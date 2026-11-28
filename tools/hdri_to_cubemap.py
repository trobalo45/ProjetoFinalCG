#!/usr/bin/env python3
"""
hdri_to_cubemap.py - converte um HDRI equirretangular (Radiance .hdr) nas 6
faces de um cubemap LDR (JPG), no formato que o BikeTrail le
(<prefixo>_posx.jpg, _negx, _posy, _negy, _posz, _negz).

Usado para a skybox (Fase 4) com o HDRI "Pizzo Pernice" do Poly Haven (CC0):
  https://polyhaven.com/a/pizzo_pernice
  (ficheiro: https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/4k/pizzo_pernice_4k.hdr)

Uso:
  tools/.venv/bin/python tools/hdri_to_cubemap.py pizzo_pernice_4k.hdr assets/skybox/sky \
      --size 1024 --sun-azimuth 225 --horizon-shift 2.5

Passos:
  1. Le o .hdr (RGBE com RLE por linhas, so numpy).
  2. Encontra o sol (centroide dos pixeis mais brilhantes) e roda o panorama em
     azimute para o sol do HDRI ficar na direcao do sol da aplicacao
     (kSunDir em main.cpp: de sudoeste, azimute 225 graus a partir do norte).
  3. --horizon-shift: o HDRI foi tirado num cume, por isso o horizonte "visual"
     (base das montanhas distantes) esta uns graus ABAIXO do horizonte
     geometrico. Sobe-se o panorama esses graus (com peso 0 no zenite, para o
     topo nao deformar) para as montanhas ficarem logo acima do terreno.
  4. Abaixo do horizonte repete-se a linha do horizonte (ver o ciclo das faces).
  5. Tone mapping (exposicao + Reinhard estendido) e gama sRGB -> 8 bits.
  6. Para cada texel de cada face calcula-se a direcao 3D (convencao do
     OpenGL para cubemaps) e amostra-se o panorama com interpolacao bilinear.

Convencoes (iguais as da aplicacao): Y para cima, norte = -Z, este = +X.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image


# ------------------------------------------------------------------ leitura RGBE
def read_hdr(path):
    with open(path, "rb") as f:
        data = f.read()
    # Cabecalho: linhas de texto ate uma linha vazia, depois "-Y H +X W".
    pos = 0
    while True:
        end = data.index(b"\n", pos)
        line = data[pos:end]
        pos = end + 1
        if line.strip() == b"":
            break
        if line.startswith(b"FORMAT=") and b"32-bit_rle_rgbe" not in line:
            sys.exit("formato nao suportado: " + line.decode())
    end = data.index(b"\n", pos)
    dims = data[pos:end].split()
    pos = end + 1
    if dims[0] != b"-Y" or dims[2] != b"+X":
        sys.exit("orientacao nao suportada: " + data[pos:end].decode())
    H, W = int(dims[1]), int(dims[3])

    buf = np.frombuffer(data, dtype=np.uint8, offset=pos)
    img = np.empty((H, W, 4), dtype=np.uint8)
    p = 0
    for y in range(H):
        # RLE "novo": 2,2,hi,lo e depois cada um dos 4 canais em separado.
        if buf[p] != 2 or buf[p + 1] != 2 or (int(buf[p + 2]) << 8 | int(buf[p + 3])) != W:
            sys.exit("so e suportado o RLE por canais (formato novo)")
        p += 4
        for c in range(4):
            x = 0
            row = img[y, :, c]
            while x < W:
                n = int(buf[p])
                p += 1
                if n > 128:  # sequencia repetida
                    n -= 128
                    row[x:x + n] = buf[p]
                    p += 1
                else:        # sequencia literal
                    row[x:x + n] = buf[p:p + n]
                    p += n
                x += n
    e = img[..., 3].astype(np.int32)
    scale = np.where(e == 0, 0.0, np.ldexp(1.0, e - 136)).astype(np.float32)  # 2^(e-128) / 256
    return img[..., :3].astype(np.float32) * scale[..., None]


# ------------------------------------------------------------------ geometria
def face_dirs(face, n):
    # Centro de cada texel em [-1,1]. A linha 0 da imagem e t = 0 (a imagem e
    # enviada sem flip), tal como na tabela 8.19 da especificacao do OpenGL.
    c = (np.arange(n, dtype=np.float64) + 0.5) / n * 2.0 - 1.0
    sc, tc = np.meshgrid(c, c)  # sc ao longo das colunas, tc ao longo das linhas
    one = np.ones_like(sc)
    d = {
        "posx": (one, -tc, -sc),
        "negx": (-one, -tc, sc),
        "posy": (sc, one, tc),
        "negy": (sc, -one, -tc),
        "posz": (sc, -tc, one),
        "negz": (-sc, -tc, -one),
    }[face]
    v = np.stack(d, axis=-1)
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def sample_bilinear(img, u, v):
    H, W, _ = img.shape
    x = u * W - 0.5
    y = np.clip(v * H - 0.5, 0, H - 1)
    x0 = np.floor(x).astype(np.int64)
    y0 = np.floor(y).astype(np.int64)
    fx = (x - x0)[..., None]
    fy = (y - y0)[..., None]
    x0m, x1m = x0 % W, (x0 + 1) % W           # o azimute da a volta
    y1 = np.minimum(y0 + 1, H - 1)
    a = img[y0, x0m] * (1 - fx) + img[y0, x1m] * fx
    b = img[y1, x0m] * (1 - fx) + img[y1, x1m] * fx
    return a * (1 - fy) + b * fy


def luminance(rgb):
    # Soma explicita (e nao rgb @ w): o matmul do numpy com o Accelerate do
    # macOS emite avisos espurios de overflow em arrays grandes.
    return 0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]


def find_sun(img):
    lum = luminance(img)
    thr = np.percentile(lum, 99.995)
    ys, xs = np.nonzero(lum >= thr)
    w = lum[ys, xs]
    H, W = lum.shape
    # Media circular no azimute (o sol pode estar junto da costura).
    ang = (xs + 0.5) / W * 2 * np.pi
    az = np.arctan2((np.sin(ang) * w).sum(), (np.cos(ang) * w).sum()) % (2 * np.pi)
    elev = 90.0 - ((ys + 0.5) / H * 180.0 * w).sum() / w.sum()
    return np.degrees(az), elev  # azimute medido como u (0 = centro-esquerda da imagem)


def tonemap(rgb, exposure, white):
    x = rgb * exposure
    lum = luminance(x)
    # Reinhard estendido na luminancia (mantem a cor; 'white' satura a branco).
    lt = lum * (1 + lum / (white * white)) / (1 + lum)
    x = x * (lt / np.maximum(lum, 1e-8))[..., None]
    x = np.clip(x, 0, 1)
    srgb = np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(x, 1 / 2.4) - 0.055)
    return (np.clip(srgb, 0, 1) * 255 + 0.5).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("hdr")
    ap.add_argument("prefix", help="ex.: assets/skybox/sky -> sky_posx.jpg, ...")
    ap.add_argument("--size", type=int, default=1024)
    ap.add_argument("--sun-azimuth", type=float, default=225.0,
                    help="azimute (graus a partir do norte, sentido horario) onde por o sol do HDRI")
    ap.add_argument("--horizon-shift", type=float, default=0.0, help="graus a subir o panorama no horizonte")
    ap.add_argument("--exposure", type=float, default=1.0)
    ap.add_argument("--white", type=float, default=6.0)
    ap.add_argument("--quality", type=int, default=90)
    ap.add_argument("--preview", help="grava tambem o panorama tonemapped (equirretangular)")
    a = ap.parse_args()

    img = read_hdr(a.hdr)
    H, W, _ = img.shape
    print(f"{a.hdr}: {W}x{H}, max {img.max():.0f}")
    sun_u_deg, sun_el = find_sun(img)
    print(f"sol no HDRI: u = {sun_u_deg:.1f} graus, elevacao {sun_el:.1f} graus")

    # Azimute da aplicacao (0 = norte = -Z, 90 = este = +X): az = atan2(x, -z).
    # Coluna do panorama: u = (az + offset) / 360. Com o offset o sol do HDRI
    # (u = sun_u_deg) fica no azimute pedido.
    offset = sun_u_deg - a.sun_azimuth

    if a.preview:
        Image.fromarray(tonemap(img, a.exposure, a.white)).save(a.preview, quality=a.quality)

    os.makedirs(os.path.dirname(a.prefix) or ".", exist_ok=True)
    shift = np.radians(a.horizon_shift)
    for face in ("posx", "negx", "posy", "negy", "posz", "negz"):
        d = face_dirs(face, a.size)
        az = np.degrees(np.arctan2(d[..., 0], -d[..., 2]))
        # Abaixo do horizonte repete-se a linha do horizonte (el = 0): o chao da
        # fotografia nunca se ve (fica atras do terreno ou e substituido pelo
        # nevoeiro no skybox.frag) e assim nao "suja" os mipmaps que o
        # nevoeiro usa para tirar a cor do horizonte.
        el = np.maximum(np.arcsin(np.clip(d[..., 1], -1, 1)), 0.0)
        # Subir o horizonte: elevacao a ler no panorama = el - shift*(1 - |el|/90),
        # deslocamento maximo no horizonte e nulo nos polos.
        el_src = el - shift * (1 - np.abs(el) / (np.pi / 2))
        u = ((az + offset) / 360.0) % 1.0
        v = 0.5 - el_src / np.pi
        rgb = sample_bilinear(img, u, v)
        out = f"{a.prefix}_{face}.jpg"
        Image.fromarray(tonemap(rgb, a.exposure, a.white)).save(out, quality=a.quality)
        print("  ", out)


if __name__ == "__main__":
    main()
