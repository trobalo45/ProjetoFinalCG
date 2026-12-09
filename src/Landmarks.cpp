#include "Landmarks.h"

#include "Json.h"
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

glm::vec4 Landmarks::color(Landmark::Kind k) {
    switch (k) {
        case Landmark::Kind::Start: return glm::vec4(0.25f, 0.85f, 0.35f, 1.0f);   // como o TrailMap
        case Landmark::Kind::Finish: return glm::vec4(0.95f, 0.30f, 0.25f, 1.0f);
        case Landmark::Kind::Compass: return glm::vec4(1.0f, 0.62f, 0.22f, 1.0f);  // laranja: fora do mapa
        default: return glm::vec4(0.35f, 0.70f, 1.0f, 1.0f);                       // azul
    }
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
