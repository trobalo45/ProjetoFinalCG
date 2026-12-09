#include "Landmarks.h"

#include "Json.h"
#include "Shader.h"
#include "Terrain.h"
#include "Trail.h"
#include "UI.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using FontId = UI::FontId;

namespace {
const glm::vec4 kPill(0.05f, 0.07f, 0.10f, 0.74f);
const glm::vec4 kLabelText(0.95f, 0.96f, 0.98f, 1.0f);
const glm::vec4 kOutline(0.04f, 0.05f, 0.08f, 0.95f);
glm::vec4 fade(glm::vec4 c, float a) { return glm::vec4(glm::vec3(c), c.a * a); }

// Mundo -> pixeis do framebuffer (origem em cima a esquerda, como a UI).
// false se o ponto estiver atras da camara.
bool project(const glm::mat4& vp, const glm::vec3& p, float W, float H, glm::vec2& out) {
    glm::vec4 c = vp * glm::vec4(p, 1.0f);
    if (c.w <= 1e-4f) return false;
    glm::vec3 n = glm::vec3(c) / c.w;
    out = glm::vec2((0.5f * n.x + 0.5f) * W, (0.5f - 0.5f * n.y) * H);
    return true;
}

// Retangulos ja ocupados por etiquetas: as seguintes procuram outro lado.
struct Placer {
    std::vector<glm::vec4> used;  // x0, y0, x1, y1
    bool freeAt(const glm::vec4& r) const {
        for (const glm::vec4& u : used)
            if (r.x < u.z && u.x < r.z && r.y < u.w && u.y < r.w) return false;
        return true;
    }
};

// Etiqueta com o anchor a esquerda (dx > 0), a direita (dx < 0) ou ao centro
// (dx == 0) do texto; devolve o retangulo ocupado.
glm::vec4 pillRect(UI& ui, glm::vec2 anchor, float dx, float dy, const std::string& text, float size) {
    const float s = ui.scale();
    float tw = ui.textWidth(FontId::Bold, size, text), lh = ui.lineHeight(FontId::Bold, size);
    float w = tw + 12.0f * s, h = lh + 4.0f * s;
    float x0 = dx > 0 ? anchor.x + dx : dx < 0 ? anchor.x + dx - w : anchor.x - 0.5f * w;
    float y0 = anchor.y + dy - 0.5f * h;
    return glm::vec4(x0, y0, x0 + w, y0 + h);
}
void drawPill(UI& ui, const glm::vec4& r, const std::string& text, float size, float a) {
    const float s = ui.scale(), h = r.w - r.y;
    ui.rect(r.x, r.y, r.z - r.x, h, 0.5f * h, fade(kPill, a));
    ui.text(FontId::Bold, size, r.x + 6.0f * s, r.y + 2.0f * s, text, fade(kLabelText, a));
}
// Tenta direita, esquerda, e depois por cima/baixo de cada lado; sem lugar livre
// fica so o marcador (sem nome), em vez de nomes uns por cima dos outros.
bool placeLabel(UI& ui, Placer& pl, glm::vec2 anchor, float gap, const std::string& text, float size, float a) {
    const float lh = ui.lineHeight(FontId::Bold, size) + 6.0f * ui.scale();
    const glm::vec2 tries[] = {{gap, 0}, {-gap, 0}, {gap, -lh}, {gap, lh}, {-gap, -lh}, {-gap, lh}};
    for (const glm::vec2& t : tries) {
        glm::vec4 r = pillRect(ui, anchor, t.x, t.y, text, size);
        if (!pl.freeAt(r)) continue;
        pl.used.push_back(r);
        drawPill(ui, r, text, size, a);
        return true;
    }
    return false;
}
}  // namespace

