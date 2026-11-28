#include "Camera.h"

#include "Ride.h"
#include "Trail.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

Camera::Camera(const glm::vec3& position, float yawDeg, float pitchDeg)
    : pos_(position), yaw_(yawDeg), pitch_(pitchDeg) {
    updateVectors();
}

const char* Camera::modeName(CameraMode m) {
    switch (m) {
        case CameraMode::Free: return "livre";
        case CameraMode::FollowTrail: return "trilho (1a pessoa)";
        case CameraMode::ThirdPerson: return "3a pessoa";
        case CameraMode::TopDown: return "vista de cima";
    }
    return "?";
}

void Camera::setMode(CameraMode m) {
    mode_ = m;
    // Rente ao chao (olhos a 1.7 m) o near tem de ser pequeno, senao o chao
    // mesmo a frente e cortado. A camara livre anda normalmente a centenas de
    // metros de altura: near maior = mais precisao de depth ao longe. O far
    // nao muda: com o nevoeiro, a 20 km ja nao se ve nada.
    nearPlane = (m == CameraMode::Free) ? 1.0f : 0.1f;
    followInit_ = false;  // ao entrar no trilho, a direcao comeca sem suavizacao
}

// ------------------------------------------------------------------ Free
void Camera::move(float forward, float right, float up, float dt, bool fast) {
    float v = speed * (fast ? fastMultiplier : 1.0f) * dt;
    pos_ += front_ * (forward * v);
    pos_ += right_ * (right * v);
    pos_ += glm::vec3(0, 1, 0) * (up * v);
}

void Camera::rotate(float dx, float dy) {
    yaw_ += dx * sensitivity;
    pitch_ -= dy * sensitivity;  // no ecra o y cresce para baixo
    // Limitar o pitch: a 90 graus front fica paralelo ao "up" e o lookAt degenera.
    pitch_ = std::clamp(pitch_, -89.0f, 89.0f);
    updateVectors();
}

// ------------------------------------------------------------------ FollowTrail
// Ponto do trilho a distancia x (desviado 'lateral' m para a direita),
// prolongado em linha reta depois do fim: assim, perto do fim, o alvo continua
// 8 m a frente em vez de "colar" ao ultimo ponto (o que faria a camara olhar
// cada vez mais para baixo).
static glm::vec3 trailPointExtended(const Trail& trail, float x, float lateral) {
    float L = trail.length();
    if (x <= L) return trail.pointAt(std::max(x, 0.0f), lateral);
    return trail.pointAt(L, lateral) + trail.tangentAt(L) * (x - L);
}

