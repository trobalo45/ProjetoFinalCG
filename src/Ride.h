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
 */
#pragma once

class Ride {
public:
    enum class Drive { Auto, Manual };

    // throttle/brake: teclas W/S (so contam em Manual).
    void update(float dt, bool throttle, bool brake, float trailLength);
    void restart();
    void toggleDrive();
    void changeAutoSpeed(float deltaKmh);

    float s = 0.0f;        // distancia ao longo do trilho (m de arco da spline)
    float speed = 0.0f;    // m/s (negativa = marcha-atras); em Auto e a velocidade efetiva
    Drive drive = Drive::Auto;
    bool paused = false;
    bool loop = false;     // no fim: true -> volta ao inicio, false -> para
    bool finished = false;

    float autoSpeedKmh = 20.0f;

    // Parametros do modo manual (ordens de grandeza de uma BTT, sem declive ainda)
    float accel = 1.5f;          // m/s^2 a pedalar
    float brakeDecel = 4.0f;     // m/s^2 a travar
    float reverseAccel = 0.8f;   // m/s^2 em marcha-atras
    float maxSpeed = 15.0f;      // m/s (54 km/h)
    float maxReverse = 1.5f;     // m/s (~5 km/h, "a empurrar a bicicleta")
    float rollFriction = 0.15f;  // m/s^2, atrito de rolamento (constante)
    float airDrag = 0.004f;      // 1/m, resistencia do ar: desacel. = k * v^2
};
