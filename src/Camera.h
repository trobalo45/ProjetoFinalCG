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
 *   FollowTrail - 1a pessoa no trilho (enunciado 3.1). Com a bicicleta
 *                 visivel (Fase 5), os olhos ficam por cima do guiador e a
 *                 vista inclina com uma fracao da inclinacao da bicicleta.
 *   ThirdPerson - 3a pessoa (Fase 5): atras e acima da bicicleta, suavizada.
 *   TopDown     - vista de cima, na vertical, com projecao ORTOGRAFICA (Fase 6:
 *                 fundo do menu de pausa; base do minimapa). E a mesma cena
 *                 com outra matriz view (de cima, norte para cima) e projection.
 *   Showcase    - apresentacao da bicicleta no menu inicial (Fase 6): de lado
 *                 e ligeiramente a frente, a balancar devagar, com o
 *                 enquadramento desviado (lens shift) para a direita.
 */
#pragma once

#include "CameraTransition.h"  // CameraPose

#include <glm/glm.hpp>

class Trail;
class Ride;
class Bike;
class Terrain;

enum class CameraMode { Free, FollowTrail, ThirdPerson, TopDown, Showcase };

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
    // ride: s, velocidade (amplitude do bobbing; 0 em pausa/fim) e desvio
    // lateral d (a camara fica em P(s) + B*d, com a altura do terreno nesse ponto).
    // bike (opcional, Fase 5): se nao for nulo, a posicao vem dos olhos do
    // ciclista na bicicleta (Bike::eyeWorld) em vez de P(s) + up*eyeHeight.
    void followTrail(const Trail& trail, const Ride& ride, float dt, const glm::vec2& mouseDelta,
                     double mouseIdle, const Bike* bike = nullptr);

    // ---- Modo ThirdPerson (Fase 5) ----
    // Camara atras e acima da bicicleta, a olhar para ela. A posicao segue a
    // posicao desejada com um filtro exponencial (tau = chaseSmoothTime), por
    // isso nao treme nem "salta" com a bicicleta. O rato orbita a camara (volta
    // ao sitio sozinha, como a cabeca na 1a pessoa).
    void followBike(const Bike& bike, const Terrain& terrain, float dt, const glm::vec2& mouseDelta,
                    double mouseIdle);
    void resetHead() { headYaw_ = headPitch_ = 0.0f; }

    // Virar a camara para um ponto (calcula yaw/pitch a partir da direcao).
    void lookAt(const glm::vec3& target);

    // ---- Modo Showcase (menu inicial, Fase 6) ----
    // time: segundos no menu (o angulo balanca devagar a volta do lado da bicicleta).
    void showcase(const Bike& bike, const Terrain& terrain, float time);
    // Desvio do enquadramento em NDC (+ = o centro da imagem vai para a direita):
    //   P' = T(lensShift, 0, 0) * P   (translacao no clip space: x_ndc' = x_ndc + shift)
    // Mantem a perspetiva (as linhas verticais continuam verticais), ao contrario
    // de rodar a camara, que veria a bicicleta "de esguelha".
    float lensShift = 0.0f;
    float showcaseFov = 32.0f;       // graus: tele, como uma fotografia de produto
    float showcaseDistance = 4.2f;   // m ao centro da bicicleta
    float showcaseAngle = 28.0f;     // graus a partir do lado, para a frente
    float showcaseSwing = 14.0f;     // graus de balanco
    float showcasePeriod = 40.0f;    // s por balanco completo
    float showcaseSide = 1.0f;       // +1 = lado direito (transmissao), -1 = esquerdo

    // ---- Modo TopDown (pausa, Fase 6) ----
    // Centrado em 'center', a ver halfHeight metros para cima e para baixo do
    // centro (a largura vem do aspect). A camara fica na altura em que uma
    // perspetiva de topDownFov graus veria a mesma area ao nivel do chao: assim
    // a transicao "Recomecar" (que interpola uma perspetiva) parte da mesma imagem.
    void topDown(const glm::vec3& center, float halfHeight);
    float orthoHalfHeight() const { return orthoHalf_; }
    float topDownFov = 30.0f;

    // ---- Pose (transicao, Fase 6) ----
    // pose(): posicao + orientacao (quaterniao camara -> mundo) + fov + lens shift.
    // setPose(): impoe uma pose (a view passa a usar o "cima" do quaterniao,
    // incluindo roll); fica ate ao proximo setMode.
    CameraPose pose(float aspectUnused = 0.0f) const;
    void setPose(const CameraPose& p);

    // view = lookAt(pos, pos + front, up'), com up' = up rodado de roll_ em torno de front.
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

    // Camera bobbing (Fase 4, extra 2): so na camara do trilho. Mexe so na
    // POSICAO (depois de calculada a direcao), nunca no olhar suavizado.
    //   y   += A * g * sin(phi)          (2 vezes por pedalada: cada perna)
    //   lado = A_l * g * sin(phi / 2)    (1 vez por pedalada: balanco do corpo)
    // phi = Ride::cadencePhase: avanca com a DISTANCIA (2*pi a cada
    // Ride::strideLength metros), por isso a frequencia acompanha a velocidade
    // (e o pedaleiro da bicicleta roda com a mesma fase); g -> 0 quando para.
    bool bobEnabled = true;
    float bobAmplitude = 0.025f;     // m (vertical)
    float bobSideAmplitude = 0.012f; // m (lateral)
    float bobFullSpeed = 3.0f;       // m/s a partir dos quais a amplitude e total
    float bobFadeTime = 0.3f;        // s, constante de tempo de g (exponencial)
    float bobGain() const { return bobGain_; }

    // Bicicleta (Fase 5)
    float leanFollow = 0.5f;       // fracao da inclinacao da bicicleta aplicada a vista (1a pessoa)
    float bikeFov = 70.0f;         // graus, 1a pessoa com bicicleta: ve-se o guiador e a roda
    float bikeLookDown = 5.0f;     // graus extra a olhar para baixo (ve-se o pneu da frente)
    float chaseDistance = 4.0f;    // m, 3a pessoa: distancia ao centro da bicicleta
    float chaseElevation = 18.0f;  // graus acima da horizontal
    float chaseSmoothTime = 0.3f;  // s
    float rollDeg() const { return glm::degrees(roll_); }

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
    float bobGain_ = 0.0f;   // 0..1
    float roll_ = 0.0f;      // rad, inclinacao da vista (+ = cabeca para a esquerda)
    float currentFov_ = 60.0f;
    glm::vec3 chasePos_{0.0f};
    bool chaseInit_ = false;
    float orthoHalf_ = 1000.0f;      // TopDown: meia altura da janela ortografica (m)
    float orthoNear_ = 1.0f, orthoFar_ = 10000.0f;
    bool poseOverride_ = false;      // setPose: usar overrideUp_ na view
    glm::vec3 overrideUp_{0, 1, 0};
};
