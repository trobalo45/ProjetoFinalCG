#!/usr/bin/env python3
"""
prepare_trees.py - modelos low-poly das arvores (Fase 10) -> formato da app.

Origem: Kenney "Nature Kit" 2.1 (www.kenney.nl), licenca CC0 (assets/trees/
kenney/License.txt): tree_pineTallA_detailed (pinheiro, 134 triangulos) e
tree_oak (folhosa, 196 triangulos). Os OBJ originais ficam em assets/trees/kenney/.

O que muda:
  - normalizacao: base do tronco em y = 0, ALTURA = 1 e RAIO DA COPA (maior
    distancia ao eixo dos vertices das folhas) = 1. Assim a matriz de cada
    instancia e so escala (raio, altura, raio) + rotacao em Y + translacao, com
    a altura e o raio REAIS do LiDAR;
  - cores: as do Kenney sao estilizadas (verde-azulado); a cor vem do shader
    (verde de pinheiro, casca castanha), por isso guarda-se so o MATERIAL de
    cada vertice (0 = casca, 1 = folhas);
  - triangulos soltos (sem indices) com a normal da FACE do OBJ (aspeto
    facetado do low-poly).

Formato (little-endian): "BTMS", versao u32 = 1, n u32 (vertices); depois n x
7 float: posicao (3), normal (3), material (1).

Uso: tools/.venv/bin/python tools/prepare_trees.py
"""
import os
import struct

import numpy as np

SRC = "assets/trees/kenney"
MODELS = [("tree_pineTallA_detailed", "assets/trees/pine.mesh"), ("tree_oak", "assets/trees/broadleaf.mesh")]
LEAF_MATS = ("leafsDark", "leafsGreen")


def load_obj(path):
    V, N, tris = [], [], []
    mat = None
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == "v":
            V.append([float(c) for c in p[1:4]])
        elif p[0] == "vn":
            N.append([float(c) for c in p[1:4]])
        elif p[0] == "usemtl":
            mat = p[1]
        elif p[0] == "f":
            idx = [[int(i) if i else 0 for i in c.split("/")] for c in p[1:]]
            for k in range(1, len(idx) - 1):  # leque (os do Kenney ja sao triangulos)
                tris.append(([idx[0], idx[k], idx[k + 1]], mat))
    return np.array(V), np.array(N), tris


def main():
    for name, out in MODELS:
        V, N, tris = load_obj(os.path.join(SRC, name + ".obj"))
        verts = []
        skipped = 0
        for corners, mat in tris:
            m = 1.0 if mat in LEAF_MATS else 0.0
            P = [V[c[0] - 1] for c in corners]
            # Normal da face (o OBJ do Kenney tem uma por face; recalcula-se para
            # nao depender disso) com o sentido da normal do ficheiro.
            n = np.cross(P[1] - P[0], P[2] - P[0])
            if np.linalg.norm(n) < 1e-9:
                skipped += 1  # triangulo degenerado (area 0): normal indefinida
                continue
            n /= np.linalg.norm(n)
            if len(corners[0]) > 2 and corners[0][2] and np.dot(n, N[corners[0][2] - 1]) < 0:
                n = -n
            for q in P:
                verts.append([*q, *n, m])
        A = np.array(verts, np.float32)
        y0, y1 = A[:, 1].min(), A[:, 1].max()
        leaf = A[:, 6] > 0.5
        cx, cz = 0.0, 0.0  # o eixo do tronco esta em x = z = 0 nos modelos do Kenney
        rad = np.sqrt((A[leaf, 0] - cx) ** 2 + (A[leaf, 2] - cz) ** 2).max()
        A[:, 1] = (A[:, 1] - y0) / (y1 - y0)
        A[:, 0] /= rad
        A[:, 2] /= rad
        # As normais com escala nao uniforme: n' = n / escala (transposta da inversa), normalizada.
        A[:, 3] *= rad
        A[:, 4] *= (y1 - y0)
        A[:, 5] *= rad
        A[:, 3:6] /= np.linalg.norm(A[:, 3:6], axis=1, keepdims=True)
        # Altura do inicio da copa (fracao): o vento so mexe acima dela.
        crown0 = A[leaf, 1].min()
        with open(out, "wb") as f:
            f.write(b"BTMS" + struct.pack("<II", 1, len(A)))
            f.write(A.tobytes())
        print(f"{name}: {len(A) // 3} triangulos ({skipped} degenerados ignorados), altura original {y1 - y0:.3f}, raio da copa {rad:.3f}, "
              f"copa a partir de {crown0:.2f} da altura -> {out}")


if __name__ == "__main__":
    main()
