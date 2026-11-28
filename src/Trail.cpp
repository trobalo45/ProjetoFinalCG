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
}

// ------------------------------------------------------------------ carregar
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
        control_.emplace_back(x, terrain.heightAt(x, z), z);
    }
    if (control_.size() < 2) {
        std::fprintf(stderr, "Trilho %s: precisa de pelo menos 2 pontos\n", path.c_str());
        return false;
    }

    spline_ = makeSpline(splineKind, control_);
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
        smp.pos = glm::vec3(p.x, terrain.heightAt(p.x, p.z), p.z);  // colar ao relevo
        smp.splineT = spline_->T(t);
    }
    // Distancias acumuladas e direcao do trilho ja assente.
    for (size_t i = 0; i < samples_.size(); ++i) {
        TrailSample& smp = samples_[i];
        if (i == 0) {
            smp.s = smp.sH = 0.0f;
        } else {
            glm::vec3 d = smp.pos - samples_[i - 1].pos;
            smp.s = samples_[i - 1].s + glm::length(d);
            smp.sH = samples_[i - 1].sH + std::sqrt(d.x * d.x + d.z * d.z);
        }
        size_t a = (i == 0) ? 0 : i - 1, b = std::min(i + 1, samples_.size() - 1);
        smp.dir = glm::normalize(samples_[b].pos - samples_[a].pos);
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

void Trail::renderDebug(GLSLProgram& prog, const glm::mat4& viewProj, float pixelScale) const {
    if (!debugVao_) return;
    prog.use();
    prog.setUniform("uMVP", viewProj);
    glBindVertexArray(debugVao_);
    // Trilho assente (vermelho) e curva P(t) sem assentar (amarelo).
    prog.setUniform("uRound", false);
    prog.setUniform("uColor", glm::vec3(1.0f, 0.15f, 0.1f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_ + nCurve_, nDraped_);
    prog.setUniform("uColor", glm::vec3(1.0f, 0.9f, 0.1f));
    glDrawArrays(GL_LINE_STRIP, nCtrl_, nCurve_);
    // Pontos de controlo: GL_POINTS grandes e redondos (o tamanho e em pixeis do
    // framebuffer, por isso escala com o Retina).
    prog.setUniform("uRound", true);
    prog.setUniform("uPointSize", 14.0f * pixelScale);
    prog.setUniform("uColor", glm::vec3(0.1f, 0.5f, 1.0f));
    glDrawArrays(GL_POINTS, 0, nCtrl_);
    glBindVertexArray(0);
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
size_t Trail::sampleIndexAt(float s, float& frac) const {
    if (samples_.size() < 2) {
        frac = 0.0f;
        return 0;
    }
    s = std::clamp(s, 0.0f, samples_.back().s);
    auto it = std::upper_bound(samples_.begin(), samples_.end(), s,
                               [](float v, const TrailSample& smp) { return v < smp.s; });
    size_t i = std::min(size_t(std::max<long>(long(it - samples_.begin()) - 1, 0)), samples_.size() - 2);
    float ds = samples_[i + 1].s - samples_[i].s;
    frac = ds > 0.0f ? (s - samples_[i].s) / ds : 0.0f;
    return i;
}

glm::vec3 Trail::pointAt(float s) const {
    if (samples_.empty()) return glm::vec3(0.0f);
    float f;
    size_t i = sampleIndexAt(s, f);
    if (samples_.size() < 2) return samples_[0].pos;
    return glm::mix(samples_[i].pos, samples_[i + 1].pos, f);
}

glm::vec3 Trail::tangentAt(float s) const {
    if (samples_.size() < 2) return glm::vec3(0, 0, -1);
    float f;
    size_t i = sampleIndexAt(s, f);
    return glm::normalize(glm::mix(samples_[i].dir, samples_[i + 1].dir, f));
}
