#include "Hud.h"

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
    time += dt;
    odometer += std::fabs(ride.speed) * dt;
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

void drawMinimap(UI& ui, const Minimap& map, const glm::vec3& riderPos, float bearing, bool northUp, float a) {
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
