#!/usr/bin/env python3
"""
dem_to_heightmap.py - MDT da DGT (folhas GeoTIFF) -> heightmap PNG de 16 bits + JSON.

Fase 8 do BikeTrail: terreno REAL da Beira Interior (enunciado, seccao 3.2).

Dados: MDT LiDAR de 2 m da Direcao-Geral do Territorio (Centro de Dados,
https://cdd.dgterritorio.gov.pt/dgt-fe). Folhas de 1x1 km, 500x500, float32,
nodata = -999, EPSG:3763 (ETRS89 / PT-TM06). Nome: MDT-2m-XXXYYY-...tif, com o
canto inferior esquerdo em ((XXX-200)*1000, (YYY-301)*1000) - verificado com
os metadados de cada folha (o script avisa se algum nao bater certo).

Uso (a partir da pasta BikeTrail; precisa do venv com rasterio, gpxpy, pyproj, scipy):
  tools/.venv/bin/python tools/dem_to_heightmap.py --res 4 \
      --gpx assets/real/covilha-agua-alta.gpx --out assets/heightmaps/real
  (ou: make real-terrain)

Passos:
  1. Le TODAS as folhas de --mdt (as que existirem: podem ser acrescentadas mais).
  2. Caixa do trilho (GPX projetado para EPSG:3763) + margem (--margin, 1.5 km).
  3. Escolhe o quadrado: o mais centrado possivel no trilho, so com folhas
     existentes (procura numa grelha de 50 m o que maximiza a menor margem e,
     depois, a centragem). Se num lado nao houver dados para a margem pedida,
     avisa e usa a que houver.
  4. Mosaico + reamostragem para --res m/px (media dos pixeis de 2 m:
     rasterio.merge com Resampling.average) e preenchimento do nodata
     (vizinho mais proximo; o numero de pixeis preenchidos e impresso).
  5. PNG de 16 bits (0..65535 = altitude minima..maxima) + JSON com a escala,
     a origem em EPSG:3763, o tamanho, a fonte e a licenca.

Convencoes (iguais as da aplicacao): o pixel (col, lin) e um VERTICE da malha;
a linha 0 e o NORTE. O vertice (0,0) fica no centro do pixel do canto noroeste:
  X = origin_x + col * mpp,   Y = origin_y - lin * mpp          (EPSG:3763)
Na aplicacao o terreno e centrado na origem (x local = X - centro_x, z local =
-(Y - centro_y)), ver "real_to_local" no JSON.
"""
import argparse
import glob
import json
import math
import os
import re
import sys

import numpy as np
import rasterio
from rasterio.enums import Resampling
from rasterio.merge import merge
from scipy import ndimage
from PIL import Image

NAME = re.compile(r"MD[TS]-2m-(\d{3})(\d{3})")


def tile_origin(path):
    """Canto inferior esquerdo (m, EPSG:3763) a partir do nome da folha."""
    m = NAME.search(os.path.basename(path))
    if not m:
        return None
    return (int(m.group(1)) - 200) * 1000, (int(m.group(2)) - 301) * 1000


def gpx_bbox(path):
    import gpxpy
    from pyproj import Transformer
    g = gpxpy.parse(open(path))
    pts = [p for t in g.tracks for s in t.segments for p in s.points]
    tr = Transformer.from_crs("EPSG:4326", "EPSG:3763", always_xy=True)
    x, y = tr.transform([p.longitude for p in pts], [p.latitude for p in pts])
    return min(x), min(y), max(x), max(y)


