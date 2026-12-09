#!/usr/bin/env python3
"""
osm_landmarks.py - pontos de referencia REAIS da Covilha a partir do OpenStreetMap.

Para cada sitio ha um seletor Overpass preciso (tags + nome exato). O script
NAO inventa coordenadas:
  - 0 resultados  -> o sitio fica de fora ("nao encontrado");
  - >1 resultados -> fica de fora ("ambiguo"), com os candidatos listados;
  - 1 resultado   -> centro do objeto (no: a posicao; way/relation: o "center"
                     que o Overpass calcula, o centro da caixa envolvente).
Depois: WGS84 -> EPSG:3763 (pyproj, always_xy) -> local do terreno
(x = X - center_x, z = -(Y - center_y), como em gpx_to_trail.py) e so ficam os
que caem DENTRO do recorte (assets/heightmaps/real.json). A Torre fica fora do
recorte e vai a parte, so para a bussola.

Dados (c) OpenStreetMap contributors, licenca ODbL
(https://www.openstreetmap.org/copyright).

Uso: tools/.venv/bin/python tools/osm_landmarks.py [--out assets/real/landmarks.json]
"""
import argparse
import json
import math
import time
import urllib.error
import urllib.parse
import urllib.request

from pyproj import Transformer

# Servidores publicos do Overpass: o principal da 502 quando esta carregado.
ENDPOINTS = ["https://overpass-api.de/api/interpreter",
             "https://maps.mail.ru/osm/tools/overpass/api/interpreter"]
USER_AGENT = "BikeTrail-landmarks/1.0 (projeto academico de Computacao Grafica)"

# (id, nome no mapa, tipo, seletor Overpass, nota). {bbox} = recorte + 3 km.
# Os seletores foram escolhidos a olhar para os dados do OSM (ver NOTAS.md).
SITES = [
    ("ubi", "UBI (Pólo I)", "universidade",
     'way["building"="university"]["name"="1ª Fase"]["office"="university"]({bbox})',
     "edificio original do Polo I (1a fase, sede dos servicos); o OSM nao marca um 'edificio principal'"),
    ("camara", "Câmara Municipal", "centro histórico",
     'nwr["amenity"="townhall"]["name"="Câmara Municipal da Covilhã"]({bbox})',
     "Praca do Municipio; o Pelourinho fica a frente (distancia no relatorio do script)"),
    ("santa_maria", "Igreja de Santa Maria Maior", "igreja",
     'nwr["amenity"="place_of_worship"]["name"="Igreja Paroquial de Santa Maria Maior"]({bbox})', ""),
    ("carpinteira", "Ponte da Carpinteira", "ponte pedonal",
     'way["bridge"="yes"]["name"="Ponte Pedonal da Ribeira da Carpinteira"]({bbox})', ""),
    # O museu tem dois nucleos no OSM (Real Fabrica Veiga e Real Fabrica dos Panos);
    # pelo nome so, era ambiguo. Escolhido (Fase 10): o da Real Fabrica Veiga.
    ("museu", "Museu de Lanifícios", "museu",
     'way["building"]["name"~"^Museu dos Lanif"]["alt_name"="Real Fábrica Veiga"]({bbox})',
     "nucleo da Real Fabrica Veiga (o outro nucleo, Real Fabrica dos Panos, e o way 1421512934)"),
    ("jardim", "Jardim Público", "jardim",
     'nwr["leisure"="park"]["name"="Jardim Público da Covilhã"]({bbox})', ""),
    ("estacao", "Estação da Covilhã", "estação ferroviária",
     'node["railway"="station"]["name"="Covilhã"]({bbox})', ""),
    ("hospital", "Hospital Pêro da Covilhã", "hospital",
     'nwr["amenity"="hospital"]["name"="Hospital Pêro da Covilhã"]({bbox})', "CHUCB"),
    ("penhas", "Penhas da Saúde", "aldeia",
     'node["place"]["name"="Penhas da Saúde"]({bbox})', ""),
]
# So para a bussola (fora do recorte): o pico, nao o edificio "Torre".
COMPASS = [("torre", "Torre", "ponto mais alto (1993 m)",
            'node["natural"="peak"]["ele"="1993"](40.30,-7.65,40.34,-7.58)', "")]
PELOURINHO = 'node["historic"="pillory"]["name"="Pelourinho da Covilhã"]({bbox})'


def overpass(selector):
    q = f"[out:json][timeout:60];({selector};);out center tags;"
    last = None
    for attempt in range(3):
        for ep in ENDPOINTS:
            try:
                req = urllib.request.Request(ep, data=urllib.parse.urlencode({"data": q}).encode(),
                                             headers={"User-Agent": USER_AGENT})
                with urllib.request.urlopen(req, timeout=90) as r:
                    return json.load(r)["elements"]
            except (urllib.error.URLError, ValueError, TimeoutError) as e:  # 502/504, HTML de erro
                last = e
        time.sleep(5 * (attempt + 1))
    raise SystemExit(f"Overpass indisponivel ({last}); tente mais tarde")


