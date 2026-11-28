/*
 * CatmullRomSpline - spline interpoladora (passa em todos os pontos de controlo).
 *
 * Cada troco entre P_i e P_{i+1} e definido por 4 pontos (P_{i-1}..P_{i+2}).
 * Usa a parametrizacao com nos t_{k+1} = t_k + |P_{k+1} - P_k|^alpha:
 *   alpha = 0   uniforme   (pode fazer lacos e "cuspides" com pontos irregulares)
 *   alpha = 0.5 centripeta (sem lacos nem cuspides dentro de um troco; Yuksel et al. 2011)
 *   alpha = 1   cordal
 * Usamos a centripeta: os pontos do trilho estao a distancias muito
 * diferentes (50 m a 900 m) e a uniforme faria lacos nas curvas apertadas.
 *
 * Mapeamento global: t em [0,1] e dividido em n-1 trocos iguais; o troco i
 * cobre t em [i/(n-1), (i+1)/(n-1)]. Nas pontas criam-se pontos "fantasma"
 * por reflexao (P_{-1} = 2P_0 - P_1), para a curva comecar e acabar nos pontos dados.
 */
#pragma once

#include "Spline.h"

class CatmullRomSpline : public Spline {
public:
    CatmullRomSpline(const std::vector<glm::vec3>& controlPoints, float alpha = 0.5f);

    glm::vec3 P(float t) const override;

    size_t numControlPoints() const { return pts_.size() - 2; }  // sem os fantasma

private:
    std::vector<glm::vec3> pts_;  // [fantasma, P_0, ..., P_{n-1}, fantasma]
    float alpha_;
};
