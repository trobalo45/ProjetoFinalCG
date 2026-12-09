#!/usr/bin/env python3
"""
canopy.py - arvores REAIS a partir do LiDAR da DGT (Fase 10).

  1. CHM (Canopy Height Model, altura das copas) = MDS - MDT, a 2 m, so onde
     ha MDS (assets/real/mds/; cobre ~68% do recorte). Nodata (-999) fica de
     fora; ruido: valores < 0 -> 0, picos isolados (> 5 m acima da mediana 3x3
     dos vizinhos, ex. aves, cabos) -> mediana.
  2. Edificios: o MDS - MDT tambem "ve" as casas (a Covilha esta no recorte).
     Pegadas building=* do OpenStreetMap (Overpass, (c) OSM contributors,
     ODbL), rasterizadas na grelha de 2 m e alargadas 2 m (margem: telhados,
     beirais, erro de registo) -> CHM = 0 nessas celulas.
  3. Arvores individuais: maximos locais do CHM suavizado (gaussiana 0.5 px)
     com uma janela que CRESCE com a altura (variable window filter, Popescu &
     Wynne 2004): largura da copa de um pinheiro CW(h) = 3.75 - 0.179 h +
     0.0124 h^2 (m); um pixel e topo de arvore se for o maximo num disco de
     raio ~CW(h)/2. Cada arvore: posicao (centro do pixel), altura (maximo do
     CHM original no 3x3), raio da copa (CW/2, limitado a 60% da distancia a
     vizinha mais proxima). Fora de [2, 40] m: mato ou erro -> ignorada.
  4. Nenhuma arvore em cima do trilho: tronco a < 1.5 m do bordo (eixo a
     < 1 + 1.5 m) e removido. A copa pode cobrir o trilho.
  5. Especie: o LiDAR nao a da. O pinhal da zona e sobretudo pinheiro-bravo;
     ~10% das arvores passam a folhosa (carvalho/castanheiro) por sorteio fixo
     (mais provavel em copas largas e baixas). E uma aproximacao (NOTAS.md).
  6. Fora do MDS (faixas oeste e norte do recorte): NAO ha dados. Para o pinhal
     nao acabar numa linha reta (a norte, a faixa junto a fronteira tem 28% de
     copa), uma faixa de 400 m com arvores PROCEDIMENTAIS esparsas: cada celula
     de 10 m copia as arvores da celula refletida para dentro do MDS com
     probabilidade 0.25 x (1 - d/400 m). Marcadas no ficheiro (bit 6) e no
     NOTAS.md como nao reais. Mais longe: nenhuma.

Saidas:
  assets/real/trees.bin     binario compacto (8 bytes por arvore, ver write_trees)
  assets/real/canopy.png    cobertura das copas (0-255) na grelha do heightmap
                            (4 m/px, linha 0 = norte): chao do pinhal e mapas
  docs/fase10_chm_arvores.jpg  imagem de debug (--debug-image)

Uso: tools/.venv/bin/python tools/canopy.py [--debug-image docs/fase10_chm_arvores.jpg]
"""
import argparse
import glob
import json
import math
import os
import struct
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

import numpy as np
import rasterio
from PIL import Image, ImageDraw, ImageFont
from pyproj import Transformer
from rasterio.features import rasterize
from rasterio.merge import merge
from rasterio.transform import from_origin
from scipy import ndimage
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_trail  # noqa: E402
from gpx_to_trail import RealTerrain  # noqa: E402

RES = 2.0              # m/px do CHM (o do MDS/MDT)
MIN_H, MAX_H = 2.0, 40.0
TRAIL_HALF = 1.0       # meia largura do trilho na app (colisoes)
TRUNK_CLEAR = 1.5      # m livres entre o tronco e o bordo do trilho
BUILDING_MARGIN = 2.0  # m a volta de cada pegada
# Um segmento de copa com >= SPLIT x a area da copa de UM pinheiro dessa altura
# e dividido (testado: 1.5 -> 425 arv/ha e 77% inferidas; 2 -> 297/ha, 66%;
# 3 -> 190/ha, 49%). 2: um pinhal adulto de pinheiro-bravo tem ~250-400 arv/ha.
SPLIT = 2.0
ENDPOINTS = ["https://overpass-api.de/api/interpreter",
             "https://maps.mail.ru/osm/tools/overpass/api/interpreter",
             "https://overpass.private.coffee/api/interpreter"]