def center(e):
    return (e["lat"], e["lon"]) if e["type"] == "node" else (e["center"]["lat"], e["center"]["lon"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--terrain", default="assets/heightmaps/real.json")
    ap.add_argument("--out", default="assets/real/landmarks.json")
    a = ap.parse_args()

    meta = json.load(open(a.terrain))
    crop = meta["crop"]
    to3763 = Transformer.from_crs("EPSG:4326", "EPSG:3763", always_xy=True)
    to4326 = Transformer.from_crs("EPSG:3763", "EPSG:4326", always_xy=True)
    m = 3000.0
    corners = [to4326.transform(x, y) for x in (crop["left"] - m, crop["right"] + m)
               for y in (crop["bottom"] - m, crop["top"] + m)]
    bbox = "%.5f,%.5f,%.5f,%.5f" % (min(c[1] for c in corners), min(c[0] for c in corners),
                                    max(c[1] for c in corners), max(c[0] for c in corners))

    def resolve(site):
        key, label, kind, sel, note = site
        els = overpass(sel.format(bbox=bbox))
        time.sleep(1.0)  # ser simpatico com o servidor publico
        if len(els) != 1:
            cands = [dict(osm=f"{e['type']}/{e['id']}", name=e.get("tags", {}).get("name"),
                          alt_name=e.get("tags", {}).get("alt_name"), lat=center(e)[0], lon=center(e)[1])
                     for e in els]
            return None, dict(id=key, name=label, reason="nao encontrado" if not els else "ambiguo",
                              candidates=cands, note=note)
        e = els[0]
        lat, lon = center(e)
        X, Y = to3763.transform(lon, lat)
        inside = crop["left"] <= X <= crop["right"] and crop["bottom"] <= Y <= crop["top"]
        rec = dict(id=key, name=label, type=kind, osm=f"{e['type']}/{e['id']}",
                   osm_name=e.get("tags", {}).get("name"), lat=round(lat, 7), lon=round(lon, 7),
                   epsg3763=[round(X, 1), round(Y, 1)],
                   local=[round(X - meta["center_x"], 1), round(-(Y - meta["center_y"]), 1)])
        if note:
            rec["note"] = note
        return (rec, inside), None

    landmarks, outside, skipped = [], [], []
    for site in SITES:
        r, skip = resolve(site)
        if skip:
            skipped.append(skip)
            print(f"  [fora] {site[1]}: {skip['reason']} ({len(skip['candidates'])} candidatos)")
            for c in skip["candidates"]:
                print(f"         {c['osm']} {c['name']} / {c['alt_name']} ({c['lat']:.5f}, {c['lon']:.5f})")
            continue
        rec, inside = r
        (landmarks if inside else outside).append(rec)
        print(f"  [{'ok' if inside else 'fora do recorte'}] {rec['name']}: {rec['osm']} "
              f"({rec['lat']:.5f}, {rec['lon']:.5f}) -> EPSG:3763 {rec['epsg3763']} -> local {rec['local']}")
    compass = []
    for site in COMPASS:
        r, skip = resolve(site)
        if skip:
            skipped.append(skip)
            print(f"  [fora] {site[1]}: {skip['reason']}")
            continue
        compass.append(r[0])
        print(f"  [bussola] {r[0]['name']}: {r[0]['osm']} -> local {r[0]['local']}")

    # Pelourinho vs Camara: um so ponto no mapa (estao lado a lado); regista-se a distancia.
    pel = overpass(PELOURINHO.format(bbox=bbox))
    cam = next((l for l in landmarks if l["id"] == "camara"), None)
    if len(pel) == 1 and cam:
        X, Y = to3763.transform(center(pel[0])[1], center(pel[0])[0])
        d = math.hypot(X - cam["epsg3763"][0], Y - cam["epsg3763"][1])
        cam["note"] += f"; Pelourinho da Covilha ({pel[0]['type']}/{pel[0]['id']}) a {d:.0f} m"
        print(f"  Pelourinho a {d:.0f} m da Camara")

    out = dict(
        source="OpenStreetMap via Overpass API (tools/osm_landmarks.py)",
        license="(c) OpenStreetMap contributors, ODbL 1.0 (https://www.openstreetmap.org/copyright)",
        retrieved=time.strftime("%Y-%m-%d"),
        crs="EPSG:3763; local x = X - center_x, z = -(Y - center_y)",
        center=[meta["center_x"], meta["center_y"]],
        landmarks=landmarks, compass=compass,
        outside_crop=outside, skipped=skipped)
    with open(a.out, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    print(f"{len(landmarks)} pontos no recorte, {len(compass)} so na bussola, {len(outside)} fora do recorte, "
          f"{len(skipped)} deixados de fora -> {a.out}")


if __name__ == "__main__":
    main()
