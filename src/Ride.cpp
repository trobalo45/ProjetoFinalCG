#include "Ride.h"

#include <algorithm>
#include <cmath>

void Ride::update(float dt, bool throttle, bool brake, float steer, float L, float halfWidth) {
    collided = false;
    if (float(sExact) != s) sExact = s;  // s foi escrito de fora: sincronizar
    if (paused || L <= 0.0f) return;

    if (drive == Drive::Auto) {
        // Simulacao: velocidade constante. Como s e comprimento de arco, ds = v*dt
        // da mesmo velocidade uniforme no ecra (ver Spline::tFromDistance).
        speed = finished ? 0.0f : autoSpeedKmh / 3.6f;
        // Arranque: fator smoothstep(0..1) -> aceleracao nula no inicio e no fim
        // (sem "esticao"); depois da rampa a velocidade e a normal.
        if (rampTime < rampDuration) {
            rampTime += dt;
            float x = std::min(rampTime / rampDuration, 1.0f);
            speed *= x * x * (3.0f - 2.0f * x);
        }
    } else {
        if (throttle) speed += accel * dt;
        // Travar reduz a velocidade; a partir de parado, S faz marcha-atras.
        if (brake) speed -= (speed > 0.0f ? brakeDecel : reverseAccel) * dt;
        // Atrito: sempre contra o movimento e nunca o suficiente para inverter o
        // sentido (se o atrito do frame for maior do que |v|, para).
        float f = (rollFriction + airDrag * speed * speed) * dt;
        speed = std::fabs(speed) <= f ? 0.0f : speed - std::copysign(f, speed);
        speed = std::clamp(speed, -maxReverse, maxSpeed);
    }

    // ---- Desvio lateral ----
    if (drive == Drive::Auto) {
        // O piloto automatico segue o eixo (d = 0). Volta suavemente, para nao
        // haver um salto lateral ao passar de manual para auto.
        latVel = 0.0f;
        lateral *= std::exp(-dt / autoReturnTau);
    } else {
        // A velocidade lateral possivel cresce com a velocidade (parado nao se
        // anda de lado); latVel segue o alvo com inercia (filtro exponencial).
        // Depois de bater, durante recoverTime o ciclista nao controla (o
        // ressalto leva-o para dentro); sem isto, com D mantido, batia a cada 0.15 s.
        recover = std::max(0.0f, recover - dt);
        if (recover > 0.0f) steer = 0.0f;
        float target = std::clamp(steer, -1.0f, 1.0f) * std::min(steerRate * std::fabs(speed), maxLatSpeed);
        // Integracao EXATA do filtro de 1a ordem (v -> alvo com constante tau):
        //   v(dt) = alvo + (v0 - alvo) e^(-dt/tau)
        //   d(dt) = d0 + alvo dt + (v0 - alvo) tau (1 - e^(-dt/tau))
        // Com Euler (d += v dt) o desvio dependia ~4% dos FPS (30 vs 144).
        float e = std::exp(-dt / latTau);
        lateral += target * dt + (latVel - target) * latTau * (1.0f - e);
        latVel = target + (latVel - target) * e;
        // Colisao por verificacao de distancia: |d| e a distancia ao eixo
        // (d e medido ao longo da normal horizontal ao eixo; ver NOTAS.md).
        if (std::fabs(lateral) > halfWidth) {
            float side = std::copysign(1.0f, lateral);
            lateral = side * halfWidth;           // nao sai do trilho
            latVel = -side * bounceSpeed;         // ressalto para dentro
            speed *= 1.0f - collisionSpeedLoss;   // perde 30% da velocidade
            recover = recoverTime;
            collided = true;
            ++collisions;
        }
    }

    sExact += double(speed) * double(dt);
    // |v| dt: tambem roda em marcha-atras (fase nunca recua -> sem saltos).
    cadencePhase = std::fmod(cadencePhase + 6.28318531f * std::fabs(speed) * dt / strideLength, 2.0f * 6.28318531f);  // [0, 4pi)

    if (sExact >= L) {
        if (loop) {
            sExact = std::fmod(sExact, double(L));  // volta ao inicio, mantendo o "excesso"
        } else {
            sExact = L;
            finished = true;
            speed = 0.0f;
        }
    } else if (sExact < 0.0) {  // marcha-atras ate ao inicio: para
        sExact = 0.0;
        speed = 0.0f;
    } else {
        finished = false;  // ex.: depois de chegar ao fim, marcha-atras em manual
    }
    s = float(sExact);
}

void Ride::restart() {
    s = 0.0f;
    finished = false;
    lateral = latVel = recover = 0.0f;
    if (drive == Drive::Manual) speed = 0.0f;
}

void Ride::toggleDrive() {
    // Passar para manual mantem a velocidade atual (sem travagem brusca).
    drive = drive == Drive::Auto ? Drive::Manual : Drive::Auto;
}

void Ride::startRamp(float seconds) {
    rampTime = 0.0f;
    rampDuration = std::max(seconds, 0.0f);
}

void Ride::changeAutoSpeed(float dKmh) { autoSpeedKmh = std::clamp(autoSpeedKmh + dKmh, 0.0f, 60.0f); }
