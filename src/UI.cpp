#include "UI.h"

#include "Shader.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>

namespace {
// Paleta da UI (azul UBI, como a livery da bicicleta).
const glm::vec4 kBtn(0.16f, 0.20f, 0.27f, 0.92f), kBtnHover(0.22f, 0.28f, 0.38f, 0.95f),
    kBtnPress(0.10f, 0.13f, 0.18f, 0.95f);
const glm::vec4 kPrimary(0.05f, 0.24f, 0.50f, 1.0f), kPrimaryHover(0.10f, 0.34f, 0.66f, 1.0f),
    kPrimaryPress(0.03f, 0.17f, 0.36f, 1.0f);
}  // namespace

UI::UI() = default;

UI::~UI() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

bool UI::init() {
    // Inter (SIL OFL 1.1): Regular para o corpo, Bold para botoes, Black Italic
    // (a mesma dos autocolantes da bicicleta) para o titulo.
    if (!regular_.load("assets/fonts/Inter-Regular.ttf") || !bold_.load("assets/fonts/Inter-Bold.ttf") ||
        !title_.load("tools/livery_bike/Inter-BlackItalic.otf"))
        return false;
    prog_ = std::make_unique<GLSLProgram>();
    try {
        prog_->compileShader("shaders/ui.vert");
        prog_->compileShader("shaders/ui.frag");
        prog_->link();
    } catch (const GLSLProgramException& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return false;
    }
    // Um lote so com retangulos nao precisa de textura, mas o sampler tem de ter
    // uma valida (o driver do macOS avisa se a unidade 0 estiver vazia).
    const unsigned char white = 255;
    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 1, 1, 0, GL_RED, GL_UNSIGNED_BYTE, &white);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const GLsizei st = sizeof(Vertex);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)offsetof(Vertex, pos));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, st, (void*)offsetof(Vertex, uv));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, st, (void*)offsetof(Vertex, color));
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, st, (void*)offsetof(Vertex, shape));
    for (int i = 0; i < 4; ++i) glEnableVertexAttribArray(i);
    glBindVertexArray(0);
    return true;
}

Font& UI::font(FontId f) { return f == FontId::Bold ? bold_ : f == FontId::Title ? title_ : regular_; }

// ------------------------------------------------------------------ frame
void UI::begin(int fbW, int fbH, glm::vec2 mouse, bool mouseDown, bool pressed) {
    fbW_ = std::max(fbW, 1);
    fbH_ = std::max(fbH, 1);
    scale_ = std::clamp(float(fbH_) / 900.0f, 0.5f, 4.0f);
    mouse_ = mouse;
    mouseDown_ = mouseDown;
    pressed_ = pressed;
    verts_.clear();
    currentTex_ = 0;
    // A UI desenha-se por cima de tudo, sem profundidade nem culling, com blending.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    prog_->use();
    prog_->setUniform("uProjection", glm::ortho(0.0f, float(fbW_), float(fbH_), 0.0f));
    prog_->setUniform("uAtlas", 0);
}

void UI::end() {
    flush();
    // O clique so "pertence" a um botao enquanto o rato estiver carregado.
    if (!mouseDown_ && !pressed_) active_.clear();
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
}

void UI::flush() {
    if (verts_.empty()) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, currentTex_ ? currentTex_ : whiteTex_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    // STREAM: dados novos a cada frame (a UI e refeita sempre).
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts_.size() * sizeof(Vertex)), verts_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size()));
    glBindVertexArray(0);
    verts_.clear();
}

void UI::quad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
    verts_.insert(verts_.end(), {a, b, c, a, c, d});
}

// ------------------------------------------------------------------ primitivas
void UI::rect(float x, float y, float w, float h, float radius, const glm::vec4& color, float feather) {
    if (w <= 0.0f || h <= 0.0f) return;
    // O quad cresce 'feather' pixeis para fora, para a borda difusa caber.
    float e = std::max(feather, 1.0f);
    float hw = 0.5f * w, hh = 0.5f * h;
    glm::vec4 shape(hw, hh, std::min(radius, std::min(hw, hh)), e);
    glm::vec2 c(x + hw, y + hh);
    auto v = [&](float dx, float dy) { return Vertex{c + glm::vec2(dx, dy), glm::vec2(dx, dy), color, shape}; };
    quad(v(-hw - e, -hh - e), v(hw + e, -hh - e), v(hw + e, hh + e), v(-hw - e, hh + e));
}

float UI::lineHeight(FontId f, float size) {
    const Font::Atlas& a = font(f).atlas(size * scale_);
    return a.ascent - a.descent;
}

