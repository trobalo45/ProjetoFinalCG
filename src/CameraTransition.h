/*
 * CameraTransition - a camara desliza da vista de apresentacao (menu) para a
 * camara de jogo (Fase 6).
 *
 *   u(t)     = smoothstep(0, 1, t / T)                  ease-in-out (T = 2.5 s)
 *   pos(u)   = Bezier cubica B(u) com P0 = inicio, P3 = fim e P1, P2 escolhidos
 *              para a camara subir um pouco e "aterrar" a andar para a frente
 *   rot(u)   = slerp(q0, q3, u)                          (quaternioes)
 *   fov(u), lensShift(u): interpolacao linear
 *
 * Porque slerp e nao interpolar yaw/pitch/roll: interpolar angulos de Euler
 * componente a componente nao segue o caminho mais curto entre as duas
 * orientacoes (ex. de yaw 170 para -170 da a volta por 0, 340 graus em vez de
 * 20), nao tem velocidade angular constante e perto de pitch +-90 graus
 * (gimbal lock) da rotacoes bruscas. O slerp interpola sobre a esfera dos
 * quaternioes unitarios: roda em torno de UM eixo fixo, pelo arco mais curto,
 * a velocidade angular constante. Ver NOTAS.md.
 *
 * Sem atravessar o terreno: ao comecar, a curva e amostrada (64 pontos) e, se
 * algum ponto ficar a menos de 1 m do chao (Terrain::heightAt), P1 e P2 sobem
 * e repete-se. Em cada frame ha ainda um "clamp" de seguranca.
 */
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

class Terrain;

// Pose de uma camara: o suficiente para a desenhar.
struct CameraPose {
    glm::vec3 pos{0.0f};
    glm::quat rot{1, 0, 0, 0};  // camara -> mundo (a camara olha para -Z local, cima = +Y local)
    float fov = 60.0f;
    float lensShift = 0.0f;
};

class CameraTransition {
public:
    void begin(const CameraPose& from, const CameraPose& to, const Terrain& terrain, float duration = 2.5f);
    CameraPose at(float t) const;  // t em segundos desde o inicio
    bool done(float t) const { return t >= duration_; }
    float duration() const { return duration_; }
    float minClearance() const { return minClearance_; }  // m, ao chao (verificado no begin)
    int lifts() const { return lifts_; }

    static float ease(float x);  // smoothstep: 3x^2 - 2x^3

private:
    glm::vec3 bezier(float u) const;
    CameraPose from_, to_;
    glm::vec3 p_[4]{};
    float duration_ = 2.5f;
    float minClearance_ = 0.0f;
    int lifts_ = 0;
    const Terrain* terrain_ = nullptr;
};
