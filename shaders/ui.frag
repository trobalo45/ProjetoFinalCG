#version 410 core
// UI 2D (Fase 6; Fase 7: poligonos e imagem circular). Casos, por vertice (vShape.w):
//  - poligono solido (w = -1): so a cor (setas, marcas da bussola, perfil);
//  - imagem circular (w = -2): textura RGB (o minimapa, renderizado num FBO)
//    recortada num circulo: d = |p| - raio (p = vShape.xy relativo ao centro,
//    raio = vShape.z), alpha = 1 - smoothstep(-1, 1, d) (borda suave de 2 px);
//  - texto (feather = 0): o atlas do stb_truetype tem a cobertura do glifo no
//    canal R; alpha = cobertura * alpha da cor;
//  - retangulo de cantos arredondados: distancia com sinal (SDF) a uma caixa
//    de meia-dimensao b e raio r, no ponto p (relativo ao centro):
//        q = |p| - b + r;   d = length(max(q, 0)) + min(max(q.x, q.y), 0) - r
//    d < 0 dentro, d > 0 fora (em pixeis). alpha = 1 - smoothstep(-f/2, f/2, d):
//    com f = 1 px e uma borda antialiased; com f grande e uma sombra suave.
in vec2 vUV;
in vec4 vColor;
in vec4 vShape;

uniform sampler2D uAtlas;

out vec4 FragColor;

void main() {
    if (vShape.w < -1.5) {
        float d = length(vShape.xy) - vShape.z;
        float a = 1.0 - smoothstep(-1.0, 1.0, d);
        if (a <= 0.0) discard;
        FragColor = vec4(texture(uAtlas, vUV).rgb, vColor.a * a);
        return;
    }
    if (vShape.w < -0.5) {
        FragColor = vColor;
        return;
    }
    if (vShape.w <= 0.0) {
        float cover = texture(uAtlas, vUV).r;
        FragColor = vec4(vColor.rgb, vColor.a * cover);
        return;
    }
    vec2 b = vShape.xy;
    float r = vShape.z;
    vec2 q = abs(vUV) - b + r;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    float f = vShape.w;
    float a = 1.0 - smoothstep(-0.5 * f, 0.5 * f, d);
    if (a <= 0.0) discard;
    FragColor = vec4(vColor.rgb, vColor.a * a);
}
