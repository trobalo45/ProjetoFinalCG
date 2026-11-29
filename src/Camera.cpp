#include "Camera.h"

#include "Bike.h"
#include "Ride.h"
#include "Terrain.h"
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
        case CameraMode::Showcase: return "apresentacao";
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
    chaseInit_ = false;
    roll_ = 0.0f;
    currentFov_ = fovDeg;
    lensShift = 0.0f;
    poseOverride_ = false;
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
void Camera::followTrail(const Trail& trail, const Ride& ride, float dt, const glm::vec2& mouseDelta,
                         double mouseIdle, const Bike* bike) {
    const glm::vec3 up(0, 1, 0);
    const float s = ride.s;
    // Em pausa (ou no fim) o bobbing tem de se extinguir: velocidade 0.
    const float speed = ride.paused || ride.finished ? 0.0f : ride.speed;
    // s "saltou" (inicio, Backspace, loop, --follow, Tab): sem suavizacao neste frame.
    const bool jumped = !followInit_ || std::fabs(s - lastS_) > 5.0f || dt > 0.5f;

    // Posicao: o trilho ASSENTE (altura exata dos triangulos) + altura dos olhos.
    // E a formula do enunciado, pos = P(t) + up*h, com t = tFromDistance(s).
    // Com desvio lateral d (extra 3): P(s) + B*d, e a altura vem do terreno no
    // ponto DESVIADO (numa encosta lateral, a camara sobe/desce com o chao).
    pos_ = trail.pointAt(s, ride.lateral) + up * eyeHeight;
    // Com a bicicleta (Fase 5): olhos do ciclista, presos a bicicleta (que ja
    // esta em P(s) com o desvio d, o pitch e a inclinacao). Mais estreito do que
    // o enunciado (a 1.7 m por cima de P(s)), mas e o que se ve de cima dela.
    if (bike) pos_ = bike->eyeWorld();
    // A vista inclina so uma FRACAO da bicicleta: inclinar 100% (ate 35 graus)
    // enjoa; 50% ainda da a sensacao de curva.
    roll_ = bike ? leanFollow * bike->lean() : 0.0f;
    currentFov_ = bike ? bikeFov : fovDeg;

    // Alvo: P(s + ds), como no enunciado. Prolongado em linha reta depois do
    // fim (pointAtExtended): perto do fim o alvo continua 8 m a frente em vez de
    // "colar" ao ultimo ponto (a camara olharia cada vez mais para baixo).
    // Com desvio, o alvo e desviado pelo d PREVISTO daqui a ds metros
    // (d + ds * vd/v): olha-se para onde se vai, e a vista vira ao desviar.
    float aheadLat = ride.lateral;
    if (std::fabs(ride.speed) > 0.5f)
        aheadLat += std::clamp(ride.latVel / std::fabs(ride.speed), -0.3f, 0.3f) * lookAhead;
    glm::vec3 target = trail.pointAtExtended(s + lookAhead, aheadLat) + up * targetHeight;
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
    // Na bicicleta, o ciclista olha um pouco mais para baixo (o pneu da frente
    // fica no fundo da imagem, por baixo da coroa da suspensao).
    if (bike) basePitch -= bikeLookDown;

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
    // Fase: a da pedalada (Ride::cadencePhase), que avanca com a distancia
    // percorrida, nao com o tempo. A 20 km/h: 5.56 / 2.1 = 2.6 Hz vertical,
    // 1.3 Hz lateral; a 40 km/h o dobro. Parado, a fase congela.
    const float bobPhase = ride.cadencePhase;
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
    pos_ += up * (bobAmplitude * bobGain_ * std::sin(bobPhase))
          + side * (bobSideAmplitude * bobGain_ * std::sin(0.5f * bobPhase));
}

