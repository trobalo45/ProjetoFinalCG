#include "Hud.h"

#include "Landmarks.h"
#include "Minimap.h"
#include "Ride.h"
#include "Trail.h"
#include "UI.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
using Align = UI::Align;
using FontId = UI::FontId;

const glm::vec4 kPanel(0.06f, 0.08f, 0.12f, 0.80f);
const glm::vec4 kText(0.93f, 0.95f, 0.98f, 1.0f);
const glm::vec4 kMuted(0.66f, 0.72f, 0.80f, 1.0f);
const glm::vec4 kNorth(1.0f, 0.42f, 0.30f, 1.0f);   // N a vermelho, como numa bussola
const glm::vec4 kArrow(1.0f, 0.78f, 0.15f, 1.0f);   // amarelo, igual a seta da pausa

glm::vec4 fade(glm::vec4 c, float a) { return glm::vec4(glm::vec3(c), c.a * a); }

// Medidas do minimapa (pontos de desenho; x escala).
const float kMapR = 118.0f;   // raio do mapa
const float kRing = 26.0f;    // largura do anel da bussola
const float kMargin = 26.0f;  // margem ao canto
const float kLabelH = 40.0f;  // espaco para o rumo por cima

// Pontos de referencia no minimapa e na bussola (Fase 9). Mesma regra das marcas
// da bussola: um ponto com rumo b (visto do ciclista) aparece no angulo b - rot,
// contado de cima no sentido dos ponteiros; a distancia escala por R / raio.
// Os nomes sao texto da UI, sempre direitos (tambem em heading-up).
// Primeiro as formas (losango da Torre no anel, setas no bordo, discos dentro),
// cujo lugar fica reservado; depois os nomes, cada um no primeiro lugar livre
// (sem tapar formas nem outros nomes, e dentro do circulo) ou nenhum.
void drawMinimapLandmarks(UI& ui, const Landmarks& lm, glm::vec2 c, float R, float ring, float radiusMeters,
                          const glm::vec3& rider, float rot, float a) {
    const float s = ui.scale();
    const glm::vec4 kDark(0.02f, 0.03f, 0.05f, 0.95f * a);
    auto dirOf = [&](const glm::vec3& p, float& d) {
        glm::vec2 rel(p.x - rider.x, p.z - rider.z);
        d = glm::length(rel);
        float ang = std::atan2(rel.x, -rel.y) - rot;  // rumo: norte = -Z, este = +X
        return glm::vec2(std::sin(ang), -std::cos(ang));
    };
    std::vector<glm::vec4> used;
    auto reserve = [&](glm::vec2 p, float r) { used.push_back(glm::vec4(p - glm::vec2(r), p + glm::vec2(r))); };
    auto isFree = [&](const glm::vec4& r) {
        for (const glm::vec4& u : used)
            if (r.x < u.z && u.x < r.z && r.y < u.w && u.y < r.w) return false;
        // Dentro do circulo do mapa (os 4 cantos).
        for (glm::vec2 q : {glm::vec2(r.x, r.y), glm::vec2(r.z, r.y), glm::vec2(r.x, r.w), glm::vec2(r.z, r.w)})
            if (glm::length(q - c) > R - 2.0f * s) return false;
        return true;
    };
    struct Item { float d; glm::vec2 dir, p; std::string text; bool edge; };
    std::vector<Item> labels;

    // Bussola: a Torre (fora do mapa) como losango no anel.
    for (const Landmark& l : lm.compass()) {
        float d;
        glm::vec2 dir = dirOf(l.pos, d), p = c + dir * (R + 0.5f * ring), n(-dir.y, dir.x);
        for (float k : {1.0f, 0.0f}) {  // contorno escuro, depois a cor
            float r = (6.5f + 2.0f * k) * s;
            glm::vec2 q[4] = {p + dir * r, p + n * r, p - dir * r, p - n * r};
            ui.poly(q, 4, k > 0 ? kDark : fade(Landmarks::color(l.kind), a));
        }
        labels.push_back({-1.0f, dir, p, l.name + " " + Landmarks::distanceText(d), true});  // -1: primeiro
    }
    for (const Landmark& l : lm.places()) {
        float d;
        glm::vec2 dir = dirOf(l.pos, d);
        if (d < 0.92f * radiusMeters) {
            // Dentro do circulo: disco + nome (a partida/chegada ja sao discos do mapa).
            glm::vec2 p = c + dir * (d / radiusMeters * R);
            float rr = 5.0f * s;
            if (l.kind == Landmark::Kind::Place) {
                ui.circle(p.x, p.y, rr + 1.5f * s, kDark);
                ui.circle(p.x, p.y, rr, fade(Landmarks::color(l.kind), a));
            } else {
                rr = 8.0f * s;
            }
            reserve(p, rr);
            labels.push_back({d, dir, p, l.name, false});
        } else {
            // Fora: seta no bordo, a apontar para la.
            glm::vec2 n(-dir.y, dir.x);
            for (float k : {1.0f, 0.0f}) {
                float w = (5.5f + 1.5f * k) * s;
                glm::vec2 tip = c + dir * (R - (3.0f - k) * s), back = c + dir * (R - (15.0f + 1.5f * k) * s);
                glm::vec2 tri[3] = {tip, back + n * w, back - n * w};
                ui.poly(tri, 3, k > 0 ? kDark : fade(Landmarks::color(l.kind), a));
            }
            reserve(c + dir * (R - 9.0f * s), 8.0f * s);
            if (d < 6000.0f) labels.push_back({d, dir, c + dir * R, l.name + " " + Landmarks::distanceText(d), true});
        }
    }
    // Nomes: Torre, depois do mais perto para o mais longe.
    std::sort(labels.begin(), labels.end(), [](const Item& x, const Item& y) { return x.d < y.d; });
    for (const Item& it : labels) {
        glm::vec4 r(0.0f);
        bool ok = false;
        if (it.edge) {
            // Junto ao bordo, com o texto virado para o centro; se estiver ocupado,
            // um pouco mais para dentro.
            for (float in : {24.0f, 44.0f}) {
                glm::vec2 anchor = c + it.dir * (R - in * s);
                r = Landmarks::labelRect(ui, anchor, it.dir.x > 0.0f ? -1.0f : 1.0f, 0.0f, it.text, 12);
                if ((ok = isFree(r))) break;
            }
        } else {
            for (float side : {1.0f, -1.0f}) {
                r = Landmarks::labelRect(ui, it.p, side * 13.0f * s, 0.0f, it.text, 12);
                if ((ok = isFree(r))) break;
            }
        }
        if (!ok) continue;
        used.push_back(r);
        Landmarks::drawLabel(ui, r, it.text, 12, a);
    }
}
}  // namespace

