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
# Passo 2: "bake" em espaço UV (2048²) da posição 3D, normal e peça
# (loose part) de cada texel. Assim os autocolantes podem ser projetados em 3D e ficam direitos,
# por mais confuso que seja o atlas de UVs. Uso: python3 2_bake_posicoes.py tris.npz bake.npz
import numpy as np, sys, time
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
d=np.load(sys.argv[1]); co=d['co']; tv=d['tri_v']; tuv=d['tri_uv']; tn=d['tri_n']
nv=len(co); r=np.r_[tv[:,0],tv[:,1]]; c=np.r_[tv[:,1],tv[:,2]]
ncomp,lab=connected_components(coo_matrix((np.ones(len(r)),(r,c)),shape=(nv,nv)),directed=False)
tpart=lab[tv[:,0]]
N=2048
P=np.full((N,N,3),np.nan,np.float32); NM=np.zeros((N,N,3),np.float32); PART=np.full((N,N),-1,np.int32)
CONF=np.zeros((N,N),bool)
t0=time.time()
tp=co[tv]  # (T,3,3)
for i in range(len(tv)):
    uv=tuv[i]*[N,N]; uv[:,1]=N-uv[:,1]  # image row from top
    x0,y0=np.floor(uv.min(0)).astype(int); x1,y1=np.ceil(uv.max(0)).astype(int)
    x0=max(x0,0);y0=max(y0,0);x1=min(x1,N-1);y1=min(y1,N-1)
    if x1<x0 or y1<y0: continue
    xs,ys=np.meshgrid(np.arange(x0,x1+1)+0.5,np.arange(y0,y1+1)+0.5)
    a,b,cc=uv; den=(b[1]-cc[1])*(a[0]-cc[0])+(cc[0]-b[0])*(a[1]-cc[1])
    if abs(den)<1e-12: continue
    w0=((b[1]-cc[1])*(xs-cc[0])+(cc[0]-b[0])*(ys-cc[1]))/den
    w1=((cc[1]-a[1])*(xs-cc[0])+(a[0]-cc[0])*(ys-cc[1]))/den
    w2=1-w0-w1; e=-1e-3
    m=(w0>=e)&(w1>=e)&(w2>=e)
    if not m.any(): continue
    W=np.stack([w0[m],w1[m],w2[m]],-1)
    p=W@tp[i]; n=W@tn[i]
    yy=(ys[m]-0.5).astype(int); xx=(xs[m]-0.5).astype(int)
    old=P[yy,xx]; had=np.isfinite(old[:,0])
    CONF[yy[had],xx[had]] |= np.linalg.norm(old[had]-p[had],axis=1)>0.02
    P[yy,xx]=p; NM[yy,xx]=n; PART[yy,xx]=tpart[i]
print("time",time.time()-t0,"parts",ncomp,"covered",np.isfinite(P[...,0]).mean(),"conflicts",CONF.sum())
np.savez_compressed(sys.argv[2],P=P,NM=NM,PART=PART,CONF=CONF,tpart=tpart)
