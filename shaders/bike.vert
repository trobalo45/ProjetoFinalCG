#version 410 core
// Vertex shader da bicicleta (Fase 5). Igual ao do terreno, mais a tangente
// (atributo 3, gerada pelo ObjMesh) ja passada ao fragment shader: fica
// preparada para o normal mapping (bike_normal_opengl.png), que ainda nao e usado.

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTangent;  // xyz = tangente, w = +-1 (sentido da bitangente)

uniform mat4 uModel;         // hierarquia: bicicleta * peca (ver Bike::partMatrix)
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat3 uNormalMatrix;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vTangent;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = uNormalMatrix * aNormal;
    vTangent = vec4(mat3(uModel) * aTangent.xyz, aTangent.w);
    vUV = aUV;
    gl_Position = uProjection * uView * world;
}
