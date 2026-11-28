/*
 * BikeTrail - Projeto final de Computacao Grafica (14350, UBI)
 * FASE 1: janela + terreno a partir de heightmap + camara livre.
 * FASE 2: trilho (spline, reamostragem assente no terreno, fita e mascara).
 *
 * Uso: ./biketrail [heightmap.png] [opcoes]
 *   --trail f.txt              pontos de controlo (por omissao assets/trails/default.txt)
 *   --screenshot f.png         vista inicial; grava a imagem e sai
 *   --screenshot-top f.png     vista aerea com o trilho todo
 *   --screenshot-ground f.png  ao nivel do chao, perto do trilho
 *   --mode ribbon|mask|both    tecnica de desenho do trilho (como a tecla M)
 *   --debug                    pontos de controlo e curvas (como a tecla T)
 *   --carve                    trilho escavado (como a tecla G)
 *
 * Teclas: WASD mover, rato olhar, Shift mais rapido, Espaco/C subir/descer,
 *         F wireframe, R recarregar shaders, M fita/mascara/ambas,
 *         T debug do trilho, G escavar o trilho, Esc sair.
 */
#include "GLCommon.h"  // GLEW tem de vir antes do GLFW
#include <GLFW/glfw3.h>

#include "Camera.h"
#include "Input.h"
#include "Shader.h"
#include "Terrain.h"
#include "Texture.h"
#include "Trail.h"
#include "TrailMask.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <string>

namespace {
const glm::vec3 kSkyColor(0.62f, 0.75f, 0.90f);
// Sol a ~35 graus de elevacao, vindo de sudoeste: sombras longas realcam o relevo.
const glm::vec3 kSunDir = glm::normalize(glm::vec3(-0.6f, 0.55f, 0.6f));
const float kFogDensity = 1.0f / 14000.0f;

// Mascara: 8192^2 texels sobre 10.24 km = 1.25 m/texel. Tem de ser bem menor do
// que a largura do trilho: no eixo, a bilinear de |d| entre texels dos dois
// lados da ~meio texel de erro (0.6 m), ainda dentro da meia largura.
const int kMaskResolution = 8192;
const float kMaskMaxDist = 8.0f;     // m codificados nos 8 bits (~3 cm por nivel)
const float kMaskHalfWidth = 1.0f;   // trilho pintado com ~2 m (fita: 1.5 m)
const float kMaskFeather = 0.4f;

enum class TrailMode { Ribbon, Mask, Both };
const char* modeName(TrailMode m) {
    return m == TrailMode::Ribbon ? "fita" : m == TrailMode::Mask ? "mascara" : "fita+mascara";
}

enum class Shot { None, Default, Top, Ground };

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

struct Programs {
    std::unique_ptr<GLSLProgram> terrain, trail, debug;
    // Tudo ou nada: se um falhar, os programas atuais ficam como estavam.
    bool reload() {
        auto t = buildProgram("shaders/terrain.vert", "shaders/terrain.frag");
        auto r = buildProgram("shaders/terrain.vert", "shaders/trail.frag");  // mesmo vertex shader
        auto d = buildProgram("shaders/debug.vert", "shaders/debug.frag");
        if (!t || !r || !d) return false;
        terrain = std::move(t);
        trail = std::move(r);
        debug = std::move(d);
        return true;
    }
};

// Uniforms comuns a terreno e fita (mesma luz e nevoeiro para combinarem).
void setSceneUniforms(GLSLProgram& p, const Camera& cam, const glm::mat4& proj, float fogDensity) {
    glm::mat4 model(1.0f);
    p.setUniform("uModel", model);
    p.setUniform("uView", cam.view());
    p.setUniform("uProjection", proj);
    p.setUniform("uNormalMatrix", glm::mat3(glm::transpose(glm::inverse(model))));
    p.setUniform("uCameraPos", cam.position());
    p.setUniform("uSunDir", kSunDir);
    p.setUniform("uSunColor", glm::vec3(1.0f, 0.95f, 0.85f));
    p.setUniform("uAmbient", glm::vec3(0.28f, 0.32f, 0.38f));
    p.setUniform("uFogColor", kSkyColor);
    p.setUniform("uFogDensity", fogDensity);
}

void toggleCarve(Terrain& terrain, Trail& trail) {
    // Escavar: alturas modificadas -> normais e VBOs do terreno refeitos ->
    // o trilho volta a ser assente (fita incluida) no terreno novo.
    if (terrain.isModified()) terrain.restoreOriginalHeights();
    else terrain.setHeights(trail.carvedHeights(terrain));
    trail.drape(terrain);
    std::printf("Trilho %s.\n", terrain.isModified() ? "escavado" : "nao escavado (terreno original)");
    trail.printStats();
}

void glfwErrorCallback(int code, const char* desc) { std::fprintf(stderr, "GLFW erro %d: %s\n", code, desc); }
}  // namespace

