// Adaptado do codigo disponibilizado pelo Prof. Abel Gomes, CG UBI
// (interpolationspline3D). Ver o cabecalho para as adaptacoes.
#include "NaturalCubicSpline.h"

#include <algorithm>
#include <cmath>

// Parametric1DSpline::Build do original, linha a linha (em double).
// h_i = u_{i+1} - u_i. Impor S'' continua nos pontos interiores da, para os c_i:
//   h_{i-1} c_{i-1} + 2 (h_{i-1} + h_i) c_i + h_i c_{i+1} = alpha_i,
//   alpha_i = 3/h_i (a_{i+1} - a_i) - 3/h_{i-1} (a_i - a_{i-1}),
// com c_0 = c_{n-1} = 0 (natural). E tridiagonal: eliminacao para a frente (l, mu, z)
// e substituicao para tras; depois b_i e d_i saem de c_i e c_{i+1}.
void NaturalCubicSpline::Coord1D::build(const std::vector<double>& u, const std::vector<double>& v) {
    const size_t n = u.size();
    a = v;
    b.assign(n - 1, 0.0);
    c.assign(n, 0.0);
    d.assign(n - 1, 0.0);
    std::vector<double> h(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) h[i] = u[i + 1] - u[i];

    std::vector<double> alpha(n, 0.0);
    for (size_t i = 1; i + 1 < n; ++i)
        alpha[i] = (3.0 / h[i]) * (a[i + 1] - a[i]) - (3.0 / h[i - 1]) * (a[i] - a[i - 1]);

    std::vector<double> l(n, 1.0), mu(n, 0.0), z(n, 0.0);
    for (size_t i = 1; i + 1 < n; ++i) {
        l[i] = 2.0 * (u[i + 1] - u[i - 1]) - h[i - 1] * mu[i - 1];
        mu[i] = h[i] / l[i];
        z[i] = (alpha[i] - h[i - 1] * z[i - 1]) / l[i];
    }
    c[n - 1] = 0.0;
    for (size_t k = n - 1; k-- > 0;) {
        c[k] = z[k] - mu[k] * c[k + 1];
        b[k] = (a[k + 1] - a[k]) / h[k] - h[k] * (c[k + 1] + 2.0 * c[k]) / 3.0;
        d[k] = (c[k + 1] - c[k]) / (3.0 * h[k]);
    }
}

NaturalCubicSpline::NaturalCubicSpline(const std::vector<glm::vec3>& cp) {
    // Nos por comprimento de corda (NaturalCubicSpline3D::BuildSpline do original).
    std::vector<double> xs, ys, zs;
    for (const glm::vec3& p : cp) {
        if (!u_.empty()) {
            double dx = double(p.x) - xs.back(), dy = double(p.y) - ys.back(), dz = double(p.z) - zs.back();
            double chord = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (chord < 1e-6) continue;  // ponto repetido: h = 0 partia o sistema
            u_.push_back(u_.back() + chord);
        } else {
            u_.push_back(0.0);
        }
        xs.push_back(p.x);
        ys.push_back(p.y);
        zs.push_back(p.z);
    }
    if (u_.size() < 2) {  // curva degenerada: um so ponto -> segmento minimo
        glm::vec3 p = cp.empty() ? glm::vec3(0.0f) : cp[0];
        u_ = {0.0, 1e-3};
        xs = {p.x, p.x};
        ys = {p.y, p.y};
        zs = {p.z, p.z - 1e-3};
    }
    maxT_ = u_.back();
    x_.build(u_, xs);
    y_.build(u_, ys);
    z_.build(u_, zs);
    // Mesma densidade da Catmull-Rom (~1000 amostras por troco), para a tabela
    // de comprimento de arco ter a mesma precisao com as duas curvas.
    buildArcLengthTable(int(u_.size() - 1) * 1000);
}

size_t NaturalCubicSpline::segment(double u, double& du) const {
    // Como Parametric1DSpline::Evaluate: ultimo no <= u, limitado a [0, n-2].
    size_t i = size_t(std::upper_bound(u_.begin(), u_.end(), u) - u_.begin());
    i = (i == 0) ? 0 : std::min(i - 1, u_.size() - 2);
    du = u - u_[i];
    return i;
}

glm::vec3 NaturalCubicSpline::P(float t) const {
    double du;
    size_t i = segment(double(std::clamp(t, 0.0f, 1.0f)) * maxT_, du);
    return glm::vec3(float(x_.value(i, du)), float(y_.value(i, du)), float(z_.value(i, du)));
}

glm::vec3 NaturalCubicSpline::T(float t) const {
    double du;
    size_t i = segment(double(std::clamp(t, 0.0f, 1.0f)) * maxT_, du);
    glm::dvec3 d(x_.derivative(i, du), y_.derivative(i, du), z_.derivative(i, du));
    double len = glm::length(d);
    return len > 0.0 ? glm::vec3(d / len) : glm::vec3(0.0f, 0.0f, -1.0f);
}
