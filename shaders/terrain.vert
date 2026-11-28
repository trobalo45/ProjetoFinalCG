#version 410 core
// Vertex shader do terreno: transforma cada vertice com MVP e passa ao
// fragment shader a posicao e a normal em coordenadas do MUNDO (a iluminacao
// e feita no mundo porque o sol e a camara estao definidos nesse espaco).

layout(location = 0) in vec3 aPos;     // (x, altura, z) em metros
layout(location = 1) in vec3 aNormal;  // calculada no CPU (Terrain::computeNormals)
layout(location = 2) in vec2 aUV;      // [0,1] sobre o terreno inteiro

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat3 uNormalMatrix;  // transposta da inversa de uModel (correta mesmo com escalas nao uniformes)

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = uNormalMatrix * aNormal;
    vUV = aUV;
    gl_Position = uProjection * uView * world;
}
