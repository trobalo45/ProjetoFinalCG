#include "Input.h"

#include "GLCommon.h"  // GLEW antes do GLFW
#include <GLFW/glfw3.h>

namespace {
bool g_down[GLFW_KEY_LAST + 1] = {};
bool g_pressed[GLFW_KEY_LAST + 1] = {};
glm::vec2 g_mouseDelta(0.0f);
double g_lastX = 0.0, g_lastY = 0.0;
bool g_firstMouse = true;  // evita um "salto" na primeira leitura do cursor
int g_fbW = 1, g_fbH = 1;

void keyCallback(GLFWwindow*, int key, int, int action, int) {
    if (key < 0 || key > GLFW_KEY_LAST) return;  // teclas desconhecidas vem como -1
    if (action == GLFW_PRESS) {
        g_down[key] = true;
        g_pressed[key] = true;
    } else if (action == GLFW_RELEASE) {
        g_down[key] = false;
    }
}

void cursorCallback(GLFWwindow*, double x, double y) {
    if (g_firstMouse) {
        g_lastX = x;
        g_lastY = y;
        g_firstMouse = false;
    }
    g_mouseDelta += glm::vec2(float(x - g_lastX), float(y - g_lastY));
    g_lastX = x;
    g_lastY = y;
}

// No Retina o framebuffer tem mais pixeis do que a janela (em "pontos"):
// o viewport tem de usar o tamanho do framebuffer, senao so se desenha 1/4.
void framebufferCallback(GLFWwindow*, int w, int h) {
    g_fbW = w;
    g_fbH = h;
    glViewport(0, 0, w, h);
}
}  // namespace

namespace Input {
void install(GLFWwindow* window) {
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetFramebufferSizeCallback(window, framebufferCallback);
    glfwGetFramebufferSize(window, &g_fbW, &g_fbH);

    // Cursor escondido e "preso" a janela: movimento ilimitado para a camara.
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
}

bool isDown(int key) { return key >= 0 && key <= GLFW_KEY_LAST && g_down[key]; }

bool wasPressed(int key) {
    if (key < 0 || key > GLFW_KEY_LAST || !g_pressed[key]) return false;
    g_pressed[key] = false;
    return true;
}

glm::vec2 consumeMouseDelta() {
    glm::vec2 d = g_mouseDelta;
    g_mouseDelta = glm::vec2(0.0f);
    return d;
}

int framebufferWidth() { return g_fbW; }
int framebufferHeight() { return g_fbH; }
}  // namespace Input
