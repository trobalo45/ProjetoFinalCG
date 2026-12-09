#include "Input.h"

#include "GLCommon.h"  // GLEW antes do GLFW
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
using Input::Action;
constexpr int kNumActions = int(Action::Count);

// ---------------------------------------------------------------- tabela de teclas
// Uma acao pode ter ate 2 teclas e/ou um caracter. O '+' e o '-' sao lidos como
// CARACTERES (glfwSetCharCallback) e nao como teclas: os codigos de tecla do
// GLFW seguem a posicao no teclado americano, e num teclado portugues o '+'
// esta noutro sitio. O caracter respeita o layout do sistema (e o teclado numerico).
struct Binding {
    Action action;
    int keys[2];        // GLFW_KEY_* (0 = nenhuma)
    unsigned ch;        // caracter unicode (0 = nenhum)
    const char* label;  // como aparece na ajuda
    const char* help;
    const char* group;
};

// Textos em UTF-8 (com acentos): sao mostrados no menu inicial (fonte Inter)
// e na consola (H). O grupo "Câmara" + "Trilho" + Esc e o que o menu lista.
const Binding kBindings[] = {
    {Action::ToggleCamera, {GLFW_KEY_TAB, 0}, 0, "Tab", "câmara: trilho / livre", "Câmara"},
    {Action::ToggleView, {GLFW_KEY_V, 0}, 0, "V", "trilho: 1.ª pessoa / 3.ª pessoa", "Câmara"},
    {Action::ToggleAutopilot, {GLFW_KEY_P, 0}, 0, "P", "piloto automático: auto / manual", "Trilho"},
    {Action::SpeedUp, {0, 0}, '+', "+", "auto: mais 2 km/h", "Trilho"},
    {Action::SpeedDown, {0, 0}, '-', "-", "auto: menos 2 km/h", "Trilho"},
    {Action::Forward, {GLFW_KEY_W, GLFW_KEY_UP}, 0, "W / ↑", "manual: acelerar · livre: frente", "Trilho"},
    {Action::Back, {GLFW_KEY_S, GLFW_KEY_DOWN}, 0, "S / ↓", "manual: travar e marcha-atrás · livre: trás", "Trilho"},
    {Action::Left, {GLFW_KEY_A, GLFW_KEY_LEFT}, 0, "A / ←", "manual: desviar para a esquerda · livre: esquerda", "Trilho"},
    {Action::Right, {GLFW_KEY_D, GLFW_KEY_RIGHT}, 0, "D / →", "manual: desviar para a direita · livre: direita", "Trilho"},
    {Action::Pause, {GLFW_KEY_SPACE, 0}, 0, "Espaço", "parar / continuar a simulação", "Trilho"},
    {Action::Restart, {GLFW_KEY_BACKSPACE, 0}, 0, "Backspace", "voltar ao início do trilho", "Trilho"},
    {Action::ToggleLoop, {GLFW_KEY_L, 0}, 0, "L", "loop: no fim volta ao início (senão para)", "Trilho"},
    {Action::ToggleHud, {GLFW_KEY_I, 0}, 0, "I", "mostrar / esconder o HUD", "HUD"},
    {Action::ToggleNorthUp, {GLFW_KEY_O, 0}, 0, "O", "minimapa: rumo para cima / norte para cima", "HUD"},
    {Action::ToggleLandmarks, {GLFW_KEY_X, 0}, 0, "X", "pontos de referência (mapas, bússola, 3D)", "HUD"},
    {Action::Up, {GLFW_KEY_E, 0}, 0, "E", "livre: subir", "Câmara livre"},
    {Action::Down, {GLFW_KEY_Q, 0}, 0, "Q", "livre: descer", "Câmara livre"},
    {Action::Fast, {GLFW_KEY_LEFT_SHIFT, GLFW_KEY_RIGHT_SHIFT}, 0, "Shift", "livre: mais rápido", "Câmara livre"},
    {Action::Wireframe, {GLFW_KEY_F, 0}, 0, "F", "wireframe on/off", "Geral"},
    {Action::ReloadShaders, {GLFW_KEY_R, 0}, 0, "R", "recarregar shaders", "Geral"},
    {Action::TrailDebug, {GLFW_KEY_T, 0}, 0, "T", "debug do trilho (pontos de controlo, curvas, bordas)", "Geral"},
    {Action::Help, {GLFW_KEY_H, 0}, 0, "H", "mostrar esta ajuda na consola", "Geral"},
    {Action::Menu, {GLFW_KEY_ESCAPE, 0}, 0, "Esc", "menu de pausa / voltar ao jogo", "Geral"},
    {Action::Confirm, {GLFW_KEY_ENTER, GLFW_KEY_KP_ENTER}, 0, "Enter", "menu: confirmar (Iniciar trilho)", "Geral"},
    {Action::TrailRenderMode, {GLFW_KEY_M, 0}, 0, "M", "trilho: máscara / fita / ambas", "Extras"},
    {Action::Carve, {GLFW_KEY_G, 0}, 0, "G", "escavar o trilho no terreno", "Extras"},
    {Action::ToggleSkybox, {GLFW_KEY_K, 0}, 0, "K", "skybox on/off (off = fundo liso)", "Extras"},
    {Action::ToggleBob, {GLFW_KEY_B, 0}, 0, "B", "camera bobbing on/off (câmara do trilho)", "Extras"},
    {Action::ToggleBike, {GLFW_KEY_N, 0}, 0, "N", "mostrar / esconder a bicicleta", "Extras"},
    {Action::ToggleLivery, {GLFW_KEY_U, 0}, 0, "U", "bicicleta: livery UBI / cores originais", "Extras"},
};