// ------------------------------------------------------------------ ThirdPerson
void Camera::followBike(const Bike& bike, const Terrain& terrain, float dt, const glm::vec2& mouseDelta,
                        double mouseIdle) {
    const glm::vec3 up(0, 1, 0);
    roll_ = 0.0f;
    currentFov_ = fovDeg;
    // Alvo: centro da bicicleta, um pouco a frente (ve-se para onde vai).
    glm::vec3 center = bike.toWorld(glm::vec3(0.6f, 0.8f, 0.0f));
    glm::vec3 fwd = bike.forward();
    glm::vec3 fwdH = glm::length(glm::vec2(fwd.x, fwd.z)) > 1e-4f ? glm::normalize(glm::vec3(fwd.x, 0, fwd.z))
                                                                  : glm::vec3(1, 0, 0);
    // Orbita com o rato: mesmos desvios (e o mesmo regresso) da cabeca na 1a pessoa.
    headYaw_ = std::clamp(headYaw_ + mouseDelta.x * sensitivity, -180.0f, 180.0f);
    headPitch_ = std::clamp(headPitch_ - mouseDelta.y * sensitivity, -15.0f, 60.0f);
    if (mouseIdle > headReturnDelay) {
        float k = std::exp(-dt / headReturnTime);
        headYaw_ *= k;
        headPitch_ *= k;
    }
    // Posicao desejada em coordenadas esfericas a volta do centro:
    //   d = -fwdH rodado de yaw em torno de Y, elevado de (elevacao + pitch).
    float yaw = glm::radians(headYaw_), elev = glm::radians(std::clamp(chaseElevation + headPitch_, 2.0f, 80.0f));
    glm::vec3 back = -fwdH;
    glm::vec3 side = glm::cross(up, back);  // perpendicular horizontal
    glm::vec3 horiz = back * std::cos(yaw) + side * std::sin(yaw);
    glm::vec3 desired = center + (horiz * std::cos(elev) + up * std::sin(elev)) * chaseDistance;

    // Seguir com atraso (filtro de 1a ordem, independente dos FPS); "snap" ao
    // entrar no modo ou quando a bicicleta salta (Backspace, loop).
    if (!chaseInit_ || glm::length(desired - chasePos_) > 20.0f || dt > 0.5f) {
        chasePos_ = desired;
        chaseInit_ = true;
    } else {
        chasePos_ += (desired - chasePos_) * (1.0f - std::exp(-dt / chaseSmoothTime));
    }
    // Nunca dentro do terreno (numa encosta atras da bicicleta isso acontecia).
    float ground = terrain.heightAt(chasePos_.x, chasePos_.z) + 0.5f;
    if (chasePos_.y < ground) chasePos_.y = ground;

    pos_ = chasePos_;
    lookAt(center + fwdH * 1.0f);
}

// ------------------------------------------------------------------ Showcase
void Camera::showcase(const Bike& bike, const Terrain& terrain, float time) {
    const glm::vec3 up(0, 1, 0);
    roll_ = 0.0f;
    currentFov_ = showcaseFov;
    glm::vec3 center = bike.toWorld(glm::vec3(0.62f, 0.62f, 0.0f));  // meio do quadro
    glm::vec3 fwd = bike.forward();
    glm::vec3 fwdH = glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z));
    glm::vec3 right = glm::cross(fwdH, up);
    // Angulo a partir do lado (para a frente), a balancar devagar (seno): a
    // bicicleta mostra sempre o mesmo lado (o da livery escolhida).
    float a = glm::radians(showcaseAngle + showcaseSwing * std::sin(6.2831853f * time / showcasePeriod));
    glm::vec3 horiz = right * (showcaseSide * std::cos(a)) + fwdH * std::sin(a);
    // Camara baixa (2 graus): o fundo e o terreno distante e o ceu, nao o
    // chao. O lado direito (showcaseSide = +1) e o que o sol ilumina (vem de
    // sudoeste) e o da transmissao; os autocolantes da livery estao nos dois.
    float elev = glm::radians(2.0f);
    pos_ = center + (horiz * std::cos(elev) + up * std::sin(elev)) * showcaseDistance;
    float ground = terrain.heightAt(pos_.x, pos_.z) + 0.4f;
    if (pos_.y < ground) pos_.y = ground;
    lookAt(center);
}