USER_AGENT = "BikeTrail-canopy/1.0 (projeto academico de Computacao Grafica)"


# ------------------------------------------------------------------ rasters
def mosaic(folder, bounds):
    files = sorted(glob.glob(os.path.join(folder, "*.tif")))
    if not files:
        sys.exit(f"sem folhas em {folder}")
    srcs = [rasterio.open(f) for f in files]
    arr, _ = merge(srcs, bounds=bounds, res=RES, nodata=-999.0)
    for s in srcs:
        s.close()
    a = arr[0].astype(np.float32)
    a[a <= -998] = np.nan
    return a


def crown_width(h):
    """Largura da copa (m) de um pinheiro em funcao da altura (Popescu & Wynne
    2004, pinheiros do sudeste dos EUA). So serve para o tamanho da janela."""
    return 3.75105 - 0.17919 * h + 0.01241 * h * h


# ------------------------------------------------------------------ edificios (OSM)
def overpass(query, cache):
    if os.path.exists(cache):
        with open(cache) as f:
            return json.load(f)
    last = None
    for attempt in range(6):
        for ep in ENDPOINTS:
            try:
                req = urllib.request.Request(ep, data=urllib.parse.urlencode({"data": query}).encode(),
                                             headers={"User-Agent": USER_AGENT})
                with urllib.request.urlopen(req, timeout=200) as r:
                    data = json.load(r)
                with open(cache, "w") as f:
                    json.dump(data, f)
                return data
            except (urllib.error.URLError, ValueError, TimeoutError, ConnectionError) as e:
                last = e
        wait = 10 * 2 ** attempt  # servidores publicos sobrecarregados: espera exponencial
        print(f"    Overpass ocupado ({last}); nova tentativa em {wait} s")
        time.sleep(wait)
    sys.exit(f"Overpass indisponivel ({last})")


def building_polygons(crop, cache_dir):
    """Pegadas building=* no recorte, em EPSG:3763. Pedido em 4x4 blocos (um
    pedido grande dava 502/504 nos servidores publicos), com cache por bloco."""
    os.makedirs(cache_dir, exist_ok=True)
    to4326 = Transformer.from_crs("EPSG:3763", "EPSG:4326", always_xy=True)
    to3763 = Transformer.from_crs("EPSG:4326", "EPSG:3763", always_xy=True)
    n = 4
    xs = np.linspace(crop["left"], crop["right"], n + 1)
    ys = np.linspace(crop["bottom"], crop["top"], n + 1)
    polys, seen = [], set()
    for i in range(n):
        for j in range(n):
            c = [to4326.transform(x, y) for x in (xs[i], xs[i + 1]) for y in (ys[j], ys[j + 1])]
            bb = "%.5f,%.5f,%.5f,%.5f" % (min(p[1] for p in c), min(p[0] for p in c),
                                           max(p[1] for p in c), max(p[0] for p in c))
            q = f'[out:json][timeout:180];(way["building"]({bb});relation["building"]({bb}););out geom;'
            data = overpass(q, os.path.join(cache_dir, f"osm_buildings_{i}{j}.json"))
            for e in data["elements"]:
                key = (e["type"], e["id"])
                if key in seen:  # um edificio na fronteira vem em dois blocos
                    continue
                seen.add(key)
                rings = []
                if e["type"] == "way" and "geometry" in e:
                    rings = [e["geometry"]]
                elif e["type"] == "relation":
                    rings = [m["geometry"] for m in e.get("members", [])
                             if m.get("role") == "outer" and "geometry" in m]
                for g in rings:
                    if len(g) < 3:
                        continue
                    X, Y = to3763.transform([p["lon"] for p in g], [p["lat"] for p in g])
                    polys.append({"type": "Polygon", "coordinates": [list(zip(X, Y))]})
    return polys


