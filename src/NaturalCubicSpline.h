/*
 * NaturalCubicSpline - spline cubica NATURAL 3D interpoladora (a do enunciado, 3.3).
 *
 * Adaptado do codigo disponibilizado pelo Prof. Abel Gomes, CG UBI
 * (interpolationspline3D/main.cpp, "Abel J. P. Gomes + IA (Google)", 31/10/2026):
 * classes Parametric1DSpline e NaturalCubicSpline3D. A matematica e a dele:
 *   - parametrizacao por comprimento de CORDA: u_0 = 0, u_i = u_{i-1} + |P_i - P_{i-1}|,
 *     u em [0, maxT] (maxT = soma das cordas);
 *   - para cada coordenada (x, y, z) um polinomio cubico por troco,
 *     S_i(u) = a_i + b_i du + c_i du^2 + d_i du^3, du = u - u_i;
 *   - continuidade de posicao, 1.a e 2.a derivadas nos pontos interiores
 *     -> um sistema TRIDIAGONAL nos c_i, resolvido pelo algoritmo de Thomas;
 *   - condicao "natural": segunda derivada nula nas pontas (c_0 = c_{n-1} = 0).
 *   Resultado: curva C2 (a curvatura varia de forma continua), mas GLOBAL (mover
 *   um ponto mexe, cada vez menos, em todos os trocos).
 *
 * Adaptacoes para a interface Spline da app:
 *   - t normalizado: P(t) avalia em u = t * maxT, para t em [0,1] como as outras curvas;
 *   - tangente T(t) ANALITICA: S_i'(u) = b_i + 2 c_i du + 3 d_i du^2 (em vez da
 *     diferenca central numerica da classe base);
 *   - coeficientes e somas em double: o trilho real tem ~9,4 km e troco de 2 m
 *     a centenas de metros; em float, u perto do fim so tem ~1 mm de resolucao
 *     e a eliminacao do sistema acumula erros. A saida volta a float (glm::vec3).
 *   - pesquisa do troco com std::upper_bound, como no original; pontos repetidos
 *     (corda 0) sao ignorados, porque dariam h = 0 (divisao por zero).
 */
#pragma once

#include "Spline.h"

#include <vector>

class NaturalCubicSpline : public Spline {
public:
    explicit NaturalCubicSpline(const std::vector<glm::vec3>& controlPoints);

    glm::vec3 P(float t) const override;
    glm::vec3 T(float t) const override;

    double maxT() const { return maxT_; }

private:
    // Uma coordenada: os coeficientes a, b, c, d de cada troco (Parametric1DSpline).
    struct Coord1D {
        std::vector<double> a, b, c, d;
        void build(const std::vector<double>& u, const std::vector<double>& values);
        double value(size_t i, double du) const { return a[i] + du * (b[i] + du * (c[i] + du * d[i])); }
        double derivative(size_t i, double du) const { return b[i] + du * (2.0 * c[i] + 3.0 * du * d[i]); }
    };

    // Troco que contem u (0..n-2) e o deslocamento du = u - u_i.
    size_t segment(double u, double& du) const;

    std::vector<double> u_;  // nos (comprimento de corda acumulado)
    Coord1D x_, y_, z_;
    double maxT_ = 0.0;
};
