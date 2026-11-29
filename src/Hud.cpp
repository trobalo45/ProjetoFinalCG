#include "Hud.h"

#include "Minimap.h"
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