void Camera::followTrail(const Trail& trail, const Ride& ride, float dt, const glm::vec2& mouseDelta,
                         double mouseIdle) {
    const glm::vec3 up(0, 1, 0);
    const float s = ride.s;
    // Em pausa (ou no fim) o bobbing tem de se extinguir: velocidade 0.
    const float speed = ride.paused || ride.finished ? 0.0f : ride.speed;
    // s "saltou" (inicio, Backspace, loop, --follow, Tab): sem suavizacao nem bobbing neste frame.
    const bool jumped = !followInit_ || std::fabs(s - lastS_) > 5.0f || dt > 0.5f;
    const float ds = jumped ? 0.0f : s - lastS_;

    // Posicao: o trilho ASSENTE (altura exata dos triangulos) + altura dos olhos.
    // E a formula do enunciado, pos = P(t) + up*h, com t = tFromDistance(s).
    // Com desvio lateral d (extra 3): P(s) + B*d, e a altura vem do terreno no
    // ponto DESVIADO (numa encosta lateral, a camara sobe/desce com o chao).
    pos_ = trail.pointAt(s, ride.lateral) + up * eyeHeight;

    // Alvo: P(s + ds), como no enunciado (prolongado em reta depois do fim).
    // Com desvio, o alvo e desviado pelo d PREVISTO daqui a ds metros
    // (d + ds * vd/v): olha-se para onde se vai, e a vista vira ao desviar.
    float aheadLat = ride.lateral;
    if (std::fabs(ride.speed) > 0.5f)
        aheadLat += std::clamp(ride.latVel / std::fabs(ride.speed), -0.3f, 0.3f) * lookAhead;
    glm::vec3 target = trailPointExtended(trail, s + lookAhead, aheadLat) + up * targetHeight;
    // targetHeight = 0: alvo no chao (olhar ~12 graus para baixo, para o trilho
    // a 8 m). Com targetHeight = eyeHeight o olhar seria paralelo ao chao.
    glm::vec3 rawDir = glm::normalize(target - pos_);

    // Suavizacao: o trilho assente e linear por triangulos (celulas de 10 m).
    // Ao passar uma aresta, a inclinacao muda de repente e a velocidade angular
    // do olhar da um "salto" (sente-se como tremer). Media exponencial da
    // direcao, dependente de dt:
    //   dir <- normalize( mix(dir, rawDir, 1 - exp(-dt / tau)) )
    // 1 - exp(-dt/tau) e o peso exato de um filtro de 1a ordem com constante de
    // tempo tau: o resultado e o mesmo a 30 ou a 144 FPS (um peso fixo por
    // frame, ex. 0.1, suavizaria o dobro a 120 FPS). Medido (NOTAS.md): o pico
    // de aceleracao angular cai de ~500 para ~40 graus/s^2. Uma media ESPACIAL
    // do alvo (varios pontos a frente) quase nao ajudava, porque os saltos vem
    // sobretudo da POSICAO da camara a passar as arestas, nao do alvo.
    // "Snap" (sem suavizar) quando s salta: inicio, Backspace, loop, --follow, Tab.
    if (jumped) {
        smoothDir_ = rawDir;
        followInit_ = true;
    } else {
        float a = 1.0f - std::exp(-dt / lookSmoothTime);
        smoothDir_ = glm::normalize(glm::mix(smoothDir_, rawDir, a));
    }
    lastS_ = s;
    const glm::vec3& d = smoothDir_;
    float baseYaw = glm::degrees(std::atan2(d.z, d.x));
    float basePitch = glm::degrees(std::asin(std::clamp(d.y, -1.0f, 1.0f)));

    // "Cabeca": o rato desvia o olhar RELATIVAMENTE a direcao do trilho, com
    // limites. Sem mexer o rato durante headReturnDelay s, volta ao centro com
    // decaimento exponencial: offset *= exp(-dt/tau). Usar exp(-dt/tau) (e nao
    // offset *= 0.9 por frame) faz o regresso demorar o mesmo a 30 ou a 120 FPS.
    headYaw_ = std::clamp(headYaw_ + mouseDelta.x * sensitivity, -headYawLimit, headYawLimit);
    headPitch_ = std::clamp(headPitch_ - mouseDelta.y * sensitivity, -headPitchLimit, headPitchLimit);
    if (mouseIdle > headReturnDelay) {
        float k = std::exp(-dt / headReturnTime);
        headYaw_ *= k;
        headPitch_ *= k;
    }

    yaw_ = baseYaw + headYaw_;
    pitch_ = std::clamp(basePitch + headPitch_, -89.0f, 89.0f);
    updateVectors();

    // ---- Camera bobbing ----
    // Fase: avanca com a distancia percorrida (|ds|, tambem em marcha-atras),
    // nao com o tempo. A 20 km/h: 5.56 / 2.1 = 2.6 Hz vertical, 1.3 Hz lateral;
    // a 40 km/h o dobro. Parado, a fase congela.
    const float twoPi = 6.28318531f;
    bobPhase_ = std::fmod(bobPhase_ + twoPi * std::fabs(ds) / bobStride, 2.0f * twoPi);
    // Amplitude: g segue o alvo (|v| / bobFullSpeed, ou 0 em pausa/desligado)
    // com o mesmo filtro exponencial do olhar -> sem saltos ao parar, ao
    // arrancar ou ao carregar em B, e independente dos FPS.
    float gTarget = bobEnabled ? std::clamp(std::fabs(speed) / bobFullSpeed, 0.0f, 1.0f) : 0.0f;
    bobGain_ += (gTarget - bobGain_) * (1.0f - std::exp(-dt / bobFadeTime));
    // Lado: perpendicular HORIZONTAL a direcao suavizada (nao a do rato, para
    // olhar para o lado nao mudar o eixo do balanco).
    glm::vec3 side = glm::cross(glm::vec3(smoothDir_.x, 0.0f, smoothDir_.z), up);
    side = glm::dot(side, side) > 1e-8f ? glm::normalize(side) : glm::vec3(1, 0, 0);
    // So a POSICAO muda: a direcao (front_) ja foi calculada a partir da posicao
    // sem bobbing, por isso o olhar suavizado e exatamente o mesmo da Fase 3 e o
    // tremor resolvido la nao volta. A view = lookAt(pos, pos + front) e uma translacao pura.
    pos_ += up * (bobAmplitude * bobGain_ * std::sin(bobPhase_))
          + side * (bobSideAmplitude * bobGain_ * std::sin(0.5f * bobPhase_));
}

// ------------------------------------------------------------------ comum
// Inverso de updateVectors(): direcao -> angulos. pitch = asin(d.y), yaw = atan2(d.z, d.x).
void Camera::lookAt(const glm::vec3& target) {
    glm::vec3 d = target - pos_;
    if (glm::length(d) < 1e-6f) return;
    d = glm::normalize(d);
    pitch_ = std::clamp(glm::degrees(std::asin(d.y)), -89.0f, 89.0f);
    yaw_ = glm::degrees(std::atan2(d.z, d.x));
    updateVectors();
}

// Coordenadas esfericas -> vetor direcao. yaw = -90 olha para -Z (convencao OpenGL).
void Camera::updateVectors() {
    float y = glm::radians(yaw_), p = glm::radians(pitch_);
    front_ = glm::normalize(glm::vec3(std::cos(y) * std::cos(p), std::sin(p), std::sin(y) * std::cos(p)));
    right_ = glm::normalize(glm::cross(front_, glm::vec3(0, 1, 0)));
}

// view = lookAt(pos, target, up) com target = pos + front. Em FollowTrail, sem
// desvio da cabeca, front = normalize(alvo - pos), ou seja, exatamente o lookAt do enunciado.
glm::mat4 Camera::view() const { return glm::lookAt(pos_, pos_ + front_, glm::vec3(0, 1, 0)); }

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(fovDeg), aspect, nearPlane, farPlane);
}
