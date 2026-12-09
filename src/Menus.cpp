#include "Menus.h"

#include "Input.h"
#include "UI.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
void keyRow(UI& ui, float x, float y, float keyW, float avail, const char* key, const char* help, float a,
            float size = 16.0f) {
    const float s = ui.scale();
    float lh = ui.lineHeight(FontId::Bold, size);
    float kw = std::max(ui.textWidth(FontId::Bold, size, key) + 16.0f * s, 34.0f * s);
    float kh = lh + 8.0f * s;
    ui.rect(x, y - 4.0f * s, kw, kh, 6.0f * s, glm::vec4(1, 1, 1, 0.10f * a));
    ui.text(FontId::Bold, size, x + 0.5f * kw, y, key, fade(kText, a), Align::Center);
    float hs = size;
    float room = avail - keyW;
    while (hs > 11.0f && ui.textWidth(FontId::Regular, hs, help) > room) hs -= 0.5f;
    ui.text(FontId::Regular, hs, x + keyW, y + 0.5f * (lh - ui.lineHeight(FontId::Regular, hs)), help,
            fade(kMuted, a));
}

std::string g_subtitle, g_detail;  // setPlace()
}  // namespace

namespace Menus {

void setPlace(const std::string& subtitle, const std::string& detail) {
    g_subtitle = subtitle;
    g_detail = detail;
}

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
    if (g_subtitle.empty()) {
        ui.text(FontId::Regular, 22, x, y, "Computação Gráfica — UBI", fade(kMuted, a));
        y += ui.lineHeight(FontId::Regular, 22) + 22.0f * s;
    } else {
        // Onde e o trilho (Fase 9). O texto encolhe ate caber na largura do painel.
        auto fit = [&](UI::FontId f, float size, const std::string& t) {
            while (size > 12.0f && ui.textWidth(f, size, t) > cw) size -= 0.5f;
            return size;
        };
        float s1 = fit(FontId::Bold, 20, g_subtitle);
        ui.text(FontId::Bold, s1, x, y, g_subtitle, fade(kText, a));
        y += ui.lineHeight(FontId::Bold, s1) + 4.0f * s;
        float s2 = fit(FontId::Regular, 15, g_detail);
        ui.text(FontId::Regular, s2, x, y, g_detail, fade(kMuted, a));
        y += ui.lineHeight(FontId::Regular, s2) + 18.0f * s;
    }
    ui.rect(x, y, cw, 2.0f * s, 1.0f * s, glm::vec4(1, 1, 1, 0.12f * a));
    y += 24.0f * s;

    // Controlos: lidos da tabela do Input (nunca ficam desatualizados).
    ui.text(FontId::Bold, 15, x, y, "CONTROLOS", fade(kAccent, a));
    y += ui.lineHeight(FontId::Bold, 15) + 14.0f * s;
    // A lista tem de caber entre aqui e o botao: a altura de cada linha (e o
    // tamanho da letra) vem do espaco disponivel e do numero de teclas, por
    // isso acrescentar teclas a tabela nunca faz a lista passar por baixo do botao.
    const float bh = 64.0f * s;
    float by = P.y + P.w - pad - bh - 30.0f * s;
    Input::KeyHelp rows[40];
    int n = 0;
    const char* groups[] = {"Câmara", "Trilho", "HUD"};
    for (const char* g : groups) n += Input::keysInGroup(g, rows + n, 40 - n);
    rows[n++] = Input::keyHelp(Input::Action::ToggleTrees);
    rows[n++] = Input::keyHelp(Input::Action::Menu);
    rows[n++] = Input::KeyHelp{"Rato", "olhar à volta (volta ao centro sozinho)"};
    const float row = std::min(34.0f * s, (by - 16.0f * s - y) / float(n)), keyW = 118.0f * s;
    const float size = std::clamp(16.0f * row / (34.0f * s), 11.0f, 16.0f);
    for (int i = 0; i < n; ++i, y += row) keyRow(ui, x, y, keyW, cw, rows[i].label, rows[i].help, a, size);

    // Botao no fundo do painel (+ dica do Enter).
    bool clicked = ui.button("start", x, by, cw, bh, "Iniciar trilho", true, a);
    ui.text(FontId::Regular, 15, x + 0.5f * cw, by + bh + 10.0f * s, "Enter ou clique para começar",
            fade(kMuted, a), Align::Center);
    return clicked;
}

// Numero com virgula decimal (portugues): "%.2f" -> "1,23".
static std::string num(const char* fmt, float v) {
    char b[32];
    std::snprintf(b, sizeof(b), fmt, v);
    std::string s = b;
    for (char& c : s)
        if (c == '.') c = ',';
    return s;
}

glm::vec4 pausePanel(float fbW, float fbH) {
    float s = std::clamp(fbH / 900.0f, 0.5f, 4.0f);
    float m = 36.0f * s;
    float w = std::min(std::clamp(0.30f * fbW, 420.0f * s, 520.0f * s), fbW - 2.0f * m);
    float h = std::min(640.0f * s, fbH - 2.0f * m);
    return glm::vec4(m, 0.5f * (fbH - h), w, h);
}

// ---- Componentes partilhados pela pausa e pelos resultados ----
// Painel (com sombra) e titulo; devolve o y por baixo do titulo.
static float panelWithTitle(UI& ui, glm::vec4 P, float pad, const char* title, float a) {
    const float s = ui.scale();
    ui.rect(P.x, P.y + 10.0f * s, P.z, P.w, 26.0f * s, glm::vec4(0, 0, 0, 0.35f * a), 40.0f * s);
    ui.rect(P.x, P.y, P.z, P.w, 26.0f * s, fade(kPanel, a));
    ui.text(FontId::Title, 48, P.x + pad - 3.0f * s, P.y + pad, title, fade(kText, a));
    return P.y + pad + ui.lineHeight(FontId::Title, 48) + 18.0f * s;
}

