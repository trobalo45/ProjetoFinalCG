#include "Ride.h"

#include <algorithm>
#include <cmath>

void Ride::update(float dt, bool throttle, bool brake, float L) {
    if (paused || L <= 0.0f) return;

    if (drive == Drive::Auto) {
        // Simulacao: velocidade constante. Como s e comprimento de arco, ds = v*dt
        // da mesmo velocidade uniforme no ecra (ver Spline::tFromDistance).
        speed = finished ? 0.0f : autoSpeedKmh / 3.6f;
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

    s += speed * dt;

    if (s >= L) {
        if (loop) {
            s = std::fmod(s, L);  // volta ao inicio, mantendo o "excesso"
        } else {
            s = L;
            finished = true;
            speed = 0.0f;
        }
    } else if (s < 0.0f) {  // marcha-atras ate ao inicio: para
        s = 0.0f;
        speed = 0.0f;
    } else {
        finished = false;  // ex.: depois de chegar ao fim, marcha-atras em manual
    }
}

void Ride::restart() {
    s = 0.0f;
    finished = false;
    if (drive == Drive::Manual) speed = 0.0f;
}

void Ride::toggleDrive() {
    // Passar para manual mantem a velocidade atual (sem travagem brusca).
    drive = drive == Drive::Auto ? Drive::Manual : Drive::Auto;
}

void Ride::changeAutoSpeed(float dKmh) { autoSpeedKmh = std::clamp(autoSpeedKmh + dKmh, 0.0f, 60.0f); }
