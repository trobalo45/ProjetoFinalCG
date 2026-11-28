#!/usr/bin/env python3
"""
gen_heightmap.py - gera um heightmap PROVISORIO (PNG 16 bits, tons de cinzento).

Porque: enquanto nao temos os dados reais da DGT (MDT em GeoTIFF), precisamos
de um terreno plausivel para desenvolver o resto da aplicacao. Usamos ruido de
Perlin somado em varias oitavas (fBm) + uma componente "ridged" (cristas), o
que da montanhas com cumeadas e vales largos, ao estilo da Serra da Estrela.

Convencao (igual a que o loader C++ espera):
  branco (65535) = ponto mais alto, preto (0) = ponto mais baixo.
  Tamanho 1025x1025 = 2^10 + 1 -> 1024x1024 quadrados na malha.

Uso:
  tools/.venv/bin/python tools/gen_heightmap.py [saida.png] [--size N] [--seed S]
Dependencia: numpy (o PNG e escrito a mao com zlib, sem Pillow).
"""
import argparse
import struct
import zlib

import numpy as np


def perlin(shape, freq, rng):
    """Ruido de Perlin 2D (gradientes aleatorios numa grelha freq x freq),
    avaliado em todos os pixeis de uma vez com numpy. Devolve ~[-1, 1]."""
    h, w = shape
    # Gradientes unitarios aleatorios nos cantos da grelha
    ang = rng.uniform(0, 2 * np.pi, (freq + 1, freq + 1))
    gx, gy = np.cos(ang), np.sin(ang)

    ys = np.linspace(0, freq, h, endpoint=False)
    xs = np.linspace(0, freq, w, endpoint=False)
    X, Y = np.meshgrid(xs, ys)
    xi, yi = X.astype(int), Y.astype(int)
    xf, yf = X - xi, Y - yi

    def dot(ix, iy, dx, dy):
        return gx[iy, ix] * dx + gy[iy, ix] * dy

    n00 = dot(xi, yi, xf, yf)
    n10 = dot(xi + 1, yi, xf - 1, yf)
    n01 = dot(xi, yi + 1, xf, yf - 1)
    n11 = dot(xi + 1, yi + 1, xf - 1, yf - 1)

    # Curva "fade" de Perlin (6t^5 - 15t^4 + 10t^3): derivada continua,
    # evita o aspeto de grelha nas normais.
    u = xf * xf * xf * (xf * (xf * 6 - 15) + 10)
    v = yf * yf * yf * (yf * (yf * 6 - 15) + 10)
    nx0 = n00 + u * (n10 - n00)
    nx1 = n01 + u * (n11 - n01)
    return (nx0 + v * (nx1 - nx0)) * np.sqrt(2)


def fbm(shape, rng, base_freq=3, octaves=8, lacunarity=2, gain=0.5, ridged=False):
    """fractional Brownian motion: soma de oitavas, cada uma com o dobro da
    frequencia e metade da amplitude. 'ridged' usa 1-|n| para criar cristas."""
    total = np.zeros(shape)
    amp, freq, norm = 1.0, base_freq, 0.0
    for _ in range(octaves):
        n = perlin(shape, freq, rng)
        if ridged:
            n = 1.0 - np.abs(n)
            n = n * n
        total += amp * n
        norm += amp
        amp *= gain
        freq *= lacunarity
    return total / norm


def write_png16(path, img16):
    """Escreve um PNG grayscale de 16 bits (color type 0, bit depth 16).
    O PNG guarda as amostras em big-endian."""
    h, w = img16.shape
    raw = img16.astype('>u2').tobytes()
    stride = w * 2
    # Cada linha comeca com o byte de filtro (0 = None)
    rows = b''.join(b'\x00' + raw[y * stride:(y + 1) * stride] for y in range(h))

    def chunk(tag, data):
        c = struct.pack('>I', len(data)) + tag + data
        return c + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 16, 0, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(rows, 9))
    png += chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out', nargs='?', default='assets/heightmaps/provisorio_1025.png')
    ap.add_argument('--size', type=int, default=1025)
    ap.add_argument('--seed', type=int, default=7)
    # Fase 2: valores mais suaves do que na Fase 1 (seed 1350, 8 oitavas, ganho
    # 0.5, ^1.6). Com 10 m/px, as oitavas mais finas criavam "bossas" de ~40 m
    # e um declive mediano de 39%: irrealista e sem nenhum trilho <= 20% possivel
    # com 15-25 pontos (testado com tools/gen_trail.py). Agora o declive mediano
    # e ~22%, tipico de uma serra. A seed 7 deu o melhor trilho entre as testadas.
    ap.add_argument('--octaves', type=int, default=6)
    ap.add_argument('--gain', type=float, default=0.38)
    ap.add_argument('--power', type=float, default=2.0)
    args = ap.parse_args()

    rng = np.random.default_rng(args.seed)
    shape = (args.size, args.size)

    # Forma geral suave (colinas/vales grandes) + cristas para as cumeadas.
    base = fbm(shape, rng, base_freq=2, octaves=args.octaves, gain=args.gain)  # ~[-1,1]
    ridges = fbm(shape, rng, base_freq=3, octaves=args.octaves - 1, gain=args.gain, ridged=True)  # ~[0,1]

    base = (base - base.min()) / (base.max() - base.min())
    # As cristas pesam mais onde o terreno ja e alto (montanha), pouco nos vales.
    h = 0.55 * base + 0.45 * ridges * (0.3 + 0.7 * base)

    # Normalizar e aplicar uma curva de potencia: alarga os vales (planos no
    # fundo) e acentua os picos, como num relevo de origem glaciar.
    h = (h - h.min()) / (h.max() - h.min())
    h = h ** args.power

    img16 = np.round(h * 65535).astype(np.uint16)
    write_png16(args.out, img16)
    print(f'Escrito {args.out} ({args.size}x{args.size}, 16 bits, seed={args.seed})')


if __name__ == '__main__':
    main()
