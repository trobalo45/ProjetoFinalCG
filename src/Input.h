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
    Wireframe, ReloadShaders, TrailDebug, Help,
    // menus (Fase 6): Esc abre/fecha a pausa (ja nao sai da app); Enter confirma
    Menu, Confirm,
    // extras
    TrailRenderMode, Carve, ToggleSkybox, ToggleBob, ToggleView, ToggleBike, ToggleLivery,
    // HUD (Fase 7)
    ToggleHud, ToggleNorthUp,
    // pontos de referencia (Fase 9)
    ToggleLandmarks,
    Count
};

void install(GLFWwindow* window);  // regista os callbacks e captura o cursor
// false: ignora teclado e rato (modo screenshot: a janela ganha o foco ao abrir
// e uma tecla carregada nesse momento mudava a imagem, ex. F = wireframe).
void setEnabled(bool enabled);

bool isDown(Action a);
bool wasPressed(Action a);       // consome o evento

glm::vec2 consumeMouseDelta();   // movimento do rato (pixeis) desde a ultima chamada
double secondsSinceMouseMoved();

// ---- Rato para a UI (Fase 6) ----
// Cursor "preso" (jogo: movimento ilimitado para a camara, invisivel) ou
// livre e visivel (menus). Ao prender de novo, o primeiro delta e ignorado
// (senao a camara dava um salto do tamanho do movimento feito no menu).
void setCursorCaptured(bool captured);
bool cursorCaptured();
// Posicao do cursor em pixeis do FRAMEBUFFER (Retina: 2x os "pontos" da
// janela), origem no canto superior esquerdo: as mesmas coordenadas da UI.
glm::vec2 cursorPos();
bool mouseDown();                // botao esquerdo em baixo
bool mouseClicked();             // botao esquerdo carregado desde a ultima chamada (consome)

// Lista de teclas (para o menu inicial): um grupo da tabela, como pares
// (tecla, descricao). Gerada da mesma tabela que a ajuda (H).
struct KeyHelp { const char* label; const char* help; };
int keysInGroup(const char* group, KeyHelp* out, int max);
KeyHelp keyHelp(Action a);

void printHelp();                // lista de teclas na consola (gerada da tabela)

// Tamanho do framebuffer (pixeis reais, 2x no Retina) atualizado pelo callback.
int framebufferWidth();
int framebufferHeight();

}  // namespace Input