Landmarks::~Landmarks() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool Landmarks::load(const std::string& path, const Terrain& terrain) {
    JsonValue root;
    std::string err;
    if (!parseJsonFile(path, root, &err)) {
        std::fprintf(stderr, "Pontos de referencia: %s\n", err.c_str());
        return false;
    }
    // As coordenadas locais sao relativas ao centro do recorte: so servem para o
    // terreno com esse centro (o JSON guarda-o para se poder confirmar).
    const TerrainConfig& cfg = terrain.config();
    const JsonValue& c = root["center"];
    if (!cfg.georeferenced || std::fabs(c[0].number() - cfg.centerX) > 0.5 ||
        std::fabs(c[1].number() - cfg.centerY) > 0.5) {
        std::fprintf(stderr, "Pontos de referencia: %s nao corresponde ao terreno (centro diferente)\n",
                     path.c_str());
        return false;
    }
    auto read = [&](const JsonValue& list, Landmark::Kind kind, std::vector<Landmark>& out) {
        for (size_t i = 0; i < list.size(); ++i) {
            const JsonValue& l = list[i];
            Landmark m;
            m.name = l["name"].string();
            m.type = l["type"].string();
            m.osm = l["osm"].string();
            m.kind = kind;
            float x = float(l["local"][0].number()), z = float(l["local"][1].number());
            // Fora do terreno (a Torre): fica a altitude 0, so a direcao interessa.
            m.pos = glm::vec3(x, terrain.contains(x, z) ? terrain.surfaceHeightAt(x, z) : 0.0f, z);
            out.push_back(m);
        }
    };
    // A partida/chegada (se ja existirem) ficam no fim da lista.
    std::vector<Landmark> ends;
    for (const Landmark& l : places_)
        if (l.kind != Landmark::Kind::Place) ends.push_back(l);
    places_.clear();
    compass_.clear();
    read(root["landmarks"], Landmark::Kind::Place, places_);
    read(root["compass"], Landmark::Kind::Compass, compass_);
    places_.insert(places_.end(), ends.begin(), ends.end());
    std::printf("Pontos de referencia: %zu no terreno + %zu na bussola (%s, (c) OpenStreetMap contributors)\n",
                places_.size() - ends.size(), compass_.size(), path.c_str());
    return true;
}

void Landmarks::setTrailEnds(const Trail& trail) {
    places_.erase(std::remove_if(places_.begin(), places_.end(),
                                 [](const Landmark& l) { return l.kind != Landmark::Kind::Place; }),
                  places_.end());
    if (trail.samples().empty()) return;
    Landmark a, b;
    a.name = "Partida";
    a.kind = Landmark::Kind::Start;
    a.pos = trail.samples().front().pos;
    b.name = "Chegada";
    b.kind = Landmark::Kind::Finish;
    b.pos = trail.samples().back().pos;
    places_.push_back(a);
    places_.push_back(b);
}

glm::vec4 Landmarks::bounds() const {
    glm::vec4 b(1e9f, 1e9f, -1e9f, -1e9f);
    for (const Landmark& l : places_) {
        b.x = std::min(b.x, l.pos.x);
        b.y = std::min(b.y, l.pos.z);
        b.z = std::max(b.z, l.pos.x);
        b.w = std::max(b.w, l.pos.z);
    }
    return b;
}

glm::vec4 Landmarks::color(Landmark::Kind k) {
    switch (k) {
        case Landmark::Kind::Start: return glm::vec4(0.25f, 0.85f, 0.35f, 1.0f);   // como o TrailMap
        case Landmark::Kind::Finish: return glm::vec4(0.95f, 0.30f, 0.25f, 1.0f);
        case Landmark::Kind::Compass: return glm::vec4(1.0f, 0.62f, 0.22f, 1.0f);  // laranja: fora do mapa
        default: return glm::vec4(0.35f, 0.70f, 1.0f, 1.0f);                       // azul
    }
}

void Landmarks::label(UI& ui, glm::vec2 anchor, float dx, const std::string& text, float size, float alpha) {
    drawPill(ui, pillRect(ui, anchor, dx, 0.0f, text, size), text, size, alpha);
}

glm::vec4 Landmarks::labelRect(UI& ui, glm::vec2 anchor, float dx, float dy, const std::string& text, float size) {
    return pillRect(ui, anchor, dx, dy, text, size);
}

void Landmarks::drawLabel(UI& ui, const glm::vec4& rect, const std::string& text, float size, float alpha) {
    drawPill(ui, rect, text, size, alpha);
}

std::string Landmarks::distanceText(float m) {
    char b[32];
    if (m < 950.0f) {
        std::snprintf(b, sizeof b, "%.0f m", std::round(m / 10.0f) * 10.0f);
    } else {
        std::snprintf(b, sizeof b, "%.1f km", m / 1000.0f);
        for (char* p = b; *p; ++p)
            if (*p == '.') *p = ',';  // virgula decimal (portugues)
    }
    return b;
}

