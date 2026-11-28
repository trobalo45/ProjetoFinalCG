# Livery UBI da bicicleta (Fase 6). Gera assets/bike/bike_base_color_ubi.png a partir da
# Base_Color original do modelo "MTB Mongoose Tyax" (Saushkin, CC BY 4.0). 3 passos, a partir
# da pasta BikeTrail (o .fbx e a textura original vem do zip assets/bike/mtb-mongoose-tyax.zip;
# os ficheiros intermedios tris.npz e bake.npz nao vao para o git):
#   1. blender -b --factory-startup -P tools/livery_bike/1_exportar_triangulos.py -- \
#          <pasta do zip>/source/MTB_mongoose_tyax.fbx tris.npz
#      (ou, com o bpy instalado como modulo: python3 1_exportar_triangulos.py <fbx> tris.npz)
#   2. tools/.venv/bin/python tools/livery_bike/2_bake_posicoes.py tris.npz bake.npz
#   3. tools/.venv/bin/python tools/livery_bike/3_pintura.py <pasta>
#      <pasta> tem de ter bake.npz, ubi_logo.png, Inter-BlackItalic.otf e
#      Bike_Mongoose_Tyax_Base_Color.png (do zip); grava la Bike_Mongoose_Tyax_Base_Color_UBI.png,
#      que depois se copia para assets/bike/bike_base_color_ubi.png.
#   Os passos 2 e 3 precisam de numpy, scipy e Pillow (tools/requirements.txt).
# Ver NOTAS.md, Fase 6, "Livery da bicicleta".
#
# Passo 1 (Blender/bpy): exporta os triangulos com posicoes 3D, UVs e normais.
import bpy, sys, numpy as np
# Argumentos: dentro do Blender (blender -b -P script.py -- a b) vem depois de "--";
# com o bpy como modulo Python (python3 script.py a b) vem logo a seguir ao script.
args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:]
if len(args) < 2: sys.exit('uso: ... 1_exportar_triangulos.py <fbx> <tris.npz>')
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=args[0])
o=[x for x in bpy.data.objects if x.type=='MESH'][0]
me=o.data; me.calc_loop_triangles()
M=np.array(o.matrix_world)
co=np.array([v.co for v in me.vertices]); co=(np.c_[co,np.ones(len(co))]@M.T)[:,:3]
uvl=me.uv_layers.active.data
tri_v=np.array([t.vertices[:] for t in me.loop_triangles])
tri_l=np.array([t.loops[:] for t in me.loop_triangles])
uv=np.array([d.uv[:] for d in uvl])
nrm=np.array([me.corner_normals[i].vector[:] for i in range(len(me.loops))]) if hasattr(me,'corner_normals') else np.array([l.normal[:] for l in me.loops])
R=M[:3,:3]; nrm=nrm@np.linalg.inv(R).T if False else nrm@R.T
np.savez(args[1], co=co, tri_v=tri_v, tri_uv=uv[tri_l], tri_n=nrm[tri_l])
print("tris",len(tri_v))
