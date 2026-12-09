#version 410 core
// Impostor (Fase 10): albedo e normal do atlas (gerado do modelo 3D) e a MESMA
// iluminacao do modelo (treeShade, igual a tree.frag), com a normal rodada pelo
// yaw de cada arvore: o impostor e iluminado pelo sol como o modelo seria.
// Bordas: o alfa do atlas vai para o alpha-to-coverage (MSAA 4x): recorte suave
// sem ordenar os quads nem misturar (blending) por tras/frente.

in vec3 vWorldPos;
in vec2 vUV0, vUV1;
in float vViewMix;
in float vLocalY;
in float vTint;
in float vYaw;
in float vLod;
in float vFar;

uniform sampler2D uAlbedoAtlas;
uniform sampler2D uNormalAtlas;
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
uniform vec4 uTerrainBounds;
uniform float uEdgeFade;

out vec4 FragColor;

vec3 fogColor(vec3 viewDir) {  // igual a do terreno
    if (!uSkyFog) return uFogColor;
    vec3 h = vec3(viewDir.x, 0.0, viewDir.z);
    h = dot(h, h) < 1e-8 ? vec3(1.0, 0.0, 0.0) : normalize(h);
    return textureLod(uSkyTex, normalize(h + vec3(0.0, uFogElev, 0.0)), uFogLod).rgb;
}

float bayer4(vec2 p) {  // igual a tree.frag
    ivec2 i = ivec2(mod(p, 4.0));
    int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(m[i.y * 4 + i.x]) + 0.5) / 16.0;
}

vec3 treeShade(vec3 albedo, float leaf, float y, float tint, vec3 N) {  // igual a tree.frag
    vec3 L = normalize(uSunDir);
    float ndl = dot(N, L);
    float diff = leaf > 0.5 ? max(ndl * 0.6 + 0.4, 0.0) : max(ndl, 0.0);
    float ao = leaf > 0.5 ? mix(0.55, 1.10, y) : 0.70;
    if (leaf > 0.5) albedo *= mix(0.80, 1.18, tint) * vec3(1.0 + 0.10 * (tint - 0.5), 1.0, 1.0 - 0.12 * (tint - 0.5));
    return albedo * ao * (1.35 * uAmbient + uSunColor * diff);
}

void main() {
    // Cross-fade com o modelo: o modelo fica onde bayer < fade = 1 - vLod; o
    // impostor no resto. Mesmo limiar, regras complementares: sem "piscar".
    if (bayer4(gl_FragCoord.xy) < 1.0 - vLod) discard;
    vec4 a0 = texture(uAlbedoAtlas, vUV0), a1 = texture(uAlbedoAtlas, vUV1);
    vec4 n0 = texture(uNormalAtlas, vUV0), n1 = texture(uNormalAtlas, vUV1);
    vec4 alb = mix(a0, a1, vViewMix);
    vec4 nrm = mix(n0, n1, vViewMix);
    // Alfa "afiado" pelo seu gradiente no ecra: a mistura das duas vistas da
    // alfa ~0.5 onde as silhuetas nao coincidem, e o alpha-to-coverage mostrava
    // metade das amostras (arvore translucida). Assim a borda fica com ~1 pixel
    // de transicao (antialiasing do MSAA) e o interior opaco.
    float a = clamp((alb.a - 0.35) / max(fwidth(alb.a), 1e-4) + 0.5, 0.0, 1.0);
    float alpha = a * vFar;
    if (alpha < 0.02) discard;
    // O atlas guarda a cor PRE-multiplicada pela cobertura nas bordas (mipmaps):
    // divide-se pelo alfa para nao escurecer o contorno.
    vec3 albedo = alb.rgb / max(alb.a, 1e-3);
    vec3 nl = normalize(nrm.rgb / max(alb.a, 1e-3) * 2.0 - 1.0);
    float c = cos(vYaw), s = sin(vYaw);
    vec3 N = normalize(vec3(c * nl.x + s * nl.z, nl.y, -s * nl.x + c * nl.z));  // = rotate(yaw, Y) * nl
    vec3 color = treeShade(albedo, nrm.a / max(alb.a, 1e-3), vLocalY, vTint, N);
    float dist = length(uCameraPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    if (uEdgeFade > 0.0) {
        vec2 lo = vWorldPos.xz - uTerrainBounds.xy, hi = uTerrainBounds.zw - vWorldPos.xz;
        fog = max(fog, 1.0 - smoothstep(0.0, uEdgeFade, min(min(lo.x, lo.y), min(hi.x, hi.y))));
    }
    color = mix(color, fogColor(normalize(vWorldPos - uCameraPos)), clamp(fog, 0.0, 1.0));
    FragColor = vec4(color, alpha);
}
