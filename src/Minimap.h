/*
 * Minimap - render-to-texture da vista de cima (Fase 7, HUD).
 *
 * A vista de cima (camara TopDown ortografica, como no fundo da pausa) e
 * desenhada para um FRAMEBUFFER OBJECT com uma textura de cor (512^2) e um
 * renderbuffer de profundidade, em vez de diretamente no ecra. Depois a
 * textura e desenhada pela UI num circulo (UI::imageCircle). Vantagens sobre
 * um 2.o viewport direto no ecra (ver NOTAS.md):
 *   - recorte CIRCULAR com borda suave (um viewport e sempre retangular);
 *   - resolucao propria (512^2, independente da janela) e mipmaps;
 *   - pode ser atualizado MENOS vezes do que o ecra (ex. 20 Hz): entre
 *     atualizacoes a imagem guardada continua a ser mostrada;
 *   - a rotacao do heading-up e o pequeno deslocamento do ciclista desde a
 *     ultima atualizacao fazem-se ao desenhar (nas UV), a cada frame: o mapa
 *     roda e anda suave mesmo atualizado a 20 Hz.
 *
 * O mapa e sempre renderizado NORTE PARA CIMA (-Z em cima, +X a direita) e
 * centrado no ciclista no instante da atualizacao.
 */
#pragma once

#include "GLCommon.h"

#include <glm/glm.hpp>

class Minimap {
public:
    Minimap() = default;
    Minimap(const Minimap&) = delete;
    Minimap& operator=(const Minimap&) = delete;
    ~Minimap();

    bool init(int size = 512);

    // A imagem precisa de ser refeita? (frequencia maxima rateHz; 0 = sempre)
    bool due(double now) const { return !valid_ || rateHz <= 0.0f || now - lastUpdate_ >= 1.0 / rateHz; }

    // Liga o FBO (viewport = textura) e limpa-o. Desenha-se a cena com a matriz
    // devolvida por viewProj(center), depois chama-se end().
    void begin(const glm::vec3& center, double now);
    void end(int restoreW, int restoreH);
    void invalidate() { valid_ = false; }

    // view (de cima, norte para cima) e projecao ortografica (lado = sideMeters).
    glm::mat4 view(const glm::vec3& center) const;
    glm::mat4 projection() const;
    glm::mat4 viewProj(const glm::vec3& center) const { return projection() * view(center); }
    float metersPerPixel() const { return sideMeters / float(size_); }

    // Para desenhar: centro (UV) correspondente a posicao ATUAL do ciclista
    // (compensa o que andou desde a ultima atualizacao) e raio (UV) de um
    // circulo com 'radiusMeters'.
    glm::vec2 uvCenter(const glm::vec3& current) const;
    float uvRadius(float radiusMeters) const { return radiusMeters / sideMeters; }

    GLuint texture() const { return tex_; }
    int size() const { return size_; }
    bool valid() const { return valid_; }

    float sideMeters = 760.0f;  // lado do quadrado renderizado (o circulo mostra ~700 m)
    float rateHz = 20.0f;       // atualizacoes por segundo (0 = todos os frames)

private:
    GLuint fbo_ = 0, tex_ = 0, depth_ = 0;
    float savedClear_[4] = {0, 0, 0, 1};  // cor de fundo do ecra (reposta no end)
    int size_ = 0;
    glm::vec3 center_{0.0f};
    double lastUpdate_ = -1e9;
    bool valid_ = false;
};
