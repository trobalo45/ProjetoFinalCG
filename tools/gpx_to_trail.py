#!/usr/bin/env python3
"""
gpx_to_trail.py - trilho real (GPX do Wikiloc) -> pontos de controlo do BikeTrail.

Fase 8. Trilho "Covilha - Agua Alta", de Francisco Bizarro, no Wikiloc
(https://pt.wikiloc.com/trilhas-mountain-bike/covilha-agua-alta-69653331).
O GPX nao vai para o git (e de outro autor); vai so o resultado convertido.

Uso (a partir da pasta BikeTrail, depois do tools/dem_to_heightmap.py):
  tools/.venv/bin/python tools/gpx_to_trail.py assets/real/covilha-agua-alta.gpx \
      --terrain assets/heightmaps/real --out assets/trails/real
  (ou: make real-trail)
Escreve:
  <out>.txt      pontos de controlo "x z" (formato de sempre; vai para o git)
  <out>_gpx.txt  tracado LIMPO reamostrado a 2 m (debug: a tecla T desenha-o)
  --debug-image  imagem antes/depois da limpeza

Passos:
  1. WGS84 (lat/lon) -> EPSG:3763 (pyproj) -> coordenadas locais do terreno
     (x = X - center_x, z = -(Y - center_y), do JSON do heightmap).
  2. Limpeza do ruido do GPS:
     a) pontos a menos de 2 m do anterior;
     b) idas e voltas: se o tracado volta a menos de 6 m de um ponto depois de
        andar 15-150 m, o que esta entre os dois e um desvio (ida e volta ou
        "voltas" de uma paragem) e e removido;
     c) emaranhado final: a parte final em que pelo menos metade das viragens
        passa de 60 graus (o GPS a vaguear parado), a partir da 1a viragem forte;
     d) suavizacao ligeira: gaussiana ao longo do comprimento de arco
        (sigma = 3 m), com as pontas fixas.
     A ALTITUDE do GPX nao e usada (o GPS erra dezenas de metros: este tem um
     degrau de +104 m a meio): a altura vem do terreno, como no resto da app.
  3. Pontos de controlo: Douglas-Peucker sobre o tracado limpo e depois,
     enquanto a spline (a MESMA da app: por omissao a natural do professor,
     --spline catmull para a Catmull-Rom centripeta; 3D, com a altura do
     terreno nos pontos de controlo) se afastar mais de --tol m do tracado,
     acrescenta-se no troco o ponto do tracado mais afastado.
  4. Estatisticas com o mesmo assentamento da app (Trail::drape).
"""
import argparse
import json
import math
import os
import sys

import gpxpy
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from pyproj import Transformer
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_trail  # noqa: E402
from gen_trail import drape, spline_dense, summarize  # noqa: E402  (mesma spline e assentamento)


class RealTerrain:
    """Espelho de src/Terrain com a escala do JSON (altitude = min + v (max - min))."""

    def __init__(self, prefix):
        self.meta = json.load(open(prefix + ".json"))
        img = np.array(Image.open(prefix + ".png")).astype(np.float64) / 65535.0
        lo, hi = self.meta["min_altitude"], self.meta["max_altitude"]
        self.h = lo + img * (hi - lo)
        self.rows, self.cols = self.h.shape
        self.mpp = self.meta["meters_per_pixel"]
        self.min_x = -0.5 * (self.cols - 1) * self.mpp
        self.min_z = -0.5 * (self.rows - 1) * self.mpp

    def to_local(self, X, Y):
        return np.asarray(X) - self.meta["center_x"], -(np.asarray(Y) - self.meta["center_y"])

    def surface_height_at(self, x, z):
        """= Terrain::surfaceHeightAt (os 2 triangulos de cada celula)."""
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


# ------------------------------------------------------------------ limpeza
def arclen(P):
    return np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P, axis=0).T))])


def remove_close(P, keep, min_d):
    out = [0]
    for i in range(1, len(P)):
        if np.hypot(*(P[i] - P[out[-1]])) >= min_d:
            out.append(i)
    return P[out], keep[out], len(P) - len(out)


def remove_out_and_back(P, keep, near=6.0, arc_min=15.0, arc_max=150.0):
    """Corta os desvios: de i salta para o ULTIMO j (arco <= arc_max) que fica a
    menos de 'near' m de P[i] depois de andar mais de arc_min m."""
    cum = arclen(P)
    out, cuts, i = [], [], 0
    while i < len(P):
        out.append(i)
        best = None
        j = i + 2
        while j < len(P) and cum[j] - cum[i] <= arc_max:
            if cum[j] - cum[i] > arc_min and np.hypot(*(P[j] - P[i])) < near:
                best = j
            j += 1
        if best is not None:
            cuts.append((int(keep[i]), int(keep[best]), round(float(cum[best] - cum[i]))))
            i = best
        else:
            i += 1
    return P[out], keep[out], cuts


