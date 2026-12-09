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
// Aspeto do terreno real (Fase 8: Serra da Estrela a 600-1100 m): relva seca
// misturada com a verde e rocha (xisto) nas encostas ingremes. Desligado no
// provisorio (fica como nas fases anteriores).
uniform bool uRealLook;
uniform sampler2D uRockTex;    // ambientCG Rock051 (CC0), rocha em camadas (xisto)
uniform sampler2D uDryTex;     // ambientCG Ground037 (CC0), relva seca com terra
uniform float uRockTiling;     // metros por repeticao
uniform float uDryTiling;
uniform vec2 uAltRange;        // altitude minima e maxima do terreno (m)

// Chao do pinhal (Fase 10): onde o CHM tem copa (canopy.png, fracao de copa com
// >= 2 m, 4 m/px, gerada por tools/canopy.py) o chao passa a caruma/terra de
// pinhal e fica mais escuro (sombra APROXIMADA das copas: nao e shadow
// mapping, e so "aqui ha copas por cima -> menos sol direto").
uniform bool uHasCanopy;
uniform sampler2D uCanopyTex;
uniform float uCanopySize;     // pixeis de lado (= vertices do heightmap)
uniform sampler2D uForestFloorTex;  // ambientCG Ground077 (CC0): caruma e pinhas
uniform float uForestTiling;   // metros por repeticao
// Vista de "mapa" (pausa, minimapa): o pinhal aparece como manchas verde-escuras.
uniform bool uMapView;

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

// Ruido de valor 2D (interpolacao suave entre valores aleatorios nos cantos de
// uma grelha) e fBm de 3 oitavas: manchas de relva seca com ~150 m, sem textura extra.
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
float fbm(vec2 p) {
    return 0.5 * valueNoise(p) + 0.3 * valueNoise(p * 2.03 + 17.0) + 0.2 * valueNoise(p * 4.01 + 41.0);
}

// Rocha com projecao TRIPLANAR: numa encosta quase vertical, a projecao de cima
// (xz) estica a textura; aqui mistura-se a projecao de cada eixo com o peso
// |N|^4 (a da face virada para esse eixo domina).
vec3 triplanarRock(vec3 p, vec3 N) {
    vec3 w = pow(abs(N), vec3(4.0));
    w /= (w.x + w.y + w.z);
    vec2 s = 1.0 / vec2(uRockTiling);
    return texture(uRockTex, p.zy * s).rgb * w.x + texture(uRockTex, p.xz * s).rgb * w.y +
           texture(uRockTex, p.xy * s).rgb * w.z;
}

void main() {
    // A interpolacao entre vertices encurta a normal -> renormalizar.
    vec3 N = normalize(vNormal);
    vec3 L = normalize(uSunDir);
    vec3 V = normalize(uCameraPos - vWorldPos);

    vec3 albedo = texture(uGrassTex, vUV * uTiling).rgb;
    if (uRealLook) {
        // Relva seca vs verde: manchas de ruido (escala ~150 m) com mais relva
        // seca em altitude e nas encostas viradas ao sol (secam mais depressa).
        float alt01 = clamp((vWorldPos.y - uAltRange.x) / max(uAltRange.y - uAltRange.x, 1.0), 0.0, 1.0);
        float sunny = clamp(dot(normalize(vec2(N.x, N.z)), normalize(vec2(L.x, L.z))) * length(N.xz) * 3.0, 0.0, 1.0);
        float n = fbm(vWorldPos.xz / 150.0);
        float dry = smoothstep(0.48, 0.72, n + 0.20 * alt01 + 0.10 * sunny);
        // Duas escalas da mesma textura (8 m e ~35 m, com desvio): quebra a
        // repeticao, que ao longe se via como riscas nas encostas.
        vec2 q = vWorldPos.xz / uDryTiling;
        vec3 dryCol = 0.5 * (texture(uDryTex, q).rgb + texture(uDryTex, q * 0.23 + vec2(0.37, 0.71)).rgb);
        dryCol *= vec3(0.85, 0.82, 0.78);  // a textura e clara (fotografada com sol a pino)
        albedo = mix(albedo * vec3(0.95, 0.92, 0.80), dryCol, dry);  // verde tambem menos saturado
        // Rocha nas encostas ingremes: N.y = cos(inclinacao); ~38 graus -> 0.79.
        float rock = smoothstep(0.82, 0.70, N.y);
        // So se amostra a rocha onde ela conta: a maior parte do terreno tem
        // menos de 35 graus, e as 3 leituras do triplanar custavam ~1 ms por frame.
        if (rock > 0.001) albedo = mix(albedo, triplanarRock(vWorldPos, N), rock);
    }

    // Copas por cima deste ponto (0..1). vUV = vertice / (n - 1); o texel do
    // vertice i e (i + 0.5) / n; a imagem foi lida com a linha 0 (norte) em cima,
    // e o loadTexture vira-a (linha 0 em t = 1).
    float canopy = 0.0;
    if (uHasCanopy) {
        vec2 cuv = (vUV * (uCanopySize - 1.0) + 0.5) / uCanopySize;
        canopy = texture(uCanopyTex, vec2(cuv.x, 1.0 - cuv.y)).r;
    }
    float forest = smoothstep(0.12, 0.55, canopy);
    if (uMapView) {
        albedo = mix(albedo, vec3(0.06, 0.17, 0.06), 0.85 * smoothstep(0.10, 0.45, canopy));
    } else if (forest > 0.0) {
        // Caruma: a textura do ambientCG e laranja (fotografia com sol); mais
        // escura e menos saturada, e com uma 2.a escala contra a repeticao.
        vec2 fq = vWorldPos.xz / uForestTiling;
        vec3 floorCol = 0.5 * (texture(uForestFloorTex, fq).rgb + texture(uForestFloorTex, fq * 0.31 + 0.5).rgb);
        floorCol = mix(vec3(dot(floorCol, vec3(0.299, 0.587, 0.114))), floorCol, 0.6) * vec3(0.92, 0.82, 0.66);
        albedo = mix(albedo, floorCol, 0.75 * forest);  // deixa passar um pouco de verde
    }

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

    // Sombra aproximada das copas: menos sol direto (e menos ceu) onde ha pinhal.
    float shade = uMapView ? 1.0 : 1.0 - 0.45 * forest;
    vec3 color = albedo * (uAmbient * (1.0 - 0.25 * forest * float(!uMapView)) + uSunColor * diff * shade) +
                 uSunColor * spec * shade;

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
