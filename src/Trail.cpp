#include "Trail.h"

#include "Shader.h"
#include "Terrain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>

Trail::~Trail() {
    if (debugVbo_) glDeleteBuffers(1, &debugVbo_);
    if (debugVao_) glDeleteVertexArrays(1, &debugVao_);
    if (markerVbo_) glDeleteBuffers(1, &markerVbo_);
    if (markerVao_) glDeleteVertexArrays(1, &markerVao_);
}

// ------------------------------------------------------------------ carregar
bool Trail::loadReference(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    reference_.clear();
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line.substr(0, line.find('#')));
        float x, z;
        if (ss >> x >> z) reference_.emplace_back(x, z);
    }
    if (debugVao_) buildDebugGeometry();
    return !reference_.empty();
}

bool Trail::load(const std::string& path, const Terrain& terrain, const std::string& splineKind) {
    std::ifstream in(path);
    if (!in) {
        std::fprintf(stderr, "Erro ao abrir trilho %s\n", path.c_str());
        return false;
    }
    // Formato: "x z" por linha (m, sistema do terreno); '#' inicia comentario.
    // E o mesmo que tools/gen_trail.py (e o futuro conversor de GPX) escreve.
    control_.clear();
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        line = line.substr(0, line.find('#'));
        std::istringstream ss(line);
        float x, z;
        if (!(ss >> x)) continue;  // linha vazia ou so comentario
        if (!(ss >> z)) {
            std::fprintf(stderr, "%s:%d: esperava \"x z\"\n", path.c_str(), lineNo);
            continue;
        }
        if (!terrain.contains(x, z)) std::fprintf(stderr, "%s:%d: ponto fora do terreno\n", path.c_str(), lineNo);
        // A altura NAO vem do ficheiro: vem do terreno.
        control_.emplace_back(x, terrain.surfaceHeightAt(x, z), z);
    }
    if (control_.size() < 2) {
        std::fprintf(stderr, "Trilho %s: precisa de pelo menos 2 pontos\n", path.c_str());
        return false;
    }

    spline_ = makeSpline(splineKind, control_);
    splineKind_ = splineKind;
    terrain_ = &terrain;
    drape(terrain);
    return true;
}

// ------------------------------------------------------------------ assentar
void Trail::drape(const Terrain& terrain) {
    // Reamostrar por comprimento de arco: n intervalos iguais de s (~1 m), e nao
    // de t, para as amostras ficarem equidistantes ao longo da curva.
    const float L = spline_->length();
    const int n = std::max(1, int(std::ceil(L / sampleSpacing)));
    samples_.assign((size_t)n + 1, TrailSample{});
    for (int i = 0; i <= n; ++i) {
        float t = spline_->tFromDistance(L * float(i) / float(n));
        glm::vec3 p = spline_->P(t);
        TrailSample& smp = samples_[(size_t)i];
        smp.pos = glm::vec3(p.x, terrain.surfaceHeightAt(p.x, p.z), p.z);  // colar ao relevo
        smp.splineT = spline_->T(t);
    }
    // Distancias acumuladas no trilho ja assente.
    for (size_t i = 0; i < samples_.size(); ++i) {
        TrailSample& smp = samples_[i];
        if (i == 0) {
            smp.s = smp.sH = 0.0f;
        } else {
            glm::vec3 d = smp.pos - samples_[i - 1].pos;
            smp.s = samples_[i - 1].s + glm::length(d);
            smp.sH = samples_[i - 1].sH + std::sqrt(d.x * d.x + d.z * d.z);
        }
    }

    computeStats();
    buildRibbon(terrain);
    buildDebugGeometry();
}

// ------------------------------------------------------------------ estatisticas
void Trail::computeStats() {
    TrailStats st;
    st.splineLength = spline_->length();
    st.length = samples_.back().s;
    st.minAlt = st.maxAlt = samples_[0].pos.y;
    for (size_t i = 1; i < samples_.size(); ++i) {
        float dh = samples_[i].pos.y - samples_[i - 1].pos.y;
        (dh > 0 ? st.up : st.down) += std::fabs(dh);
        st.minAlt = std::min(st.minAlt, samples_[i].pos.y);
        st.maxAlt = std::max(st.maxAlt, samples_[i].pos.y);
    }
    // Declive = |dh| / distancia HORIZONTAL (e assim que se define em %), medido
    // numa janela de 10 m: amostra a amostra (1 m) o valor seria dominado pelo
    // ruido da interpolacao. Mesma definicao que tools/gen_trail.py.
    const float window = 10.0f;
    size_t j = 0;
    for (size_t i = 0; i < samples_.size(); ++i) {
        j = std::max(j, i + 1);
        while (j < samples_.size() && samples_[j].sH - samples_[i].sH < window) ++j;
        if (j >= samples_.size()) break;
        float g = std::fabs(samples_[j].pos.y - samples_[i].pos.y) / (samples_[j].sH - samples_[i].sH);
        if (g > st.maxSlope) {
            st.maxSlope = g;
            st.maxSlopeAt = samples_[i].s;
        }
    }
    stats_ = st;
}

