/*
 * Menus - ecras 2D da maquina de estados (Fase 6), desenhados com a UI.
 *
 *   menu inicial: painel a esquerda com o titulo, os controlos (lidos do
 *                 modulo Input) e o botao "Iniciar trilho"; a direita a cena
 *                 3D real (bicicleta parada no inicio do trilho).
 *
 * As funcoes so desenham e devolvem o que o utilizador escolheu: a decisao de
 * mudar de estado fica no main (GameState).
 */
#pragma once

#include <glm/glm.hpp>

class UI;

namespace Menus {

// Retangulo (x, y, w, h) do painel do menu inicial, em pixeis do framebuffer.
// O main usa-o tambem para centrar a bicicleta na parte livre do ecra.
glm::vec4 startPanel(float fbW, float fbH);

// alpha: 1 = visivel; vai a 0 no desvanecimento da transicao.
// Devolve true quando "Iniciar trilho" e clicado (o Enter e tratado no main).
bool drawStart(UI& ui, float alpha);

}  // namespace Menus
