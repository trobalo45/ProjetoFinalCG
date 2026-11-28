/*
 * Input - callbacks GLFW de teclado e rato -> ACOES.
 *
 * Todo o mapeamento tecla -> acao esta numa unica tabela (Input.cpp). O resto
 * da aplicacao nunca pergunta "a tecla W esta em baixo?", pergunta "a acao
 * Forward esta ativa?". Vantagens: mudar uma tecla e mexer numa linha; a
 * ajuda (H) e gerada da mesma tabela, por isso nunca fica desatualizada.
 *
 * Os callbacks so registam estado; a logica corre no ciclo principal, que
 * consulta este estado uma vez por frame:
 *   - isDown(a): acoes continuas (acelerar, andar) -> suaves e independentes
 *     da taxa de repeticao do teclado do sistema;
 *   - wasPressed(a): acoes "toggle" (pausa, Tab...), verdadeiras uma vez por
 *     cada vez que a tecla e premida (o evento e consumido).
 */
#pragma once

#include <glm/glm.hpp>

struct GLFWwindow;

namespace Input {

enum class Action {
    // movimento (o significado depende do modo de camara)
    Forward, Back, Left, Right, Up, Down, Fast,
    // simulacao do trilho
    ToggleCamera, ToggleAutopilot, SpeedUp, SpeedDown, Pause, Restart, ToggleLoop,
    // geral
    Wireframe, ReloadShaders, TrailDebug, Help, Quit,
    // extras
    TrailRenderMode, Carve, ToggleSkybox, ToggleBob, ToggleView, ToggleBike, ToggleLivery,
    Count
};

void install(GLFWwindow* window);  // regista os callbacks e captura o cursor

bool isDown(Action a);
bool wasPressed(Action a);       // consome o evento

glm::vec2 consumeMouseDelta();   // movimento do rato (pixeis) desde a ultima chamada
double secondsSinceMouseMoved();

void printHelp();                // lista de teclas na consola (gerada da tabela)

// Tamanho do framebuffer (pixeis reais, 2x no Retina) atualizado pelo callback.
int framebufferWidth();
int framebufferHeight();

}  // namespace Input
