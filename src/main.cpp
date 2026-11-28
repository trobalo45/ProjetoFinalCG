/*
 * BikeTrail - Projeto final de Computacao Grafica (14350, UBI)
 * FASE 1: janela + terreno a partir de heightmap + camara livre.
 *
 * Uso: ./biketrail [heightmap.png] [--screenshot ficheiro.png]
 *   --screenshot: desenha alguns frames, grava a imagem e sai (para o relatorio).
 *
 * Teclas: WASD mover, rato olhar, Shift mais rapido, Espaco/C subir/descer,
 *         F wireframe, R recarregar shaders, Esc sair.
 */
#include "GLCommon.h"  // GLEW tem de vir antes do GLFW
#include <GLFW/glfw3.h>

#include "Camera.h"
#include "Input.h"
#include "Shader.h"
#include "Terrain.h"
#include "Texture.h"
#include "Trail.h"

#include <cstdio>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <string>

namespace {
const char* kTerrainVert = "shaders/terrain.vert";
const char* kTerrainFrag = "shaders/terrain.frag";
const glm::vec3 kSkyColor(0.62f, 0.75f, 0.90f);

// Compila um programa novo. Em caso de erro devolve nullptr e mostra o log,
// para que o R (recarregar) nao rebente a aplicacao por causa de um erro de sintaxe.
std::unique_ptr<GLSLProgram> buildProgram(const char* vert, const char* frag) {
    auto prog = std::make_unique<GLSLProgram>();
    try {
        prog->compileShader(vert);
        prog->compileShader(frag);
        prog->link();
    } catch (const GLSLProgramException& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return nullptr;
    }
    return prog;
}

void glfwErrorCallback(int code, const char* desc) { std::fprintf(stderr, "GLFW erro %d: %s\n", code, desc); }
}  // namespace