float Landmarks::fadeAt(float d) const {
    float f0 = fadeStart * maxDistance;
    if (d <= f0) return 1.0f;
    return std::clamp(1.0f - (d - f0) / (maxDistance - f0), 0.0f, 1.0f);
}

// ------------------------------------------------------------------ 3D
void Landmarks::renderPoles(GLSLProgram& prog, const glm::mat4& viewProj, const glm::vec3& camPos, float proj11,
                            float fbH, float alpha) {
    verts_.clear();
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec4 ca, glm::vec4 cb) {
        verts_.push_back({a, ca});
        verts_.push_back({b, ca});
        verts_.push_back({c, cb});
        verts_.push_back({a, ca});
        verts_.push_back({c, cb});
        verts_.push_back({d, cb});
    };
    for (const Landmark& l : places_) {
        if (l.kind != Landmark::Kind::Place) continue;
        glm::vec2 toCam(camPos.x - l.pos.x, camPos.z - l.pos.z);
        float dh = glm::length(toCam);
        float a = fadeAt(dh) * alpha;
        if (a <= 0.0f) continue;
        glm::vec3 top = l.pos + glm::vec3(0, poleHeight, 0);
        // Billboard a volta do eixo vertical: o "lado" do quad e horizontal e
        // perpendicular a direcao da camara, por isso o poste fica sempre de frente.
        glm::vec2 h = dh > 1e-3f ? toCam / dh : glm::vec2(1, 0);
        glm::vec3 side(-h.y, 0.0f, h.x);
        // Largura constante no ecra: 1 px a distancia d mede 2 d / (H * proj11) m.
        auto mPerPx = [&](const glm::vec3& p) { return 2.0f * glm::length(camPos - p) / (fbH * proj11); };
        glm::vec3 base = l.pos - glm::vec3(0, 2.0f, 0);  // enterrado 2 m: sem "pe" no ar em declive
        float wb = 0.5f * poleWidthPx * mPerPx(base), wt = 0.5f * poleWidthPx * mPerPx(top);
        glm::vec4 cBase(0.95f, 0.96f, 1.0f, 0.25f * a), cTop(0.95f, 0.96f, 1.0f, 0.90f * a);
        quad(base - side * wb, base + side * wb, top + side * wt, top - side * wt, cBase, cTop);
        // "Cabeca" do alfinete: losango de ~4 larguras, na cor dos pontos do mapa.
        float r = 2.2f * poleWidthPx * mPerPx(top);
        glm::vec4 cc = color(l.kind);
        cc.a *= a;
        glm::vec3 up(0, r, 0);
        quad(top - up, top + side * r, top + up, top - side * r, cc, cc);
    }
    if (verts_.empty()) return;
    if (!vao_) {
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
        glEnableVertexAttribArray(1);
    }
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts_.size() * sizeof(Vertex)), verts_.data(), GL_STREAM_DRAW);
    prog.use();
    prog.setUniform("uMVP", viewProj);
    // Transparente e SEM nevoeiro (o shader do mapa nao o tem): ve-se por cima
    // da neblina ao longe. Com depth test (um monte a frente tapa-o), sem
    // escrever profundidade (nao tapa o que se desenhar depois).
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size()));
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void Landmarks::drawLabels3D(UI& ui, const glm::mat4& viewProj, const glm::vec3& camPos, const Terrain& terrain,
                             float alpha) const {
    const float s = ui.scale(), W = ui.width(), H = ui.height();
    Placer pl;
    // Mais perto primeiro: em caso de sobreposicao fica o nome do mais proximo.
    std::vector<const Landmark*> order;
    for (const Landmark& l : places_)
        if (l.kind == Landmark::Kind::Place) order.push_back(&l);
    std::sort(order.begin(), order.end(), [&](const Landmark* a, const Landmark* b) {
        return glm::length(a->pos - camPos) < glm::length(b->pos - camPos);
    });
    for (const Landmark* l : order) {
        glm::vec3 top = l->pos + glm::vec3(0, poleHeight, 0);
        float dh = glm::length(glm::vec2(top.x - camPos.x, top.z - camPos.z));
        float a = fadeAt(dh) * alpha;
        glm::vec2 p;
        if (a <= 0.01f || !project(viewProj, top, W, H, p)) continue;
        if (p.x < -50.0f * s || p.x > W + 50.0f * s || p.y < 0.0f || p.y > H) continue;
        // Tapado pelo relevo? Amostra-se o segmento camara -> topo do poste: se o
        // terreno passar por cima do segmento em algum ponto, o nome nao aparece
        // (o poste, com depth test, tambem fica tapado). Amostras em u = (k/N)^2:
        // mais densas perto da camara, onde uma encosta a 10-40 m tapa muito
        // (com passos iguais de 3 km / 64 = 47 m, a encosta ao lado escapava).
        bool hidden = false;
        const int N = 96;
        for (int k = 1; k < N && !hidden; ++k) {
            float u = float(k) / float(N);
            glm::vec3 q = glm::mix(camPos, top, u * u);
            hidden = terrain.contains(q.x, q.z) && terrain.surfaceHeightAt(q.x, q.z) > q.y;
        }
        if (hidden) continue;
        std::string text = l->name + " · " + distanceText(glm::length(l->pos - camPos));
        glm::vec4 r = pillRect(ui, p, 0.0f, -18.0f * s, text, 14);
        if (!pl.freeAt(r)) r = pillRect(ui, p, 0.0f, -18.0f * s - (r.w - r.y) - 4.0f * s, text, 14);
        if (!pl.freeAt(r)) continue;
        pl.used.push_back(r);
        drawPill(ui, r, text, 14, a);
    }
}

