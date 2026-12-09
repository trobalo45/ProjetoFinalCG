#version 410 core
// Impostor de uma arvore (Fase 10): um quad (2 triangulos) virado para a camara
// a volta do eixo vertical, com a imagem da arvore gerada a partir do proprio
// modelo 3D (atlas de 8 vistas, Forest::bakeImpostors). Usa os MESMOS atributos
// por instancia que o modelo (tree.vert): mesma posicao, escala, yaw e vento.

layout(location = 0) in vec2 aCorner;   // x em [-1, 1] (largura), y em [0, 1] (altura)
layout(location = 3) in mat4 aModel;
layout(location = 7) in vec4 aExtra;    // (variacao de cor, fase do vento, yaw, altura em m)

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCameraPos;
uniform float uTime;
uniform vec2 uWindDir;
uniform float uWindAmp;
uniform vec2 uLodRange;    // (inicio, fim) da passagem modelo -> impostor (m)
uniform vec2 uFarRange;    // (inicio, fim) do desvanecimento ao longe (m)
uniform int uViews;        // vistas no atlas (a volta do eixo vertical)
uniform vec2 uPad;         // margem do atlas: a vista cobre [-pad.x, pad.x] do raio e [0, pad.y] da altura

out vec3 vWorldPos;
out vec2 vUV0, vUV1;       // UV no atlas nas duas vistas mais proximas
out float vViewMix;        // peso da segunda vista
out float vLocalY;
out float vTint;
out float vYaw;
out float vLod;            // 1 = so impostor; 0 = ainda modelo (dithering complementar)
out float vFar;            // 1 = perto; 0 = ja desapareceu ao longe

vec3 windOffset(float y, float h, float phase) {  // igual a tree.vert
    float w = clamp((y - 0.3) / 0.7, 0.0, 1.0);
    w *= w;
    float s = sin(uTime * 1.3 + phase) + 0.35 * sin(uTime * 3.1 + 1.7 * phase);
    return vec3(uWindDir.x, 0.0, uWindDir.y) * (uWindAmp * h * w * s);
}

void main() {
    vec3 base = aModel[3].xyz;
    vec2 toCam = uCameraPos.xz - base.xz;
    float d = length(toCam);
    vLod = smoothstep(uLodRange.x, uLodRange.y, d);
    vFar = 1.0 - smoothstep(uFarRange.x, uFarRange.y, d);
    if (vLod <= 0.0 || vFar <= 0.0) {  // fora da banda: fora do ecra (descartado no clipping)
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    float r = length(aModel[0].xyz), h = length(aModel[1].xyz);
    // Rumo (azimute) da camara vista da arvore, alfa = atan2(dx, dz). O "lado"
    // do quad e (cos a, 0, -sin a): o mesmo eixo X da camara ortografica com que a
    // vista foi gerada, por isso a imagem nao fica espelhada.
    vec2 dir = d > 1e-4 ? toCam / d : vec2(0.0, 1.0);
    vec3 right = vec3(dir.y, 0.0, -dir.x);
    float y = aCorner.y * uPad.y;  // altura relativa (como aPos.y do modelo)
    vec3 world = base + right * (aCorner.x * r * uPad.x) + vec3(0.0, y * h, 0.0);
    world += windOffset(y, aExtra.w, aExtra.y);
    // Vista do atlas: azimute LOCAL da camara = azimute no mundo - yaw da arvore
    // (a arvore 3D esta rodada; o impostor mostra o lado que o modelo mostraria).
    // Mistura das duas vistas mais proximas (8 vistas = 45 graus entre cada).
    const float TWO_PI = 6.28318531;
    float phi = atan(dir.x, dir.y) - aExtra.z;
    float f = fract(phi / TWO_PI) * float(uViews);
    float k0 = floor(f);
    vViewMix = f - k0;
    float k1 = mod(k0 + 1.0, float(uViews));
    float u = aCorner.x * 0.5 + 0.5;
    vUV0 = vec2((k0 + u) / float(uViews), aCorner.y);
    vUV1 = vec2((k1 + u) / float(uViews), aCorner.y);
    vWorldPos = world;
    vLocalY = y;
    vTint = aExtra.x;
    vYaw = aExtra.z;
    gl_Position = uProjection * uView * vec4(world, 1.0);
}
