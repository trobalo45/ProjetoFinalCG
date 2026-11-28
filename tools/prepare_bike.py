#!/usr/bin/env python3
"""
prepare_bike.py - separa o modelo "MTB Mongoose Tyax" (Saushkin, Sketchfab,
CC BY 4.0) nas pecas que se mexem e exporta-as em .obj para o BikeTrail.

  https://sketchfab.com/3d-models/mtb-mongoose-tyax-d5c7ab157aa84eb08e2deaee6165e764

Uso (a partir da pasta BikeTrail):
  tools/.venv/bin/python tools/prepare_bike.py assets/bike/mtb-mongoose-tyax.zip [saida] [renders]
  (ou: make bike; por omissao saida = assets/bike, renders = docs)

Corre em DUAS fases, no mesmo ficheiro:
  1. Python normal (venv, Pillow): descomprime o zip para uma pasta temporaria,
     converte as texturas (Base_Color, Roughness, Metallic -> JPG q90;
     Normal_OpenGL fica PNG, porque o JPG estraga as normais) e chama o
     Blender em modo headless sobre este mesmo script:
        blender -b --factory-startup -P tools/prepare_bike.py -- <fbx> <saida>
  2. Dentro do Blender (bpy): importa o .fbx, separa por "loose parts" (379
     pecas soltas), agrupa cada peca pela posicao, muda de eixos e de escala,
     poe a origem de cada grupo no seu eixo de rotacao, exporta os .obj,
     escreve bike_rig.txt e faz um render de verificacao (cada grupo com uma
     cor), montado a partir dos .obj exportados + rig: docs/fase5_pecas_*.jpg.

Grupos (regras sobre a caixa envolvente / centro de cada peca, coordenadas do .fbx):
  roda_frente / roda_tras : pecas CENTRADAS no eixo da roda (pneu, aro, cubo,
                            disco; atras tambem a cassete) + raios (pecas de
                            6 vertices, compridas, dentro do aro)
  pedaleiro               : pecas centradas no eixo do pedaleiro (pratos, aranha,
                            eixo) + bracos (centro a altura do eixo, > 10 cm);
                            os elos da corrente (pequenos) ficam no quadro
  pedal_esq / pedal_dir   : cortados dos bracos: as faces para fora do braco
                            (|y| maior do que o do braco junto ao eixo)
  direcao                 : tudo o que esta a frente de x = 0.40 m (forqueta,
                            coroa, avanco, guiador, manetes, pinca da frente)
  quadro                  : o resto (inclui corrente, desviador, pinca de tras)

Eixos: o .fbx (apos importar) tem Z para cima, Y lateral e a frente para -X.
Saida (o "espaco da bicicleta" do BikeTrail), em metros:
  +X = frente, +Y = cima, +Z = direita;  origem = chao, por baixo do eixo de tras.
  local = s * R * (p - G),  R: (X, Y, Z)_fbx -> (-X, Z, Y)  (rotacao, det = +1),
  G = eixo de tras - raio * Z (ponto de contacto),  s = 1.20 m / distancia entre eixos.
"""
import os
import subprocess
import sys
import tempfile
import zipfile

WHEELBASE = 1.20          # m, entre eixos de uma BTT real (o modelo tem 1.41 m)
STEER_X_MAX = 0.40        # m (coordenadas do fbx): pecas a frente disto rodam com a direcao
GROUPS = ["quadro", "direcao", "roda_frente", "roda_tras", "pedaleiro", "pedal_esq", "pedal_dir"]
COLORS = {  # render de verificacao
    "quadro": (0.75, 0.75, 0.75, 1), "direcao": (0.95, 0.55, 0.1, 1),
    "roda_frente": (0.15, 0.45, 0.95, 1), "roda_tras": (0.1, 0.75, 0.3, 1),
    "pedaleiro": (0.85, 0.15, 0.15, 1), "pedal_esq": (0.95, 0.9, 0.1, 1), "pedal_dir": (0.7, 0.2, 0.9, 1),
}


