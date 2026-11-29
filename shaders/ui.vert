#version 410 core
// UI 2D (Fase 6): vertices em pixeis do framebuffer; ortho(0, W, H, 0) leva-os
// para o clip space com a origem no canto superior esquerdo e y para baixo.
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;     // texto: UV no atlas | retangulo: posicao relativa ao centro (px)
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aShape;  // retangulo: (meia largura, meia altura, raio, feather); texto: feather = 0;
                                      // poligono: w = -1; imagem circular: (x, y relativos ao centro, raio, -2)

uniform mat4 uProjection;

out vec2 vUV;
out vec4 vColor;
out vec4 vShape;

void main() {
    vUV = aUV;
    vColor = aColor;
    vShape = aShape;
    gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
}