namespace Hud {

// ------------------------------------------------------------------ estatisticas
float slopeAt(const Trail& trail, float s, float hw) {
    float L = trail.length();
    float a = std::clamp(s - hw, 0.0f, L), b = std::clamp(s + hw, 0.0f, L);
    glm::vec3 pa = trail.pointAt(a), pb = trail.pointAt(b);
    float horiz = glm::length(glm::vec2(pb.x - pa.x, pb.z - pa.z));
    return horiz > 0.5f ? (pb.y - pa.y) / horiz : 0.0f;
}

void Stats::update(float dt, const Ride& ride, const Trail& trail, bool moving) {
    // Altitude do EIXO do trilho (sem o desvio lateral): assim D+/D- batem com as
    // estatisticas do trilho (Trail::printStats) quando se percorre o trilho todo.
    float alt = trail.pointAt(ride.s).y;
    // Declive no sentido do movimento: (h(s+5) - h(s-5)) / distancia horizontal,
    // com o sinal da velocidade (em marcha-atras uma subida e uma descida).
    float dir = ride.speed < 0.0f ? -1.0f : 1.0f;
    float target = dir * slopeAt(trail, ride.s);
    if (!started) {
        started = true;
        lastAlt = alt;
        lastS = ride.s;
        slope = target;
        return;
    }
    if (!moving) return;
    time += double(dt);
    odometer += std::fabs(double(ride.speed)) * double(dt);
    maxSpeed = std::max(maxSpeed, std::fabs(ride.speed));
    // Saltos de s (Backspace, loop: do fim para o inicio) nao contam como subida.
    if (std::fabs(ride.s - lastS) < 5.0f) {
        float d = alt - lastAlt;
        if (d > 0.0f) gain += d;
        else loss -= d;
    }
    lastAlt = alt;
    lastS = ride.s;
    // Filtro de 1a ordem (tau = 0.6 s, independente dos FPS): a janela de +-5 m ja
    // tira os vincos dos triangulos; isto tira o resto do "tremor" do numero.
    slope += (target - slope) * (1.0f - std::exp(-dt / 0.6f));
}

// Histerese: so muda quando v se afasta mais de 0.6 do valor mostrado.
static int hysteresis(float v, int shown, bool init) {
    if (!init || std::fabs(v - float(shown)) > 0.6f) return int(std::lround(v));
    return shown;
}

static std::string fmt(const char* f, float v) {
    char b[48];
    std::snprintf(b, sizeof(b), f, v);
    std::string s = b;
    for (char& c : s)
        if (c == '.') c = ',';  // virgula decimal
    return s;
}

// ------------------------------------------------------------------ painel de dados
void drawDataPanel(UI& ui, Display& d, const Stats& st, float speedMs, float altitude, float distance, float total,
                   float a) {
    const float s = ui.scale();
    d.speed = hysteresis(std::fabs(speedMs) * 3.6f, d.speed, d.init);
    d.alt = hysteresis(altitude, d.alt, d.init);
    d.slope = hysteresis(st.slope * 100.0f, d.slope, d.init);
    d.init = true;

    const float w = 330.0f * s, h = 214.0f * s, m = 26.0f * s;
    const float x = m, y = ui.height() - m - h, pad = 20.0f * s;
    ui.rect(x, y + 6.0f * s, w, h, 22.0f * s, glm::vec4(0, 0, 0, 0.28f * a), 30.0f * s);
    ui.rect(x, y, w, h, 22.0f * s, fade(kPanel, a));

    // Velocidade (grande) e declive (com sinal, cor e seta) na 1.a linha.
    float cx = x + pad, cy = y + pad - 6.0f * s;
    std::string v = std::to_string(d.speed);
    float vw = ui.text(FontId::Title, 60, cx, cy, v, fade(kText, a));
    float lh60 = ui.lineHeight(FontId::Title, 60);
    ui.text(FontId::Bold, 16, cx + vw + 8.0f * s, cy + lh60 - ui.lineHeight(FontId::Bold, 16) - 10.0f * s, "km/h",
            fade(kMuted, a));
    // Declive: subida a laranja, descida a azul, plano (|d| < 1%) neutro.
    glm::vec4 sc = d.slope >= 1 ? glm::vec4(1.0f, 0.62f, 0.25f, 1.0f)
                 : d.slope <= -1 ? glm::vec4(0.45f, 0.75f, 1.0f, 1.0f) : kText;
    const char* arrow = d.slope >= 1 ? "↗ " : d.slope <= -1 ? "↘ " : "→ ";
    // Sinal de menos tipografico (U+2212), da mesma largura que o "+".
    std::string slopeText = std::string(arrow) + (d.slope > 0 ? "+" : d.slope < 0 ? "−" : "") +
                            std::to_string(std::abs(d.slope)) + " %";
    float sx = x + w - pad;
    ui.text(FontId::Bold, 28, sx, cy + 12.0f * s, slopeText, fade(sc, a), Align::Right);
    ui.text(FontId::Regular, 13, sx, cy + 12.0f * s + ui.lineHeight(FontId::Bold, 28), "declive", fade(kMuted, a),
            Align::Right);

    // Grelha 2 x 2: rotulo pequeno + valor.
    float gy = y + pad + lh60 + 4.0f * s;
    ui.rect(x + pad, gy, w - 2.0f * pad, 1.5f * s, 0.5f * s, glm::vec4(1, 1, 1, 0.10f * a));
    gy += 12.0f * s;
    int mins = int(st.time) / 60, secs = int(st.time) % 60;
    char tb[16];
    std::snprintf(tb, sizeof(tb), "%02d:%02d", mins, secs);
    struct Cell { const char* label; std::string value; } cells[4] = {
        {"ALTITUDE", std::to_string(d.alt) + " m"},
        {"DISTÂNCIA", fmt("%.2f", distance / 1000.0f) + " / " + fmt("%.2f", total / 1000.0f) + " km"},
        {"TEMPO", tb},
        {"D+ / D−", "+" + std::to_string(int(std::lround(st.gain))) + " / −" + std::to_string(int(std::lround(st.loss))) + " m"},
    };
    const float colW = 0.5f * (w - 2.0f * pad), rowH = 48.0f * s;
    for (int i = 0; i < 4; ++i) {
        float px = x + pad + (i % 2) * colW, py = gy + (i / 2) * rowH;
        ui.text(FontId::Bold, 11, px, py, cells[i].label, fade(kMuted, a));
        ui.text(FontId::Bold, 18, px, py + 15.0f * s, cells[i].value, fade(kText, a));
    }
}

// ------------------------------------------------------------------ perfil de elevacao
void Profile::build(const Trail& trail, int n) {
    pts.clear();
    total = std::max(trail.length(), 1.0f);
    minAlt = 1e9f;
    maxAlt = -1e9f;
    for (int i = 0; i <= n; ++i) {
        float s = total * float(i) / float(n);
        float a = trail.pointAt(s).y;
        pts.emplace_back(s, a);
        minAlt = std::min(minAlt, a);
        maxAlt = std::max(maxAlt, a);
    }
}

float Profile::altitudeAt(float s) const {
    if (pts.size() < 2) return 0.0f;
    float u = std::clamp(s / total, 0.0f, 1.0f) * float(pts.size() - 1);
    size_t i = std::min(size_t(u), pts.size() - 2);
    return glm::mix(pts[i].y, pts[i + 1].y, u - float(i));
}

void drawProfile(UI& ui, const Profile& prof, float sNow, float a) {
    if (prof.pts.size() < 2) return;
    const float sc = ui.scale(), m = 26.0f * sc;
    // Largura: ate 540 pontos, centrado, sem entrar no painel de dados (que acaba
    // em 26 + 330 pontos) nem no canto direito.
    const float dataRight = (26.0f + 330.0f + 16.0f) * sc;
    float w = 540.0f * sc, h = 96.0f * sc;
    float x = 0.5f * (ui.width() - w);
    if (x < dataRight) {
        x = dataRight;
        w = std::max(ui.width() - dataRight - m, 160.0f * sc);
    }
    const float y = ui.height() - m - h;
    ui.rect(x, y + 6.0f * sc, w, h, 18.0f * sc, glm::vec4(0, 0, 0, 0.25f * a), 26.0f * sc);
    ui.rect(x, y, w, h, 18.0f * sc, fade(kPanel, a));

    // Area do grafico (por dentro do painel) e mapeamento (s, alt) -> pixeis.
    const float gx = x + 54.0f * sc, gw = w - 54.0f * sc - 16.0f * sc;
    const float gy = y + 14.0f * sc, gh = h - 14.0f * sc - 26.0f * sc;
    const float span = std::max(prof.maxAlt - prof.minAlt, 1.0f);
    auto P = [&](float s, float alt) {
        return glm::vec2(gx + gw * s / prof.total, gy + gh * (1.0f - (alt - prof.minAlt) / span));
    };
    const float base = gy + gh;
    const glm::vec4 doneFill(0.20f, 0.56f, 1.0f, 0.55f * a), todoFill(1, 1, 1, 0.16f * a);
    const glm::vec4 doneLine(0.35f, 0.68f, 1.0f, a), todoLine(1, 1, 1, 0.75f * a);
    const float lw = 1.1f * sc;  // meia espessura da linha

    // Um troco [p, q] do perfil: area (trapezio ate a base) + linha (quad fino).
    auto segment = [&](glm::vec2 p, glm::vec2 q, bool done) {
        glm::vec2 area[4] = {glm::vec2(p.x, base), p, q, glm::vec2(q.x, base)};
        ui.poly(area, 4, done ? doneFill : todoFill);
        glm::vec2 d = q - p;
        float len = glm::length(d);
        if (len < 1e-3f) return;
        glm::vec2 n = glm::vec2(-d.y, d.x) / len * lw;
        glm::vec2 line[4] = {p - n, q - n, q + n, p + n};
        ui.poly(line, 4, done ? doneLine : todoLine);
    };
    // Corta o troco que contem o ciclista: a parte antes fica "percorrida".
    for (size_t i = 0; i + 1 < prof.pts.size(); ++i) {
        const glm::vec2 &A = prof.pts[i], &B = prof.pts[i + 1];
        if (B.x <= sNow) segment(P(A.x, A.y), P(B.x, B.y), true);
        else if (A.x >= sNow) segment(P(A.x, A.y), P(B.x, B.y), false);
        else {
            float t = (sNow - A.x) / (B.x - A.x);
            glm::vec2 M(sNow, glm::mix(A.y, B.y, t));
            segment(P(A.x, A.y), P(M.x, M.y), true);
            segment(P(M.x, M.y), P(B.x, B.y), false);
        }
    }
    // Marcador: linha vertical + ponto amarelo na posicao atual.
    glm::vec2 cur = P(std::clamp(sNow, 0.0f, prof.total), prof.altitudeAt(sNow));
    ui.rect(cur.x - 0.75f * sc, gy - 4.0f * sc, 1.5f * sc, base - gy + 4.0f * sc, 0.5f * sc, glm::vec4(1, 1, 1, 0.6f * a));
    ui.circle(cur.x, cur.y, 6.5f * sc, glm::vec4(0.05f, 0.07f, 0.10f, 0.9f * a));
    ui.circle(cur.x, cur.y, 4.5f * sc, fade(kArrow, a));

    // Rotulos minimos: altitude max (em cima) e min (em baixo) a esquerda,
    // distancia total a direita, por baixo do grafico.
    char b[32];
    std::snprintf(b, sizeof(b), "%d m", int(std::lround(prof.maxAlt)));
    ui.text(FontId::Bold, 12, gx - 8.0f * sc, gy - 6.0f * sc, b, fade(kMuted, a), Align::Right);
    std::snprintf(b, sizeof(b), "%d m", int(std::lround(prof.minAlt)));
    ui.text(FontId::Bold, 12, gx - 8.0f * sc, base - ui.lineHeight(FontId::Bold, 12) + 4.0f * sc, b, fade(kMuted, a),
            Align::Right);
    ui.text(FontId::Bold, 12, gx + gw, base + 6.0f * sc, fmt("%.2f km", prof.total / 1000.0f), fade(kMuted, a),
            Align::Right);
    ui.text(FontId::Bold, 12, gx, base + 6.0f * sc, "0", fade(kMuted, a));
}

float bearingDeg(const glm::vec3& d) {
    float b = glm::degrees(std::atan2(d.x, -d.z));
    return b < 0.0f ? b + 360.0f : b;
}

std::string headingLabel(float b) {
    static const char* names[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    int i = int(std::floor((b + 22.5f) / 45.0f)) % 8;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s %d°", names[i], int(std::lround(b)) % 360);
    return buf;
}

glm::vec4 minimapRect(float fbW, float fbH) {
    float s = std::clamp(fbH / 900.0f, 0.5f, 4.0f);
    float d = 2.0f * (kMapR + kRing) * s;
    return glm::vec4(fbW - kMargin * s - d, kMargin * s, d, d + kLabelH * s);
}

void drawMinimap(UI& ui, const Minimap& map, const glm::vec3& riderPos, float bearing, bool northUp, float a,
                 const Landmarks* lm) {
    if (!map.valid()) return;
    const float s = ui.scale();
    glm::vec4 box = minimapRect(ui.width(), ui.height());
    const float R = kMapR * s, ring = kRing * s;
    const float cx = box.x + 0.5f * box.z, cy = box.y + kLabelH * s + R + ring;

    // Rumo por cima, numa "pastilha".
    std::string lab = headingLabel(bearing);
    float tw = ui.textWidth(FontId::Bold, 18, lab);
    float ph = ui.lineHeight(FontId::Bold, 18) + 10.0f * s;
    ui.rect(cx - 0.5f * tw - 14.0f * s, box.y, tw + 28.0f * s, ph, 0.5f * ph, fade(kPanel, a));
    ui.text(FontId::Bold, 18, cx, box.y + 5.0f * s, lab, fade(kText, a), Align::Center);

    // Anel da bussola (disco escuro) com sombra, e um fio claro a volta do mapa.
    ui.circle(cx, cy + 6.0f * s, R + ring, glm::vec4(0, 0, 0, 0.30f * a));
    ui.circle(cx, cy, R + ring, fade(kPanel, a));
    ui.circle(cx, cy, R + 2.0f * s, glm::vec4(1, 1, 1, 0.35f * a));

    // Mapa: textura do FBO (norte para cima). Heading-up: roda-se de -rumo para
    // a direcao do ciclista ficar para cima; north-up: sem rotacao.
    float rot = northUp ? 0.0f : glm::radians(bearing);
    float radiusMeters = 0.46f * map.sideMeters;  // o circulo mostra ~700 m de diametro
    ui.imageCircle(map.texture(), cx, cy, R, map.uvCenter(riderPos), map.uvRadius(radiusMeters), -rot, a);

    // Marcas da bussola: o rumo b aparece no angulo (b - rot) a partir de cima,
    // no sentido dos ponteiros do relogio: posicao = c + r (sin, -cos).
    const float rm = R + 0.5f * ring;
    for (int b = 0; b < 360; b += 30) {
        float ang = glm::radians(float(b)) - rot;
        glm::vec2 dir(std::sin(ang), -std::cos(ang));
        if (b % 90 == 0) {
            static const char* card[] = {"N", "E", "S", "O"};
            const char* t = card[b / 90];
            float lh = ui.lineHeight(FontId::Bold, 16);
            glm::vec2 p = glm::vec2(cx, cy) + dir * rm;
            ui.text(FontId::Bold, 16, p.x, p.y - 0.5f * lh, t, fade(b == 0 ? kNorth : kText, a), Align::Center);
        } else {
            // Traco radial: quad estreito de r0 a r1 (perpendicular = (-dir.y, dir.x)).
            glm::vec2 n(-dir.y, dir.x);
            float r0 = R + 0.30f * ring, r1 = R + 0.70f * ring, w = 1.2f * s;
            glm::vec2 c(cx, cy);
            glm::vec2 q[4] = {c + dir * r0 - n * w, c + dir * r1 - n * w, c + dir * r1 + n * w, c + dir * r0 + n * w};
            ui.poly(q, 4, fade(kMuted, a));
        }
    }

    if (lm) drawMinimapLandmarks(ui, *lm, glm::vec2(cx, cy), R, ring, radiusMeters, riderPos, rot, a);

    // Seta do ciclista no centro: para cima em heading-up; rodada do rumo em north-up.
    float ang = northUp ? glm::radians(bearing) : 0.0f;
    glm::vec2 f(std::sin(ang), -std::cos(ang)), side(-f.y, f.x), c(cx, cy);
    auto arrow = [&](float L, const glm::vec4& col) {
        glm::vec2 tip = c + f * (0.60f * L), back = c - f * (0.40f * L), notch = c - f * (0.12f * L);
        glm::vec2 t1[3] = {tip, back + side * (0.42f * L), notch};
        glm::vec2 t2[3] = {tip, notch, back - side * (0.42f * L)};
        ui.poly(t1, 3, col);
        ui.poly(t2, 3, col);
    };
    arrow(34.0f * s, glm::vec4(0.05f, 0.07f, 0.10f, 0.9f * a));
    arrow(26.0f * s, fade(kArrow, a));
}

}  // namespace Hud
