#version 410 core
uniform vec3 uColor;
uniform bool uRound;  // GL_POINTS sao quadrados; recortar um circulo com gl_PointCoord

out vec4 FragColor;

void main() {
    if (uRound) {
        vec2 c = gl_PointCoord * 2.0 - 1.0;  // [-1,1] dentro do ponto
        float r2 = dot(c, c);
        if (r2 > 1.0) discard;
        // contorno escuro para se distinguir sobre qualquer fundo
        FragColor = vec4(r2 > 0.55 ? vec3(0.05) : uColor, 1.0);
        return;
    }
    FragColor = vec4(uColor, 1.0);
}
