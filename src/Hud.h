/*
 * Hud - informacao por cima do jogo (Fase 7), desenhada com a UI da Fase 6.
 *
 *   canto superior direito: minimapa circular (textura do FBO do Minimap) com
 *                           uma bussola a volta (N/E/S/O, marcas a cada 30
 *                           graus) e o rumo por cima ("NE 47°"); heading-up por
 *                           omissao (o mapa e o anel rodam), north-up com O.
 *
 * So aparece no estado JOGO; entra com fade (alpha). Tamanhos em pontos de
 * desenho x UI::scale() -> adapta-se a janela e ao Retina.
 */
#pragma once

#include <glm/glm.hpp>
#include <string>

class UI;
class Minimap;

namespace Hud {

// Rumo (graus, 0 = norte, sentido horario) de uma direcao no mundo
// (norte = -Z, este = +X): atan2(x, -z).
float bearingDeg(const glm::vec3& dir);
// "NE 47°": ponto cardeal/colateral (rosa dos ventos de 8 pontos) + graus.
std::string headingLabel(float bearing);

// Minimapa + bussola. riderPos: posicao atual do ciclista (o mapa compensa o
// que andou desde a ultima atualizacao do FBO); bearing: rumo em graus.
void drawMinimap(UI& ui, const Minimap& map, const glm::vec3& riderPos, float bearing, bool northUp, float alpha);

// Retangulo (x, y, w, h) ocupado pelo minimapa (para os outros elementos nao o taparem).
glm::vec4 minimapRect(float fbW, float fbH);

}  // namespace Hud
