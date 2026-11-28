/*
 * Input - callbacks GLFW de teclado e rato.
 *
 * Os callbacks so registam o estado (teclas em baixo, teclas acabadas de
 * premir, delta do rato). A logica (mover a camara, wireframe, ...) fica no
 * ciclo principal, que consulta este estado uma vez por frame. Assim:
 *   - o movimento continuo (WASD) usa isDown() e e suave/independente da
 *     taxa de repeticao do teclado do sistema;
 *   - as acoes "toggle" (F, R) usam wasPressed(), que so e verdade uma vez
 *     por cada vez que a tecla e premida.
 */
#pragma once

#include <glm/glm.hpp>

struct GLFWwindow;

namespace Input {
void install(GLFWwindow* window);  // regista os callbacks e captura o cursor

bool isDown(int key);
bool wasPressed(int key);          // consome o evento
glm::vec2 consumeMouseDelta();     // movimento do rato desde a ultima chamada

// Tamanho do framebuffer (pixeis reais, 2x no Retina) atualizado pelo callback.
int framebufferWidth();
int framebufferHeight();
}  // namespace Input
