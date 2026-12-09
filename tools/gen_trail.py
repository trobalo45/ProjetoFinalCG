#!/usr/bin/env python3
"""
gen_trail.py - escolhe os pontos de controlo de um trilho de BTT a partir do heightmap.

Porque nao a mao: um trilho credivel desce em curvas para respeitar um declive
maximo, e isso e um problema de caminho mais curto com restricoes.

Porque nao um Dijkstra pixel a pixel: o caminho resultante ziguezagueia a
escala de 10-20 m; com so 15-25 pontos de controlo a spline nao consegue
reproduzir esses ziguezagues e corta a encosta a direito (testado: declives de
40%). Por isso o grafo e construido de forma a que os seus nos ja sejam
candidatos a pontos de controlo, e cada aresta seja um troco RETO valido:

  1. Nos numa grelha de 50 m; arestas retas para 32 direcoes (50-212 m).
     Uma aresta so existe se o terreno AO LONGO do segmento (amostrado a 5 m)
     tiver declive <= EDGE_SLOPE numa janela de 10 m.
     Custo = comprimento * (1 + (declive_medio / 0.08)^2): prefere descer
     devagar, o que gera curvas e, as vezes, pequenas subidas.
  2. Dijkstra a partir de varios cumes candidatos (maximos locais altos);
     para cada um, o vale e o ponto alcancavel mais baixo a 2.5-3.5 km em linha
     reta. Fica o par com maior desnivel.
  3. "String pulling": a partir de cada ponto salta-se para o ponto mais
     distante do caminho cujo segmento reto ainda e valido -> poucos pontos.
  4. Validacao com a MESMA curva da aplicacao (spline natural; --spline catmull), assente
     no terreno com a altura exata dos triangulos (= Terrain::surfaceHeightAt), a cada 1 m.
     Onde o declive passar MAX_SLOPE, insere-se o ponto medio desse troco reto
     (que e valido), puxando a spline para a reta. Desde a Fase 9 tambem onde a
     spline se afasta > MAX_POLY_DEV do troco reto (a spline natural e global e,
     junto a trocos longos, "embarriga"). Repete ate MAX_POINTS.
     --refine f.txt faz SO este passo num trilho existente (sem nova procura).
  5. Como o cume mais alto raramente tem uma descida <= 20% com <= 25 pontos,
     testam-se muitos pares cume/vale e fica o valido com maior desnivel.
     Rejeitam-se viragens > 110 graus nos pontos de controlo: com a spline, uma
     inversao de marcha curta vira um laco irrealista.

Declive = |dh| / distancia horizontal numa janela de 10 m (igual a aplicacao).

Saida: uma linha "x z" por ponto, em metros, no sistema do terreno (centrado
na origem, linha 0 da imagem = z minimo), comentarios com '#'. E o mesmo
formato que o futuro conversor de GPX vai gerar.

Uso:
  tools/.venv/bin/python tools/gen_trail.py [heightmap.png] [-o assets/trails/default.txt]
         [--mpp 10] [--max-height 1000]
"""
import argparse
import heapq

import numpy as np
from PIL import Image

NODE_STEP = 5       # px entre nos do grafo (5 px * 10 m = 50 m)
SAMPLE = 5.0        # m entre amostras ao testar um segmento
WINDOW = 10.0       # m, janela para medir o declive
EDGE_SLOPE = 0.18   # limite nos segmentos retos (folga para a spline)
MAX_SLOPE = 0.20    # limite final pedido
MIN_POINTS, MAX_POINTS = 15, 25
MAX_TURN = 110.0    # graus; viragens maiores sao inversoes (a spline faz um "laco")
MAX_POLY_DEV = 50.0  # m: afastamento maximo da spline ao troco reto validado (Fase 9)
# 32 direcoes: todos os (dr, dc) com |dr|,|dc| <= 3 e primos entre si. Com so 8
# direcoes um rumo intermedio vira um "dente de serra" artificial da grelha.
DIRS = [(dr, dc) for dr in range(-3, 4) for dc in range(-3, 4)
        if (dr or dc) and np.gcd(abs(dr), abs(dc)) == 1]