void Trail::printStats() const {
    const TrailStats& st = stats_;
    std::printf("Trilho: %zu pontos de controlo | curva P(t) %.2f km, trilho assente %.2f km\n"
                "        D+ %.0f m | D- %.0f m | declive max %.1f%% (janela 10 m, aos %.2f km) | alt %.0f..%.0f m\n",
                control_.size(), st.splineLength / 1000.0f, st.length / 1000.0f, st.up, st.down,
                st.maxSlope * 100.0f, st.maxSlopeAt / 1000.0f, st.minAlt, st.maxAlt);
}

// ------------------------------------------------------------------ fita
void Trail::buildRibbon(const Terrain& terrain) {
    std::vector<GLfloat> pos, nor, uv;
    std::vector<GLuint> idx;
    const glm::vec3 up(0, 1, 0);
    const float hw = 0.5f * ribbonWidth;
    for (const TrailSample& smp : samples_) {
        // Binormal horizontal B = normalize(T x up): aponta para a direita do
        // sentido de marcha. Vertices: esquerdo = P - B*w/2, direito = P + B*w/2.
        glm::vec3 B = glm::cross(smp.splineT, up);
        float len = glm::length(B);
        B = len > 1e-6f ? B / len : glm::vec3(1, 0, 0);
        const glm::vec3 side[2] = {smp.pos - B * hw, smp.pos + B * hw};
        for (int k = 0; k < 2; ++k) {
            const glm::vec3& v = side[k];
            // Cada vertice tem a altura do terreno NO PROPRIO vertice (nao a do eixo),
            // usando a superficie exata da malha + 5 cm: a fita acompanha a
            // inclinacao lateral da encosta e nunca fica enterrada.
            pos.insert(pos.end(), {v.x, terrain.surfaceHeightAt(v.x, v.z) + ribbonLift, v.z});
            glm::vec3 n = terrain.normalAt(v.x, v.z);
            nor.insert(nor.end(), {n.x, n.y, n.z});
            // u atravessa a fita (0..1); v ao longo, 1 repeticao a cada 'largura' metros
            // para a textura nao ficar esticada.
            uv.insert(uv.end(), {float(k), smp.s / ribbonWidth});
        }
    }
    // Dois triangulos por par de amostras, anti-horarios vistos de cima (como o terreno).
    for (GLuint i = 0; i + 1 < (GLuint)samples_.size(); ++i) {
        GLuint L0 = 2 * i, R0 = L0 + 1, L1 = L0 + 2, R1 = L0 + 3;
        idx.insert(idx.end(), {L0, R0, L1, R0, R1, L1});
    }
    ribbon_.build(idx, pos, nor, uv);
}

void Trail::render() const { ribbon_.render(); }

