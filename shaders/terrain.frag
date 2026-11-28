#version 410 core
// Fragment shader do terreno: modelo de Phong (ambiente + difusa + especular)
// com uma unica luz direcional (o sol), calculado por fragmento (per-pixel).
// Cor base: relva repetida (tiling), misturada com terra onde a mascara do
// trilho o indicar (tecnica 2 do trilho: "pintar" o trilho no terreno).

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

uniform sampler2D uGrassTex;
uniform float uTiling;       // repeticoes da relva no terreno inteiro

// Mascara do trilho (TrailMask): distancia ao eixo codificada em R8,
// 1.0 = em cima do eixo, 0.0 = a uMaskMaxDist metros ou mais.
uniform sampler2D uTrailMask;
uniform sampler2D uDirtTex;
uniform float uDirtTiling;
uniform bool  uShowMask;
uniform float uMaskMaxDist;    // m (tem de ser igual ao usado no CPU)
uniform float uMaskHalfWidth;  // m, meia largura do trilho pintado
uniform float uMaskFeather;    // m, largura da transicao relva->terra

uniform vec3 uSunDir;        // direcao PARA o sol (unitaria), espaco do mundo
uniform vec3 uSunColor;
uniform vec3 uAmbient;       // luz ambiente (ceu), evita encostas a sombra totalmente pretas
uniform vec3 uCameraPos;

uniform vec3 uFogColor;      // cor lisa (= glClearColor), usada sem skybox
uniform float uFogDensity;
// Com skybox (Fase 4): a cor do nevoeiro vem do horizonte da skybox na direcao
// do fragmento, para o terreno distante ter a cor do ceu que esta atras dele.
uniform bool uSkyFog;
uniform samplerCube uSkyTex;
uniform float uFogLod;
uniform float uFogElev;
// Bordo do mapa: nos ultimos uEdgeFade metros o terreno desvanece para o
// nevoeiro (senao o fim do heightmap via-se como uma linha contra o ceu).
uniform vec4 uTerrainBounds;  // (minX, minZ, maxX, maxZ)
uniform float uEdgeFade;      // m (0 = desligado)

out vec4 FragColor;

// IGUAL a skyFogColor() do skybox.frag: horizonte da skybox nesse azimute,
// lido num mip pequeno (media de varios graus, sem pormenores).
vec3 fogColor(vec3 viewDir) {
    if (!uSkyFog) return uFogColor;
    vec3 h = vec3(viewDir.x, 0.0, viewDir.z);
    h = dot(h, h) < 1e-8 ? vec3(1.0, 0.0, 0.0) : normalize(h);
    return textureLod(uSkyTex, normalize(h + vec3(0.0, uFogElev, 0.0)), uFogLod).rgb;
}

void main() {
    // A interpolacao entre vertices encurta a normal -> renormalizar.
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec3 albedo = texture(uGrassTex, vUV * uTiling).rgb;

    if (uShowMask) {
        // Descodificar a distancia ao eixo do trilho (m).
        float d = (1.0 - texture(uTrailMask, vUV).r) * uMaskMaxDist;
        // Bordas irregulares: perturbar a distancia com o brilho da relva, para a
        // fronteira nao ser uma linha perfeita (trilho "gasto", com tufos).
        float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
        d += (lum - 0.35) * 1.2;
        // cobertura = 1 dentro do trilho, 0 fora, transicao suave na borda.
        float cover = 1.0 - smoothstep(uMaskHalfWidth - uMaskFeather, uMaskHalfWidth + uMaskFeather, d);
        vec3 dirt = texture(uDirtTex, vUV * uDirtTiling).rgb;
        albedo = mix(albedo, dirt, cover);
    }

    // Termos de Phong
    float diff = max(dot(N, L), 0.0);
    vec3 R = reflect(-L, N);
    // Relva e terra sao materiais baco: especular fraco e largo.
    float spec = diff > 0.0 ? pow(max(dot(R, V), 0.0), 16.0) * 0.05 : 0.0;

    vec3 color = albedo * (uAmbient + uSunColor * diff) + uSunColor * spec;

    // Nevoeiro exponencial com a distancia: da nocao de profundidade numa
    // paisagem de varios km e esconde o fim do terreno no horizonte.
    float dist = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    if (uEdgeFade > 0.0) {
        vec2 lo = vWorldPos.xz - uTerrainBounds.xy, hi = uTerrainBounds.zw - vWorldPos.xz;
        float edgeDist = min(min(lo.x, lo.y), min(hi.x, hi.y));
        fog = max(fog, 1.0 - smoothstep(0.0, uEdgeFade, edgeDist));
    }
    color = mix(color, fogColor(-V), clamp(fog, 0.0, 1.0));

    FragColor = vec4(color, 1.0);
}
