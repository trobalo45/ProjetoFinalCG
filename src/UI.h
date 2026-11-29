/*
 * UI - desenho 2D por cima da cena (Fase 6; vai ser reutilizado pelo HUD).
 *
 * Modo "imediato": em cada frame chama-se begin(), depois rect/text/button
 * (que so acrescentam vertices a um buffer) e end(), que desenha tudo.
 * Coordenadas em pixeis do FRAMEBUFFER (Retina: 2x os pontos da janela),
 * origem no canto superior esquerdo, y para baixo:
 *   projecao = ortho(0, largura, altura, 0)   -> 1 unidade = 1 pixel
 *
 * Tamanhos (texto, margens) em "pontos de desenho" multiplicados por
 * scale() = altura do framebuffer / 900: a UI mantem as proporcoes quando a
 * janela muda de tamanho (como nos menus de jogos).
 *
 * Um so shader (ui.vert/ui.frag) faz duas coisas, escolhidas por vertice:
 *   - retangulo de cantos arredondados: funcao de distancia (SDF) no
 *     fragment shader, com a transicao de 1 pixel (antialiasing) ou larga
 *     (sombra suave);
 *   - texto: quads do atlas do stb_truetype (canal R = cobertura).
 * Alpha blending: cor = a*src + (1-a)*dst (painel semitransparente).
 */
#pragma once

#include "Font.h"
#include "GLCommon.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class GLSLProgram;

class UI {
public:
    enum class FontId { Regular, Bold, Title };
    enum class Align { Left, Center, Right };

    UI();  // definido no .cpp: o unique_ptr<GLSLProgram> precisa do tipo completo
    UI(const UI&) = delete;
    UI& operator=(const UI&) = delete;
    ~UI();

    bool init();  // fontes (assets/fonts/), shader e VAO/VBO

    // Estado do rato deste frame (pixeis do framebuffer). pressed = clique
    // desde o ultimo frame (mesmo que ja tenha sido largado: cliques rapidos).
    void begin(int fbW, int fbH, glm::vec2 mouse, bool mouseDown, bool pressed);
    void end();

    float scale() const { return scale_; }
    float width() const { return float(fbW_); }
    float height() const { return float(fbH_); }

    // Retangulo de cantos arredondados (raio em pixeis). feather > 1 = borda
    // difusa (sombras).
    void rect(float x, float y, float w, float h, float radius, const glm::vec4& color, float feather = 1.0f);
    // Texto numa linha; (x, y) = canto superior esquerdo da linha (ou centro /
    // direita, conforme align). size em pontos de desenho. Devolve a largura (px).
    float text(FontId f, float size, float x, float y, const std::string& s, const glm::vec4& color,
               Align align = Align::Left);
    float textWidth(FontId f, float size, const std::string& s);
    float lineHeight(FontId f, float size);

    // Botao com estados normal / hover (rato por cima) / pressionado. Devolve
    // true no frame em que o clique e LARGADO dentro do botao (como nos
    // sistemas operativos: carregar e arrastar para fora cancela).
    bool button(const std::string& id, float x, float y, float w, float h, const std::string& label,
                bool primary = false, float alpha = 1.0f);
    bool hovering(float x, float y, float w, float h) const;

    // ---- Fase 7 (HUD) ----
    // Poligono convexo solido (leque a partir do 1.o ponto), em pixeis.
    void poly(const glm::vec2* pts, int n, const glm::vec4& color);
    void circle(float cx, float cy, float r, const glm::vec4& color) { rect(cx - r, cy - r, 2 * r, 2 * r, r, color); }
    // Textura (ex. o minimapa) num circulo de raio r centrado em (cx, cy). A
    // imagem mostrada e o circulo de raio uvRadius a volta de uvCenter (UV da
    // textura), rodado de 'angle' radianos (sentido anti-horario no ecra). As UV
    // rodam-se nos 4 cantos do quad (a rotacao e afim: a GPU interpola-a bem).
    void imageCircle(GLuint tex, float cx, float cy, float r, glm::vec2 uvCenter, float uvRadius, float angle,
                     float alpha = 1.0f);

private:
    struct Vertex {
        glm::vec2 pos;
        glm::vec2 uv;     // texto: UV do atlas | retangulo: posicao relativa ao centro (px)
        glm::vec4 color;
        glm::vec4 shape;  // retangulo: (meia largura, meia altura, raio, feather); texto: feather = 0
    };
    Font& font(FontId f);
    void flush();
    void quad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d);

    Font regular_, bold_, title_;
    std::unique_ptr<GLSLProgram> prog_;
    GLuint vao_ = 0, vbo_ = 0;
    std::vector<Vertex> verts_;
    GLuint currentTex_ = 0;  // atlas do lote atual (os retangulos nao usam textura)
    GLuint whiteTex_ = 0;    // 1x1: fica ligada quando o lote so tem retangulos
    int fbW_ = 1, fbH_ = 1;
    float scale_ = 1.0f;

    glm::vec2 mouse_{-1.0f};
    bool mouseDown_ = false, pressed_ = false;
    std::string active_;  // botao onde o clique comecou
};
