#version 410 core
// Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (chapter05/shader/skybox.vert.glsl
// e cubemap_reflect_41.vs, ramo DrawSkyBox)
// Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
//
// Alteracoes: GLSL 4.10 (sem layout(binding)); view SEM translacao (o cubo
// acompanha a camara, so a rotacao conta); gl_Position = pos.xyww, ou seja,
// z/w = 1 depois da divisao: a skybox fica sempre no plano de fundo
// (desenhada com glDepthFunc(GL_LEQUAL), so passa onde nada foi desenhado).

layout(location = 0) in vec3 aPos;  // vertice do cubo = direcao de amostragem

uniform mat4 uViewRot;     // mat4(mat3(view)): rotacao da camara, sem translacao
uniform mat4 uProjection;

out vec3 vDir;

void main() {
    vDir = aPos;
    vec4 pos = uProjection * uViewRot * vec4(aPos, 1.0);
    gl_Position = pos.xyww;
}
