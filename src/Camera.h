/*
 * Camera - modos de camara.
 *
 * Orientacao guardada como dois angulos de Euler (yaw em torno de Y, pitch
 * para cima/baixo). Nao ha roll, por isso nao ha gimbal lock pratico desde que
 * o pitch fique em ]-90, 90[. A partir dos angulos calcula-se o vetor "front"
 * e a matriz de vista com glm::lookAt(pos, pos + front, up).
 *
 * Todos os modos escrevem no mesmo estado (pos_, yaw_, pitch_). Por isso, ao
 * trocar de modo (Tab), a nova camara comeca exatamente onde a outra estava,
 * sem saltos.
 *
 * Modos:
 *   Free        - camara livre (Fase 1): WASD + rato.
 *   FollowTrail - 1a pessoa no trilho (enunciado 3.1).
 *   ThirdPerson, TopDown - previstos (extras); ainda nao implementados.
 */
#pragma once

#include <glm/glm.hpp>

class Trail;

enum class CameraMode { Free, FollowTrail, ThirdPerson, TopDown };

class Camera {
public:
    Camera(const glm::vec3& position = glm::vec3(0.0f), float yawDeg = -90.0f, float pitchDeg = 0.0f);

    CameraMode mode() const { return mode_; }
    void setMode(CameraMode m);
    static const char* modeName(CameraMode m);

    // ---- Modo Free ----
    // Movimento WASD relativo a direcao em que se olha; up/down no eixo Y do mundo.
    // 'fast' multiplica a velocidade (Shift). dt em segundos => independente dos FPS.
    void move(float forward, float right, float up, float dt, bool fast);
    void rotate(float dxPixels, float dyPixels);  // rodar com o delta do rato

    // ---- Modo FollowTrail ----
    // Coloca a camara no trilho a distancia s (m de arco):
    //   pos    = P(s) + up * eyeHeight
    //   target = P(s + lookAhead)
    //   view   = lookAt(pos, target, up), com a direcao suavizada no tempo
    //            (ver .cpp) e o desvio da "cabeca" (rato).
    // mouseDelta: pixeis desde o ultimo frame; mouseIdle: segundos sem mexer o rato.
    void followTrail(const Trail& trail, float s, float dt, const glm::vec2& mouseDelta, double mouseIdle);
    void resetHead() { headYaw_ = headPitch_ = 0.0f; }

    // Virar a camara para um ponto (calcula yaw/pitch a partir da direcao).
    void lookAt(const glm::vec3& target);

    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;

    const glm::vec3& position() const { return pos_; }
    void setPosition(const glm::vec3& p) { pos_ = p; }
    glm::vec3 front() const { return front_; }

    // Free
    float speed = 150.0f;          // m/s (terreno tem ~10 km)
    float fastMultiplier = 6.0f;   // Shift
    float sensitivity = 0.1f;      // graus por pixel do rato
    float fovDeg = 60.0f;

    // FollowTrail
    float eyeHeight = 1.7f;        // m, olhos de um ciclista
    float lookAhead = 8.0f;        // m, delta s do alvo
    float targetHeight = 0.0f;     // m acima do trilho no alvo (0 = P(s+ds), enunciado)
    float lookSmoothTime = 0.25f;  // s, constante de tempo da suavizacao do olhar
    float headYawLimit = 90.0f;    // graus, olhar para os lados
    float headPitchLimit = 45.0f;  // graus, olhar para cima/baixo
    float headReturnDelay = 1.5f;  // s sem mexer o rato ate a cabeca voltar
    float headReturnTime = 0.35f;  // s, constante de tempo do regresso (exponencial)

    // near/far: dependem do modo (ver setMode e NOTAS.md, "near/far").
    float nearPlane = 1.0f;
    float farPlane = 20000.0f;

private:
    void updateVectors();

    CameraMode mode_ = CameraMode::Free;
    glm::vec3 pos_;
    float yaw_, pitch_;  // graus
    glm::vec3 front_{0, 0, -1}, right_{1, 0, 0};
    float headYaw_ = 0.0f, headPitch_ = 0.0f;  // desvio do olhar em FollowTrail (graus)
    glm::vec3 smoothDir_{0, 0, -1};            // direcao do olhar suavizada
    bool followInit_ = false;
    float lastS_ = 0.0f;
};