# ====================================================================== fase 1
def stage_outside(zip_path, out_dir, render_dir):
    from PIL import Image

    tmp = tempfile.mkdtemp(prefix="bike_")
    with zipfile.ZipFile(zip_path) as z:
        z.extractall(tmp)
    fbx = os.path.join(tmp, "source", "MTB_mongoose_tyax.fbx")
    tex = os.path.join(tmp, "textures")
    os.makedirs(out_dir, exist_ok=True)
    for name, fmt in [("Base_Color", "jpg"), ("Roughness", "jpg"), ("Metallic", "jpg"), ("Normal_OpenGL", "png")]:
        src = os.path.join(tex, f"Bike_Mongoose_Tyax_{name}.png")
        # A Base_Color original fica com o sufixo _original: a usada por omissao
        # e a livery UBI (bike_base_color_ubi.png, gerada por tools/livery_bike/).
        suffix = "_original" if name == "Base_Color" else ""
        dst = os.path.join(out_dir, f"bike_{name.lower()}{suffix}.{fmt}")
        im = Image.open(src)
        if fmt == "jpg":
            im.convert("L" if im.mode == "L" else "RGB").save(dst, quality=90)
        else:
            im.save(dst, optimize=True)
        print("textura:", dst)

    me = os.path.abspath(__file__)
    blender = os.environ.get("BLENDER", "blender")
    subprocess.run([blender, "-b", "--factory-startup", "-P", me, "--", fbx, out_dir, render_dir], check=True)


