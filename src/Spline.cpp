#include "Spline.h"

#include "CatmullRomSpline.h"
#include "NaturalCubicSpline.h"

#include <algorithm>
#include <cstdio>

glm::vec3 Spline::T(float t) const {
    // Diferenca central: (P(t+h) - P(t-h)) / 2h tem erro O(h^2). Nas pontas
    // fica unilateral. Como so interessa a direcao, nao e preciso dividir por 2h.
    const float h = 1e-4f;
    float a = std::max(t - h, 0.0f), b = std::min(t + h, 1.0f);
    glm::vec3 d = P(b) - P(a);
    float len = glm::length(d);
    return len > 0.0f ? d / len : glm::vec3(0.0f, 0.0f, -1.0f);
}

void Spline::buildArcLengthTable(int samples) {
    tableT_.resize((size_t)samples + 1);
    tableS_.resize((size_t)samples + 1);
    glm::vec3 prev = P(0.0f);
    tableT_[0] = 0.0f;
    tableS_[0] = 0.0f;
    for (int i = 1; i <= samples; ++i) {
        float t = float(i) / float(samples);
        glm::vec3 p = P(t);
        tableT_[(size_t)i] = t;
        tableS_[(size_t)i] = tableS_[(size_t)i - 1] + glm::length(p - prev);
        prev = p;
    }
}

float Spline::length() const { return tableS_.empty() ? 0.0f : tableS_.back(); }

float Spline::tFromDistance(float s) const {
    if (tableS_.size() < 2) return 0.0f;
    if (s <= 0.0f) return 0.0f;
    if (s >= tableS_.back()) return 1.0f;
    // Primeiro s_i > s; o intervalo [i-1, i] contem s. Interpolar t linearmente.
    size_t i = size_t(std::upper_bound(tableS_.begin(), tableS_.end(), s) - tableS_.begin());
    float s0 = tableS_[i - 1], s1 = tableS_[i];
    float f = (s1 > s0) ? (s - s0) / (s1 - s0) : 0.0f;
    return tableT_[i - 1] + f * (tableT_[i] - tableT_[i - 1]);
}

std::unique_ptr<Spline> makeSpline(const std::string& kind, const std::vector<glm::vec3>& pts) {
    if (kind == "natural") return std::make_unique<NaturalCubicSpline>(pts);  // a do professor (Fase 9)
    if (kind == "catmull" || kind == "catmull-rom") return std::make_unique<CatmullRomSpline>(pts, 0.5f);
    std::fprintf(stderr, "Spline desconhecida '%s', a usar a natural\n", kind.c_str());
    return std::make_unique<NaturalCubicSpline>(pts);
}
