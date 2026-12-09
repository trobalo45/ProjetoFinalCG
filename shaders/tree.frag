#version 410 core
// Arvores 3D (Fase 10). Mesma luz e nevoeiro do terreno. A cor e a iluminacao
// estao em treeShade(), IGUAL em impostor.frag: assim o modelo e o impostor
// ficam com a mesma cor e a passagem entre os dois nao se nota.

in vec3 vWorldPos;
in vec3 vNormal;
in float vMaterial;
in float vLocalY;
in float vTint;
in float vFade;

uniform vec3 uLeafColor;
uniform vec3 uBarkColor;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uCameraPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform bool uSkyFog;
uniform samplerCube uSkyTex;
uniform float uFogLod;
uniform float uFogElev;
uniform bool uBake;  // a gerar o atlas do impostor: escreve albedo e normal (local)
uniform vec4 uTerrainBounds;  // (minX, minZ, maxX, maxZ): desvanecer no bordo, como o terreno
uniform float uEdgeFade;

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 NormalOut;  // so no atlas do impostor

vec3 fogColor(vec3 viewDir) {  // igual a do terreno (horizonte da skybox)
    if (!uSkyFog) return uFogColor;
    vec3 h = vec3(viewDir.x, 0.0, viewDir.z);
    h = dot(h, h) < 1e-8 ? vec3(1.0, 0.0, 0.0) : normalize(h);
    return textureLod(uSkyTex, normalize(h + vec3(0.0, uFogElev, 0.0)), uFogLod).rgb;
}

// Limiar de Bayer 4x4 no ecra (0..1): para o cross-fade modelo <-> impostor por
// dithering. O impostor usa o MESMO limiar com a regra complementar, por isso em
// cada pixel aparece exatamente um dos dois (nunca os dois, nunca nenhum).
float bayer4(vec2 p) {
    ivec2 i = ivec2(mod(p, 4.0));
    int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(m[i.y * 4 + i.x]) + 0.5) / 16.0;
}

// Cor de uma arvore: albedo (casca ou folhas com variacao por arvore),
// "oclusao" barata pela altura (a parte de baixo da copa recebe menos luz, as
// copas vizinhas tapam-na: da volume sem sombras a serio) e Lambert "embrulhado"
// nas folhas (a copa e translucida: o lado da sombra nao fica preto).
vec3 treeShade(vec3 albedo, float leaf, float y, float tint, vec3 N) {
    vec3 L = normalize(uSunDir);
    float ndl = dot(N, L);
    float diff = leaf > 0.5 ? max(ndl * 0.6 + 0.4, 0.0) : max(ndl, 0.0);
    float ao = leaf > 0.5 ? mix(0.55, 1.10, y) : 0.70;
    if (leaf > 0.5) albedo *= mix(0.80, 1.18, tint) * vec3(1.0 + 0.10 * (tint - 0.5), 1.0, 1.0 - 0.12 * (tint - 0.5));
    return albedo * ao * (1.35 * uAmbient + uSunColor * diff);
}

void main() {
    vec3 albedo = vMaterial > 0.5 ? uLeafColor : uBarkColor;
    vec3 N = normalize(vNormal);
    if (uBake) {
        // Atlas do impostor: albedo SEM variacao (aplicada por arvore no impostor),
        // normal no espaco do MODELO (o impostor roda-a com o yaw de cada arvore)
        // e o material no alfa da normal.
        FragColor = vec4(albedo, 1.0);
        NormalOut = vec4(N * 0.5 + 0.5, vMaterial);
        return;
    }
    if (bayer4(gl_FragCoord.xy) >= vFade) discard;
    vec3 color = treeShade(albedo, vMaterial, vLocalY, vTint, N);
    float dist = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    if (uEdgeFade > 0.0) {
        vec2 lo = vWorldPos.xz - uTerrainBounds.xy, hi = uTerrainBounds.zw - vWorldPos.xz;
        fog = max(fog, 1.0 - smoothstep(0.0, uEdgeFade, min(min(lo.x, lo.y), min(hi.x, hi.y))));
    }
    color = mix(color, fogColor(normalize(vWorldPos - uCameraPos)), clamp(fog, 0.0, 1.0));
    FragColor = vec4(color, 1.0);
}