# ====================================================================== fase 2 (bpy)
def stage_blender(fbx, out_dir, render_dir):
    import bmesh
    import bpy
    import numpy as np
    from mathutils import Matrix, Vector

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    src = [o for o in bpy.context.scene.objects if o.type == "MESH"][0]
    bpy.context.view_layer.objects.active = src
    src.select_set(True)
    # O objeto vem com escala 0.01 (cm -> m): aplicar para trabalhar em metros.
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.separate(type="LOOSE")
    bpy.ops.object.mode_set(mode="OBJECT")
    parts = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    print(f"{len(parts)} pecas soltas")

    def verts(o):
        return np.array([tuple(v.co) for v in o.data.vertices])

    info = {}
    for o in parts:
        v = verts(o)
        lo, hi = v.min(0), v.max(0)
        info[o.name] = dict(v=v, lo=lo, hi=hi, c=(lo + hi) / 2, size=hi - lo, n=len(v))

    def xz(p):
        return np.array([p[0], p[2]])

    # ---- referencias geometricas (detetadas, nao escritas a mao) ----
    # Pneus: as duas pecas REDONDAS (largura = altura) com maior diametro; o
    # centro de cada uma e um eixo. (Sem o "redondas" apanhava os cabos, que
    # sao mais compridos do que uma roda.)
    def round_part(o):
        sz = info[o.name]["size"]
        return abs(sz[0] - sz[2]) < 0.01
    tyres = sorted([o for o in parts if round_part(o)], key=lambda o: -info[o.name]["size"][0])[:2]
    tyres.sort(key=lambda o: info[o.name]["c"][0])
    front_axle = info[tyres[0].name]["c"].copy()   # x menor = frente (-X)
    rear_axle = info[tyres[1].name]["c"].copy()
    radius = 0.5 * info[tyres[1].name]["size"][2]
    front_axle[1] = rear_axle[1] = 0.0
    # Pedaleiro: maior peca circular (prato) entre os eixos e abaixo deles.
    rings = [o for o in parts
             if front_axle[0] + 0.3 < info[o.name]["c"][0] < rear_axle[0] - 0.3
             and info[o.name]["c"][2] < 0 and info[o.name]["size"][0] > 0.15 and round_part(o)]
    bb = info[max(rings, key=lambda o: info[o.name]["size"][0]).name]["c"].copy()
    bb[1] = 0.0
    # Direcao: a peca com mais vertices perto da roda da frente mas nao centrada
    # nela e a forqueta; as pernas sao paralelas ao eixo da direcao -> PCA.
    cand = [o for o in parts if np.linalg.norm(xz(info[o.name]["c"] - front_axle)) < 0.4
            and np.linalg.norm(xz(info[o.name]["c"] - front_axle)) > 0.1]
    fork = max(cand, key=lambda o: info[o.name]["n"])
    fv = info[fork.name]["v"]
    fmean = fv.mean(0)
    _, _, vt = np.linalg.svd(fv - fmean, full_matrices=False)
    axis = vt[0].copy()
    axis[1] = 0.0                      # simetria esquerda/direita
    axis /= np.linalg.norm(axis)
    if axis[2] < 0:
        axis = -axis
    fmean[1] = 0.0
    # Pivo da direcao: o ponto do eixo mais proximo do eixo da roda da frente.
    pivot = fmean + axis * np.dot(front_axle - fmean, axis)
    print(f"eixo tras {rear_axle.round(3)}, frente {front_axle.round(3)}, raio {radius:.3f}")
    print(f"pedaleiro {bb.round(3)}, direcao: ponto {pivot.round(3)} dir {axis.round(3)} "
          f"({np.degrees(np.arctan2(axis[2], abs(axis[0]))):.1f} graus com a horizontal)")

    # ---- classificar ----
    group = {}
    for o in parts:
        I = info[o.name]
        c, n, size = I["c"], I["n"], I["size"]
        dF = np.linalg.norm(xz(c - front_axle))
        dR = np.linalg.norm(xz(c - rear_axle))
        dB = np.linalg.norm(xz(c - bb))
        # Raio: 6 vertices e comprido. Mede-se a DIAGONAL da caixa: um raio na
        # diagonal tem so ~0.24 m em x e em z (com size.max() ficavam fora).
        spoke = n == 6 and np.linalg.norm(size) > 0.25
        if dF < 0.02 or (spoke and dF < radius):
            g = "roda_frente"
        elif dR < 0.02 or (spoke and dR < radius):
            g = "roda_tras"
        elif dB < 0.02 or (dB < 0.3 and abs(c[2] - bb[2]) < 0.03 and size.max() > 0.1):
            g = "pedaleiro"
        elif I["hi"][0] < STEER_X_MAX:
            g = "direcao"
        else:
            g = "quadro"
        group[o.name] = g

    # ---- pedais: cortar dos bracos ----
    # Bracos = pecas do pedaleiro que nao estao centradas no eixo e tem mais de
    # 100 vertices. O braco junto ao eixo ocupa |y| <= yRaiz; o pedal (eixo +
    # gaiola) esta para fora disso.
    pedal_objs = {}
    for o in list(parts):
        I = info[o.name]
        if group[o.name] != "pedaleiro" or I["n"] < 100 or np.linalg.norm(xz(I["c"] - bb)) < 0.02:
            continue
        v = I["v"]
        root = v[np.abs(v[:, 0] - bb[0]) < 0.04]
        y_root = np.abs(root[:, 1]).max()
        side = "pedal_dir" if I["c"][1] > 0 else "pedal_esq"
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = o
        o.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bm = bmesh.from_edit_mesh(o.data)
        for f in bm.faces:
            f.select = all(abs(vx.co.y) > y_root + 0.002 for vx in f.verts)
        bmesh.update_edit_mesh(o.data)
        bpy.ops.mesh.separate(type="SELECTED")
        bpy.ops.object.mode_set(mode="OBJECT")
        new = [x for x in bpy.context.selected_objects if x is not o][0]
        pv = verts(new)
        group[new.name] = side
        pedal_objs[side] = ((pv.min(0) + pv.max(0)) / 2, len(new.data.polygons))
        print(f"{side}: {len(new.data.polygons)} faces cortadas do braco (|y| > {y_root + 0.002:.3f})")

    # ---- mudar para o espaco da bicicleta ----
    s = WHEELBASE / np.linalg.norm(xz(rear_axle - front_axle))
    ground = rear_axle - np.array([0, 0, radius])
    R = np.array([[-1, 0, 0], [0, 0, 1], [0, 1, 0]], dtype=float)  # (X,Y,Z) -> (-X, Z, Y)

    def to_local(p):
        return s * R @ (np.asarray(p) - ground)

    origins = {
        "quadro": np.zeros(3),
        "roda_tras": to_local(rear_axle),
        "roda_frente": to_local(front_axle),
        "pedaleiro": to_local(bb),
        "direcao": to_local(pivot),
    }
    for side, (c, _) in pedal_objs.items():
        origins[side] = to_local(c)
    steer_axis = R @ axis

    M = Matrix((s * R).tolist())
    M4 = M.to_4x4()
    M4.translation = Vector(-(s * R @ ground))

    # Juntar cada grupo num objeto, transformar e exportar.
    os.makedirs(out_dir, exist_ok=True)
    exported = {}
    for g in GROUPS:
        objs = [bpy.data.objects[name] for name, gg in group.items() if gg == g]
        if not objs:
            raise SystemExit(f"grupo vazio: {g}")
        bpy.ops.object.select_all(action="DESELECT")
        for o in objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        if len(objs) > 1:
            bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        o.name = g
        T = Matrix.Translation(Vector(-origins[g])) @ M4
        o.data.transform(T)     # vertices E normais (personalizadas) transformados
        o.data.update()
        path = os.path.join(out_dir, f"bike_{g}.obj")
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        # forward=Y, up=Z: o .obj fica com as MESMAS coordenadas que o Blender
        # (ja convertidas acima para +X frente, +Y cima, +Z direita).
        bpy.ops.wm.obj_export(filepath=path, export_selected_objects=True, forward_axis="Y", up_axis="Z",
                              export_uv=True, export_normals=True, export_materials=False,
                              export_triangulated_mesh=True, apply_modifiers=False)
        exported[g] = (len(objs), len(o.data.polygons))
        print(f"{g:12s}: {len(objs):3d} pecas, {len(o.data.polygons):6d} faces -> {path}")

    # ---- bike_rig.txt ----
    rig = os.path.join(out_dir, "bike_rig.txt")
    with open(rig, "w") as f:
        f.write("# BikeTrail - rig da bicicleta (gerado por tools/prepare_bike.py)\n")
        f.write("# Espaco da bicicleta: +X frente, +Y cima, +Z direita, metros; origem = chao por baixo do eixo de tras.\n")
        f.write("# Cada .obj tem a origem no seu eixo de rotacao; aqui esta onde fica esse eixo.\n")
        f.write(f"# Escala aplicada ao modelo original: {s:.4f} (distancia entre eixos {WHEELBASE} m)\n")
        f.write(f"wheelbase {WHEELBASE:.4f}\n")
        f.write(f"wheel_radius {radius * s:.4f}\n")
        for g in ["roda_tras", "roda_frente", "pedaleiro", "pedal_esq", "pedal_dir", "direcao"]:
            p = origins[g]
            f.write(f"{g} {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n")
        f.write(f"direcao_eixo {steer_axis[0]:.4f} {steer_axis[1]:.4f} {steer_axis[2]:.4f}\n")
    print(open(rig).read())

    # ---- render de verificacao: re-importar os .obj e montar pelo rig ----
    for o in list(bpy.context.scene.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    scene = bpy.context.scene
    for g in GROUPS:
        bpy.ops.wm.obj_import(filepath=os.path.join(out_dir, f"bike_{g}.obj"), forward_axis="Y", up_axis="Z")
        o = bpy.context.selected_objects[0]
        o.location = Vector(origins[g])
        o.color = COLORS[g]
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "OBJECT"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.show_cavity = True
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    scene.world = world
    scene.render.resolution_x, scene.render.resolution_y = 1600, 900
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    camo = bpy.data.objects.new("cam", cam)
    scene.collection.objects.link(camo)
    scene.camera = camo
    renders = []
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 90
    # Vista lateral (do lado direito, +Z) e vista de 3/4 (frente-direita, de cima).
    # A camara e orientada a mao: o "cima" deste espaco e +Y (o to_track_quat
    # do Blender assume +Z para cima e rodava a imagem).
    # A bicicleta ocupa x em [-0.38, 1.58] e y em [0, 1.16]: com 16:9, a escala
    # ortografica (largura) tem de ser >= 1.16 * 16/9 = 2.06 para caber em altura.
    target = Vector((0.6, 0.58, 0.0))
    views = [("lado", Vector((0.6, 0.58, 3.0)), 2.35), ("34", Vector((2.4, 1.6, 2.2)), 2.35)]
    for name, loc, scale in views:
        f = (target - loc).normalized()
        r = f.cross(Vector((0, 1, 0))).normalized()
        u = r.cross(f)
        camo.matrix_world = Matrix((
            (r.x, u.x, -f.x, loc.x), (r.y, u.y, -f.y, loc.y), (r.z, u.z, -f.z, loc.z), (0, 0, 0, 1)))
        cam.ortho_scale = scale
        path = os.path.join(render_dir, f"fase5_pecas_{name}.jpg")
        scene.render.filepath = path
        bpy.ops.render.render(write_still=True)
        renders.append(path)
    print("RENDERS", " ".join(renders))


if __name__ == "__main__":
    if "--" in sys.argv:  # dentro do Blender
        a = sys.argv[sys.argv.index("--") + 1:]
        stage_blender(a[0], a[1], a[2])
    else:
        if len(sys.argv) < 2:
            sys.exit(__doc__)
        stage_outside(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "assets/bike",
                      sys.argv[3] if len(sys.argv) > 3 else "docs")
