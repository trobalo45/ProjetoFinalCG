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
# Passo 3 (Tomé Pedro 53702 · colega 54584)
# Quadro azul UBI (#0C2950) mantendo o micro-sombreado; verde-lima do resto passa a branco;
# autocolantes projetados em 3D ao longo dos tubos, nos dois lados, sempre legíveis:
#   tubo inferior: símbolo + "UBI" e o nome por extenso; tubo superior: "53702 · 54584";
#   forqueta (branca): símbolo UBI azul.
# Peças do quadro (loose parts do .fbx): 36 triângulo principal, 37 tubo do selim, 38 caixa do
# pedaleiro, 39 triângulo traseiro; 45 forqueta. Coordenadas do .fbx: Z para cima, Y lateral.
# Uso: python3 3_pintura.py <pasta com bake.npz, ubi_logo.png e Bike_Mongoose_Tyax_Base_Color.png>
import numpy as np, sys
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as ndi
import os
B=os.path.join(sys.argv[1] if len(sys.argv)>1 else '.','')
b=np.load(B+'bake.npz'); P=b['P']; PART=b['PART']; NM=b['NM']
N=2048; ok=PART>=0
X,Y,Z=[np.nan_to_num(P[...,i]) for i in range(3)]
NM=NM/np.maximum(np.linalg.norm(NM,axis=-1,keepdims=True),1e-6); ny=NM[...,1]
src8=np.array(Image.open(B+'Bike_Mongoose_Tyax_Base_Color.png').convert('RGB'))
src=src8.astype(np.float32)/255
NAVY=np.array([12,41,80],np.float32)/255; WHITE=np.array([240,242,245],np.float32)/255
FRAME=np.isin(PART,[36,37,38,39])
mx=src.max(-1); mn=src.min(-1); lum=src.mean(-1)
white=(mn>0.62)
lime=(src[...,1]>0.45)&(src[...,2]<0.35)&(src[...,1]>src[...,2]+0.2)
decal_navy=(src[...,2]>src[...,0]+0.04)&(mx<0.35)
paint=FRAME&(white|lime|decal_navy|((mx-mn)<0.12)&(lum>0.35))   # tinta do quadro (não o espigão preto)
paint=ndi.binary_closing(paint,iterations=2)&FRAME
# sombreado fino (micro-detalhe) das zonas brancas
med=ndi.median_filter(lum,size=9)
detail=np.where(white,np.clip(lum/np.maximum(med,1e-3),0.88,1.06),1.0)
col=src.copy()
m=ndi.gaussian_filter(paint.astype(np.float32),0.6)[...,None]
col=col*(1-m)+(NAVY*detail[...,None])*m
# verde-lima no resto (selim, punhos...) passa a branco
lm=lime&~FRAME
col[lm]=WHITE*np.clip(lum[lm]/np.median(lum[lm]),0.8,1.05)[:,None]

def stamp(im,mask,U,V):
    a=np.array(im).astype(np.float32)/255; h,w=a.shape[:2]
    ins=mask&(U>=0)&(U<=1)&(V>=0)&(V<=1)
    if not ins.any(): return
    smp=np.stack([ndi.map_coordinates(a[...,k],[V[ins]*(h-1),U[ins]*(w-1)],order=1) for k in range(4)],-1)
    al=smp[:,3:4]; col[ins]=col[ins]*(1-al)+smp[:,:3]*al
