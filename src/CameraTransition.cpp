#include "CameraTransition.h"

#include "Terrain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

float CameraTransition::ease(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);  // derivada 0 nos extremos: arranca e para devagar
}

// Bezier cubica (forma de Bernstein):
//   B(u) = (1-u)^3 P0 + 3(1-u)^2 u P1 + 3(1-u) u^2 P2 + u^3 P3
// B(0) = P0, B(1) = P3; a tangente em 0 aponta para P1 e em 1 vem de P2.
glm::vec3 CameraTransition::bezier(float u) const {
    float v = 1.0f - u;
    return v * v * v * p_[0] + 3.0f * v * v * u * p_[1] + 3.0f * v * u * u * p_[2] + u * u * u * p_[3];
}

void CameraTransition::begin(const CameraPose& from, const CameraPose& to, const Terrain& terrain, float duration) {
    from_ = from;
    to_ = to;
    duration_ = duration;
    terrain_ = &terrain;
    const glm::vec3 up(0, 1, 0);
    glm::vec3 a = from.pos, b = to.pos;
    float L = glm::length(b - a);
    // Direcao do olhar no fim (-Z da camara): a camara chega a andar para a
    // frente, como se "entrasse" na cabeca do ciclista (1a pessoa) ou se
    // pusesse atras dele (3a pessoa).
    glm::vec3 fwdEnd = to.rot * glm::vec3(0, 0, -1);
    fwdEnd.y = 0.0f;
    fwdEnd = glm::length(fwdEnd) > 1e-4f ? glm::normalize(fwdEnd) : glm::vec3(0);
    // Do menu para o jogo a distancia e curta (~4 m): com P1, P2 so a 1/3 do
    // caminho, a camara passava rente ao guiador a olhar para a relva. Por isso
    // ha minimos absolutos: a curva sobe pelo menos 1.5 m e recua pelo menos
    // 3 m para tras do ponto final (a camara "encaixa" atras do ciclista,
    // vinda de cima e de tras, a ver a bicicleta e o trilho a frente).
    float lift = std::max(0.25f * L, 1.5f);
    float back = std::max(L / 3.0f, 3.0f);
    p_[0] = a;
    p_[3] = b;
    p_[1] = a - fwdEnd * (0.6f * back) + up * lift;
    p_[2] = b - fwdEnd * back + up * lift;

    // Verificar o terreno ao longo da curva; se algum ponto ficar a menos de
    // 1 m do chao, subir P1 e P2 o que faltar (x2, porque a meio a curva so sobe
    // 3/4 do que sobem os pontos de controlo) e voltar a verificar.
    lifts_ = 0;
    for (int iter = 0; iter < 8; ++iter) {
        float worst = 1e9f;
        for (int i = 1; i < 64; ++i) {  // os extremos sao as poses dadas (ja validas)
            glm::vec3 p = bezier(float(i) / 64.0f);
            worst = std::min(worst, p.y - terrain.heightAt(p.x, p.z));
        }
        minClearance_ = worst;
        if (worst >= 1.0f) break;
        float need = (1.0f - worst) * 2.0f;
        p_[1].y += need;
        p_[2].y += need;
        ++lifts_;
    }
    std::printf("Transicao: %.1f m em %.1f s, folga minima ao terreno %.2f m (%d ajustes)\n", L, duration_,
                minClearance_, lifts_);
}

CameraPose CameraTransition::at(float t) const {
    float u = ease(t / duration_);
    CameraPose p;
    p.pos = bezier(u);
    // Seguranca: nunca abaixo de 0.3 m do chao (o begin ja garante >= 1 m na
    // curva amostrada; isto cobre o que fica entre amostras).
    if (terrain_) p.pos.y = std::max(p.pos.y, terrain_->heightAt(p.pos.x, p.pos.z) + 0.3f);
    p.rot = glm::slerp(from_.rot, to_.rot, u);  // caminho mais curto (o glm troca o sinal se dot < 0)
    p.fov = from_.fov + (to_.fov - from_.fov) * u;
    p.lensShift = from_.lensShift + (to_.lensShift - from_.lensShift) * u;
    return p;
}