# ------------------------------------------------------------------ arvores
def detect_trees(chm, sigma=1.0):
    """Topos de arvores: maximos locais do CHM suavizado (sigma em px; 1 px juntava
    copas vizinhas: 53 arv/ha no pinhal, contra 115 com 0.5) numa janela de raio
    ~CW(h)/2 (variable window filter). Devolve (linhas, colunas)."""
    sm = ndimage.gaussian_filter(np.nan_to_num(chm), sigma) if sigma > 0 else np.nan_to_num(chm)
    radius_px = np.clip(np.round(crown_width(sm) / 2.0 / RES), 1, 4).astype(int)
    tops = np.zeros(sm.shape, bool)
    for r in range(1, 5):
        yy, xx = np.mgrid[-r:r + 1, -r:r + 1]
        # Disco de raio r com as diagonais do 3x3 (r^2 + r): sem isso, dois pixeis
        # vizinhos na diagonal eram ambos "maximos" e davam arvores aos pares.
        mx = ndimage.maximum_filter(sm, footprint=(xx * xx + yy * yy) <= r * r + r)
        tops |= (radius_px == r) & (sm >= mx) & (sm >= MIN_H)
    # Planaltos (2+ pixeis iguais) davam varios topos: fica um por componente.
    lab, n = ndimage.label(tops)
    rows, cols = np.array(ndimage.center_of_mass(tops, lab, range(1, n + 1))).T if n else ([], [])
    return np.round(rows).astype(int), np.round(cols).astype(int)


def write_trees(path, x, z, h, r, species, seed):
    """Formato (little-endian): cabecalho "BTRE", versao u32 = 1, n u32;
    depois n registos de 8 bytes: x, z (i16, decimetros, coordenadas locais),
    altura (u8, 0.2 m), raio da copa (u8, 0.05 m), especie (u8: bit 0 = 0
    pinheiro / 1 folhosa; bit 7 = arvore inferida pela area da copa, nao um
    topo detetado; bit 6 = procedimental, fora do MDS), semente (u8: variacao
    fixa da cor/rotacao/fase do vento)."""
    rec = np.zeros(len(x), dtype=[("x", "<i2"), ("z", "<i2"), ("h", "u1"), ("r", "u1"), ("sp", "u1"), ("seed", "u1")])
    rec["x"] = np.round(x * 10)
    rec["z"] = np.round(z * 10)
    rec["h"] = np.clip(np.round(h / 0.2), 0, 255)
    rec["r"] = np.clip(np.round(r / 0.05), 1, 255)
    rec["sp"] = species
    rec["seed"] = seed
    with open(path, "wb") as f:
        f.write(b"BTRE" + struct.pack("<II", 1, len(x)))
        f.write(rec.tobytes())


def debug_image(path, chm, valid, bmask, tx, tz, trad, tinf, crop, meta, trail_xz, zoom_center):
    """Esquerda: recorte inteiro (CHM em verdes, edificios a cinzento, sem MDS a
    branco, trilho a vermelho). Direita: zoom de 300 m com cada arvore
    (amarelo = topo detetado, laranja = inferida pela area da copa; circulo = raio)."""
    W = 900
    f = ImageFont.truetype("assets/fonts/Inter-Regular.ttf", 15)
    fb = ImageFont.truetype("assets/fonts/Inter-Bold.ttf", 17)

    def colorize(c, v, b):
        t = np.clip(np.nan_to_num(c) / 25.0, 0, 1)
        img = np.stack([235 - 200 * t, 230 - 120 * t, 200 - 170 * t], -1)
        img[np.nan_to_num(c) < MIN_H] = (226, 222, 196)
        img[b] = (150, 150, 155)
        img[~v] = (255, 255, 255)
        return img.astype(np.uint8)

    H0, W0 = chm.shape
    full = Image.fromarray(colorize(chm, valid, bmask)).resize((W, W), Image.BILINEAR)
    d = ImageDraw.Draw(full)
    sc = W / W0

    def to_px(x, z):  # local -> pixel do CHM -> pixel da imagem
        col = (x + meta["center_x"] - crop["left"]) / RES
        row = (crop["top"] - (meta["center_y"] - z)) / RES
        return col, row

    tc, tr = to_px(trail_xz[:, 0], trail_xz[:, 1])
    d.line(list(zip(tc * sc, tr * sc)), fill=(220, 30, 30), width=3)
    zc, zr = to_px(*zoom_center)
    half = 150.0 / RES
    d.rectangle([(zc - half) * sc, (zr - half) * sc, (zc + half) * sc, (zr + half) * sc], outline=(0, 0, 0), width=2)
    d.text((10, 8), "CHM (MDS - MDT): verde escuro = copas altas; cinzento = edificios OSM;", fill=(0, 0, 0), font=fb)
    d.text((10, 30), "branco = sem MDS; vermelho = trilho", fill=(0, 0, 0), font=fb)

    r0, r1 = int(zr - half), int(zr + half)
    c0, c1 = int(zc - half), int(zc + half)
    z = Image.fromarray(colorize(chm[r0:r1, c0:c1], valid[r0:r1, c0:c1], bmask[r0:r1, c0:c1])).resize((W, W),
                                                                                                         Image.NEAREST)
    dz = ImageDraw.Draw(z)
    zs = W / (c1 - c0)
    m = (tc >= c0) & (tc < c1) & (tr >= r0) & (tr < r1)
    dz.line(list(zip((tc[m] - c0) * zs, (tr[m] - r0) * zs)), fill=(220, 30, 30), width=4)
    pc, pr = to_px(tx, tz)
    sel = (pc >= c0) & (pc < c1) & (pr >= r0) & (pr < r1)
    for c, r_, rr, inf in zip(pc[sel], pr[sel], trad[sel], tinf[sel]):
        cx, cy = (c - c0) * zs, (r_ - r0) * zs  # pc/pr ja sao o centro do pixel
        col = (255, 140, 0) if inf else (255, 215, 0)
        rad = max(2.5, rr / RES * zs)
        dz.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], outline=col, width=2)
        dz.ellipse([cx - 2.5, cy - 2.5, cx + 2.5, cy + 2.5], fill=col)
    dz.text((10, 8), f"Zoom 300 m: {sel.sum()} arvores ({(~tinf[sel]).sum()} topos detetados a amarelo, "
            f"{tinf[sel].sum()} inferidas a laranja)", fill=(0, 0, 0), font=fb)
    out = Image.new("RGB", (2 * W, W), "white")
    out.paste(full, (0, 0))
    out.paste(z, (W, 0))
    out.save(path, quality=88)


