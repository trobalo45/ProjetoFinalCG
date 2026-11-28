#version 410 core
// Fragment shader do terreno: modelo de Phong (ambiente + difusa + especular)
// com uma unica luz direcional (o sol), calculado por fragmento (per-pixel).
// A cor base vem de uma textura de relva repetida (tiling).

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

uniform sampler2D uGrassTex;
uniform float uTiling;       // quantas vezes a textura se repete no terreno inteiro

uniform vec3 uSunDir;        // direcao PARA o sol (unitaria), espaco do mundo
uniform vec3 uSunColor;
uniform vec3 uAmbient;       // luz ambiente (ceu), evita encostas a sombra totalmente pretas
uniform vec3 uCameraPos;

uniform vec3 uFogColor;      // = cor do ceu (glClearColor)
uniform float uFogDensity;

out vec4 FragColor;

void main() {
    // A interpolacao entre vertices encurta a normal -> renormalizar.
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec3 albedo = texture(uGrassTex, vUV * uTiling).rgb;

    // Termos de Phong
    float diff = max(dot(N, L), 0.0);
    vec3 R = reflect(-L, N);
    // Relva e terra sao materiais baco: especular fraco e largo.
    float spec = diff > 0.0 ? pow(max(dot(R, V), 0.0), 16.0) * 0.05 : 0.0;

    vec3 color = albedo * (uAmbient + uSunColor * diff) + uSunColor * spec;

    // Nevoeiro exponencial com a distancia: da nocao de profundidade numa
    // paisagem de varios km e esconde o fim do terreno no horizonte.
    float d = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(d * uFogDensity, 2.0));
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));

    FragColor = vec4(color, 1.0);
}
