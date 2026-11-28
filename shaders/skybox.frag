#version 410 core
// Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (chapter05/shader/skybox.frag.glsl
// e cubemap_reflect_41.fs, ramo DrawSkyBox)
// Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
//
// Alteracoes: GLSL 4.10; faces LDR ja em sRGB (sem pow(1/2.2)); faixa do
// horizonte misturada com a cor do nevoeiro, para o terreno distante (que
// tem essa cor) se fundir com o ceu sem uma linha visivel (ver NOTAS.md).

in vec3 vDir;

uniform samplerCube uSkyTex;
uniform float uFogLod;       // nivel de mipmap usado como "cor do horizonte" (desfocada)
uniform float uFogElev;      // y da direcao onde se le essa cor (um pouco acima do horizonte)
uniform float uHorizonFade;  // y ate onde o ceu passa gradualmente da cor do nevoeiro a skybox

out vec4 FragColor;

// Cor do nevoeiro na direcao d: o horizonte da skybox nesse azimute, lido num
// mip pequeno (media de varios graus). IGUAL a fogColor() de terrain.frag e trail.frag.
vec3 skyFogColor(vec3 d) {
    vec3 h = vec3(d.x, 0.0, d.z);
    h = dot(h, h) < 1e-8 ? vec3(1.0, 0.0, 0.0) : normalize(h);
    return textureLod(uSkyTex, normalize(h + vec3(0.0, uFogElev, 0.0)), uFogLod).rgb;
}

void main() {
    vec3 d = normalize(vDir);
    vec3 sky = texture(uSkyTex, d).rgb;
    // Abaixo do horizonte so ha nevoeiro; entre 0 e uHorizonFade passa para a skybox.
    float t = smoothstep(0.0, uHorizonFade, d.y);
    FragColor = vec4(mix(skyFogColor(d), sky, t), 1.0);
}