int main(int argc, char** argv) {
    std::string heightmapPath = "assets/heightmaps/provisorio_1025.png";
    std::string screenshotPath;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshotPath = argv[++i];
        else heightmapPath = argv[i];
    }

    // ---------------- Janela e contexto OpenGL ----------------
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) return 1;
    // macOS: 4.1 core e o maximo; FORWARD_COMPAT e obrigatorio para obter um contexto core.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);  // MSAA 4x: suaviza as arestas das cumeadas

    GLFWwindow* window = glfwCreateWindow(1280, 800, "BikeTrail", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);  // vsync

    // glewExperimental e necessario em contextos core, senao o GLEW nao carrega
    // as funcoes "modernas". O glewInit gera um GL_INVALID_ENUM inofensivo que limpamos.
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        std::fprintf(stderr, "Falha no glewInit\n");
        return 1;
    }
    glGetError();
    std::printf("OpenGL %s | GLSL %s | %s\n", glGetString(GL_VERSION),
                glGetString(GL_SHADING_LANGUAGE_VERSION), glGetString(GL_RENDERER));

    Input::install(window);
    if (!screenshotPath.empty()) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    glViewport(0, 0, Input::framebufferWidth(), Input::framebufferHeight());

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);  // os triangulos do terreno sao CCW vistos de cima
    glEnable(GL_MULTISAMPLE);
    glClearColor(kSkyColor.r, kSkyColor.g, kSkyColor.b, 1.0f);

    // Bloco proprio: os destrutores (VAO/VBOs do terreno, programa) tem de
    // correr ANTES de destruir o contexto OpenGL.
    {
        // ---------------- Recursos ----------------
        auto program = buildProgram(kTerrainVert, kTerrainFrag);
        if (!program) return 1;

        TerrainConfig cfg;  // 10 m/pixel, 1000 m de desnivel (ver NOTAS.md)
        Terrain terrain;
        if (!terrain.load(heightmapPath, cfg)) return 1;

        GLuint grassTex = Texture::loadTexture("assets/textures/grass_color.jpg");
        const float tileMeters = 25.0f;  // um "azulejo" de relva cobre 25 m x 25 m
        const float tiling = terrain.width() / tileMeters;

        Trail trail;  // fase 2

        // Camara inicial: na borda sul, acima do ponto mais alto, a olhar para o centro.
        Camera camera(glm::vec3(0.0f, terrain.maxHeight() + 600.0f, terrain.depth() * 0.5f), -90.0f, -18.0f);

        // Sol a ~35 graus de elevacao, vindo de sudoeste: sombras longas realcam o relevo.
        const glm::vec3 sunDir = glm::normalize(glm::vec3(-0.6f, 0.55f, 0.6f));

        bool wireframe = false;
        double lastTime = glfwGetTime(), fpsTimer = lastTime;
        int frames = 0, frameCount = 0;

        // ---------------- Ciclo principal ----------------
        while (!glfwWindowShouldClose(window)) {
            double now = glfwGetTime();
            float dt = float(now - lastTime);
            lastTime = now;

            // FPS no titulo, atualizado 2x por segundo (atualizar a cada frame seria ilegivel).
            ++frames;
            if (now - fpsTimer >= 0.5) {
                char title[128];
                std::snprintf(title, sizeof(title), "BikeTrail | %.0f FPS | %.2f ms | (%.0f, %.0f, %.0f)",
                              frames / (now - fpsTimer), 1000.0 * (now - fpsTimer) / frames,
                              camera.position().x, camera.position().y, camera.position().z);
                glfwSetWindowTitle(window, title);
                frames = 0;
                fpsTimer = now;
            }

            // ---- Input ----
            glfwPollEvents();
            if (Input::wasPressed(GLFW_KEY_ESCAPE)) glfwSetWindowShouldClose(window, GLFW_TRUE);
            if (Input::wasPressed(GLFW_KEY_F)) {
                wireframe = !wireframe;
                glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
            }
            if (Input::wasPressed(GLFW_KEY_R)) {
                // So substitui o programa se o novo compilar: um erro nao fecha a app.
                if (auto p = buildProgram(kTerrainVert, kTerrainFrag)) {
                    program = std::move(p);
                    std::printf("Shaders recarregados.\n");
                }
            }

            float fwd = float(Input::isDown(GLFW_KEY_W)) - float(Input::isDown(GLFW_KEY_S));
            float right = float(Input::isDown(GLFW_KEY_D)) - float(Input::isDown(GLFW_KEY_A));
            float up = float(Input::isDown(GLFW_KEY_SPACE)) - float(Input::isDown(GLFW_KEY_C));
            bool fast = Input::isDown(GLFW_KEY_LEFT_SHIFT) || Input::isDown(GLFW_KEY_RIGHT_SHIFT);
            camera.move(fwd, right, up, dt, fast);
            glm::vec2 md = Input::consumeMouseDelta();
            if (screenshotPath.empty()) camera.rotate(md.x, md.y);

            // Nao deixar a camara entrar no terreno (primeiro uso de heightAt).
            glm::vec3 cp = camera.position();
            float ground = terrain.heightAt(cp.x, cp.z) + 2.0f;
            if (cp.y < ground) camera.setPosition(glm::vec3(cp.x, ground, cp.z));

            // ---- Render ----
            int fbW = Input::framebufferWidth(), fbH = Input::framebufferHeight();
            if (fbW == 0 || fbH == 0) continue;  // janela minimizada
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glm::mat4 model(1.0f);
            program->use();
            program->setUniform("uModel", model);
            program->setUniform("uView", camera.view());
            program->setUniform("uProjection", camera.projection(float(fbW) / float(fbH)));
            program->setUniform("uNormalMatrix", glm::mat3(glm::transpose(glm::inverse(model))));
            program->setUniform("uCameraPos", camera.position());
            program->setUniform("uSunDir", sunDir);
            program->setUniform("uSunColor", glm::vec3(1.0f, 0.95f, 0.85f));
            program->setUniform("uAmbient", glm::vec3(0.28f, 0.32f, 0.38f));
            program->setUniform("uFogColor", kSkyColor);
            program->setUniform("uFogDensity", 1.0f / 14000.0f);
            program->setUniform("uTiling", tiling);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, grassTex);
            program->setUniform("uGrassTex", 0);

            terrain.render();
            trail.render();

            // Modo screenshot: espera uns frames (o macOS so mostra a janela depois
            // de alguns swaps), grava e sai.
            if (!screenshotPath.empty() && ++frameCount == 10) {
                bool ok = Texture::saveScreenshot(screenshotPath, fbW, fbH);
                std::printf("Screenshot %s: %s\n", ok ? "gravado" : "FALHOU", screenshotPath.c_str());
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }

            glfwSwapBuffers(window);
        }

        glDeleteTextures(1, &grassTex);
    }  // <- terrain e program destruidos aqui, com o contexto ainda valido

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
