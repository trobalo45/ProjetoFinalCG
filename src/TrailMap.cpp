#include "TrailMap.h"

#include "Shader.h"
#include "Trail.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {
const glm::vec4 kDone(0.20f, 0.56f, 1.0f, 1.0f);  // percorrido (azul)
const glm::vec4 kTodo(0.97f, 0.97f, 0.95f, 1.0f); // por percorrer (branco)
const glm::vec4 kOutline(0.05f, 0.07f, 0.10f, 0.85f);
const float kLift = 2.0f;  // m acima do trilho (sem depth test nao conta; so para ficar "por cima")
}  // namespace

TrailMap::~TrailMap() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

void TrailMap::triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec4& color) {
    verts_.insert(verts_.end(), {Vertex{a, color}, Vertex{b, color}, Vertex{c, color}});
}

// Linha grossa no plano XZ: para cada ponto, dois vertices a +-largura/2 na
// perpendicular (media das direcoes dos segmentos vizinhos: os cantos ficam
// unidos, sem buracos nas curvas).
void TrailMap::strip(const std::vector<glm::vec3>& pts, float width, const std::vector<glm::vec4>& colors) {
    const size_t n = pts.size();
    if (n < 2) return;
    std::vector<glm::vec3> left(n), right(n);
    for (size_t i = 0; i < n; ++i) {
        glm::vec3 d = pts[std::min(i + 1, n - 1)] - pts[i > 0 ? i - 1 : 0];
        glm::vec2 t(d.x, d.z);
        t = glm::length(t) > 1e-6f ? glm::normalize(t) : glm::vec2(1, 0);
        glm::vec3 nrm(-t.y, 0.0f, t.x);
        left[i] = pts[i] - nrm * (0.5f * width);
        right[i] = pts[i] + nrm * (0.5f * width);
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        const glm::vec4& c = colors.size() == 1 ? colors[0] : colors[i];
        triangle(left[i], right[i], right[i + 1], c);
        triangle(left[i], right[i + 1], left[i + 1], c);
    }
}

void TrailMap::disc(const glm::vec3& c, float r, const glm::vec4& color) {
    const int seg = 24;
    for (int i = 0; i < seg; ++i) {
        float a0 = 6.2831853f * float(i) / seg, a1 = 6.2831853f * float(i + 1) / seg;
        triangle(c, c + glm::vec3(std::cos(a0) * r, 0, std::sin(a0) * r), c + glm::vec3(std::cos(a1) * r, 0, std::sin(a1) * r),
                 color);
    }
}

void TrailMap::draw(GLSLProgram& prog, const glm::mat4& viewProj, const Trail& trail, float riderS,
                    const glm::vec3& riderPos, const glm::vec3& riderDir, float mpp) {
    verts_.clear();
    const auto& S = trail.samples();
    if (S.size() < 2) return;

    // Pontos a cada ~mpp metros (1 por pixel; mais nao se ve) e cor por troco.
    // O trilho assente usa s 3D e o ciclista s da spline (diferem ~0.2%): para a
    // fronteira percorrido/por percorrer usa-se a fracao do comprimento.
    const float frac = trail.length() > 0.0f ? riderS / trail.length() : 0.0f;
    const float total = S.back().s;
    size_t step = std::max<size_t>(1, size_t(mpp / std::max(trail.sampleSpacing, 0.1f)));
    std::vector<glm::vec3> pts;
    std::vector<glm::vec4> cols;
    for (size_t i = 0; i < S.size(); i += step) {
        pts.push_back(S[i].pos + glm::vec3(0, kLift, 0));
        cols.push_back(S[i].s <= frac * total ? kDone : kTodo);
    }
    if ((S.size() - 1) % step != 0) {
        pts.push_back(S.back().pos + glm::vec3(0, kLift, 0));
        cols.push_back(kTodo);
    }

    const float w = lineWidthPx * mpp, o = outlinePx * mpp;
    strip(pts, w + 2.0f * o, {kOutline});  // contorno (por baixo)
    if (drawEnds) {
        disc(pts.front(), 0.5f * w + 2.5f * o, kOutline);
        disc(pts.back(), 0.5f * w + 2.5f * o, kOutline);
    }
    strip(pts, w, cols);
    if (drawEnds) {
        disc(pts.front(), 0.5f * w + 1.5f * o, glm::vec4(0.25f, 0.85f, 0.35f, 1.0f));  // inicio
        disc(pts.back(), 0.5f * w + 1.5f * o, glm::vec4(0.95f, 0.30f, 0.25f, 1.0f));   // fim
    }

    // Seta do ciclista: triangulo com a ponta na direcao do movimento.
    glm::vec2 d(riderDir.x, riderDir.z);
    d = glm::length(d) > 1e-6f ? glm::normalize(d) : glm::vec2(0, -1);
    glm::vec3 f(d.x, 0, d.y), side(-d.y, 0, d.x);
    glm::vec3 c = riderPos + glm::vec3(0, 2.0f * kLift, 0);
    auto arrow = [&](float L, const glm::vec4& col) {
        glm::vec3 tip = c + f * (0.6f * L), back = c - f * (0.4f * L);
        triangle(tip, back + side * (0.42f * L), c - f * (0.15f * L), col);
        triangle(tip, c - f * (0.15f * L), back - side * (0.42f * L), col);
    };
    if (drawArrow) {
        arrow((arrowPx + 2.0f * outlinePx) * mpp, kOutline);
        arrow(arrowPx * mpp, glm::vec4(1.0f, 0.78f, 0.15f, 1.0f));  // amarelo: ve-se sobre o azul e o branco
    }

    if (!vao_) {
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
    }
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts_.size() * sizeof(Vertex)), verts_.data(), GL_STREAM_DRAW);
    prog.use();
    prog.setUniform("uMVP", viewProj);
    // Por cima do terreno (e um mapa) e com transparencia no contorno.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size()));
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);
}
