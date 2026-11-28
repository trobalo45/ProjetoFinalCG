#include "CatmullRomSpline.h"

#include <algorithm>
#include <cmath>

CatmullRomSpline::CatmullRomSpline(const std::vector<glm::vec3>& cp, float alpha) : alpha_(alpha) {
    if (cp.size() < 2) {  // curva degenerada: um ponto (ou nenhum)
        glm::vec3 p = cp.empty() ? glm::vec3(0.0f) : cp[0];
        pts_ = {p, p, p + glm::vec3(0, 0, -1e-3f), p};
    } else {
        pts_.reserve(cp.size() + 2);
        pts_.push_back(2.0f * cp[0] - cp[1]);  // fantasma inicial (reflexao)
        pts_.insert(pts_.end(), cp.begin(), cp.end());
        pts_.push_back(2.0f * cp.back() - cp[cp.size() - 2]);  // fantasma final
    }
    // ~1000 amostras por troco: cordas de < 1 m num trilho com trocos de ate ~900 m.
    buildArcLengthTable(int(numControlPoints() - 1) * 1000);
}

// Algoritmo de Barry-Goldman: tres niveis de interpolacoes lineares entre os
// 4 pontos, com pesos dados pelos nos t0..t3 (piramide de de Casteljau-Neville).
glm::vec3 CatmullRomSpline::P(float t) const {
    const int segments = int(numControlPoints()) - 1;
    t = std::clamp(t, 0.0f, 1.0f);
    float x = t * float(segments);
    int i = std::min(int(x), segments - 1);  // troco i: entre P_i e P_{i+1}
    float u = x - float(i);                   // parametro local [0,1]

    // Em pts_ o ponto P_i esta no indice i+1 (por causa do fantasma inicial).
    const glm::vec3& p0 = pts_[(size_t)i];
    const glm::vec3& p1 = pts_[(size_t)i + 1];
    const glm::vec3& p2 = pts_[(size_t)i + 2];
    const glm::vec3& p3 = pts_[(size_t)i + 3];

    // Nos: t_{k+1} = t_k + |P_{k+1} - P_k|^alpha (epsilon evita divisao por zero com pontos repetidos).
    auto knot = [this](const glm::vec3& a, const glm::vec3& b) {
        return std::pow(std::max(glm::length(b - a), 1e-4f), alpha_);
    };
    float t0 = 0.0f;
    float t1 = t0 + knot(p0, p1);
    float t2 = t1 + knot(p1, p2);
    float t3 = t2 + knot(p2, p3);
    float tt = t1 + u * (t2 - t1);  // u em [0,1] -> [t1, t2]

    glm::vec3 a1 = ((t1 - tt) * p0 + (tt - t0) * p1) / (t1 - t0);
    glm::vec3 a2 = ((t2 - tt) * p1 + (tt - t1) * p2) / (t2 - t1);
    glm::vec3 a3 = ((t3 - tt) * p2 + (tt - t2) * p3) / (t3 - t2);
    glm::vec3 b1 = ((t2 - tt) * a1 + (tt - t0) * a2) / (t2 - t0);
    glm::vec3 b2 = ((t3 - tt) * a2 + (tt - t1) * a3) / (t3 - t1);
    return ((t2 - tt) * b1 + (tt - t1) * b2) / (t2 - t1);
}
