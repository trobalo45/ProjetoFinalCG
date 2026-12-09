/*
 * TrailMap - o trilho desenhado "como num mapa" por cima da vista de cima
 * (Fase 6: fundo do menu de pausa; vai ser a base do minimapa do HUD).
 *
 * Desenha-se no MUNDO (a mesma cena, com outra matriz view/projection: a
 * camara TopDown, ortografica), por cima do terreno (sem depth test):
 *   - o trilho como uma linha grossa: o ja percorrido (s < s_ciclista) a azul,
 *     o que falta a branco, com um contorno escuro para contrastar com a relva;
 *   - o inicio (verde) e o fim (vermelho) como discos;
 *   - uma seta na posicao e na direcao do ciclista.
 * As larguras sao dadas em PIXEIS e convertidas para metros com a escala da
 * projecao ortografica (metros por pixel = 2 * meia-altura / altura do
 * framebuffer): a linha tem sempre a mesma espessura no ecra, seja qual for o
 * zoom. Por isso a malha e refeita sempre que se desenha (~2 k triangulos).
 */
#pragma once

#include "GLCommon.h"

#include <glm/glm.hpp>
#include <vector>

class Trail;
class GLSLProgram;

class TrailMap {
public:
    TrailMap() = default;
    TrailMap(const TrailMap&) = delete;
    TrailMap& operator=(const TrailMap&) = delete;
    ~TrailMap();

    // metersPerPixel: escala da vista (ortografica). riderPos/riderDir: posicao
    // e direcao (horizontal) do ciclista. riderS: distancia ja percorrida.
    void draw(GLSLProgram& prog, const glm::mat4& viewProj, const Trail& trail, float riderS,
              const glm::vec3& riderPos, const glm::vec3& riderDir, float metersPerPixel);

    float lineWidthPx = 7.0f;
    float outlinePx = 3.0f;
    float arrowPx = 34.0f;
    // false no minimapa: a seta e desenhada pelo HUD a cada frame (o FBO pode
    // ser atualizado so a 20 Hz e a seta tem de rodar suave).
    bool drawArrow = true;
    // false no minimapa (Fase 10): a partida e a chegada so aparecem no mapa da pausa.
    bool drawEnds = true;

private:
    struct Vertex { glm::vec3 pos; glm::vec4 color; };
    void strip(const std::vector<glm::vec3>& pts, float width, const std::vector<glm::vec4>& colors);
    void disc(const glm::vec3& c, float r, const glm::vec4& color);
    void triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec4& color);

    std::vector<Vertex> verts_;
    GLuint vao_ = 0, vbo_ = 0;
};