// ------------------------------------------------------------------ TopDown
void Camera::topDown(const glm::vec3& center, float halfHeight) {
    orthoHalf_ = std::max(halfHeight, 1.0f);
    float h = orthoHalf_ / std::tan(glm::radians(0.5f * topDownFov));
    pos_ = center + glm::vec3(0.0f, h, 0.0f);
    front_ = glm::vec3(0, -1, 0);
    // Olhar na vertical: o "cima" do ecra e o norte (-Z); o lookAt nao pode
    // usar o Y do mundo (paralelo ao olhar). Fica: direita = +X (este).
    overrideUp_ = glm::vec3(0, 0, -1);
    poseOverride_ = true;
    right_ = glm::vec3(1, 0, 0);
    pitch_ = -89.9f;
    yaw_ = -90.0f;
    roll_ = 0.0f;
    currentFov_ = topDownFov;  // so para pose()/transicao: a projecao e ortografica
    orthoNear_ = 1.0f;
    orthoFar_ = h + 3000.0f;   // chega ao fundo dos vales (o terreno tem < 1 km de desnivel)
}

// ------------------------------------------------------------------ pose
// Base da camara no mundo, igual a que o glm::lookAt constroi:
//   f = front, s = normalize(f x up'), u = s x f
// A camara olha para -Z e tem +Y para cima, por isso a rotacao camara -> mundo
// tem as colunas (s, u, -f); quat_cast converte essa matriz num quaterniao.
CameraPose Camera::pose(float) const {
    glm::vec3 upParam = poseOverride_ ? overrideUp_ : glm::vec3(0, 1, 0);
    if (!poseOverride_ && roll_ != 0.0f) upParam = upParam * std::cos(roll_) - right_ * std::sin(roll_);
    glm::vec3 f = glm::normalize(front_);
    glm::vec3 s = glm::normalize(glm::cross(f, upParam));
    glm::vec3 u = glm::cross(s, f);
    CameraPose p;
    p.pos = pos_;
    p.rot = glm::normalize(glm::quat_cast(glm::mat3(s, u, -f)));
    p.fov = mode_ == CameraMode::Free ? fovDeg : currentFov_;
    p.lensShift = lensShift;
    return p;
}

void Camera::setPose(const CameraPose& p) {
    pos_ = p.pos;
    front_ = glm::normalize(p.rot * glm::vec3(0, 0, -1));
    overrideUp_ = glm::normalize(p.rot * glm::vec3(0, 1, 0));
    // yaw/pitch coerentes com a direcao (para quem continuar a partir daqui).
    pitch_ = glm::degrees(std::asin(std::clamp(front_.y, -1.0f, 1.0f)));
    yaw_ = glm::degrees(std::atan2(front_.z, front_.x));
    glm::vec3 r = glm::cross(front_, glm::vec3(0, 1, 0));
    right_ = glm::length(r) > 1e-6f ? glm::normalize(r) : glm::vec3(1, 0, 0);
    roll_ = 0.0f;
    currentFov_ = p.fov;
    lensShift = p.lensShift;
    poseOverride_ = true;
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
// Com roll (1a pessoa na bicicleta inclinada): o "cima" passado ao lookAt e
// rodado de roll_ em torno de front (formula de Rodrigues, com k = front e
// up . front ignorado, porque o lookAt so usa a parte perpendicular).
glm::mat4 Camera::view() const {
    glm::vec3 up(0, 1, 0);
    if (poseOverride_) up = overrideUp_;
    else if (roll_ != 0.0f) up = up * std::cos(roll_) - right_ * std::sin(roll_);
    return glm::lookAt(pos_, pos_ + front_, up);
}

glm::mat4 Camera::projection(float aspect) const {
    float fov = mode_ == CameraMode::Free ? fovDeg : currentFov_;
    glm::mat4 p = glm::perspective(glm::radians(fov), aspect, nearPlane, farPlane);
    // Ortografica: x, y no ecra proporcionais a x, z no mundo (sem perspetiva):
    // e um mapa, as distancias leem-se a mesma escala em todo o lado.
    if (mode_ == CameraMode::TopDown)
        p = glm::ortho(-orthoHalf_ * aspect, orthoHalf_ * aspect, -orthoHalf_, orthoHalf_, orthoNear_, orthoFar_);
    if (lensShift != 0.0f) p = glm::translate(glm::mat4(1.0f), glm::vec3(lensShift, 0.0f, 0.0f)) * p;
    return p;
}