// ------------------------------------------------------------------ debug
void Trail::buildDebugGeometry() {
    std::vector<glm::vec3> v(control_);
    nCtrl_ = (GLsizei)control_.size();
    // Curva P(t) "no ar" (sem assentar), para comparar com o trilho assente.
    const int curveN = 4000;
    for (int i = 0; i <= curveN; ++i) v.push_back(spline_->P(float(i) / curveN) + glm::vec3(0, 1.0f, 0));
    nCurve_ = curveN + 1;
    for (const TrailSample& smp : samples_) v.push_back(smp.pos + glm::vec3(0, 1.0f, 0));
    nDraped_ = (GLsizei)samples_.size();
    // Bordas do trilho (limite das colisoes, Fase 4): a mesma funcao que a
    // camara usa, pointAt(s, +-meia largura), a cada ~1 m, 5 cm acima do chao
    // (mais alto, vistas da camara do trilho, ficavam desalinhadas por paralaxe).
    const float L = length();
    nEdge_ = (GLsizei)std::ceil(L / sampleSpacing) + 1;
    for (float side : {-1.0f, 1.0f})
        for (GLsizei i = 0; i < nEdge_; ++i)
            v.push_back(pointAt(L * float(i) / float(nEdge_ - 1), side * edgeHalfWidth_) + glm::vec3(0, 0.05f, 0));
    // Tracado de referencia (GPX limpo), assente como o trilho e 1 m acima
    // (a mesma altura da curva vermelha, para as duas se compararem em planta).
    nRef_ = GLsizei(reference_.size());
    for (const glm::vec2& p : reference_)
        v.push_back(glm::vec3(p.x, terrain_->surfaceHeightAt(p.x, p.y) + 1.0f, p.y));
    // A OUTRA spline pelos mesmos pontos de controlo (verde), para comparar a
    // natural com a Catmull-Rom no debug (Fase 9). Mesma amostragem que a curva amarela.
    std::unique_ptr<Spline> alt = makeSpline(splineKind_ == "natural" ? "catmull" : "natural", control_);
    for (int i = 0; i <= curveN; ++i) v.push_back(alt->P(float(i) / curveN) + glm::vec3(0, 1.0f, 0));
    nAlt_ = curveN + 1;

    if (!debugVao_) {
        glGenVertexArrays(1, &debugVao_);
        glGenBuffers(1, &debugVbo_);
    }
    glBindVertexArray(debugVao_);
    glBindBuffer(GL_ARRAY_BUFFER, debugVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(glm::vec3)), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

void Trail::setDebugEdgeHalfWidth(float halfWidth) {
    if (halfWidth == edgeHalfWidth_) return;
    edgeHalfWidth_ = halfWidth;
    if (debugVao_) buildDebugGeometry();
}

void Trail::renderDebug(GLSLProgram& prog, const glm::mat4& viewProj, float pixelScale,
                        const glm::vec3* marker) const {
    if (!debugVao_) return;
    prog.use();
    prog.setUniform("uMVP", viewProj);
    glBindVertexArray(debugVao_);
    // Trilho assente (vermelho) e curva P(t) sem assentar (amarelo).
    prog.setUniform("uRound", false);
    prog.setUniform("uColor", glm::vec3(1.0f, 0.15f, 0.1f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_, nDraped_);
    // Outra spline (verde): por baixo da amarela, so se ve onde as duas se afastam.
    prog.setUniform("uColor", glm::vec3(0.2f, 1.0f, 0.3f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_ + nDraped_ + 2 * nEdge_ + nRef_, nAlt_);
    prog.setUniform("uColor", glm::vec3(1.0f, 0.9f, 0.1f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_, nCurve_);
    // Bordas do trilho (ciano): esquerda e direita.
    prog.setUniform("uColor", glm::vec3(0.1f, 0.95f, 1.0f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_ + nDraped_, nEdge_);
    glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_ + nDraped_ + nEdge_, nEdge_);
    if (nRef_ > 1) {  // GPX limpo (magenta), por cima do trilho assente (vermelho)
        prog.setUniform("uColor", glm::vec3(1.0f, 0.2f, 0.95f));
        glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_ + nDraped_ + 2 * nEdge_, nRef_);
    }
    // Pontos de controlo: GL_POINTS grandes e redondos (o tamanho e em pixeis do
    // framebuffer, por isso escala com o Retina).
    prog.setUniform("uRound", true);
    // Com muitos pontos (trilho real: ~240) os discos de 14 px tapavam as curvas:
    // o tamanho desce com a raiz do numero de pontos (14 px ate 30 pontos, minimo 6).
    prog.setUniform("uPointSize", std::clamp(14.0f * std::sqrt(30.0f / float(std::max(nCtrl_, 1))), 6.0f, 14.0f) *
                                      pixelScale);
    prog.setUniform("uColor", glm::vec3(0.1f, 0.5f, 1.0f));
    glDrawArrays(GL_POINTS, 0, nCtrl_);
    glBindVertexArray(0);

    // Ciclista (posicao desviada no chao): ponto branco.
    if (marker) {
        if (!markerVao_) {
            glGenVertexArrays(1, &markerVao_);
            glGenBuffers(1, &markerVbo_);
            glBindVertexArray(markerVao_);
            glBindBuffer(GL_ARRAY_BUFFER, markerVbo_);
            glBufferData(GL_ARRAY_BUFFER, sizeof(glm::vec3), nullptr, GL_DYNAMIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
            glEnableVertexAttribArray(0);
        }
        glBindVertexArray(markerVao_);
        glBindBuffer(GL_ARRAY_BUFFER, markerVbo_);
        glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(glm::vec3), marker);
        prog.setUniform("uPointSize", 10.0f * pixelScale);
        prog.setUniform("uColor", glm::vec3(1.0f));
        glDrawArrays(GL_POINTS, 0, 1);
        glBindVertexArray(0);
    }
}

// ------------------------------------------------------------------ escavar
std::vector<float> Trail::carvedHeights(const Terrain& terrain, float halfBand) const {
    std::vector<float> h = terrain.heights();
    const int W = terrain.gridWidth(), H = terrain.gridHeight();
    const float mpp = terrain.config().metersPerPixel;
    // Raio de influencia: a faixa + 1 pixel de transicao. Com 10 m/px a faixa de
    // 1.5 m e mais estreita do que uma celula, por isso na pratica so os vertices
    // das celulas atravessadas pelo trilho sao ajustados.
    const float R = halfBand + mpp;
    std::vector<float> bestD((size_t)W * H, std::numeric_limits<float>::max());
    std::vector<float> target((size_t)W * H, 0.0f);

    // Distancia de cada vertice da grelha ao segmento [a,b] mais proximo (em XZ)
    // e altura do eixo do trilho nesse ponto.
    for (size_t i = 0; i + 1 < samples_.size(); ++i) {
        glm::vec2 a(samples_[i].pos.x, samples_[i].pos.z), b(samples_[i + 1].pos.x, samples_[i + 1].pos.z);
        glm::vec2 ab = b - a;
        float ab2 = std::max(glm::dot(ab, ab), 1e-9f);
        int c0 = std::max(0, int(std::floor((std::min(a.x, b.x) - R - terrain.minX()) / mpp)));
        int c1 = std::min(W - 1, int(std::ceil((std::max(a.x, b.x) + R - terrain.minX()) / mpp)));
        int r0 = std::max(0, int(std::floor((std::min(a.y, b.y) - R - terrain.minZ()) / mpp)));
        int r1 = std::min(H - 1, int(std::ceil((std::max(a.y, b.y) + R - terrain.minZ()) / mpp)));
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                glm::vec2 p(terrain.minX() + c * mpp, terrain.minZ() + r * mpp);
                float u = std::clamp(glm::dot(p - a, ab) / ab2, 0.0f, 1.0f);
                float d = glm::length(p - (a + u * ab));
                size_t k = (size_t)r * W + c;
                if (d < bestD[k]) {
                    bestD[k] = d;
                    target[k] = glm::mix(samples_[i].pos.y, samples_[i + 1].pos.y, u);
                }
            }
        }
    }
    // Mistura: peso 1 dentro da faixa, smoothstep ate 0 a R metros.
    for (size_t k = 0; k < h.size(); ++k) {
        if (bestD[k] >= R) continue;
        float x = std::clamp((bestD[k] - halfBand) / (R - halfBand), 0.0f, 1.0f);
        float w = 1.0f - x * x * (3.0f - 2.0f * x);
        h[k] = glm::mix(h[k], target[k], w);
    }
    return h;
}

// ------------------------------------------------------------------ consultas
glm::vec3 Trail::pointAt(float s) const {
    if (!spline_ || !terrain_) return glm::vec3(0.0f);
    // Comprimento de arco -> parametro: e isto que torna a velocidade uniforme.
    glm::vec3 p = spline_->P(spline_->tFromDistance(s));
    return glm::vec3(p.x, terrain_->surfaceHeightAt(p.x, p.z), p.z);
}

glm::vec3 Trail::rightAt(float s) const {
    glm::vec3 t = tangentAt(s);
    // T x up = (-t.z, 0, t.x): horizontal, a direita de quem segue o trilho.
    glm::vec3 b(-t.z, 0.0f, t.x);
    float len = glm::length(b);
    return len > 1e-6f ? b / len : glm::vec3(1, 0, 0);
}

glm::vec3 Trail::pointAt(float s, float lateral) const {
    glm::vec3 p = pointAt(s);
    if (lateral == 0.0f || !terrain_) return p;
    p += rightAt(s) * lateral;
    p.y = terrain_->surfaceHeightAt(p.x, p.z);  // altura do terreno no ponto desviado
    return p;
}

glm::vec3 Trail::pointAtExtended(float s, float lateral) const {
    float L = length();
    if (s <= L) return pointAt(std::max(s, 0.0f), lateral);
    return pointAt(L, lateral) + tangentAt(L) * (s - L);
}

float Trail::curvatureAt(float s, float h) const {
    // Rumo (so XZ) antes e depois de s. O angulo com sinal entre os dois vem de
    // atan2(cross.y, dot); cross(T1, T2).y > 0 quando T2 vira para a esquerda
    // de T1 (com +X frente e +Z direita, cross(X, -Z).y = +1).
    float L = length();
    float a = std::clamp(s - h, 0.0f, L), b = std::clamp(s + h, 0.0f, L);
    if (b - a < 1e-3f) return 0.0f;
    glm::vec3 t1 = tangentAt(a), t2 = tangentAt(b);
    glm::vec2 u(t1.x, t1.z), v(t2.x, t2.z);
    if (glm::length(u) < 1e-6f || glm::length(v) < 1e-6f) return 0.0f;
    u = glm::normalize(u);
    v = glm::normalize(v);
    float cr = u.y * v.x - u.x * v.y;  // = cross((u.x,0,u.y), (v.x,0,v.y)).y
    return std::atan2(cr, glm::dot(u, v)) / (b - a);
}

glm::vec3 Trail::tangentAt(float s) const {
    const float h = 0.5f;  // m
    float a = std::max(s - h, 0.0f), b = std::min(s + h, length());
    glm::vec3 d = pointAt(b) - pointAt(a);
    float len = glm::length(d);
    return len > 1e-6f ? d / len : glm::vec3(0, 0, -1);
}