// ------------------------------------------------------------------ mapa da pausa
void Landmarks::drawOnMap(UI& ui, const glm::mat4& viewProj, float a) const {
    const float s = ui.scale(), W = ui.width(), H = ui.height();
    Placer pl;
    // Partida/chegada primeiro (sao as mais importantes no mapa do trilho).
    std::vector<const Landmark*> order;
    for (const Landmark& l : places_)
        if (l.kind != Landmark::Kind::Place) order.push_back(&l);
    for (const Landmark& l : places_)
        if (l.kind == Landmark::Kind::Place) order.push_back(&l);
    // 1.o todos os discos (e o lugar que ocupam), depois os nomes: assim nenhum
    // nome fica por baixo de um disco desenhado mais tarde.
    std::vector<std::pair<const Landmark*, glm::vec3>> shown;  // (ponto, (x, y, raio))
    for (const Landmark* l : order) {
        glm::vec2 p;
        if (!project(viewProj, l->pos, W, H, p)) continue;
        float rr = 7.0f * s;
        if (l->kind == Landmark::Kind::Place) {  // a partida/chegada ja sao discos do TrailMap
            ui.circle(p.x, p.y, rr + 2.0f * s, fade(kOutline, a));
            ui.circle(p.x, p.y, rr, fade(color(l->kind), a));
        } else {
            rr = 12.0f * s;
        }
        pl.used.push_back(glm::vec4(p.x - rr, p.y - rr, p.x + rr, p.y + rr));
        shown.emplace_back(l, glm::vec3(p, rr));
    }
    for (const auto& [l, p] : shown) placeLabel(ui, pl, glm::vec2(p), p.z + 6.0f * s, l->name, 14, a);
}

void Landmarks::drawAttribution(UI& ui, bool osm, float a) {
    const float s = ui.scale();
    std::string t = osm ? "Terreno: DGT, LiDAR 2 m (CC BY 4.0) · Pontos: © OpenStreetMap contributors (ODbL)"
                        : "Terreno provisório (gerado)";
    glm::vec2 anchor(ui.width() - 14.0f * s, ui.height() - 22.0f * s);
    glm::vec4 r = pillRect(ui, anchor, -1e-3f, 0.0f, t, 12);
    const float h = r.w - r.y;
    ui.rect(r.x, r.y, r.z - r.x, h, 0.5f * h, fade(kPill, a));
    ui.text(FontId::Regular, 12, r.x + 6.0f * s, r.y + 2.0f * s, t, fade(glm::vec4(0.80f, 0.84f, 0.90f, 1.0f), a));
}
