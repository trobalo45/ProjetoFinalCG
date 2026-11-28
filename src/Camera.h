/*
 * Camera - por agora so a camara livre ("fly camera").
 *
 * Orientacao guardada como dois angulos de Euler (yaw em torno de Y, pitch
 * para cima/baixo). Nao ha roll, por isso nao ha gimbal lock pratico desde que
 * o pitch fique em ]-90, 90[. A partir dos angulos calcula-se o vetor "front"
 * e a matriz de vista com glm::lookAt.
 *
 * Na fase seguinte vai haver um segundo modo que segue o trilho.
 */
#pragma once

#include <glm/glm.hpp>

class Camera {
public:
    Camera(const glm::vec3& position = glm::vec3(0.0f), float yawDeg = -90.0f, float pitchDeg = 0.0f);

    // Movimento WASD relativo a direcao em que se olha; up/down no eixo Y do mundo.
    // 'fast' multiplica a velocidade (Shift). dt em segundos => velocidade
    // independente dos FPS.
    void move(float forward, float right, float up, float dt, bool fast);

    // Rodar com o delta do rato (em pixeis).
    void rotate(float dxPixels, float dyPixels);

    // Virar a camara para um ponto (calcula yaw/pitch a partir da direcao).
    void lookAt(const glm::vec3& target);

    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;

    const glm::vec3& position() const { return pos_; }
    void setPosition(const glm::vec3& p) { pos_ = p; }
    glm::vec3 front() const { return front_; }

    float speed = 150.0f;          // m/s (terreno tem ~10 km)
    float fastMultiplier = 6.0f;   // Shift
    float sensitivity = 0.1f;      // graus por pixel do rato
    float fovDeg = 60.0f;
    float nearPlane = 1.0f;        // near/far escolhidos para a escala do terreno:
    float farPlane = 40000.0f;     // ver o mapa todo sem perder precisao de depth perto

private:
    void updateVectors();

    glm::vec3 pos_;
    float yaw_, pitch_;  // graus
    glm::vec3 front_{0, 0, -1}, right_{1, 0, 0};
};
