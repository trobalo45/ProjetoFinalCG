/*
 * Ride - o "ciclista": onde esta no trilho (s, em metros de comprimento de
 * arco) e a que velocidade anda.
 *
 * Separado da Camera de proposito: a Camera so decide COMO se ve (posicao,
 * orientacao, projecao); o Ride decide ONDE se esta e como se move. Assim a
 * futura camara de 3a pessoa ou a vista de cima usam o mesmo Ride.
 *
 * Dois modos:
 *   Auto   - simulacao: velocidade constante (20 km/h por omissao, +/- ajusta).
 *   Manual - W acelera, S trava e, parado, faz marcha-atras lenta. Atrito de
 *            rolamento + resistencia do ar fazem a bicicleta abrandar sozinha.
 * Tudo multiplicado por dt (s) -> o comportamento nao depende dos FPS.
 *
 * Desvio lateral (Fase 4, extra 3): 'lateral' = d, metros para a direita do
 * eixo do trilho (ao longo de B = normalize(T x up)). Em Manual, A/D dao uma
 * velocidade lateral alvo e latVel segue-a com inercia. Colisao com a borda
 * por verificacao de distancia: |d| > meia largura -> d limitado, -30% de
 * velocidade e um ressalto para dentro. Em Auto, d volta suavemente a 0 (eixo).
 */
#pragma once

class Ride {
public:
    enum class Drive { Auto, Manual };

    // throttle/brake: teclas W/S; steer: -1 (A) .. +1 (D). So contam em Manual.
    // halfWidth: meia largura do trilho (limite das colisoes).
    void update(float dt, bool throttle, bool brake, float steer, float trailLength, float halfWidth);
    void restart();
    void toggleDrive();
    void changeAutoSpeed(float deltaKmh);
    // Arranque suave (Fase 6, fim da transicao): no modo automatico a
    // velocidade sobe de 0 ate autoSpeedKmh em 'seconds' (smoothstep).
    void startRamp(float seconds);

    float s = 0.0f;        // distancia ao longo do trilho (m de arco da spline)
    // Acumulador em DOUBLE de s (Fase 8). Um float a 7 km tem passos de ~0.5 mm
    // e cada s += v*dt (3.9 cm a 144 FPS) era arredondado: o erro somava ~0.2%.
    // Integra-se em double e s (float, o que a spline e o terreno recebem) e so
    // a conversao. Quem escreve s diretamente (Backspace, --follow, ...) e
    // detetado no update (s != float(sExact)) e o acumulador acompanha.
    double sExact = 0.0;
    float speed = 0.0f;    // m/s (negativa = marcha-atras); em Auto e a velocidade efetiva
    Drive drive = Drive::Auto;
    bool paused = false;
    bool loop = false;     // no fim: true -> volta ao inicio, false -> para
    bool finished = false;

    // Fase da pedalada (Fase 5): avanca com a DISTANCIA percorrida, 2*pi a
    // cada strideLength metros; em [0, 4*pi) = uma volta dos pedais. Partilhada
    // pelo camera bobbing (y ~ sin(fase), 2x por volta) e pelo pedaleiro da
    // bicicleta (angulo = fase / 2), para condizerem.
    float cadencePhase = 0.0f;
    float strideLength = 2.1f;   // m por meia volta dos pedais (4.2 m por volta: 79 rpm a 20 km/h)

    float lateral = 0.0f;    // d: m para a direita do eixo (negativo = esquerda)
    float latVel = 0.0f;     // m/s
    bool collided = false;   // houve colisao NESTE update (evento)
    int collisions = 0;      // total desde o inicio
    float recover = 0.0f;    // s que faltam ate A/D voltarem a contar

    float autoSpeedKmh = 20.0f;
    float rampTime = 0.0f, rampDuration = 0.0f;  // arranque suave (0 = sem rampa)

    // Parametros do modo manual (ordens de grandeza de uma BTT, sem declive ainda)
    float accel = 1.5f;          // m/s^2 a pedalar
    float brakeDecel = 4.0f;     // m/s^2 a travar
    float reverseAccel = 0.8f;   // m/s^2 em marcha-atras
    float maxSpeed = 15.0f;      // m/s (54 km/h)
    float maxReverse = 1.5f;     // m/s (~5 km/h, "a empurrar a bicicleta")
    float rollFriction = 0.15f;  // m/s^2, atrito de rolamento (constante)
    float airDrag = 0.004f;      // 1/m, resistencia do ar: desacel. = k * v^2

    // Desvio lateral e colisoes
    float steerRate = 0.3f;        // vel. lateral max = 0.3 * |v| (desvio de ~17 graus)
    float maxLatSpeed = 1.5f;      // m/s
    float latTau = 0.25f;          // s, inercia (constante de tempo da vel. lateral)
    float autoReturnTau = 0.5f;    // s, Auto: regresso ao eixo
    float collisionSpeedLoss = 0.3f;  // fracao da velocidade perdida ao bater
    float bounceSpeed = 0.6f;      // m/s para dentro, depois de bater
    float recoverTime = 0.35f;     // s depois de bater em que A/D nao contam (recuperar o equilibrio)
};
