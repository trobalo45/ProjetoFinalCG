#version 410 core
// Arvores 3D com INSTANCING (Fase 10). Ideia da receita "sceneparticlesinstanced"
// do OpenGL 4 Shading Language Cookbook, 3.a ed., cap. 10 (licenca MIT): a
// malha (um pinheiro low-poly) e enviada UMA vez e desenhada N vezes num so
// draw call; o que muda entre copias vem de atributos POR INSTANCIA
// (glVertexAttribDivisor(loc, 1)): aqui, a matriz do modelo de cada arvore
// (escala = raio e altura reais do LiDAR, rotacao aleatoria em Y, posicao) e um
// vec4 extra. Adaptado para GL 4.1 (sem base instance: o CPU muda o inicio dos
// atributos de instancia em cada bloco de arvores).

layout(location = 0) in vec3 aPos;       // malha normalizada: altura 1, raio da copa 1, base em y = 0
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aMaterial; // 0 casca, 1 folhas
layout(location = 3) in mat4 aModel;     // por instancia (ocupa as localizacoes 3..6)
layout(location = 7) in vec4 aExtra;     // (variacao de cor 0..1, fase do vento, yaw, altura em m)

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCameraPos;
uniform float uTime;
uniform vec2 uWindDir;     // direcao horizontal do vento (unitaria)
uniform float uWindAmp;    // fracao da altura que o topo oscila
uniform vec2 uLodRange;    // (inicio, fim) da passagem modelo -> impostor (m)
uniform bool uBake;        // a gerar o atlas do impostor: sem vento nem LOD
uniform float uNearCull;   // m: arvores mais perto da camara escondidas (menu inicial; 0 = nenhuma)

out vec3 vWorldPos;
out vec3 vNormal;
out float vMaterial;
out float vLocalY;
out float vTint;
out float vFade;           // 1 = modelo inteiro; 0 = ja so impostor

// Oscilacao do vento (m) a altura relativa y de uma arvore com altura h. Igual
// em impostor.vert. O tronco fica parado (peso 0 ate 30% da altura) e a copa
// mexe cada vez mais (quadratico); duas frequencias para nao parecer um pendulo,
// e uma fase por arvore para a floresta nao balancar toda em sincronia.
vec3 windOffset(float y, float h, float phase) {
    float w = clamp((y - 0.3) / 0.7, 0.0, 1.0);
    w *= w;
    float s = sin(uTime * 1.3 + phase) + 0.35 * sin(uTime * 3.1 + 1.7 * phase);
    return vec3(uWindDir.x, 0.0, uWindDir.y) * (uWindAmp * h * w * s);
}

void main() {
    vec3 base = aModel[3].xyz;
    vFade = 1.0;
    if (!uBake) {
        // LOD por distancia (horizontal) a CADA arvore: o bloco e escolhido no CPU,
        // mas a passagem modelo -> impostor e por arvore, com uma banda de cross-fade
        // (dithering no fragment shader). Fora da banda: triangulo fora do ecra.
        float d = length(uCameraPos.xz - base.xz);
        vFade = 1.0 - smoothstep(uLodRange.x, uLodRange.y, d);
        // Menu: as copas mesmo atras da bicicleta tapavam o fundo todo; escondem-se
        // as arvores a menos de uNearCull m (com a mesma passagem por dithering).
        if (uNearCull > 0.0) vFade *= smoothstep(uNearCull - 8.0, uNearCull, d);
        if (vFade <= 0.0) {
            gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
            return;
        }
    }
    vec4 world = aModel * vec4(aPos, 1.0);
    if (!uBake) world.xyz += windOffset(aPos.y, aExtra.w, aExtra.y);
    vWorldPos = world.xyz;
    // Normal com escala nao uniforme (raio, altura, raio): transposta da inversa
    // = rotacao * escala^-1 (a rotacao e so em Y).
    vec3 sc = vec3(length(aModel[0].xyz), length(aModel[1].xyz), length(aModel[2].xyz));
    vNormal = normalize(mat3(aModel) * (aNormal / (sc * sc)));
    vMaterial = aMaterial;
    vLocalY = aPos.y;
    vTint = aExtra.x;
    gl_Position = uProjection * uView * world;
}
