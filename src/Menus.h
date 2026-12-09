/*
 * Menus - ecras 2D da maquina de estados (Fase 6), desenhados com a UI.
 *
 *   menu inicial: painel a esquerda com o titulo, os controlos (lidos do
 *                 modulo Input) e o botao "Iniciar trilho"; a direita a cena
 *                 3D real (bicicleta parada no inicio do trilho).
 *
 *   pausa:        painel a esquerda com o resumo do percurso e os botoes
 *                 Continuar / Recomecar trilho / Menu inicial / Sair; a direita
 *                 o jogo visto de cima (camara TopDown + TrailMap).
 *
 * As funcoes so desenham e devolvem o que o utilizador escolheu: a decisao de
 * mudar de estado fica no main (GameState).
 */
#pragma once

#include <string>

#include <glm/glm.hpp>

class UI;

namespace Menus {

// Retangulo (x, y, w, h) do painel do menu inicial, em pixeis do framebuffer.
// O main usa-o tambem para centrar a bicicleta na parte livre do ecra.
glm::vec4 startPanel(float fbW, float fbH);

// alpha: 1 = visivel; vai a 0 no desvanecimento da transicao.
// Devolve true quando "Iniciar trilho" e clicado (o Enter e tratado no main).
bool drawStart(UI& ui, float alpha);
// Fase 9: subtitulo do menu inicial (onde e o trilho) e 2.a linha (coordenadas
// da partida). Vazios = o subtitulo antigo ("Computacao Grafica — UBI").
void setPlace(const std::string& subtitle, const std::string& detail);

// Resumo mostrado na pausa.
struct RideSummary {
    float distance = 0.0f, total = 0.0f;  // m (posicao no trilho / comprimento)
    float odometer = 0.0f;                // m percorridos (conta voltas e marcha-atras)
    float time = 0.0f;                    // s a andar (sem pausas)
    float altitude = 0.0f;                // m
};
enum class PauseChoice { None, Continue, Restart, MainMenu, Quit };

// Resultados do fim do trilho (Fase 7).
struct Results {
    float time = 0.0f, distance = 0.0f, odometer = 0.0f, maxSpeed = 0.0f;  // s, m, m, m/s
    float gain = 0.0f, loss = 0.0f;                                        // D+ / D- (m)
};
enum class EndChoice { None, Restart, MainMenu };
// Painel centrado com os resultados e os botoes Recomecar / Menu inicial
// (os mesmos componentes da pausa: painel, linhas rotulo/valor, botoes).
EndChoice drawResults(UI& ui, const Results& r, float alpha);

// Painel da pausa (mesma largura do do menu, centrado na vertical).
glm::vec4 pausePanel(float fbW, float fbH);
PauseChoice drawPause(UI& ui, const RideSummary& r, float alpha);

}  // namespace Menus
