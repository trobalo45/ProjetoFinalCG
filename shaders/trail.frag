#version 410 core
// Fragment shader da fita do trilho (tecnica 1: geometria propria).
// Mesmo Phong do terreno (para a fita ter a mesma luz que o chao a volta),
// mas com textura de terra. Usa o mesmo vertex shader (terrain.vert):
// os atributos sao os mesmos (posicao, normal, UV).
//   vUV.x atravessa a fita (0 = esquerda, 1 = direita)
//   vUV.y ao longo da fita (1 unidade = 1 largura de fita)

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

uniform sampler2D uDirtTex;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uAmbient;
uniform vec3 uCameraPos;
uniform vec3 uFogColor;
uniform float uFogDensity;

out vec4 FragColor;

void main() {
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec3 albedo = texture(uDirtTex, vUV).rgb;
    // Bordas ligeiramente mais escuras (terra mais humida/compactada nas margens),
    // para a fita nao parecer uma tira recortada em cima da relva.
    float edge = min(vUV.x, 1.0 - vUV.x);
    albedo *= mix(0.75, 1.0, smoothstep(0.0, 0.25, edge));

    float diff = max(dot(N, L), 0.0);
    vec3 R = reflect(-L, N);
    float spec = diff > 0.0 ? pow(max(dot(R, V), 0.0), 16.0) * 0.05 : 0.0;
    vec3 color = albedo * (uAmbient + uSunColor * diff) + uSunColor * spec;

    float dist = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));
    FragColor = vec4(color, 1.0);
}