int main(int argc, char** argv) {
    std::string heightmapPath = "assets/heightmaps/provisorio_1025.png";
    std::string trailPath = "assets/trails/default.txt";
    std::string shotPath;
    Shot shot = Shot::None;
    TrailMode mode = TrailMode::Both;
    bool showDebug = false, carve = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        bool hasNext = i + 1 < argc;
        if (a == "--screenshot" && hasNext) { shot = Shot::Default; shotPath = argv[++i]; }
        else if (a == "--screenshot-top" && hasNext) { shot = Shot::Top; shotPath = argv[++i]; }
        else if (a == "--screenshot-ground" && hasNext) { shot = Shot::Ground; shotPath = argv[++i]; }
        else if (a == "--trail" && hasNext) trailPath = argv[++i];
        else if (a == "--mode" && hasNext) {
            std::string m = argv[++i];
            mode = m == "ribbon" ? TrailMode::Ribbon : m == "mask" ? TrailMode::Mask : TrailMode::Both;
        }
        else if (a == "--debug") showDebug = true;
        else if (a == "--carve") carve = true;
        else heightmapPath = a;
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
    if (shot != Shot::None) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    glViewport(0, 0, Input::framebufferWidth(), Input::framebufferHeight());

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);  // terreno e fita sao CCW vistos de cima
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_PROGRAM_POINT_SIZE);  // gl_PointSize no vertex shader (pontos de controlo)
    glClearColor(kSkyColor.r, kSkyColor.g, kSkyColor.b, 1.0f);

    // Bloco proprio: os destrutores (VAO/VBOs, texturas, programas) tem de
    // correr ANTES de destruir o contexto OpenGL.
    {
        // ---------------- Recursos ----------------
        Programs programs;
        if (!programs.reload()) return 1;

        TerrainConfig cfg;  // 10 m/pixel, 1000 m de desnivel (ver NOTAS.md)
        Terrain terrain;
        if (!terrain.load(heightmapPath, cfg)) return 1;

        Trail trail;
        if (!trail.load(trailPath, terrain)) return 1;
        trail.printStats();

        TrailMask mask;
        mask.build(trail, terrain, kMaskResolution, kMaskMaxDist);
        if (carve) toggleCarve(terrain, trail);

        GLuint grassTex = Texture::loadTexture("assets/textures/grass_color.jpg");
        GLuint dirtTex = Texture::loadTexture("assets/textures/dirt_color.jpg");
        const float grassTiling = terrain.width() / 25.0f;  // um "azulejo" de relva = 25 m
        const float dirtTiling = terrain.width() / 3.0f;    // terra = 3 m (grao mais fino)

        // Camara inicial: na borda sul, acima do ponto mais alto, a olhar para o centro.
        Camera camera(glm::vec3(0.0f, terrain.maxHeight() + 600.0f, terrain.depth() * 0.5f), -90.0f, -18.0f);
        float fogDensity = kFogDensity;

        if (shot == Shot::Top) {
            // Vista aerea: centro da caixa envolvente do trilho, a uma altura em
            // que a caixa cabe no campo de visao (vertical e horizontal).
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const TrailSample& s : trail.samples()) {
                lo = glm::min(lo, s.pos);
                hi = glm::max(hi, s.pos);
            }
            glm::vec3 c = 0.5f * (lo + hi);
            float aspect = float(Input::framebufferWidth()) / float(Input::framebufferHeight());
            float half = 0.5f * 1.15f * std::max(hi.z - lo.z, (hi.x - lo.x) / aspect);
            float H = half / std::tan(glm::radians(camera.fovDeg * 0.5f));
            camera.setPosition(glm::vec3(c.x, hi.y + H, c.z + 0.02f * H));
            camera.lookAt(glm::vec3(c.x, lo.y, c.z));
            fogDensity = 0.0f;  // sem nevoeiro: e uma vista "de mapa"
        } else if (shot == Shot::Ground) {
            // Ao nivel do chao: um pouco atras e ao lado de um ponto do trilho,
            // a olhar para onde o trilho segue.
            float s0 = 0.42f * trail.length();
            glm::vec3 p = trail.pointAt(s0), t = trail.tangentAt(s0);
            glm::vec3 side = glm::normalize(glm::cross(t, glm::vec3(0, 1, 0)));
            glm::vec3 eye = p - glm::normalize(glm::vec3(t.x, 0, t.z)) * 14.0f + side * 3.0f;
            eye.y = terrain.heightAt(eye.x, eye.z) + 2.5f;
            camera.setPosition(eye);
            camera.lookAt(trail.pointAt(s0 + 30.0f) + glm::vec3(0, 0.5f, 0));
        }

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
                char title[192];
                std::snprintf(title, sizeof(title), "BikeTrail | %.0f FPS | %.2f ms | trilho: %s%s%s | (%.0f, %.0f, %.0f)",
                              frames / (now - fpsTimer), 1000.0 * (now - fpsTimer) / frames, modeName(mode),
                              terrain.isModified() ? ", escavado" : "", showDebug ? ", debug" : "",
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
            if (Input::wasPressed(GLFW_KEY_R) && programs.reload()) std::printf("Shaders recarregados.\n");
            if (Input::wasPressed(GLFW_KEY_M)) {
                mode = mode == TrailMode::Both ? TrailMode::Ribbon
                     : mode == TrailMode::Ribbon ? TrailMode::Mask : TrailMode::Both;
                std::printf("Trilho: %s\n", modeName(mode));
            }
            if (Input::wasPressed(GLFW_KEY_T)) showDebug = !showDebug;
            if (Input::wasPressed(GLFW_KEY_G)) toggleCarve(terrain, trail);

            float fwd = float(Input::isDown(GLFW_KEY_W)) - float(Input::isDown(GLFW_KEY_S));
            float right = float(Input::isDown(GLFW_KEY_D)) - float(Input::isDown(GLFW_KEY_A));
            float up = float(Input::isDown(GLFW_KEY_SPACE)) - float(Input::isDown(GLFW_KEY_C));
            bool fast = Input::isDown(GLFW_KEY_LEFT_SHIFT) || Input::isDown(GLFW_KEY_RIGHT_SHIFT);
            camera.move(fwd, right, up, dt, fast);
            glm::vec2 md = Input::consumeMouseDelta();
            if (shot == Shot::None) camera.rotate(md.x, md.y);

            // Nao deixar a camara entrar no terreno.
            glm::vec3 cp = camera.position();
            float ground = terrain.heightAt(cp.x, cp.z) + 2.0f;
            if (cp.y < ground) camera.setPosition(glm::vec3(cp.x, ground, cp.z));

            // ---- Render ----
            int fbW = Input::framebufferWidth(), fbH = Input::framebufferHeight();
            if (fbW == 0 || fbH == 0) continue;  // janela minimizada
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glm::mat4 proj = camera.projection(float(fbW) / float(fbH));

            // Terreno (com a mascara do trilho se o modo a incluir)
            GLSLProgram& tp = *programs.terrain;
            tp.use();
            setSceneUniforms(tp, camera, proj, fogDensity);
            tp.setUniform("uTiling", grassTiling);
            tp.setUniform("uDirtTiling", dirtTiling);
            tp.setUniform("uShowMask", mode != TrailMode::Ribbon);
            tp.setUniform("uMaskMaxDist", mask.maxDist());
            tp.setUniform("uMaskHalfWidth", kMaskHalfWidth);
            tp.setUniform("uMaskFeather", kMaskFeather);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, grassTex);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, dirtTex);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, mask.texture());
            tp.setUniform("uGrassTex", 0);
            tp.setUniform("uDirtTex", 1);
            tp.setUniform("uTrailMask", 2);
            terrain.render();

            // Fita: 5 cm acima do terreno + glPolygonOffset. O offset puxa a
            // profundidade da fita para a camara ao nivel do depth buffer: ao
            // longe, a precisao do depth e de dezenas de cm e os 5 cm sozinhos
            // nao evitavam z-fighting (cintilar entre fita e relva).
            if (mode != TrailMode::Mask) {
                GLSLProgram& rp = *programs.trail;
                rp.use();
                setSceneUniforms(rp, camera, proj, fogDensity);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, dirtTex);
                rp.setUniform("uDirtTex", 1);
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(-1.0f, -2.0f);
                trail.render();
                glDisable(GL_POLYGON_OFFSET_FILL);
            }

            // Debug por cima de tudo: sem depth test.
            if (showDebug) {
                int winW, winH;
                glfwGetWindowSize(window, &winW, &winH);
                float pixelScale = winW > 0 ? float(fbW) / float(winW) : 1.0f;  // 2 no Retina
                glDisable(GL_DEPTH_TEST);
                trail.renderDebug(*programs.debug, proj * camera.view(), pixelScale);
                glEnable(GL_DEPTH_TEST);
            }

            // Modo screenshot: espera uns frames (o macOS so mostra a janela depois
            // de alguns swaps), grava e sai.
            if (shot != Shot::None && ++frameCount == 10) {
                bool ok = Texture::saveScreenshot(shotPath, fbW, fbH);
                std::printf("Screenshot %s: %s\n", ok ? "gravado" : "FALHOU", shotPath.c_str());
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }

            glfwSwapBuffers(window);
        }

        glDeleteTextures(1, &grassTex);
        glDeleteTextures(1, &dirtTex);
    }  // <- terreno, trilho, mascara e programas destruidos aqui, com o contexto ainda valido

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
