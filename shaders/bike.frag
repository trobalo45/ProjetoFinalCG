#version 410 core
// Fragment shader da bicicleta (Fase 5): Phong com a mesma luz e o mesmo
// nevoeiro do terreno. Cor da textura Base_Color do modelo; os mapas de
// Roughness e Metallic (do mesmo modelo, feitos para PBR) so ajustam o
// especular do Phong:
//   expoente   = mix(96, 6, rugosidade)              (rugoso -> brilho largo)
//   cor espec. = mix(0.04, albedo, metalico) * (1 - 0.8 rugosidade)
//   difusa     = albedo * (1 - 0.6 metalico)          (metal quase nao difunde)

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vTangent;  // preparado para o normal mapping (ainda nao usado)

uniform sampler2D uBaseColor;
uniform sampler2D uRoughness;
uniform sampler2D uMetallic;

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

out vec4 FragColor;

// IGUAL a fogColor() de terrain.frag (cor do horizonte da skybox nessa direcao).
vec3 fogColor(vec3 viewDir) {
    if (!uSkyFog) return uFogColor;
    vec3 h = vec3(viewDir.x, 0.0, viewDir.z);
    h = dot(h, h) < 1e-8 ? vec3(1.0, 0.0, 0.0) : normalize(h);
    return textureLod(uSkyTex, normalize(h + vec3(0.0, uFogElev, 0.0)), uFogLod).rgb;
}

void main() {
    vec3 N = normalize(vNormal);
    // O modelo tem pecas finas vistas dos dois lados (raios, cabos) e o
    // culling esta desligado para a bicicleta: virar a normal das faces de tras.
    if (!gl_FrontFacing) N = -N;
    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec3 albedo = texture(uBaseColor, vUV).rgb;
    float rough = texture(uRoughness, vUV).r;
    float metal = texture(uMetallic, vUV).r;

    float diff = max(dot(N, L), 0.0);
    vec3 R = reflect(-L, N);
    float shininess = mix(96.0, 6.0, rough);
    vec3 specColor = mix(vec3(0.04), albedo, metal) * (1.0 - 0.8 * rough);
    float spec = diff > 0.0 ? pow(max(dot(R, V), 0.0), shininess) : 0.0;

    vec3 color = albedo * (1.0 - 0.6 * metal) * (uAmbient + uSunColor * diff)
               + uSunColor * specColor * spec * 2.0;

    float dist = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    color = mix(color, fogColor(-V), clamp(fog, 0.0, 1.0));
    FragColor = vec4(color, 1.0);
}