struct SummaryRow { const char* label; std::string value; };
// Linhas "rotulo ............ valor"; devolve o y por baixo da ultima.
static float summaryRows(UI& ui, float x, float y, float cw, const SummaryRow* rows, int n, float a) {
    const float s = ui.scale();
    for (int i = 0; i < n; ++i) {
        ui.text(FontId::Regular, 18, x, y, rows[i].label, fade(kMuted, a));
        ui.text(FontId::Bold, 18, x + cw, y, rows[i].value, fade(kText, a), Align::Right);
        y += 34.0f * s;
    }
    return y;
}

static std::string mmss(float t) {
    char b[16];
    std::snprintf(b, sizeof(b), "%02d:%02d", int(t) / 60, int(t) % 60);
    return b;
}

PauseChoice drawPause(UI& ui, const RideSummary& r, float a) {
    const float s = ui.scale();
    glm::vec4 P = pausePanel(ui.width(), ui.height());
    const float pad = 36.0f * s;
    float x = P.x + pad, cw = P.z - 2.0f * pad;
    float y = panelWithTitle(ui, P, pad, "Pausa", a);

    // Resumo do percurso: rotulo a esquerda, valor a direita.
    float avg = r.time > 1.0f ? r.odometer / r.time * 3.6f : 0.0f;
    float pct = r.total > 0.0f ? 100.0f * r.distance / r.total : 0.0f;
    const SummaryRow rows[] = {
        {"Distância", num("%.2f", r.distance / 1000.0f) + " / " + num("%.2f", r.total / 1000.0f) + " km"},
        {"Percurso", num("%.0f", pct) + " %"},
        {"Tempo", mmss(r.time)},
        {"Velocidade média", num("%.1f", avg) + " km/h"},
        {"Altitude", num("%.0f", r.altitude) + " m"},
    };
    y = summaryRows(ui, x, y, cw, rows, 5, a);
    // Barra de progresso (mesmo azul do trilho percorrido no mapa).
    y += 6.0f * s;
    float bh = 8.0f * s;
    ui.rect(x, y, cw, bh, 0.5f * bh, glm::vec4(1, 1, 1, 0.12f * a));
    ui.rect(x, y, std::max(cw * std::clamp(pct / 100.0f, 0.0f, 1.0f), bh), bh, 0.5f * bh,
            glm::vec4(0.20f, 0.56f, 1.0f, a));
    y += bh + 26.0f * s;

    // Botoes (de cima para baixo); o principal e "Continuar".
    const float bhh = 56.0f * s, gap = 14.0f * s;
    PauseChoice c = PauseChoice::None;
    if (ui.button("p_continue", x, y, cw, bhh, "Continuar", true, a)) c = PauseChoice::Continue;
    y += bhh + gap;
    if (ui.button("p_restart", x, y, cw, bhh, "Recomeçar trilho", false, a)) c = PauseChoice::Restart;
    y += bhh + gap;
    if (ui.button("p_menu", x, y, cw, bhh, "Menu inicial", false, a)) c = PauseChoice::MainMenu;
    y += bhh + gap;
    if (ui.button("p_quit", x, y, cw, bhh, "Sair", false, a)) c = PauseChoice::Quit;
    y += bhh + 14.0f * s;
    ui.text(FontId::Regular, 15, x + 0.5f * cw, y, "Esc para continuar", fade(kMuted, a), Align::Center);
    return c;
}

EndChoice drawResults(UI& ui, const Results& r, float a) {
    const float s = ui.scale();
    // Altura pelo conteudo: titulo + 6 linhas + 2 botoes + dica (centrado no ecra).
    const float pad = 36.0f * s;
    const float content = ui.lineHeight(FontId::Title, 48) + 18.0f * s + 6 * 34.0f * s + 14.0f * s +
                          2 * 56.0f * s + 14.0f * s + 14.0f * s + ui.lineHeight(FontId::Regular, 15);
    const float w = std::min(520.0f * s, ui.width() - 72.0f * s);
    const float h = std::min(content + 2.0f * pad, ui.height() - 72.0f * s);
    glm::vec4 P(0.5f * (ui.width() - w), 0.5f * (ui.height() - h), w, h);
    float x = P.x + pad, cw = P.z - 2.0f * pad;
    float y = panelWithTitle(ui, P, pad, "Trilho concluído", a);
    float avg = r.time > 1.0f ? r.odometer / r.time * 3.6f : 0.0f;
    const SummaryRow rows[] = {
        {"Tempo total", mmss(r.time)},
        {"Distância", num("%.2f", r.distance / 1000.0f) + " km"},
        {"Velocidade média", num("%.1f", avg) + " km/h"},
        {"Velocidade máxima", num("%.1f", r.maxSpeed * 3.6f) + " km/h"},
        {"D+", "+" + num("%.0f", r.gain) + " m"},
        {"D−", "−" + num("%.0f", r.loss) + " m"},
    };
    y = summaryRows(ui, x, y, cw, rows, 6, a) + 14.0f * s;
    const float bh = 56.0f * s, gap = 14.0f * s;
    EndChoice c = EndChoice::None;
    if (ui.button("e_restart", x, y, cw, bh, "Recomeçar", true, a)) c = EndChoice::Restart;
    y += bh + gap;
    if (ui.button("e_menu", x, y, cw, bh, "Menu inicial", false, a)) c = EndChoice::MainMenu;
    y += bh + 14.0f * s;
    ui.text(FontId::Regular, 15, x + 0.5f * cw, y, "Enter para recomeçar", fade(kMuted, a), Align::Center);
    return c;
}

}  // namespace Menus
