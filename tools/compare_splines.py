#!/usr/bin/env python3
"""
compare_splines.py - Catmull-Rom centripeta vs spline natural (Fase 9), com os
numeros que vao para o NOTAS.md.

Cada curva usa os SEUS pontos de controlo (escolhidos por gpx_to_trail.py para
essa curva): real_catmull.txt (Fase 8) e real.txt (Fase 9). Mede:
  - desvio ao GPX limpo (real_gpx.txt), nos dois sentidos;
  - comprimento, D+/D-, declive maximo (trilho assente, como a app);
  - curvatura horizontal maxima (janela de +-3 m, como Trail::curvatureAt);
  - salto da curvatura nos pontos de controlo: C1 (Catmull-Rom) vs C2 (natural);
  - inclinacao da bicicleta a 20 km/h (como Bike::update: atan(v^2 k / g),
    limitada a 35 graus, filtro de 1.a ordem tau = 0.3 s a 60 FPS): variacao
    maxima do roll por segundo, antes e depois do filtro;
  - "overshoot": afastamento maximo da curva ao tracado (spline -> GPX).

Uso: tools/.venv/bin/python tools/compare_splines.py
"""
import os
import sys

import numpy as np
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_trail  # noqa: E402
from gen_trail import drape, spline_dense, summarize  # noqa: E402
from gpx_to_trail import RealTerrain  # noqa: E402

V = 20 / 3.6       # m/s
G = 9.81
DT = 1 / 60.0
TAU = 0.3
MAX_LEAN = np.radians(35.0)


def curvature_jump(T, ctrl, kind, sps=2000):
    """Curvatura da curva P(t) em XZ a cada lado de cada ponto de controlo
    interior (diferencas finitas DENTRO de cada troco) e o salto entre os dois."""
    P3 = np.column_stack([ctrl[:, 0], T.surface_height_at(ctrl[:, 0], ctrl[:, 1]), ctrl[:, 1]])
    d, _ = spline_dense(P3, sps, kind)
    p = d[:, [0, 2]]

    def kappa(a, b, c):  # curvatura do circulo por 3 pontos
        ab, bc, ca = np.linalg.norm(b - a), np.linalg.norm(c - b), np.linalg.norm(a - c)
        cr = (b - a)[0] * (c - a)[1] - (b - a)[1] * (c - a)[0]
        return 2 * cr / max(ab * bc * ca, 1e-12)

    jumps = []
    for i in range(1, len(ctrl) - 1):
        k = i * sps  # amostra no ponto de controlo i
        left = kappa(p[k - 3], p[k - 2], p[k - 1])
        right = kappa(p[k + 1], p[k + 2], p[k + 3])
        jumps.append(abs(right - left))
    return np.array(jumps)


def lean_profile(x, z):
    """Roll a 20 km/h ao longo do trilho assente (amostras a ~1 m)."""
    s = np.concatenate([[0], np.cumsum(np.hypot(np.diff(x), np.diff(z)))])
    head = np.unwrap(np.arctan2(np.diff(z), np.diff(x)))
    sm = 0.5 * (s[1:] + s[:-1])
    t = np.arange(0, s[-1] / V, DT)
    st = t * V
    # k(s) = (rumo(s+3) - rumo(s-3)) / 6, sinal irrelevante para os maximos
    k = (np.interp(st + 3, sm, head) - np.interp(st - 3, sm, head)) / 6.0
    target = np.clip(np.arctan(V * V * k / G), -MAX_LEAN, MAX_LEAN)
    lean = np.empty_like(target)
    lean[0] = target[0]
    a = 1 - np.exp(-DT / TAU)
    for i in range(1, len(target)):
        lean[i] = lean[i - 1] + (target[i] - lean[i - 1]) * a
    return np.degrees(target), np.degrees(lean)


def main():
    T = RealTerrain("assets/heightmaps/real")
    gpx = np.loadtxt("assets/trails/real_gpx.txt")
    tree_gpx = cKDTree(gpx)
    rows = []
    for kind, path in [("catmull", "assets/trails/real_catmull.txt"), ("natural", "assets/trails/real.txt")]:
        gen_trail.SPLINE = kind
        ctrl = np.loadtxt(path)
        s, x, z, h, _ = drape(T, ctrl)
        st = summarize(s, x, z, h)
        P3 = np.column_stack([ctrl[:, 0], T.surface_height_at(ctrl[:, 0], ctrl[:, 1]), ctrl[:, 1]])
        S = spline_dense(P3, 400, kind)[0][:, [0, 2]]
        d_st = tree_gpx.query(S)[0]
        d_ts = cKDTree(S).query(gpx)[0]
        head = np.unwrap(np.arctan2(np.diff(z), np.diff(x)))
        kap = np.abs(head[6:] - head[:-6]) / 6.0
        jumps = curvature_jump(T, ctrl, kind)
        target, lean = lean_profile(x, z)
        rows.append(dict(kind=kind, n=len(ctrl), dts_max=d_ts.max(), dts_mean=d_ts.mean(), dst_max=d_st.max(),
                         dst_mean=d_st.mean(), L=st["length"], up=st["up"], down=st["down"], slope=st["slope"],
                         kmax=kap.max(), jump_med=np.median(jumps), jump_p95=np.percentile(jumps, 95),
                         jump_max=jumps.max(), rate_t=np.abs(np.diff(target)).max() / DT,
                         rate_t99=np.percentile(np.abs(np.diff(target)), 99) / DT,
                         rate_l=np.abs(np.diff(lean)).max() / DT, lean_max=np.abs(lean).max()))
    keys = [("n", "pontos de controlo", "%d"), ("dts_mean", "desvio GPX->curva medio (m)", "%.2f"),
            ("dts_max", "desvio GPX->curva max (m)", "%.2f"), ("dst_mean", "desvio curva->GPX medio (m)", "%.2f"),
            ("dst_max", "desvio curva->GPX max = overshoot (m)", "%.2f"), ("L", "comprimento assente (m)", "%.0f"),
            ("up", "D+ (m)", "%.0f"), ("down", "D- (m)", "%.0f"), ("slope", "declive max (fracao)", "%.3f"),
            ("kmax", "curvatura max (1/m, +-3 m)", "%.3f"),
            ("jump_med", "salto de curvatura nos nos, mediana (1/m)", "%.5f"),
            ("jump_p95", "salto de curvatura nos nos, p95 (1/m)", "%.5f"),
            ("jump_max", "salto de curvatura nos nos, max (1/m)", "%.5f"),
            ("rate_t", "roll alvo: variacao max (graus/s)", "%.1f"),
            ("rate_t99", "roll alvo: variacao p99 (graus/s)", "%.1f"),
            ("rate_l", "roll filtrado: variacao max (graus/s)", "%.1f"),
            ("lean_max", "roll filtrado max (graus)", "%.1f")]
    print("%-44s %12s %12s" % ("", "catmull", "natural"))
    for k, label, fmt in keys:
        print("%-44s %12s %12s" % (label, fmt % rows[0][k], fmt % rows[1][k]))


if __name__ == "__main__":
    main()
