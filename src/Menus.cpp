#include "Menus.h"

#include "Input.h"
#include "UI.h"

#include <algorithm>
#include <string>

namespace {
using Align = UI::Align;
using FontId = UI::FontId;

const glm::vec4 kPanel(0.06f, 0.08f, 0.12f, 0.80f);
const glm::vec4 kText(0.93f, 0.95f, 0.98f, 1.0f);
const glm::vec4 kMuted(0.66f, 0.72f, 0.80f, 1.0f);
const glm::vec4 kAccent(0.42f, 0.66f, 1.0f, 1.0f);

glm::vec4 fade(glm::vec4 c, float a) { return glm::vec4(glm::vec3(c), c.a * a); }

// Tecla num "keycap" (retangulo arredondado) + descricao a seguir.
// A descricao encolhe ate caber na largura disponivel.
void keyRow(UI& ui, float x, float y, float keyW, float avail, const char* key, const char* help, float a) {
    const float s = ui.scale();
    const float size = 16.0f;
    float lh = ui.lineHeight(FontId::Bold, size);
    float kw = std::max(ui.textWidth(FontId::Bold, size, key) + 16.0f * s, 34.0f * s);
    float kh = lh + 8.0f * s;
    ui.rect(x, y - 4.0f * s, kw, kh, 6.0f * s, glm::vec4(1, 1, 1, 0.10f * a));
    ui.text(FontId::Bold, size, x + 0.5f * kw, y, key, fade(kText, a), Align::Center);
    float hs = size;
    float room = avail - keyW;
    while (hs > 12.0f && ui.textWidth(FontId::Regular, hs, help) > room) hs -= 0.5f;
    ui.text(FontId::Regular, hs, x + keyW, y + 0.5f * (lh - ui.lineHeight(FontId::Regular, hs)), help,
            fade(kMuted, a));
}
}  // namespace

namespace Menus {

glm::vec4 startPanel(float fbW, float fbH) {
    float s = std::clamp(fbH / 900.0f, 0.5f, 4.0f);  // = UI::scale()
    float m = 36.0f * s;
    float w = std::clamp(0.38f * fbW, 520.0f * s, 640.0f * s);
    w = std::min(w, fbW - 2.0f * m);
    return glm::vec4(m, m, w, fbH - 2.0f * m);
}

bool drawStart(UI& ui, float a) {
    const float s = ui.scale();
    glm::vec4 P = startPanel(ui.width(), ui.height());
    const float pad = 40.0f * s;
    float x = P.x + pad, y = P.y + pad, cw = P.z - 2.0f * pad;

    // Painel semitransparente com sombra suave.
    ui.rect(P.x, P.y + 10.0f * s, P.z, P.w, 26.0f * s, glm::vec4(0, 0, 0, 0.35f * a), 40.0f * s);
    ui.rect(P.x, P.y, P.z, P.w, 26.0f * s, fade(kPanel, a));

    // Titulo
    ui.text(FontId::Title, 70, x - 4.0f * s, y, "BikeTrail", fade(kText, a));
    y += ui.lineHeight(FontId::Title, 70) + 2.0f * s;
    ui.text(FontId::Regular, 22, x, y, "Computação Gráfica — UBI", fade(kMuted, a));
    y += ui.lineHeight(FontId::Regular, 22) + 22.0f * s;
    ui.rect(x, y, cw, 2.0f * s, 1.0f * s, glm::vec4(1, 1, 1, 0.12f * a));
    y += 24.0f * s;

    // Controlos: lidos da tabela do Input (nunca ficam desatualizados).
    ui.text(FontId::Bold, 15, x, y, "CONTROLOS", fade(kAccent, a));
    y += ui.lineHeight(FontId::Bold, 15) + 14.0f * s;
    const float row = 34.0f * s, keyW = 118.0f * s;
    Input::KeyHelp keys[24];
    const char* groups[] = {"Câmara", "Trilho"};
    for (const char* g : groups) {
        int n = Input::keysInGroup(g, keys, 24);
        for (int i = 0; i < n; ++i, y += row) keyRow(ui, x, y, keyW, cw, keys[i].label, keys[i].help, a);
    }
    Input::KeyHelp esc = Input::keyHelp(Input::Action::Menu);
    keyRow(ui, x, y, keyW, cw, esc.label, esc.help, a);
    y += row;
    keyRow(ui, x, y, keyW, cw, "Rato", "olhar à volta (volta ao centro sozinho)", a);

    // Botao no fundo do painel (+ dica do Enter).
    const float bh = 64.0f * s;
    float by = P.y + P.w - pad - bh - 30.0f * s;
    bool clicked = ui.button("start", x, by, cw, bh, "Iniciar trilho", true, a);
    ui.text(FontId::Regular, 15, x + 0.5f * cw, by + bh + 10.0f * s, "Enter ou clique para começar",
            fade(kMuted, a), Align::Center);
    return clicked;
}

}  // namespace Menus