class Terrain:
    """Espelho de src/Terrain: mesmas coordenadas, heightAt (bilinear) e surfaceHeightAt."""

    def __init__(self, path, mpp, max_height):
        img = np.array(Image.open(path))
        scale = 65535.0 if img.dtype == np.uint16 or img.max() > 255 else 255.0
        self.h = img.astype(np.float64) / scale * max_height
        self.rows, self.cols = self.h.shape
        self.mpp = mpp
        self.min_x = -0.5 * (self.cols - 1) * mpp
        self.min_z = -0.5 * (self.rows - 1) * mpp

    def world(self, c, r):
        return np.array([self.min_x + c * self.mpp, self.min_z + r * self.mpp])

    def height_at(self, x, z):
        gx = np.clip((np.asarray(x) - self.min_x) / self.mpp, 0, self.cols - 1)
        gz = np.clip((np.asarray(z) - self.min_z) / self.mpp, 0, self.rows - 1)
        c = np.minimum(gx.astype(int), self.cols - 2)
        r = np.minimum(gz.astype(int), self.rows - 2)
        fx, fz = gx - c, gz - r
        h = self.h
        top = h[r, c] + (h[r, c + 1] - h[r, c]) * fx
        bot = h[r + 1, c] + (h[r + 1, c + 1] - h[r + 1, c]) * fx
        return top + (bot - top) * fz

    def surface_height_at(self, x, z):
        """Altura EXATA da malha desenhada (= Terrain::surfaceHeightAt): cada celula
        sao 2 triangulos, (c,r)-(c,r+1)-(c+1,r) se fx+fz <= 1, senao o outro.
        E a altura que a aplicacao usa para o trilho assente (Fase 3)."""
        gx = np.clip((np.asarray(x) - self.min_x) / self.mpp, 0, self.cols - 1)
        gz = np.clip((np.asarray(z) - self.min_z) / self.mpp, 0, self.rows - 1)
        c = np.minimum(gx.astype(int), self.cols - 2)
        r = np.minimum(gz.astype(int), self.rows - 2)
        fx, fz = gx - c, gz - r
        h = self.h
        h00, h10, h01, h11 = h[r, c], h[r, c + 1], h[r + 1, c], h[r + 1, c + 1]
        low = h00 + (h10 - h00) * fx + (h01 - h00) * fz
        high = h11 + (h01 - h11) * (1 - fx) + (h10 - h11) * (1 - fz)
        return np.where(fx + fz <= 1, low, high)

    def segment_slope(self, a, b):
        """Declive maximo (janela WINDOW) ao longo do segmento reto a->b (XZ)."""
        L = np.linalg.norm(b - a)
        n = max(int(np.ceil(L / SAMPLE)), 2)
        t = np.linspace(0, 1, n + 1)
        p = a[None, :] + t[:, None] * (b - a)[None, :]
        h = self.surface_height_at(p[:, 0], p[:, 1])
        k = max(int(round(WINDOW / (L / n))), 1)
        k = min(k, n)
        return np.max(np.abs(h[k:] - h[:-k])) / (k * L / n)