def turn_angles(P):
    s = np.diff(P, axis=0)
    L = np.hypot(*s.T)
    c = (s[:-1] * s[1:]).sum(1) / np.maximum(L[:-1] * L[1:], 1e-9)
    return np.r_[0.0, np.degrees(np.arccos(np.clip(c, -1, 1))), 0.0]


def cut_tail_tangle(P, keep, sharp=60.0, frac=0.5, search=0.1):
    """Emaranhado final: o menor k (nos ultimos 10% do tracado) com uma viragem
    > sharp em k e pelo menos 'frac' das viragens de k ate ao fim > sharp."""
    a = turn_angles(P)
    n = len(P)
    best = None
    for k in range(int(n * (1 - search)), n - 1):
        tail = a[k:n - 1]
        if a[k] > sharp and (tail > sharp).mean() >= frac:
            best = k
            break
    if best is None:
        return P, keep, None
    return P[:best], keep[:best], int(keep[best])


def resample(P, step):
    cum = arclen(P)
    s = np.linspace(0, cum[-1], max(int(np.ceil(cum[-1] / step)), 1) + 1)
    return np.column_stack([np.interp(s, cum, P[:, 0]), np.interp(s, cum, P[:, 1])])


def smooth(P, sigma):
    """Gaussiana ao longo do arco (amostras a 1 m), pontas fixas; devolve a 1 m."""
    Q = resample(P, 1.0)
    r = int(3 * sigma)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    pad = np.vstack([np.repeat(Q[:1], r, 0), Q, np.repeat(Q[-1:], r, 0)])
    S = np.column_stack([np.convolve(pad[:, i], k, mode="valid") for i in range(2)])
    S[0], S[-1] = Q[0], Q[-1]
    return S, Q