// Numero de caracteres (nao de bytes) de uma string UTF-8: para alinhar a
// ajuda na consola (o %-11s do printf conta bytes, e "↑" sao 3 bytes).
int utf8Length(const char* s) {
    int n = 0;
    for (; *s; ++s)
        if ((*s & 0xC0) != 0x80) ++n;
    return n;
}

bool g_keyDown[GLFW_KEY_LAST + 1] = {};
bool g_pressed[kNumActions] = {};
glm::vec2 g_mouseDelta(0.0f);
double g_lastX = 0.0, g_lastY = 0.0, g_lastMouseTime = -1e9;
bool g_firstMouse = true;  // evita um "salto" na primeira leitura do cursor
int g_fbW = 1, g_fbH = 1;
GLFWwindow* g_window = nullptr;
bool g_enabled = true;
bool g_captured = true, g_mouseDown = false, g_mouseClicked = false;

void keyCallback(GLFWwindow*, int key, int, int action, int) {
    if (!g_enabled) return;
    if (key < 0 || key > GLFW_KEY_LAST) return;  // teclas desconhecidas vem como -1
    if (action == GLFW_PRESS) {
        g_keyDown[key] = true;
        for (const Binding& b : kBindings)
            if (b.keys[0] == key || b.keys[1] == key) g_pressed[int(b.action)] = true;
    } else if (action == GLFW_RELEASE) {
        g_keyDown[key] = false;
    }
}

// Recebe tambem as repeticoes do sistema: manter '+' carregado vai subindo.
void charCallback(GLFWwindow*, unsigned codepoint) {
    if (!g_enabled) return;
    for (const Binding& b : kBindings)
        if (b.ch != 0 && b.ch == codepoint) g_pressed[int(b.action)] = true;
}

void cursorCallback(GLFWwindow*, double x, double y) {
    // Cursor livre (menus): nao mexe na camara.
    if (!g_captured) {
        g_lastX = x;
        g_lastY = y;
        return;
    }
    if (g_firstMouse) {
        g_lastX = x;
        g_lastY = y;
        g_firstMouse = false;
    }
    g_mouseDelta += glm::vec2(float(x - g_lastX), float(y - g_lastY));
    g_lastX = x;
    g_lastY = y;
    g_lastMouseTime = glfwGetTime();
}

void mouseButtonCallback(GLFWwindow*, int button, int action, int) {
    if (!g_enabled || button != GLFW_MOUSE_BUTTON_LEFT) return;
    if (action == GLFW_PRESS) {
        g_mouseDown = true;
        g_mouseClicked = true;
    } else if (action == GLFW_RELEASE) {
        g_mouseDown = false;
    }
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
    glfwSetCharCallback(window, charCallback);
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    g_window = window;
    glfwSetFramebufferSizeCallback(window, framebufferCallback);
    glfwGetFramebufferSize(window, &g_fbW, &g_fbH);

    // Cursor escondido e "preso" a janela: movimento ilimitado para a camara.
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
}

bool isDown(Action a) {
    for (const Binding& b : kBindings) {
        if (b.action != a) continue;
        for (int k : b.keys)
            if (k > 0 && g_keyDown[k]) return true;
    }
    return false;
}

bool wasPressed(Action a) {
    bool p = g_pressed[int(a)];
    g_pressed[int(a)] = false;
    return p;
}

glm::vec2 consumeMouseDelta() {
    glm::vec2 d = g_mouseDelta;
    g_mouseDelta = glm::vec2(0.0f);
    return d;
}

double secondsSinceMouseMoved() { return glfwGetTime() - g_lastMouseTime; }

void printHelp() {
    std::printf("\n=== BikeTrail - teclas ===\n");
    const char* group = "";
    for (const Binding& b : kBindings) {
        if (std::strcmp(group, b.group) != 0) {
            group = b.group;
            std::printf("[%s]\n", group);
        }
        std::printf("  %s%*s %s\n", b.label, std::max(0, 11 - utf8Length(b.label)), "", b.help);
    }
    std::printf("  %-11s olhar (no trilho: relativo à direção; volta ao centro sozinho)\n", "Rato");
    std::printf("==========================\n\n");
}

void setEnabled(bool enabled) { g_enabled = enabled; }

void setCursorCaptured(bool captured) {
    if (!g_window || captured == g_captured) return;
    g_captured = captured;
    glfwSetInputMode(g_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    g_firstMouse = true;            // sem salto ao voltar a prender
    g_mouseDelta = glm::vec2(0.0f);
    g_mouseClicked = false;
}

bool cursorCaptured() { return g_captured; }

glm::vec2 cursorPos() {
    if (!g_window) return glm::vec2(-1.0f);
    double x, y;
    glfwGetCursorPos(g_window, &x, &y);  // em "pontos" da janela
    int ww, wh;
    glfwGetWindowSize(g_window, &ww, &wh);
    float sx = ww > 0 ? float(g_fbW) / float(ww) : 1.0f, sy = wh > 0 ? float(g_fbH) / float(wh) : 1.0f;
    return glm::vec2(float(x) * sx, float(y) * sy);
}

bool mouseDown() { return g_mouseDown; }

bool mouseClicked() {
    bool c = g_mouseClicked;
    g_mouseClicked = false;
    return c;
}

KeyHelp keyHelp(Action a) {
    for (const Binding& b : kBindings)
        if (b.action == a) return KeyHelp{b.label, b.help};
    return KeyHelp{"?", "?"};
}

int keysInGroup(const char* group, KeyHelp* out, int max) {
    int n = 0;
    for (const Binding& b : kBindings)
        if (n < max && std::strcmp(b.group, group) == 0) out[n++] = KeyHelp{b.label, b.help};
    return n;
}

int framebufferWidth() { return g_fbW; }
int framebufferHeight() { return g_fbH; }
}  // namespace Input