def on_tube(im,A,Bp,tc,off,h,parts,flip_v=False):
    """Projeta 'im' no tubo A->B (plano XZ), centrado em tc (fração do comprimento),
    deslocado 'off' na perpendicular, com altura h; nos dois lados (y-/y+), sempre legível."""
    A=np.array(A,float);Bp=np.array(Bp,float); L=np.linalg.norm(Bp-A); d=(Bp-A)/L
    if d[0]<0: d=-d                       # texto lê-se da frente para trás no lado y-
    perp=np.array([-d[1],d[0]])
    if perp[1]<0: perp=-perp              # perpendicular "para cima"
    c=A+(Bp-A)*tc+perp*off
    w=h*im.size[0]/im.size[1]
    q=np.stack([X,Z],-1)-c; t=q@d; s=q@perp
    for sg in (-1,+1):
        mk=ok&np.isin(PART,parts)&(ny*sg>0.3)&(np.abs(s)<h)
        tt=t if sg<0 else -t              # do lado y+ o texto lê-se ao contrário em x
        stamp(im,mk,tt/w+0.5,(-s)/h+0.5)
def rgba(c): return tuple(int(v*255) for v in c)+(255,)
def text(s,font,size,fg):
    f=ImageFont.truetype(font,size); bb=f.getbbox(s); px,py=int(size*0.04),int(size*0.08)
    im=Image.new('RGBA',(bb[2]-bb[0]+2*px,bb[3]-bb[1]+2*py),(0,0,0,0))
    ImageDraw.Draw(im).text((px-bb[0],py-bb[1]),s,font=f,fill=fg); return im
def tint(im,c):
    a=np.array(im); a[...,:3]=np.array(rgba(c)[:3]); im2=Image.fromarray(a); return im2.crop(im2.getbbox())
logo=Image.open(B+'ubi_logo.png').convert('RGBA')
sym=logo.crop((0,0,180,190)); txt=logo.crop((202,0,500,190))
def hcat(*ims,gap=0.25):
    H=max(i.size[1] for i in ims); g=int(H*gap)
    W=sum(i.size[0] for i in ims)+g*(len(ims)-1); out=Image.new('RGBA',(W,H),(0,0,0,0)); x=0
    for i in ims:
        out.alpha_composite(i,(x,(H-i.size[1])//2)); x+=i.size[0]+g
    return out
FB=B+'Inter-BlackItalic.otf'  # fonte Inter (licenca OFL)
sym_w=tint(sym,WHITE); txt_w=tint(txt,WHITE)
ubi_big=text('UBI',FB,400,rgba(WHITE))
down=hcat(sym_w.resize((int(sym_w.size[0]*ubi_big.size[1]/sym_w.size[1]),ubi_big.size[1])),ubi_big,gap=0.18)
# tubo inferior: símbolo + UBI grande; por baixo do lado do pedaleiro, o nome por extenso
on_tube(down,(0.36,0.60),(0.85,-0.015),0.42,0.002,0.048,[36])
on_tube(txt_w,(0.36,0.60),(0.85,-0.015),0.80,0.0,0.034,[36])
# tubo superior: os dois números
nums=text('53702 · 54584',FB,300,rgba(WHITE))
on_tube(nums,(0.41,0.69),(0.99,0.48),0.55,-0.017,0.030,[36])
# escora de trás (seat stay): símbolo pequeno
# forqueta (branca): símbolo azul
sym_n=tint(sym,NAVY)
def upright(im,xc,zc,h,parts,nmin=0.55):
    w=h*im.size[0]/im.size[1]
    for sg in (-1,+1):
        mk=ok&np.isin(PART,parts)&(ny*sg>nmin)
        U=((X-xc) if sg<0 else (xc-X))/w+0.5; V=(zc-Z)/h+0.5; stamp(im,mk,U,V)
upright(sym_n,0.003+0.394*0.20+0.01,0.20,0.05,[45])
# margem à volta das ilhas UV (o mipmapping lê vizinhos)
far=~ok; d,(iy,ix)=ndi.distance_transform_edt(far,return_indices=True)
pad=far&(d<8); col[pad]=col[iy[pad],ix[pad]]
out=(np.clip(col,0,1)*255).astype(np.uint8)
Image.fromarray(out).save(B+'Bike_Mongoose_Tyax_Base_Color_UBI.png')
print('ok', paint.sum())