# ------------------------------------------------------------------ pontos de controlo
def rdp(P, eps):
    """Douglas-Peucker iterativo; devolve os indices mantidos."""
    keep = np.zeros(len(P), bool)
    keep[0] = keep[-1] = True
    stack = [(0, len(P) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        d = P[b] - P[a]
        L = np.hypot(*d)
        q = P[a + 1:b] - P[a]
        dist = np.abs(d[0] * q[:, 1] - d[1] * q[:, 0]) / L if L > 1e-9 else np.hypot(*q.T)
        i = int(np.argmax(dist))
        if dist[i] > eps:
            keep[a + 1 + i] = True
            stack += [(a, a + 1 + i), (a + 1 + i, b)]
    return np.nonzero(keep)[0]


def spline_xz(T, ctrl):
    P3 = np.column_stack([ctrl[:, 0], T.surface_height_at(ctrl[:, 0], ctrl[:, 1]), ctrl[:, 1]])
    dense, sps = spline_dense(P3, samples_per_seg=400)
    return dense[:, [0, 2]]


def deviation(T, track, idx):
    """Distancias tracado->spline e spline->tracado (XZ) para os controlos idx."""
    S = spline_xz(T, track[idx])
    d_ts = cKDTree(S).query(track)[0]
    d_st = cKDTree(track).query(S)[0]
    return d_ts, d_st


def choose_controls(T, track, tol, eps):
    """Douglas-Peucker e depois refinamento nos DOIS sentidos: um troco esta
    mal se algum ponto do tracado ficar a mais de tol da spline OU algum ponto
    da spline ficar a mais de tol do tracado (ex.: a spline "a passar ao lado"
    numa curva apertada). Nesse troco acrescenta-se o ponto do tracado mais
    afastado da spline."""
    idx = rdp(track, eps)
    sps = 400  # amostras por troco (como em spline_xz)
    for it in range(60):
        d_ts, d_st = deviation(T, track, idx)
        seg_bad = np.zeros(len(idx) - 1, bool)
        pos = np.searchsorted(idx, np.arange(len(track)), side="right") - 1
        seg_bad[np.clip(pos[d_ts > tol], 0, len(idx) - 2)] = True
        seg_bad[np.minimum(np.nonzero(d_st > tol)[0] // sps, len(idx) - 2)] = True
        if not seg_bad.any():
            return idx, it
        new = set(idx.tolist())
        for k in np.nonzero(seg_bad)[0]:
            a, b = idx[k], idx[k + 1]
            if b - a < 2:
                continue
            new.add(int(a + 1 + np.argmax(d_ts[a + 1:b])))
        if len(new) == len(idx):
            return idx, it  # nada a acrescentar (trocos ja de 1 passo)
        idx = np.array(sorted(new))
    return idx, 60


# ------------------------------------------------------------------ imagem de debug
def debug_image(path, raw, clean, ctrl, cuts_pts, tail_pt):
    f = ImageFont.truetype("assets/fonts/Inter-Regular.ttf", 15)
    fb = ImageFont.truetype("assets/fonts/Inter-Bold.ttf", 16)
    W = 560

    def panel(title, center, half, layers):
        im = Image.new("RGB", (W, W), "white")
        d = ImageDraw.Draw(im)
        sc = (W - 40) / (2 * half)
        m = lambda p: (W / 2 + (p[0] - center[0]) * sc, W / 2 + (p[1] - center[1]) * sc)  # z para baixo = sul
        for pts, col, wd, dots in layers:
            if len(pts) > 1:
                d.line([m(p) for p in pts], fill=col, width=wd)
            if dots:
                for p in pts:
                    c = m(p)
                    d.ellipse([c[0] - 2.5, c[1] - 2.5, c[0] + 2.5, c[1] + 2.5], fill=col)
        d.text((10, 8), title, fill=(0, 0, 0), font=fb)
        d.text((10, W - 24), f"{2 * half:.0f} m de lado", fill=(90, 90, 90), font=f)
        return im

    gray, red, blue, green = (150, 150, 150), (215, 40, 40), (30, 90, 220), (0, 150, 60)
    lo, hi = raw.min(0), raw.max(0)
    whole = panel("Tracado inteiro: GPX (cinzento) vs limpo (azul)", (lo + hi) / 2, (hi - lo).max() / 2 + 60,
                  [(raw, gray, 3, False), (clean, blue, 2, False)])
    ims = [whole]
    for (a, b), title in zip(cuts_pts[:2], ["Ida e volta 1", "Ida e volta 2"]):
        c = (a + b) / 2
        ims.append(panel(title + ": GPX (cinzento), limpo (azul)", c, 70,
                         [(raw, gray, 2, True), (clean, blue, 3, False)]))
    if tail_pt is not None:
        ims.append(panel("Fim: emaranhado cortado; controlos (verde)", tail_pt, 90,
                         [(raw, gray, 2, True), (clean, blue, 3, False), (ctrl, green, 1, True)]))
    out = Image.new("RGB", (2 * W, 2 * W), "white")
    for i, im in enumerate(ims[:4]):
        out.paste(im, ((i % 2) * W, (i // 2) * W))
    out.save(path, quality=90)


# ------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("gpx")
    ap.add_argument("--terrain", default="assets/heightmaps/real", help="prefixo do heightmap (.png + .json)")
    ap.add_argument("--out", default="assets/trails/real")
    ap.add_argument("--tol", type=float, default=3.0, help="m: desvio maximo spline-tracado")
    ap.add_argument("--eps", type=float, default=2.0, help="m: Douglas-Peucker inicial")
    ap.add_argument("--sigma", type=float, default=3.0, help="m: suavizacao gaussiana")
    ap.add_argument("--debug-image", default=None)
    ap.add_argument("--spline", default="natural", choices=["natural", "catmull"],
                    help="curva da app para que se escolhem os pontos (Fase 9: natural)")
    a = ap.parse_args()
    gen_trail.SPLINE = a.spline

    T = RealTerrain(a.terrain)
    g = gpxpy.parse(open(a.gpx))
    pts = [p for t in g.tracks for s in t.segments for p in s.points]
    tr = Transformer.from_crs("EPSG:4326", "EPSG:3763", always_xy=True)
    X, Y = tr.transform([p.longitude for p in pts], [p.latitude for p in pts])
    x, z = T.to_local(X, Y)
    raw = np.column_stack([x, z])
    ele = np.array([p.elevation for p in pts], float)
    print(f"GPX: {len(raw)} pontos, {arclen(raw)[-1]:.0f} m (2D), altitude GPS {ele[0]:.0f} -> {ele[-1]:.0f} m")
    jumps = np.nonzero(np.abs(np.diff(ele)) > 20)[0]
    for j in jumps:
        print(f"  altitude do GPS: salto de {ele[j + 1] - ele[j]:+.0f} m entre os pontos {j} e {j + 1} (ignorado)")
    inside = (np.abs(x) < -T.min_x) & (np.abs(z) < -T.min_z)
    if not inside.all():
        sys.exit(f"{(~inside).sum()} pontos fora do terreno: gere o heightmap com este GPX")

    keep = np.arange(len(raw))
    P, keep, n_close = remove_close(raw, keep, 2.0)
    print(f"a) pontos a < 2 m do anterior: {n_close}")
    P, keep, cuts = remove_out_and_back(P, keep)
    for i, j, arc in cuts:
        print(f"b) ida e volta: pontos {i}..{j} ({arc} m de desvio) -> removidos {j - i - 1} pontos")
    P, keep, tail = cut_tail_tangle(P, keep)
    if tail is not None:
        print(f"c) emaranhado final: cortado a partir do ponto {tail} ({len(raw) - tail} pontos)")
    S, Q = smooth(P, a.sigma)
    disp = np.hypot(*(S - Q).T)
    print(f"d) suavizacao gaussiana (sigma {a.sigma:g} m): deslocamento medio {disp.mean():.2f} m, maximo {disp.max():.2f} m")
    track = resample(S, 2.0)
    print(f"tracado limpo: {arclen(track)[-1]:.0f} m (2D), {len(track)} pontos a 2 m")

    idx, iters = choose_controls(T, track, a.tol, a.eps)
    ctrl = track[idx]
    d_ts, d_st = deviation(T, track, idx)
    s, sx, sz, sh, _ = drape(T, ctrl)
    st = summarize(s, sx, sz, sh)
    print(f"pontos de controlo: {len(ctrl)} (spline {a.spline}; Douglas-Peucker {a.eps:g} m + {iters} iteracoes de refinamento)")
    print(f"desvio tracado->spline: medio {d_ts.mean():.2f} m, p99 {np.percentile(d_ts, 99):.2f} m, maximo {d_ts.max():.2f} m")
    print(f"desvio spline->tracado: medio {d_st.mean():.2f} m, maximo {d_st.max():.2f} m")
    w = int(np.argmax(d_ts))
    s_w = s[int(np.argmin(np.hypot(sx - track[w, 0], sz - track[w, 1])))]
    print(f"desvio maximo em s ~ {s_w:.0f} m (local x {track[w, 0]:.0f}, z {track[w, 1]:.0f}): "
          f"para ver: ./biketrail --screenshot-top f.jpg --follow {s_w:.0f} --top-size 80 --debug")
    from gen_trail import slope_profile
    sp = slope_profile(s, sh)
    order = np.argsort(sp)[::-1]
    print(f"declive (janela de 10 m): p50 {100 * np.median(sp):.1f}%, p95 {100 * np.percentile(sp, 95):.1f}%, "
          f"p99 {100 * np.percentile(sp, 99):.1f}%; troços > 25%: {100 * (sp > 0.25).mean():.1f}% do trilho; "
          f"maximo em s = {s[order[0]]:.0f} m (horizontal)")
    print(f"trilho (assente no terreno, como na app): {st['length']:.0f} m, D+ {st['up']:.0f} m, D- {st['down']:.0f} m, "
          f"declive maximo {100 * st['slope']:.1f}%, altitude {st['hmin']:.0f}..{st['hmax']:.0f} m")

    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    with open(a.out + ".txt", "w") as f:
        f.write("# Trilho real: \"Covilha - Agua Alta\", de Francisco Bizarro (Wikiloc,\n")
        f.write("# https://pt.wikiloc.com/trilhas-mountain-bike/covilha-agua-alta-69653331).\n")
        f.write("# Gerado por tools/gpx_to_trail.py: GPX -> EPSG:3763 -> coordenadas locais do\n")
        f.write(f"# terreno {os.path.basename(a.terrain)} (x = X - {T.meta['center_x']:.1f}, z = -(Y - {T.meta['center_y']:.1f})).\n")
        f.write(f"# {len(ctrl)} pontos de controlo para a spline {a.spline}; a <= {max(d_ts.max(), d_st.max()):.2f} m do tracado limpo do GPX.\n")
        f.write(f"# {st['length']:.0f} m, D+ {st['up']:.0f} m, D- {st['down']:.0f} m. A altura vem do terreno.\n")
        for p in ctrl:
            f.write(f"{p[0]:.2f} {p[1]:.2f}\n")
    with open(a.out + "_gpx.txt", "w") as f:
        f.write("# Tracado LIMPO do GPX reamostrado a 2 m (so para debug: tecla T).\n")
        for p in track:
            f.write(f"{p[0]:.2f} {p[1]:.2f}\n")
    print(f"escrito {a.out}.txt e {a.out}_gpx.txt")
    if a.debug_image:
        cuts_pts = [(raw[i], raw[j]) for i, j, _ in cuts]
        debug_image(a.debug_image, raw, track, ctrl, cuts_pts, raw[tail] if tail is not None else None)
        print("imagem:", a.debug_image)


if __name__ == "__main__":
    main()
