#version 410 core
// Debug: pontos de controlo e curvas, cor solida, desenhados por cima de tudo.
layout(location = 0) in vec3 aPos;

uniform mat4 uMVP;
uniform float uPointSize;  // so conta para GL_POINTS (precisa de GL_PROGRAM_POINT_SIZE)

void main() {
    gl_Position = uMVP * vec4(aPos, 1.0);
    gl_PointSize = uPointSize;
}