# ---------------------------------------------------------------- spline
def catmull_rom_centripetal(pts, samples_per_seg=400):
    """Catmull-Rom centripeta (alpha = 0.5), mesma formulacao de
    src/CatmullRomSpline.cpp (algoritmo de Barry-Goldman). pts: (n,2) em XZ."""
    p = np.asarray(pts, dtype=float)
    p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])  # pontos fantasma nas pontas
    out = []
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[i - 1], p[i], p[i + 1], p[i + 2]
        t0 = 0.0
        t1 = t0 + max(np.linalg.norm(p1 - p0), 1e-6) ** 0.5
        t2 = t1 + max(np.linalg.norm(p2 - p1), 1e-6) ** 0.5
        t3 = t2 + max(np.linalg.norm(p3 - p2), 1e-6) ** 0.5
        u = np.linspace(0, 1, samples_per_seg, endpoint=False)[:, None]
        t = t1 + u * (t2 - t1)
        a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1
        a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2
        a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3
        b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2
        b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3
        out.append((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2)
    out.append(p[-2][None, :])
    return np.vstack(out), samples_per_seg


def natural_cubic_coeffs(u, v):
    """Parametric1DSpline::Build do codigo do professor (interpolationspline3D),
    igual a src/NaturalCubicSpline.cpp: sistema tridiagonal nos c_i, c_0 = c_{n-1} = 0."""
    n = len(u)
    a = np.asarray(v, float)
    h = np.diff(u)
    alpha = np.zeros(n)
    alpha[1:-1] = 3.0 / h[1:] * (a[2:] - a[1:-1]) - 3.0 / h[:-1] * (a[1:-1] - a[:-2])
    l, mu, z = np.ones(n), np.zeros(n), np.zeros(n)
    for i in range(1, n - 1):
        l[i] = 2.0 * (u[i + 1] - u[i - 1]) - h[i - 1] * mu[i - 1]
        mu[i] = h[i] / l[i]
        z[i] = (alpha[i] - h[i - 1] * z[i - 1]) / l[i]
    c = np.zeros(n)
    for i in range(n - 2, -1, -1):
        c[i] = z[i] - mu[i] * c[i + 1]
    b = (a[1:] - a[:-1]) / h - h * (c[1:] + 2.0 * c[:-1]) / 3.0
    d = (c[1:] - c[:-1]) / (3.0 * h)
    return a[:-1], b, c[:-1], d


def natural_cubic(pts, samples_per_seg=400):
    """Spline cubica natural 3D do professor (NaturalCubicSpline3D): nos por
    comprimento de corda, uma spline 1D por coordenada. Mesma saida que
    catmull_rom_centripetal (samples_per_seg amostras por troco + ultimo ponto)."""
    p = np.asarray(pts, dtype=float)
    keep = np.concatenate([[True], np.linalg.norm(np.diff(p, axis=0), axis=1) > 1e-6])
    p = p[keep]  # pontos repetidos (corda 0) partem o sistema, como na app
    u = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    co = [natural_cubic_coeffs(u, p[:, k]) for k in range(p.shape[1])]
    f = np.linspace(0, 1, samples_per_seg, endpoint=False)
    du = (np.diff(u)[:, None] * f[None, :]).ravel()
    seg = np.repeat(np.arange(len(u) - 1), samples_per_seg)
    out = np.column_stack([a[seg] + du * (b[seg] + du * (c[seg] + du * d[seg])) for a, b, c, d in co])
    return np.vstack([out, p[-1][None, :]]), samples_per_seg


# Curva usada por drape() e pelos scripts: a mesma da app (--spline). Natural
# por omissao desde a Fase 9; "catmull" para a das Fases 2-8.
SPLINE = "natural"


def spline_dense(pts, samples_per_seg=400, kind=None):
    kind = kind or SPLINE
    if kind == "natural":
        return natural_cubic(pts, samples_per_seg)
    return catmull_rom_centripetal(pts, samples_per_seg)


def drape(T, ctrl):
    """Igual a Trail::drape() da aplicacao: spline 3D pelos pontos de controlo
    (y = altura do terreno), reamostrada a cada ~1 m de comprimento de arco, e
    cada amostra assente no terreno (y = height_at). Devolve sH (distancia
    horizontal acumulada), x, z, h e o segmento de controlo de cada amostra."""
    P = np.asarray(ctrl, float)
    P3 = np.column_stack([P[:, 0], T.surface_height_at(P[:, 0], P[:, 1]), P[:, 1]])
    dense, sps = spline_dense(P3)
    seg_of = np.minimum(np.arange(len(dense)) // sps, len(ctrl) - 2)
    cum = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
    n = int(np.ceil(cum[-1]))
    s = np.linspace(0, cum[-1], n + 1)
    x = np.interp(s, cum, dense[:, 0])
    z = np.interp(s, cum, dense[:, 2])
    seg = seg_of[np.minimum(np.searchsorted(cum, s), len(dense) - 1)]
    sH = np.concatenate([[0], np.cumsum(np.hypot(np.diff(x), np.diff(z)))])
    return sH, x, z, T.surface_height_at(x, z), seg


def slope_profile(sH, h):
    """Declive em cada amostra i: |h[j]-h[i]| / (sH[j]-sH[i]), com j a primeira
    amostra >= WINDOW m (horizontais) a frente. Igual a Trail::computeStats()."""
    j = np.searchsorted(sH, sH + WINDOW)
    valid = j < len(sH)
    i, j = np.nonzero(valid)[0], j[valid]
    return np.abs(h[j] - h[i]) / (sH[j] - sH[i])


# ---------------------------------------------------------------- grafo
def build_graph(T):
    """Para cada direcao: matrizes (valido?, custo) por no. Nos a cada NODE_STEP px.
    Vectorizado: todas as arestas com a mesma direcao tem o mesmo comprimento,
    por isso amostram-se todas de uma vez."""
    R = (T.rows - 1) // NODE_STEP + 1
    C = (T.cols - 1) // NODE_STEP + 1
    rr, cc = np.mgrid[0:R, 0:C]
    edges = {}
    for dr, dc in DIRS:
        L = np.hypot(dr, dc) * NODE_STEP * T.mpp
        n = int(np.ceil(L / SAMPLE))
        k = max(int(round(WINDOW / (L / n))), 1)
        valid = (rr + dr >= 0) & (rr + dr < R) & (cc + dc >= 0) & (cc + dc < C)
        r0, c0 = rr[valid], cc[valid]
        x0, z0 = T.world(c0 * NODE_STEP, r0 * NODE_STEP)
        t = np.linspace(0, 1, n + 1)[:, None]
        hs = T.surface_height_at(x0 + t * dc * NODE_STEP * T.mpp, z0 + t * dr * NODE_STEP * T.mpp)  # (n+1, m)
        smax = np.max(np.abs(hs[k:] - hs[:-k]), axis=0) / (k * L / n)
        g = np.abs(hs[-1] - hs[0]) / L
        ok = np.zeros((R, C), bool)
        cost = np.full((R, C), np.inf)
        good = smax <= EDGE_SLOPE
        ok[r0[good], c0[good]] = True
        cost[r0[good], c0[good]] = L * (1 + (g[good] / 0.08) ** 2)
        edges[(dr, dc)] = (ok, cost)
    return R, C, edges


def dijkstra(R, C, edges, src):
    dist = np.full((R, C), np.inf)
    prev = -np.ones((R, C), dtype=np.int64)
    dist[src] = 0
    pq = [(0.0, src[0], src[1])]
    while pq:
        d, r, c = heapq.heappop(pq)
        if d > dist[r, c]:
            continue
        for (dr, dc), (ok, cost) in edges.items():
            if not ok[r, c]:
                continue
            rr, cc = r + dr, c + dc
            nd = d + cost[r, c]
            if nd < dist[rr, cc]:
                dist[rr, cc] = nd
                prev[rr, cc] = r * C + c
                heapq.heappush(pq, (nd, rr, cc))
    return dist, prev


def plan(T, C, prev, H, valley):
    """Do caminho do Dijkstra (cume->vale) ate aos pontos de controlo validados.
    Devolve (ctrl, s, x, z, h)."""
    path, k = [], valley[0] * C + valley[1]
    while k != -1:
        r, c = divmod(int(k), C)
        path.append(T.world(c * NODE_STEP, r * NODE_STEP))
        k = prev[r, c]
    path = path[::-1]  # o Dijkstra correu a partir do cume

    # String pulling: do ponto i salta para o j mais distante com segmento reto valido.
    ctrl, i = [path[0]], 0
    while i < len(path) - 1:
        j = len(path) - 1
        while j > i + 1 and T.segment_slope(path[i], path[j]) > EDGE_SLOPE:
            j -= 1
        ctrl.append(path[j])
        i = j

    # Minimo de pontos: partir o troco mais longo ao meio (o ponto medio de um troco valido e valido).
    while len(ctrl) < MIN_POINTS:
        k = int(np.argmax([np.linalg.norm(ctrl[i + 1] - ctrl[i]) for i in range(len(ctrl) - 1)]))
        ctrl.insert(k + 1, 0.5 * (ctrl[k] + ctrl[k + 1]))

    return refine(T, ctrl, MAX_POINTS)


def poly_deviation(ctrl, x, z, seg):
    """Distancia (XZ) de cada amostra da spline ao troco RETO entre os seus dois
    pontos de controlo. Os trocos retos foram validados (declive), por isso uma
    spline que se afasta muito deles sai do corredor testado: e o "overshoot"."""
    C = np.asarray(ctrl, float)
    a, b, p = C[seg], C[seg + 1], np.column_stack([x, z])
    ab = b - a
    u = np.clip(np.sum((p - a) * ab, 1) / np.maximum(np.sum(ab * ab, 1), 1e-9), 0, 1)
    return np.linalg.norm(p - (a + u[:, None] * ab), axis=1)


def refine(T, ctrl, max_points):
    """Validar com a spline; onde o declive passar MAX_SLOPE ou a curva se afastar
    mais de MAX_POLY_DEV do troco reto, inserir o ponto medio desse troco (o
    ponto medio de um troco valido e valido e puxa a spline para a reta)."""
    ctrl = [np.asarray(c, float) for c in ctrl]
    while True:
        s, x, z, h, seg = drape(T, ctrl)
        sl = slope_profile(s, h)
        dv = poly_deviation(ctrl, x, z, seg)
        worst = int(np.argmax(sl))
        if (sl[worst] <= MAX_SLOPE and dv.max() <= MAX_POLY_DEV) or len(ctrl) >= max_points:
            return ctrl, s, x, z, h
        if sl[worst] > MAX_SLOPE:
            k = int(seg[min(worst + int(WINDOW) // 2, len(seg) - 1)])
        else:
            k = int(seg[int(np.argmax(dv))])
        ctrl.insert(k + 1, 0.5 * (ctrl[k] + ctrl[k + 1]))


def max_turn(ctrl):
    """Maior mudanca de direcao (graus) nos pontos de controlo interiores."""
    P = np.asarray(ctrl)
    d = np.diff(P, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None]
    cosang = np.clip(np.sum(d[:-1] * d[1:], axis=1), -1, 1)
    return np.degrees(np.arccos(cosang)).max()


def summarize(s, x, z, h):
    dh = np.diff(h)
    return dict(length=np.sum(np.sqrt(np.diff(x) ** 2 + np.diff(z) ** 2 + dh ** 2)),
                up=dh[dh > 0].sum(), down=-dh[dh < 0].sum(), slope=slope_profile(s, h).max(),
                hmin=h.min(), hmax=h.max())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('heightmap', nargs='?', default='assets/heightmaps/provisorio_1025.png')
    ap.add_argument('-o', '--out', default='assets/trails/default.txt')
    ap.add_argument('--mpp', type=float, default=10.0)
    ap.add_argument('--max-height', type=float, default=1000.0)
    ap.add_argument('--min-dist', type=float, default=2000.0, help='distancia minima cume-vale em linha reta (m)')
    ap.add_argument('--max-dist', type=float, default=4500.0)
    ap.add_argument('--peaks', type=int, default=40, help='cumes candidatos a testar')
    ap.add_argument('--valleys', type=int, default=8, help='vales candidatos por cume')
    ap.add_argument('--spline', default='natural', choices=['natural', 'catmull'],
                    help='curva usada na validacao (a mesma da app)')
    ap.add_argument('--refine', metavar='TRILHO',
                    help='nao procura: so valida/acrescenta pontos a um trilho existente (Fase 9)')
    args = ap.parse_args()
    global SPLINE
    SPLINE = args.spline

    T = Terrain(args.heightmap, args.mpp, args.max_height)
    if args.refine:
        old = np.loadtxt(args.refine)
        ctrl, s, x, z, h = refine(T, list(old), MAX_POINTS + 10)
        st = summarize(s, x, z, h)
        dv = poly_deviation(ctrl, x, z, drape(T, ctrl)[4])
        summary = (f"{len(ctrl)} pontos ({len(ctrl) - len(old)} acrescentados a {args.refine}), {st['length'] / 1000:.2f} km, "
                   f"D+ {st['up']:.0f} m, D- {st['down']:.0f} m, declive max {st['slope'] * 100:.1f}% (janela de 10 m), "
                   f"afastamento max ao troco reto {dv.max():.1f} m, alt {st['hmin']:.0f}..{st['hmax']:.0f} m")
        print(summary)
        write_trail(args.out, ctrl, args, summary + f" [spline {SPLINE}]")
        return
    R, C, edges = build_graph(T)
    H = T.h[::NODE_STEP, ::NODE_STEP][:R, :C]
    rr, cc = np.mgrid[0:R, 0:C]
    inner = (rr > R * 0.12) & (rr < R * 0.88) & (cc > C * 0.12) & (cc < C * 0.88)

    # Cumes candidatos: maximos locais (janela 7x7 nos = 350 m) na zona central.
    pad = np.pad(H, 3, constant_values=-1)
    win = np.max([pad[3 + i:3 + i + R, 3 + j:3 + j + C] for i in range(-3, 4) for j in range(-3, 4)], axis=0)
    peaks = sorted(map(tuple, np.argwhere((H >= win) & inner)), key=lambda p: -H[p])[:args.peaks]

    # Procura: para cada cume, os vales alcancaveis mais baixos (afastados >= 500 m
    # entre si); fica o par VALIDO (<= MAX_POINTS, <= MAX_SLOPE, 4-8 km, sem
    # viragens > MAX_TURN) com maior
    # pontuacao = desnivel + bonus por alguma subida (ate 60 m).
    best, tried = None, 0
    for pk in peaks:
        dist, prev = dijkstra(R, C, edges, pk)
        dd = np.hypot(rr - pk[0], cc - pk[1]) * NODE_STEP * T.mpp
        cand = np.isfinite(dist) & inner & (dd >= args.min_dist) & (dd <= args.max_dist)
        order = sorted(map(tuple, np.argwhere(cand)), key=lambda v: H[v])
        chosen = []
        for v in order:
            if len(chosen) >= args.valleys or H[pk] - H[v] < 150:
                break
            if all(np.hypot(v[0] - u[0], v[1] - u[1]) * NODE_STEP * T.mpp >= 500 for u in chosen):
                chosen.append(v)
        for v in chosen:
            tried += 1
            ctrl, s, x, z, h = plan(T, C, prev, H, v)
            st = summarize(s, x, z, h)
            if (st['slope'] > MAX_SLOPE or not (4000 <= st['length'] <= 8000)
                    or max_turn(ctrl) > MAX_TURN):
                continue
            score = (h[0] - h[-1]) + min(st['up'], 60.0)
            if best is None or score > best[0]:
                best = (score, ctrl, st)
    if best is None:
        raise SystemExit(f'Nenhum trilho valido em {tried} pares testados '
                         '(terreno demasiado ingreme para <= %.0f%% com <= %d pontos)' % (MAX_SLOPE * 100, MAX_POINTS))
    _, ctrl, st = best

    summary = (f"{len(ctrl)} pontos, {st['length'] / 1000:.2f} km, D+ {st['up']:.0f} m, D- {st['down']:.0f} m, "
               f"declive max {st['slope'] * 100:.1f}% (janela de 10 m), alt {st['hmin']:.0f}..{st['hmax']:.0f} m")
    print(f'{tried} pares cume/vale testados. Melhor: {summary}')

    write_trail(args.out, ctrl, args, summary + f" [spline {SPLINE}]")


def write_trail(out, ctrl, args, summary):
    with open(out, 'w') as f:
        f.write('# BikeTrail - pontos de controlo do trilho\n')
        f.write('# Formato: uma linha por ponto, "x z" em metros, no sistema do terreno\n')
        f.write('#   (centrado na origem, Y para cima, linha 0 do heightmap = z minimo).\n')
        f.write('#   A altura NAO vem daqui: a aplicacao usa Terrain::heightAt(x, z).\n')
        f.write(f'# Gerado por tools/gen_trail.py a partir de {args.heightmap}\n')
        f.write(f'#   escala: {args.mpp:g} m/px, desnivel {args.max_height:g} m\n')
        f.write(f'#   {summary}\n')
        for p in ctrl:
            f.write(f'{p[0]:.1f} {p[1]:.1f}\n')
    print('Escrito', out)


if __name__ == '__main__':
    main()