float UI::textWidth(FontId f, float size, const std::string& s) { return font(f).measure(size * scale_, s); }

float UI::text(FontId f, float size, float x, float y, const std::string& s, const glm::vec4& color, Align align) {
    Font& fn = font(f);
    const Font::Atlas& a = fn.atlas(size * scale_);
    if (a.tex == 0) return 0.0f;
    float w = fn.layout(a, s, 0.0f, 0.0f, nullptr);
    if (align == Align::Center) x -= 0.5f * w;
    else if (align == Align::Right) x -= w;
    // Lotes por textura: trocar de atlas obriga a desenhar o que ja estava.
    if (currentTex_ != a.tex) {
        flush();
        currentTex_ = a.tex;
    }
    std::vector<Font::Quad> qs;
    // Linha de base = topo + ascendente. Arredondada ao pixel: as letras ficam
    // sempre na mesma posicao vertical (sem tremer quando o texto se move).
    fn.layout(a, s, x, std::round(y + a.ascent), &qs);
    const glm::vec4 none(0.0f);  // feather = 0 -> o shader trata como texto
    for (const Font::Quad& q : qs) {
        quad(Vertex{{q.x0, q.y0}, {q.s0, q.t0}, color, none}, Vertex{{q.x1, q.y0}, {q.s1, q.t0}, color, none},
             Vertex{{q.x1, q.y1}, {q.s1, q.t1}, color, none}, Vertex{{q.x0, q.y1}, {q.s0, q.t1}, color, none});
    }
    return w;
}

// ------------------------------------------------------------------ HUD (Fase 7)
void UI::poly(const glm::vec2* pts, int n, const glm::vec4& color) {
    const glm::vec4 solid(0.0f, 0.0f, 0.0f, -1.0f);
    for (int i = 1; i + 1 < n; ++i)
        verts_.insert(verts_.end(), {Vertex{pts[0], glm::vec2(0.0f), color, solid},
                                     Vertex{pts[i], glm::vec2(0.0f), color, solid},
                                     Vertex{pts[i + 1], glm::vec2(0.0f), color, solid}});
}

void UI::imageCircle(GLuint tex, float cx, float cy, float r, glm::vec2 uvC, float uvR, float angle, float alpha) {
    if (currentTex_ != tex) {
        flush();
        currentTex_ = tex;
    }
    // Canto (dx, dy) do ecra (y para baixo) -> UV: a textura tem v para cima,
    // por isso dy troca de sinal; depois roda-se de 'angle'.
    float c = std::cos(angle), s = std::sin(angle);
    auto v = [&](float dx, float dy) {
        glm::vec2 q(dx / r * uvR, -dy / r * uvR);  // em unidades de UV, v para cima
        glm::vec2 rot(c * q.x - s * q.y, s * q.x + c * q.y);
        return Vertex{glm::vec2(cx + dx, cy + dy), uvC + rot, glm::vec4(1, 1, 1, alpha), glm::vec4(dx, dy, r, -2.0f)};
    };
    quad(v(-r, -r), v(r, -r), v(r, r), v(-r, r));
}

// ------------------------------------------------------------------ botoes
bool UI::hovering(float x, float y, float w, float h) const {
    return mouse_.x >= x && mouse_.x <= x + w && mouse_.y >= y && mouse_.y <= y + h;
}

bool UI::button(const std::string& id, float x, float y, float w, float h, const std::string& label, bool primary,
                float alpha) {
    bool inside = hovering(x, y, w, h);
    if (pressed_ && inside) active_ = id;  // o clique comecou neste botao
    bool isActive = active_ == id;
    bool held = isActive && mouseDown_ && inside;
    // Clique = largar dentro do botao onde o clique comecou.
    bool clicked = isActive && !mouseDown_ && inside;
    if (clicked) active_.clear();

    glm::vec4 c = primary ? (held ? kPrimaryPress : inside ? kPrimaryHover : kPrimary)
                          : (held ? kBtnPress : inside ? kBtnHover : kBtn);
    c.a *= alpha;
    float r = 10.0f * scale_;
    float dy = held ? 1.5f * scale_ : 0.0f;  // "afunda" ao carregar
    if (inside && !held) rect(x, y + 3.0f * scale_, w, h, r, glm::vec4(0, 0, 0, 0.25f * alpha), 8.0f * scale_);
    rect(x, y + dy, w, h, r, c);
    float size = 20.0f;
    text(FontId::Bold, size, x + 0.5f * w, y + dy + 0.5f * (h - lineHeight(FontId::Bold, size)), label,
         glm::vec4(1, 1, 1, alpha), Align::Center);
    return clicked;
}