def choose_square(cells, bbox, margin, res):
    """Quadrado [l, b, l+S, b+S] dentro das folhas existentes (cells: set de
    cantos (x, y) em m), a conter o trilho com a maior margem possivel (ate
    'margin') e o mais centrado possivel."""
    x0, y0, x1, y1 = bbox
    side = max(x1 - x0, y1 - y0) + 2 * margin
    side = math.ceil(side / res) * res
    cx, cy = 0.5 * (x0 + x1), 0.5 * (y0 + y1)
    xs = [c[0] for c in cells]
    ys = [c[1] for c in cells]
    best = None
    step = 50.0
    for l in np.arange(min(xs), max(xs) + 1000 - side + 1, step):
        for b in np.arange(min(ys), max(ys) + 1000 - side + 1, step):
            r, t = l + side, b + side
            # todas as folhas que o quadrado toca tem de existir
            ok = all((kx, ky) in cells
                     for kx in range(int(l // 1000) * 1000, int(math.ceil(r / 1000)) * 1000, 1000)
                     for ky in range(int(b // 1000) * 1000, int(math.ceil(t / 1000)) * 1000, 1000))
            if not ok:
                continue
            m = min(x0 - l, r - x1, y0 - b, t - y1)
            if m < 0:
                continue
            key = (min(m, margin), -math.hypot(l + side / 2 - cx, b + side / 2 - cy))
            if best is None or key > best[0]:
                best = (key, (float(l), float(b), float(r), float(t)))
    if best is None:
        sys.exit("Nenhum quadrado com folhas completas contem o trilho: faltam folhas do MDT.")
    return best[1], side


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mdt", default="assets/real/mdt")
    ap.add_argument("--gpx", default="assets/real/covilha-agua-alta.gpx")
    ap.add_argument("--margin", type=float, default=1500.0, help="m de margem a volta do trilho")
    ap.add_argument("--res", type=float, default=4.0, help="m por pixel do heightmap")
    ap.add_argument("--out", default="assets/heightmaps/real", help="prefixo: <out>.png e <out>.json")
    a = ap.parse_args()

    files = sorted(glob.glob(os.path.join(a.mdt, "*.tif")))
    if not files:
        sys.exit("Sem folhas em " + a.mdt)
    cells = {}
    for f in files:
        o = tile_origin(f)
        with rasterio.open(f) as d:
            if d.crs.to_epsg() != 3763 or abs(d.bounds.left - o[0]) > 1e-6 or abs(d.bounds.bottom - o[1]) > 1e-6:
                print(f"AVISO: {os.path.basename(f)}: metadados ({d.crs}, {d.bounds}) nao batem com o nome")
            cells[o] = f
    xs = sorted({c[0] for c in cells})
    ys = sorted({c[1] for c in cells})
    print(f"{len(files)} folhas do MDT: x {xs[0] / 1000:.0f}-{xs[-1] / 1000 + 1:.0f} km, "
          f"y {ys[0] / 1000:.0f}-{ys[-1] / 1000 + 1:.0f} km")

    bbox = gpx_bbox(a.gpx)
    print(f"trilho (GPX): x {bbox[0]:.0f}-{bbox[2]:.0f}, y {bbox[1]:.0f}-{bbox[3]:.0f} "
          f"({(bbox[2] - bbox[0]) / 1000:.2f} x {(bbox[3] - bbox[1]) / 1000:.2f} km)")
    (l, b, r, t), side = choose_square(set(cells), bbox, a.margin, a.res)
    margins = {"oeste": bbox[0] - l, "este": r - bbox[2], "sul": bbox[1] - b, "norte": t - bbox[3]}
    print(f"recorte: x {l:.0f}-{r:.0f}, y {b:.0f}-{t:.0f} ({side / 1000:.2f} km de lado); margens: "
          + ", ".join(f"{k} {v:.0f} m" for k, v in margins.items()))
    for k, v in margins.items():
        if v < a.margin - 1:
            print(f"AVISO: margem a {k} so de {v:.0f} m (pedido {a.margin:.0f} m): nao ha folhas do MDT para alem disso.")
    cx, cy = 0.5 * (bbox[0] + bbox[2]), 0.5 * (bbox[1] + bbox[3])
    print(f"centro do trilho a {l + side / 2 - cx:+.0f} m (x) e {b + side / 2 - cy:+.0f} m (y) do centro do recorte")

    # Mosaico + reamostragem (media) so das folhas que tocam o recorte.
    used = [f for (ox, oy), f in cells.items() if ox < r and ox + 1000 > l and oy < t and oy + 1000 > b]
    srcs = [rasterio.open(f) for f in used]
    mosaic, transform = merge(srcs, bounds=(l, b, r, t), res=(a.res, a.res), nodata=-999.0,
                              resampling=Resampling.average)
    for s in srcs:
        s.close()
    h = mosaic[0].astype(np.float64)
    bad = (h <= -998.0) | ~np.isfinite(h)
    if bad.any():
        idx = ndimage.distance_transform_edt(bad, return_distances=False, return_indices=True)
        h = h[tuple(idx)]
    print(f"mosaico de {len(used)} folhas -> {h.shape[1]}x{h.shape[0]} px a {a.res:g} m/px; "
          f"nodata preenchido: {int(bad.sum())} px ({100 * bad.mean():.3f}%)")

    hmin, hmax = float(h.min()), float(h.max())
    q = np.round((h - hmin) / (hmax - hmin) * 65535.0).astype(np.uint16)
    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    Image.fromarray(q).save(a.out + ".png")  # uint16 -> PNG de 16 bits em tons de cinzento
    rows, cols = q.shape
    meta = {
        "crs": "EPSG:3763",
        "crs_name": "ETRS89 / PT-TM06",
        "meters_per_pixel": a.res,
        "width": cols,
        "height": rows,
        "min_altitude": round(hmin, 3),
        "max_altitude": round(hmax, 3),
        "altitude_step_m": round((hmax - hmin) / 65535.0, 5),
        "row0": "norte",
        # Vertice (0,0) = centro do pixel noroeste.
        "origin_x": l + a.res / 2,
        "origin_y": t - a.res / 2,
        "crop": {"left": l, "bottom": b, "right": r, "top": t},
        "center_x": l + a.res / 2 + (cols - 1) * a.res / 2,
        "center_y": t - a.res / 2 - (rows - 1) * a.res / 2,
        "real_to_local": "x = X - center_x, z = -(Y - center_y)  (metros; Y para cima = altitude)",
        "trail_margins_m": {k: round(v, 1) for k, v in margins.items()},
        "tiles": len(used),
        "source": "MDT LiDAR 2 m, Direcao-Geral do Territorio (DGT), Centro de Dados "
                  "(https://cdd.dgterritorio.gov.pt/dgt-fe), folhas de 2024",
        "license": "CC BY 4.0 (dados LiDAR abertos da DGT); atribuicao: \"Direcao-Geral do "
                   "Territorio\". Ver assets/real/CREDITOS.txt",
        "generated_by": "tools/dem_to_heightmap.py",
    }
    with open(a.out + ".json", "w") as f:
        json.dump(meta, f, indent=2, ensure_ascii=False)
    print(f"{a.out}.png ({rows}x{cols}, 16 bits; {hmin:.1f}..{hmax:.1f} m, passo {meta['altitude_step_m'] * 100:.2f} cm) "
          f"e {a.out}.json")


if __name__ == "__main__":
    main()