# ------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--terrain", default="assets/heightmaps/real")
    ap.add_argument("--trail", default="assets/trails/real.txt")
    ap.add_argument("--mds", default="assets/real/mds")
    ap.add_argument("--mdt", default="assets/real/mdt")
    ap.add_argument("--cache", default="assets/real/cache")
    ap.add_argument("--out", default="assets/real/trees.bin")
    ap.add_argument("--canopy", default="assets/real/canopy.png")
    ap.add_argument("--debug-image", default=None)
    ap.add_argument("--sigma", type=float, default=0.5, help="px: suavizacao do CHM antes dos maximos")
    ap.add_argument("--zoom", type=float, nargs=2, default=None, metavar=("X", "Z"),
                    help="centro (local) do zoom da imagem de debug")
    a = ap.parse_args()
    t0 = time.time()

    meta = json.load(open(a.terrain + ".json"))
    crop = meta["crop"]
    bounds = (crop["left"], crop["bottom"], crop["right"], crop["top"])
    mds = mosaic(a.mds, bounds)
    mdt = mosaic(a.mdt, bounds)
    valid = np.isfinite(mds) & np.isfinite(mdt)
    chm = np.where(valid, mds - mdt, np.nan).astype(np.float32)
    H0, W0 = chm.shape
    area_px = RES * RES
    print(f"CHM: {W0}x{H0} a {RES:g} m; com MDS: {valid.mean() * 100:.1f}% do recorte "
          f"({valid.sum() * area_px / 1e6:.2f} km2)")

    # Ruido: negativos (MDS abaixo do MDT por erro de interpolacao) e picos isolados.
    neg = valid & (chm < 0)
    chm[neg] = 0.0
    med = ndimage.median_filter(np.nan_to_num(chm), size=3)
    spikes = valid & (chm - med > 5.0) & (chm > 0)
    # Isolado = nenhum vizinho tambem alto (uma copa estreita tem varios pixeis altos).
    tall = np.nan_to_num(chm) > med + 5.0
    neigh = ndimage.convolve(tall.astype(np.uint8), np.ones((3, 3), np.uint8), mode="constant") - tall
    spikes &= neigh == 0
    chm[spikes] = med[spikes]
    over = valid & (chm > MAX_H)
    print(f"ruido: {neg.sum()} pixeis negativos -> 0; {spikes.sum()} picos isolados -> mediana; "
          f"{over.sum()} pixeis > {MAX_H:g} m")

    # Edificios do OSM.
    polys = building_polygons(crop, a.cache)
    tf = from_origin(crop["left"], crop["top"], RES, RES)
    bmask = rasterize(((p, 1) for p in polys), out_shape=chm.shape, transform=tf, fill=0, all_touched=True,
                      dtype=np.uint8).astype(bool)
    rpx = int(math.ceil(BUILDING_MARGIN / RES))
    yy, xx = np.mgrid[-rpx:rpx + 1, -rpx:rpx + 1]
    bmask_m = ndimage.binary_dilation(bmask, structure=(xx * xx + yy * yy) <= rpx * rpx)
    removed = valid & bmask_m & (np.nan_to_num(chm) >= MIN_H)
    print(f"edificios OSM: {len(polys)} pegadas; area {bmask.sum() * area_px / 1e4:.1f} ha "
          f"(+{BUILDING_MARGIN:g} m de margem: {bmask_m.sum() * area_px / 1e4:.1f} ha); "
          f"tirados {removed.sum() * area_px / 1e4:.1f} ha de 'copa' > {MIN_H:g} m")
    chm[bmask_m & valid] = 0.0

    # Arvores.
    rows, cols = detect_trees(chm, a.sigma)
    hmax = ndimage.maximum_filter(np.nan_to_num(chm), size=3)
    h = hmax[rows, cols]
    keep = (h >= MIN_H) & (h <= MAX_H) & valid[rows, cols]
    rows, cols, h = rows[keep], cols[keep], h[keep]
    X = crop["left"] + (cols + 0.5) * RES
    Y = crop["top"] - (rows + 0.5) * RES
    x = X - meta["center_x"]
    z = -(Y - meta["center_y"])
    print(f"topos detetados: {len(x)} arvores com {MIN_H:g}-{MAX_H:g} m")

    # Copas: cada pixel com copa (>= 2 m) vai para o topo mais proximo, ate 8 m
    # (Voronoi restrito a copa, via transformada de distancia). A area de cada
    # segmento da o raio da copa: assim a area coberta pelas copas desenhadas e
    # a area de copa REAL do CHM (com o raio do modelo CW, 93 mil copas de 1.7 m
    # cobriam ~7% do pinhal, que tem >= 50%).
    cover = np.nan_to_num(chm) >= MIN_H
    markers = np.zeros(chm.shape, np.int32)
    markers[rows, cols] = np.arange(1, len(rows) + 1)
    dist, (ir, ic) = ndimage.distance_transform_edt(markers == 0, return_indices=True)
    seg = np.where(cover & (dist * RES <= 8.0), markers[ir, ic], 0)
    area = np.bincount(seg.ravel(), minlength=len(rows) + 1)[1:] * area_px
    # A 2 m o LiDAR nao separa copas a < ~4 m: um segmento muito maior do que a
    # copa de UM pinheiro dessa altura (CW(h)) e um grupo. Divide-se em n
    # arvores ("inferidas": posicao por k-means nos pixeis do segmento, altura
    # do CHM nesse sitio). Estas NAO sao topos detetados; ficam marcadas.
    single = np.pi * (crown_width(h) / 2.0) ** 2
    nsplit = np.clip(np.floor(area / (SPLIT * single)), 1, 8).astype(int)
    order = np.argsort(seg.ravel(), kind="stable")
    segs = seg.ravel()[order]
    starts = np.searchsorted(segs, np.arange(1, len(rows) + 1))
    ends = np.searchsorted(segs, np.arange(1, len(rows) + 1), side="right")
    rng_k = np.random.default_rng(7)
    ex_r, ex_c, ex_area, ex_parent = [], [], [], []
    for i in np.nonzero(nsplit > 1)[0]:
        pix = order[starts[i]:ends[i]]
        pr, pc = np.divmod(pix, W0)
        P = np.column_stack([pr, pc]).astype(float)
        k = nsplit[i]
        C = P[rng_k.choice(len(P), k, replace=False)]
        for _ in range(6):  # k-means curto: so para espalhar os troncos pelo segmento
            lab = np.argmin(((P[:, None, :] - C[None]) ** 2).sum(-1), axis=1)
            C = np.array([P[lab == j].mean(0) if (lab == j).any() else C[j] for j in range(k)])
        lab = np.argmin(((P[:, None, :] - C[None]) ** 2).sum(-1), axis=1)
        cnts = np.bincount(lab, minlength=k)
        # O centro mais perto do topo detetado fica a ser essa arvore; os outros sao novos.
        j0 = np.argmin(((C - [rows[i], cols[i]]) ** 2).sum(-1))
        area[i] = cnts[j0] * area_px
        for j in range(k):
            if j != j0 and cnts[j] > 0:
                ex_r.append(int(round(C[j, 0])))
                ex_c.append(int(round(C[j, 1])))
                ex_area.append(cnts[j] * area_px)
                ex_parent.append(i)
    ex_r, ex_c = np.array(ex_r, int), np.array(ex_c, int)
    ex_h = np.maximum(hmax[ex_r, ex_c], MIN_H) if len(ex_r) else np.zeros(0)
    inferred = np.concatenate([np.zeros(len(x), bool), np.ones(len(ex_r), bool)])
    x = np.concatenate([x, crop["left"] + (ex_c + 0.5) * RES - meta["center_x"]])
    z = np.concatenate([z, -(crop["top"] - (ex_r + 0.5) * RES - meta["center_y"])])
    h = np.concatenate([h, ex_h])
    area = np.concatenate([area, np.array(ex_area, float)])
    # Raio: da area do segmento (circulo equivalente); topos sem segmento (copa
    # toda abaixo de 2 m a volta) ficam com metade do CW.
    r = np.where(area > 0, np.sqrt(area / np.pi), crown_width(h) / 2.0 * 0.5)
    r = np.clip(r, 0.8, 8.0)
    print(f"copas: segmentos de {np.median(area[area > 0]):.0f} m2 (mediana); {int((nsplit > 1).sum())} segmentos "
          f"divididos -> +{len(ex_r)} arvores inferidas ({100 * len(ex_r) / len(x):.0f}% do total)")
    # Faixa procedimental fora do MDS (ver o ponto 6 do cabecalho). O espelho de
    # um ponto p fora do MDS e q + (q - p), com q o pixel com MDS mais proximo
    # (transformada de distancia): reflete atraves da fronteira, seja qual for.
    procedural = np.zeros(len(x), bool)
    dout, (qr, qc) = ndimage.distance_transform_edt(~valid, return_indices=True)
    cell = 10.0
    gx = np.arange(crop["left"] + cell / 2, crop["right"], cell)
    gy = np.arange(crop["bottom"] + cell / 2, crop["top"], cell)
    GX, GY = np.meshgrid(gx, gy)
    gr = ((crop["top"] - GY) / RES).astype(int)
    gc = ((GX - crop["left"]) / RES).astype(int)
    dm = dout[gr, gc] * RES
    sel = (dm > 0) & (dm < 400.0) & ~bmask_m[gr, gc]
    if sel.any():
        pr_, pc_ = gr[sel], gc[sel]
        mr = 2 * qr[pr_, pc_] - pr_
        mc = 2 * qc[pr_, pc_] - pc_
        okm = (mr >= 0) & (mr < H0) & (mc >= 0) & (mc < W0)
        P = np.column_stack([GX[sel], GY[sel]])[okm]
        M = np.column_stack([crop["left"] + (mc[okm] + 0.5) * RES, crop["top"] - (mr[okm] + 0.5) * RES])
        prob = 0.25 * (1.0 - dm[sel][okm] / 400.0)
        XY = np.column_stack([x + meta["center_x"], meta["center_y"] - z])
        tree_in = cKDTree(XY)
        rng_p = np.random.default_rng(11)
        nx, nz, nh, nr = [], [], [], []
        for (px_, py_), (mx_, my_), pb, lst in zip(P, M, prob, tree_in.query_ball_point(M, cell * 0.5642)):
            for j in lst:
                if rng_p.random() < pb:
                    # Mesma posicao relativa, refletida (a mancha continua "em espelho").
                    nx.append(px_ - (XY[j, 0] - mx_) - meta["center_x"])
                    nz.append(-(py_ - (XY[j, 1] - my_) - meta["center_y"]))
                    nh.append(h[j])
                    nr.append(r[j])
        nprc = len(nx)
        x = np.concatenate([x, nx])
        z = np.concatenate([z, nz])
        h = np.concatenate([h, nh])
        r = np.concatenate([r, nr])
        inferred = np.concatenate([inferred, np.zeros(nprc, bool)])
        procedural = np.concatenate([procedural, np.ones(nprc, bool)])
        print(f"fora do MDS: +{nprc} arvores procedimentais (faixa de 400 m, 25% -> 0% da densidade refletida)")
    pts = np.column_stack([x, z])

    # Trilho (mesma curva e assentamento da app).
    T = RealTerrain(a.terrain)
    s_, tx_, tz_, _, _ = gen_trail.drape(T, np.loadtxt(a.trail))
    trail_xz = np.column_stack([tx_, tz_])
    dtrail = cKDTree(trail_xz).query(pts)[0]
    near = dtrail < TRAIL_HALF + TRUNK_CLEAR
    print(f"trilho: {near.sum()} arvores com o tronco a < {TRUNK_CLEAR:g} m do bordo -> removidas")
    x, z, h, r, dtrail, inferred, procedural = (x[~near], z[~near], h[~near], r[~near], dtrail[~near],
                                                inferred[~near], procedural[~near])

    # Especie e semente fixas (sorteio deterministico pela posicao).
    rng = np.random.default_rng(20261209)
    seed = rng.integers(0, 256, len(x)).astype(np.uint8)
    p_broad = 0.05 + 0.15 * np.clip((r / h - 0.25) / 0.25, 0, 1)
    species = (rng.random(len(x)) < p_broad).astype(np.uint8)
    species |= (inferred.astype(np.uint8) << 7)  # bit 7: arvore inferida (nao e um topo detetado)
    species |= (procedural.astype(np.uint8) << 6)  # bit 6: procedimental (fora do MDS, nao real)
    write_trees(a.out, x, z, h, r, species, seed)
    size = os.path.getsize(a.out)
    print(f"escrito {a.out}: {len(x)} arvores ({(species & 1).sum()} folhosas = {100 * (species & 1).mean():.1f}%; "
          f"{inferred.sum()} inferidas, {procedural.sum()} procedimentais), "
          f"{size / 1e6:.2f} MB")

    # Estatisticas: densidade nas zonas de pinhal = hectares (100 x 100 m) com
    # cobertura de copa >= 50% (fracao de pixeis do CHM com >= 2 m).
    cover = np.nan_to_num(chm) >= MIN_H
    k = int(100 / RES)
    hh, ww = (H0 // k) * k, (W0 // k) * k
    cov_ha = cover[:hh, :ww].reshape(hh // k, k, ww // k, k).mean(axis=(1, 3))
    val_ha = valid[:hh, :ww].reshape(hh // k, k, ww // k, k).mean(axis=(1, 3)) > 0.99
    ci = ((x + meta["center_x"] - crop["left"]) / 100).astype(int)
    ri = ((crop["top"] - (meta["center_y"] - z)) / 100).astype(int)
    cnt = np.zeros_like(cov_ha)
    ok = (ri < cnt.shape[0]) & (ci < cnt.shape[1])
    np.add.at(cnt, (ri[ok], ci[ok]), 1)
    forest = val_ha & (cov_ha >= 0.5)
    print(f"cobertura de copa (>= {MIN_H:g} m) na zona com MDS: {100 * cover[valid].mean():.1f}%")
    print(f"pinhal (ha com cobertura >= 50%): {forest.sum()} ha; densidade media {cnt[forest].mean():.0f} arv/ha "
          f"(p10 {np.percentile(cnt[forest], 10):.0f}, p90 {np.percentile(cnt[forest], 90):.0f}); "
          f"altura media {h.mean():.1f} m, p95 {np.percentile(h, 95):.1f} m; raio medio {r.mean():.2f} m")
    print(f"a menos de 50 m do trilho: {(dtrail < 50).sum()} arvores")

    # Cobertura das copas na grelha do heightmap (4 m/px, vertices nos centros dos
    # pixeis de 4 m): media dos 2x2 pixeis do CHM, suavizada 1 px.
    gw = meta["width"]
    cov4 = np.zeros((gw, gw), np.float32)
    c2 = cover.astype(np.float32)
    n2 = min(gw * 2, H0)
    blk = c2[:n2, :n2].reshape(n2 // 2, 2, n2 // 2, 2).mean(axis=(1, 3))
    cov4[:blk.shape[0], :blk.shape[1]] = blk
    cov4 = ndimage.gaussian_filter(cov4, 1.0)
    Image.fromarray(np.clip(cov4 * 255, 0, 255).astype(np.uint8)).save(a.canopy)
    print(f"escrito {a.canopy} ({gw}x{gw}, cobertura das copas)")

    if a.debug_image:
        zc = a.zoom if a.zoom else trail_xz[len(trail_xz) // 2]
        debug_image(a.debug_image, chm, valid, bmask_m, x, z, r, inferred, crop, meta, trail_xz, zc)
        print("imagem:", a.debug_image)
    print(f"tempo: {time.time() - t0:.1f} s")


if __name__ == "__main__":
    main()
