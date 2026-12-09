/*
 * BikeTrail - Projeto final de Computacao Grafica (14350, UBI)
 * FASE 1: janela + terreno a partir de heightmap + camara livre.
 * FASE 2: trilho (spline, reamostragem assente no terreno, mascara; fita como extra).
 * FASE 3: camara que segue o trilho, modos auto/manual, input centralizado.
 * FASE 4: extras do enunciado: skybox (K), camera bobbing (B), colisoes com os limites do trilho.
 * FASE 5: bicicleta 3D (N) com hierarquia de transformacoes; 1a / 3a pessoa (V).
 * FASE 6: maquina de estados MENU -> TRANSICAO -> JOGO <-> PAUSA (GameState), UI 2D.
 * FASE 7: HUD (minimapa por FBO com bussola, painel de dados, perfil, fim do trilho).
 * FASE 8: terreno e trilho REAIS (MDT da DGT + GPX do Wikiloc), o default.
 * FASE 9: spline natural do professor (por omissao); pontos de referencia (OSM).
 *
 * Sem opcoes abre o MENU inicial; --screenshot e --follow vao direto para o JOGO.
 *
 * Uso: ./biketrail [heightmap.png] [opcoes]
 *   --terrain real|provisorio  conjunto terreno+trilho (por omissao: real, Covilha)
 *   --spline natural|catmull   curva do trilho (por omissao a natural do professor)
 *   --trail f.txt              pontos de controlo (por omissao os do --terrain)
 *   --follow m                 camara do trilho a m metros do inicio (parada)
 *   --screenshot f.png         grava a imagem e sai (vista inicial, ou a do --follow)
 *   --screenshot-menu f.jpg    menu inicial
 *   --screenshot-transition f.jpg  meio da transicao menu -> jogo
 *   --transition-at x          fracao da transicao no screenshot (por omissao 0.5)
 *   --screenshot-pause f.jpg   menu de pausa (ciclista a 40% do trilho, ou no --follow)
 *   --screenshot-hud f.jpg     jogo com o HUD (ciclista a 40% do trilho, ou no --follow)
 *   --screenshot-end f.jpg     painel de fim do trilho (resultados)
 *   --no-hud / --north-up      HUD escondido (tecla I) / minimapa com o norte para cima (tecla O)
 *   --minimap-hz x             atualizacoes do minimapa por segundo (0 = todos os frames)
 *   --bench                    mede os FPS com e sem minimapa (sem vsync) e sai
 *   --size LxA                 tamanho da janela em pontos (por omissao 1280x800)
 *   --screenshot-top f.png     vista aerea com o trilho todo (com --follow m: zoom nesse
 *                              ponto, --top-size metros de lado, por omissao 300)
 *   --screenshot-ground f.png  ao nivel do chao, perto do trilho
 *   --screenshot-aerial f.jpg  vista aerea obliqua (drone) atras do ponto --follow m, com nevoeiro
 *   --mode mask|ribbon|both    tecnica de desenho do trilho (como a tecla M)
 *   --debug                    pontos de controlo e curvas (como a tecla T)
 *   --carve                    trilho escavado (como a tecla G)
 *   --no-sky                   sem skybox (fundo liso, como a tecla K)
 *   --lateral m                desvio lateral do ciclista (m, + = direita), para screenshots
 *   --speed kmh                velocidade do ciclista (inclinacao nas curvas nos screenshots)
 *   --view first|third         camara do trilho em 1a ou 3a pessoa (como a tecla V)
 *   --no-bike                  sem bicicleta (como a tecla N): camara do enunciado (3.1)
 *   --no-trees                 sem arvores (como a tecla J)
 *   --no-forest                sem arvores NEM chao do pinhal (imagens das Fases 8-9)
 *   --tree-lod m / --tree-dist m  distancia modelo -> impostor / distancia maxima das arvores
 *   --no-livery                bicicleta com as cores originais (como a tecla U)
 *
 * Teclas: ver Input.cpp (tabela unica) ou carregar em H.
 */
#include "GLCommon.h"  // GLEW tem de vir antes do GLFW
#include <GLFW/glfw3.h>

#include "Bike.h"
#include "Camera.h"
#include "CameraTransition.h"
#include "GameState.h"
#include "Forest.h"
#include "Geo.h"
#include "Hud.h"
#include "Landmarks.h"
#include "Menus.h"
#include "Minimap.h"
#include "Ride.h"
#include "Input.h"
#include "Shader.h"
#include "Skybox.h"
#include "Terrain.h"
#include "Texture.h"
#include "Trail.h"
#include "TrailMap.h"
#include "TrailMask.h"
#include "UI.h"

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

// Skybox (Fase 4): cubemap gerado por tools/hdri_to_cubemap.py (HDRI CC0, ver NOTAS.md).
const char* kSkyboxBase = "assets/skybox/drakensberg";
// Nevoeiro com a cor do horizonte da skybox: le-se o mip 6 (16x16 texels por
// face, ~6 graus por texel) na direcao do fragmento, a ~1 grau de elevacao.
const float kFogLod = 6.0f;
const float kFogElev = 0.02f;      // y da direcao (sin ~1.1 graus)
const float kHorizonFade = 0.05f;  // o ceu so e 100% skybox acima de ~2.9 graus
const float kEdgeFade = 1500.0f;   // m: o terreno desvanece nos ultimos 1.5 km antes do bordo
const GLint kSkyUnit = 3;          // unidade de textura do cubemap (0-2 sao do terreno)

// Mascara: 8192^2 texels sobre 10.24 km = 1.25 m/texel. Tem de ser bem menor do
// que a largura do trilho: no eixo, a bilinear de |d| entre texels dos dois
// lados da ~meio texel de erro (0.6 m), ainda dentro da meia largura.
const int kMaskResolution = 8192;
const float kMaskMaxDist = 8.0f;     // m codificados nos 8 bits (~3 cm por nivel)
const float kMaskHalfWidth = 1.0f;   // trilho pintado com ~2 m (fita: 1.5 m)
const float kMaskFeather = 0.4f;

// A mascara e a tecnica principal (enunciado 3.3: os triangulos do trilho sao
// os do proprio terreno). A fita e um extra para comparacao.
enum class TrailMode { Mask, Ribbon, Both };
const char* modeName(TrailMode m) {
    return m == TrailMode::Ribbon ? "fita" : m == TrailMode::Mask ? "mascara" : "mascara+fita";
}

enum class Shot { None, Default, Top, Ground, Aerial, Menu, Transition, Pause, Hud, End };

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
    std::unique_ptr<GLSLProgram> terrain, trail, debug, sky, bike, map, tree, impostor;
    // Tudo ou nada: se um falhar, os programas atuais ficam como estavam.
    bool reload() {
        auto t = buildProgram("shaders/terrain.vert", "shaders/terrain.frag");
        auto r = buildProgram("shaders/terrain.vert", "shaders/trail.frag");  // mesmo vertex shader
        auto d = buildProgram("shaders/debug.vert", "shaders/debug.frag");
        auto k = buildProgram("shaders/skybox.vert", "shaders/skybox.frag");
        auto b = buildProgram("shaders/bike.vert", "shaders/bike.frag");
        auto m = buildProgram("shaders/map.vert", "shaders/map.frag");
        auto e = buildProgram("shaders/tree.vert", "shaders/tree.frag");          // arvores 3D (Fase 10)
        auto i = buildProgram("shaders/impostor.vert", "shaders/impostor.frag");  // impostores
        if (!t || !r || !d || !k || !b || !m || !e || !i) return false;
        terrain = std::move(t);
        trail = std::move(r);
        debug = std::move(d);
        sky = std::move(k);
        bike = std::move(b);
        map = std::move(m);
        tree = std::move(e);
        impostor = std::move(i);
        return true;
    }
};

// Nevoeiro: densidade, cor lisa e, com a skybox ligada, a cor tirada do seu horizonte.
struct Fog {
    float density;
    glm::vec3 color;  // cor lisa (sem skybox) = cor de fundo
    bool fromSky;     // true: cor do horizonte da skybox na direcao de cada fragmento
    glm::vec4 bounds; // terreno (minX, minZ, maxX, maxZ)
    float edgeFade;   // m junto ao bordo do mapa em que o terreno desvanece (0 = nao)
};

// Uniforms comuns a terreno e fita (mesma luz e nevoeiro para combinarem).
// view/proj/camPos explicitos: tambem se usa para o minimapa (outra camara).
void setSceneUniforms(GLSLProgram& p, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& camPos,
                      const Fog& fog) {
    glm::mat4 model(1.0f);
    p.setUniform("uModel", model);
    p.setUniform("uView", view);
    p.setUniform("uProjection", proj);
    p.setUniform("uNormalMatrix", glm::mat3(glm::transpose(glm::inverse(model))));
    p.setUniform("uCameraPos", camPos);
    p.setUniform("uSunDir", kSunDir);
    p.setUniform("uSunColor", glm::vec3(1.0f, 0.95f, 0.85f));
    p.setUniform("uAmbient", glm::vec3(0.28f, 0.32f, 0.38f));
    p.setUniform("uFogColor", fog.color);
    p.setUniform("uFogDensity", fog.density);
    p.setUniform("uSkyFog", fog.fromSky);
    // O samplerCube tem SEMPRE de ter uma unidade propria: se ficasse na 0
    // (onde esta um sampler2D) o draw falhava com GL_INVALID_OPERATION.
    p.setUniform("uSkyTex", kSkyUnit);
    p.setUniform("uFogLod", kFogLod);
    p.setUniform("uFogElev", kFogElev);
    p.setUniform("uTerrainBounds", fog.bounds);
    p.setUniform("uEdgeFade", fog.edgeFade);
}

void setSceneUniforms(GLSLProgram& p, const Camera& cam, const glm::mat4& proj, const Fog& fog) {
    setSceneUniforms(p, cam.view(), proj, cam.position(), fog);
}

void toggleCarve(Terrain& terrain, Trail& trail) {
    // Escavar: alturas modificadas -> normais e VBOs do terreno refeitos ->
    // o trilho volta a ser assente (fita incluida) no terreno novo.
    if (terrain.isModified()) terrain.restoreOriginalHeights();
    else terrain.setHeights(trail.carvedHeights(terrain));
    trail.drape(terrain);
    // (o perfil de elevacao do HUD e refeito no main, depois desta funcao)
    std::printf("Trilho %s.\n", terrain.isModified() ? "escavado" : "nao escavado (terreno original)");
    trail.printStats();
}

// Tempo de GPU de um bloco de comandos (--bench): queries GL_TIME_ELAPSED
// (GL 3.3). O resultado so fica pronto uns frames depois; para nao parar o CPU
// a espera, usa-se um anel de 4 queries e le-se a mais antiga quando estiver pronta.
struct GpuTimer {
    GLuint q[4] = {0, 0, 0, 0};
    bool pending[4] = {false, false, false, false};
    int idx = 0;
    double totalMs = 0.0;
    int samples = 0;
    void init() { glGenQueries(4, q); }
    void begin() {
        poll();
        if (pending[idx]) return;  // ainda nao foi lida: salta esta medicao
        glBeginQuery(GL_TIME_ELAPSED, q[idx]);
    }
    void end() {
        if (pending[idx]) return;
        glEndQuery(GL_TIME_ELAPSED);
        pending[idx] = true;
        idx = (idx + 1) % 4;
    }
    void poll() {
        for (int i = 0; i < 4; ++i) {
            if (!pending[i]) continue;
            GLint ready = 0;
            glGetQueryObjectiv(q[i], GL_QUERY_RESULT_AVAILABLE, &ready);
            if (!ready) continue;
            GLuint64 ns = 0;
            glGetQueryObjectui64v(q[i], GL_QUERY_RESULT, &ns);
            totalMs += double(ns) * 1e-6;
            ++samples;
            pending[i] = false;
        }
    }
    double avg() const { return samples ? totalMs / samples : 0.0; }
    void reset() { totalMs = 0.0; samples = 0; }
};

void glfwErrorCallback(int code, const char* desc) { std::fprintf(stderr, "GLFW erro %d: %s\n", code, desc); }
}  // namespace

int main(int argc, char** argv) {
    // Terreno + trilho: os REAIS por omissao (Fase 8); os provisorios continuam
    // acessiveis com --terrain provisorio (para comparar). Um heightmap dado como
    // argumento, ou --trail, sobrepoem-se a escolha.
    std::string heightmapPath, trailPath;
    std::string terrainSet = "real";
    // Curva do trilho: a spline natural do professor (Fase 9) ou a Catmull-Rom
    // centripeta das Fases 2-8 (--spline catmull, para comparar).
    std::string splineKind = "natural";
    std::string shotPath;
    Shot shot = Shot::None;
    TrailMode mode = TrailMode::Mask;
    bool showDebug = false, carve = false, showSky = true;
    float followAt = -1.0f;  // --follow: < 0 = nao usado
    float lateralAt = 0.0f;  // --lateral
    float speedAt = -1.0f;   // --speed (km/h): < 0 = nao usado
    bool showBike = true, thirdPerson = false, noLivery = false;
    bool showTrees = true;                       // J (Fase 10)
    bool noForest = false;                       // --no-forest: sem arvores nem chao do pinhal
    float treeLod = -1.0f, treeDist = -1.0f;     // --tree-lod / --tree-dist (< 0: os do Forest)
    int winW = 1280, winH = 800;
    float transitionAt = 0.5f;  // --transition-at
    float topSize = 300.0f;     // --top-size
    bool showHud = true, northUp = false, bench = false;
    float minimapHz = 20.0f;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        bool hasNext = i + 1 < argc;
        if (a == "--screenshot" && hasNext) { shot = Shot::Default; shotPath = argv[++i]; }
        else if (a == "--screenshot-top" && hasNext) { shot = Shot::Top; shotPath = argv[++i]; }
        else if (a == "--screenshot-ground" && hasNext) { shot = Shot::Ground; shotPath = argv[++i]; }
        else if (a == "--screenshot-aerial" && hasNext) { shot = Shot::Aerial; shotPath = argv[++i]; }
        else if (a == "--screenshot-menu" && hasNext) { shot = Shot::Menu; shotPath = argv[++i]; }
        else if (a == "--screenshot-transition" && hasNext) { shot = Shot::Transition; shotPath = argv[++i]; }
        else if (a == "--screenshot-pause" && hasNext) { shot = Shot::Pause; shotPath = argv[++i]; }
        else if (a == "--screenshot-hud" && hasNext) { shot = Shot::Hud; shotPath = argv[++i]; }
        else if (a == "--screenshot-end" && hasNext) { shot = Shot::End; shotPath = argv[++i]; }
        else if (a == "--no-hud") showHud = false;
        else if (a == "--north-up") northUp = true;
        else if (a == "--minimap-hz" && hasNext) minimapHz = std::stof(argv[++i]);
        else if (a == "--bench") bench = true;
        else if (a == "--trail" && hasNext) trailPath = argv[++i];
        else if (a == "--terrain" && hasNext) terrainSet = argv[++i];
        else if (a == "--spline" && hasNext) splineKind = argv[++i];
        else if (a == "--follow" && hasNext) followAt = std::stof(argv[++i]);
        else if (a == "--lateral" && hasNext) lateralAt = std::stof(argv[++i]);
        else if (a == "--speed" && hasNext) speedAt = std::stof(argv[++i]);
        else if (a == "--view" && hasNext) thirdPerson = std::string(argv[++i]) == "third";
        else if (a == "--no-bike") showBike = false;
        else if (a == "--no-trees") showTrees = false;
        else if (a == "--no-forest") noForest = true;
        else if (a == "--tree-lod" && hasNext) treeLod = std::stof(argv[++i]);
        else if (a == "--tree-dist" && hasNext) treeDist = std::stof(argv[++i]);
        else if (a == "--no-livery") noLivery = true;
        else if (a == "--top-size" && hasNext) topSize = std::stof(argv[++i]);
        else if (a == "--transition-at" && hasNext) transitionAt = std::stof(argv[++i]);
        else if (a == "--size" && hasNext) std::sscanf(argv[++i], "%dx%d", &winW, &winH);
        else if (a == "--mode" && hasNext) {
            std::string m = argv[++i];
            mode = m == "ribbon" ? TrailMode::Ribbon : m == "both" ? TrailMode::Both : TrailMode::Mask;
        }
        else if (a == "--debug") showDebug = true;
        else if (a == "--carve") carve = true;
        else if (a == "--no-sky") showSky = false;
        else heightmapPath = a;
    }

    const bool realSet = terrainSet != "provisorio";
    if (heightmapPath.empty())
        heightmapPath = realSet ? "assets/heightmaps/real.png" : "assets/heightmaps/provisorio_1025.png";
    if (trailPath.empty()) trailPath = realSet ? "assets/trails/real.txt" : "assets/trails/default.txt";

    // ---------------- Janela e contexto OpenGL ----------------
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) return 1;
    // macOS: 4.1 core e o maximo; FORWARD_COMPAT e obrigatorio para obter um contexto core.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_SAMPLES, 4);  // MSAA 4x: suaviza as arestas das cumeadas

    GLFWwindow* window = glfwCreateWindow(winW, winH, "BikeTrail", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(bench ? 0 : 1);  // vsync (desligado no --bench, para medir)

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

    // Bits do depth buffer: determinam a precisao de profundidade (ver NOTAS.md, near/far).
    GLint depthBits = 0;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &depthBits);
    GLint depthType = 0;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE, &depthType);
    std::printf("Depth buffer: %d bits %s\n", depthBits, depthType == GL_FLOAT ? "(float)" : "(inteiro normalizado)");

    Input::install(window);
    if (shot != Shot::None) {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        Input::setEnabled(false);  // screenshot determinista: sem teclado nem rato
    }
    glViewport(0, 0, Input::framebufferWidth(), Input::framebufferHeight());

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);  // terreno e fita sao CCW vistos de cima
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_PROGRAM_POINT_SIZE);  // gl_PointSize no vertex shader (pontos de controlo)
    // Cubemap: filtrar ATRAVES das arestas entre faces (sem isto, o mip pequeno
    // usado pelo nevoeiro tem "costuras" visiveis nas arestas do cubo).
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    // Bloco proprio: os destrutores (VAO/VBOs, texturas, programas) tem de
    // correr ANTES de destruir o contexto OpenGL.
    {
        // ---------------- Recursos ----------------
        Programs programs;
        if (!programs.reload()) return 1;

        // Escala do heightmap: do JSON com o mesmo nome (terreno real, gerado por
        // tools/dem_to_heightmap.py); sem JSON, a do provisorio (10 m/px, 0-1000 m).
        TerrainConfig cfg;
        const std::string jsonPath = heightmapPath.substr(0, heightmapPath.find_last_of('.')) + ".json";
        if (cfg.loadJson(jsonPath))
            std::printf("Escala do terreno (%s): %.1f m/px, %.1f..%.1f m%s\n", jsonPath.c_str(), cfg.metersPerPixel,
                        cfg.minHeight, cfg.maxHeight, cfg.georeferenced ? ", EPSG:3763" : "");
        Terrain terrain;
        if (!terrain.load(heightmapPath, cfg)) return 1;

        Trail trail;
        if (!trail.load(trailPath, terrain, splineKind)) return 1;
        trail.printStats();
        // Tracado de referencia para o debug (T): <trilho>_gpx.txt, se existir.
        const std::string refPath = trailPath.substr(0, trailPath.find_last_of('.')) + "_gpx.txt";
        if (trail.loadReference(refPath)) std::printf("Debug (T): tracado do GPX em %s (magenta)\n", refPath.c_str());
        // Validacao do terreno real: altitude do inicio do trilho e a sua
        // posicao em EPSG:3763 (compara-se com o MDT lido diretamente do GeoTIFF).
        if (cfg.georeferenced) {
            glm::vec3 p0 = trail.pointAt(0.0f);
            std::printf("Inicio do trilho: local (%.1f, %.1f) = EPSG:3763 (%.1f, %.1f), altitude %.2f m\n", p0.x, p0.z,
                        cfg.centerX + p0.x, cfg.centerY - p0.z, p0.y);
        }

        // Pontos de referencia reais (Fase 9, OpenStreetMap) + partida/chegada.
        // Ao lado do heightmap real: assets/real/landmarks.json (so serve para o
        // recorte com o mesmo centro; Landmarks::load confirma-o).
        Landmarks landmarks;
        if (cfg.georeferenced) landmarks.load("assets/real/landmarks.json", terrain);
        landmarks.setTrailEnds(trail);
        // Menu inicial: onde e (nome do trilho, comprimento, fonte do terreno) e as
        // coordenadas da partida (EPSG:3763 -> lat/lon, Geo::pttm06ToLatLon).
        {
            char l1[160], l2[160];
            auto comma = [](char* s) {
                for (; *s; ++s)
                    if (*s == '.') *s = ',';
            };
            glm::vec3 p0 = trail.pointAt(0.0f);
            if (cfg.georeferenced) {
                double lat, lon;
                Geo::pttm06ToLatLon(cfg.centerX + p0.x, cfg.centerY - p0.z, lat, lon);
                std::snprintf(l1, sizeof l1, "%s · %.1f km · terreno LiDAR DGT 2 m",
                              realSet ? "Covilhã — Água Alta" : "Trilho real", trail.stats().length / 1000.0f);
                std::snprintf(l2, sizeof l2, "Partida: %.5f° %s, %.5f° %s · %.0f m", std::fabs(lat), lat >= 0 ? "N" : "S",
                              std::fabs(lon), lon >= 0 ? "E" : "O", p0.y);
            } else {
                std::snprintf(l1, sizeof l1, "Terreno provisório (gerado) · %.1f km", trail.stats().length / 1000.0f);
                std::snprintf(l2, sizeof l2, "Computação Gráfica — UBI");
            }
            comma(l1);
            comma(l2);
            Menus::setPlace(l1, l2);
            std::printf("Menu: %s | %s\n", l1, l2);
        }

        TrailMask mask;
        mask.build(trail, terrain, kMaskResolution, kMaskMaxDist);
        if (carve) toggleCarve(terrain, trail);

        GLuint grassTex = Texture::loadTexture("assets/textures/grass_color.jpg");
        GLuint dirtTex = Texture::loadTexture("assets/textures/dirt_color.jpg");
        // Terreno real (Fase 8): rocha (xisto) e relva seca (ambientCG, CC0).
        GLuint rockTex = Texture::loadTexture("assets/textures/rock_color.jpg");
        // Chao do pinhal (Fase 10): cobertura das copas (tools/canopy.py) e caruma.
        GLuint forestFloorTex = Texture::loadTexture("assets/textures/pineforest_color.jpg");
        GLuint canopyTex = cfg.georeferenced && !noForest ? Texture::loadTexture("assets/real/canopy.png") : 0;
        GLint canopyN = 1;  // pixeis de lado (= vertices do heightmap)
        if (canopyTex) {
            glBindTexture(GL_TEXTURE_2D, canopyTex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &canopyN);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        GLuint dryTex = Texture::loadTexture("assets/textures/drygrass_color.jpg");
        const bool realLook = cfg.georeferenced;
        // Desvanecimento junto ao bordo do mapa: ate 1.5 km, mas nunca mais do que
        // 80% da distancia do trilho ao bordo. No provisorio o trilho esta longe
        // dos bordos e fica 1.5 km (imagens antigas iguais); no real o trilho
        // passa a ~586 m do bordo sul e 1.5 km apagava o proprio trilho.
        float trailEdge = 0.5f * std::min(terrain.width(), terrain.depth());
        for (const TrailSample& ts : trail.samples())
            trailEdge = std::min({trailEdge, 0.5f * terrain.width() - std::fabs(ts.pos.x),
                                  0.5f * terrain.depth() - std::fabs(ts.pos.z)});
        const float edgeFade = std::min(kEdgeFade, 0.8f * trailEdge);
        std::printf("Desvanecimento no bordo: %.0f m (trilho a %.0f m do bordo)\n", edgeFade, trailEdge);
        const float grassTiling = terrain.width() / 25.0f;  // um "azulejo" de relva = 25 m
        const float dirtTiling = terrain.width() / 3.0f;    // terra = 3 m (grao mais fino)

        // Arvores reais (Fase 10): tools/canopy.py -> assets/real/trees.bin. So no
        // terreno real (as coordenadas sao as do recorte). Tempo de carregamento
        // medido (ficheiro + alturas + VBOs + atlas dos impostores).
        Forest forest;
        if (cfg.georeferenced && !noForest) {
            double t0 = glfwGetTime();
            if (forest.load("assets/real/trees.bin", "assets/trees/pine.mesh", "assets/trees/broadleaf.mesh", terrain) &&
                forest.bakeImpostors(*programs.tree)) {
                if (treeLod > 0.0f) forest.lodDistance = treeLod;
                if (treeDist > 0.0f) forest.maxDistance = treeDist;
                std::printf("Arvores carregadas em %.0f ms (modelo ate %.0f m, impostores ate %.0f m)\n",
                            (glfwGetTime() - t0) * 1000.0, forest.lodDistance, forest.maxDistance);
            }
        }

        Bike bike;
        if (!bike.load("assets/bike")) {
            std::fprintf(stderr, "Bicicleta nao carregada: N e V ficam sem efeito.\n");
            showBike = false;
        }
        if (noLivery) bike.useLivery = false;

        UI ui;
        if (!ui.init()) return 1;
        Minimap minimap;
        const bool minimapOk = minimap.init(512);
        minimap.rateHz = shot != Shot::None ? 0.0f : minimapHz;  // screenshots: sem depender do relogio
        TrailMap miniTrail;           // o trilho no minimapa (a seta e do HUD)
        miniTrail.drawArrow = false;
        miniTrail.drawEnds = false;

        Skybox skybox;
        if (!skybox.load(kSkyboxBase, ".jpg")) showSky = false;
        // Sem skybox (K): fundo e nevoeiro com a cor lisa das Fases 1-3.
        glClearColor(kSkyColor.r, kSkyColor.g, kSkyColor.b, 1.0f);

        // Camara livre inicial (usada pelo --screenshot sem --follow): na borda sul,
        // acima do ponto mais alto, a olhar para o centro.
        Camera camera(glm::vec3(0.0f, terrain.maxHeight() + 600.0f, terrain.depth() * 0.5f), -90.0f, -18.0f);
        float fogDensity = kFogDensity;  // 0 na vista aerea (--screenshot-top)

        // Simulacao: arranca na camara do trilho, em modo automatico.
        Ride ride;
        // Resumo do percurso (menu de pausa): tempo a andar e distancia
        // percorrida (odometro: conta voltas e marcha-atras).
        Hud::Stats stats;          // tempo, odometro, D+/D-, velocidade maxima, declive suavizado
        Hud::Display hudDisplay;   // valores do painel com histerese
        Hud::Profile profile;      // perfil de elevacao (calculado uma vez)
        profile.build(trail);
        // Vista do trilho escolhida com V (1a / 3a pessoa); o Tab volta a ela.
        CameraMode trailView = thirdPerson && bike.loaded() ? CameraMode::ThirdPerson : CameraMode::FollowTrail;
        // (Com --screenshot-top o --follow so diz onde fazer zoom: a camara fica livre.)
        if (shot == Shot::None || shot == Shot::Hud || shot == Shot::End || (followAt >= 0.0f && shot != Shot::Top && shot != Shot::Aerial))
            camera.setMode(trailView);

        // Estado inicial: o menu (make run). Os screenshots "de jogo" e o
        // --follow vao direto para o jogo, como ate a Fase 5.
        if (bench && followAt < 0.0f) {  // medir num ponto fixo do trilho, a andar
            ride.s = 1000.0f;
            camera.setMode(trailView);
        }
        const bool startInMenu =
            (!bench && shot == Shot::None && followAt < 0.0f) || shot == Shot::Menu || shot == Shot::Transition;
        // Screenshots (HUD, pausa, fim): estatisticas como se tivesse andado do
        // inicio ate s em piloto automatico (num screenshot nao ha tempo real).
        auto simulateStatsTo = [&](float s) {
            stats.reset();
            const float v = ride.autoSpeedKmh / 3.6f;
            stats.time = s / v;
            stats.odometer = s;
            stats.maxSpeed = v;
            float prev = trail.pointAt(0.0f).y;
            for (float x = 1.0f; x <= s; x += 1.0f) {
                float y = trail.pointAt(x).y;
                if (y > prev) stats.gain += y - prev;
                else stats.loss += prev - y;
                prev = y;
            }
            stats.started = true;
            stats.lastAlt = trail.pointAt(s).y;
            stats.lastS = s;
            stats.slope = Hud::slopeAt(trail, s);
        };
        GameState gs(startInMenu ? AppState::Menu : AppState::Playing);
        if (startInMenu) camera.setMode(CameraMode::Showcase);
        if (followAt >= 0.0f) {
            ride.s = std::min(followAt, trail.length());
            ride.paused = true;  // imagem fixa nesse ponto
        }
        // Screenshots: imagem fixa. Exceto o do HUD, em que o ciclista vai a andar
        // (os 10 frames ate gravar sao ~0.5 m) para o painel mostrar a velocidade.
        if (shot != Shot::None && shot != Shot::Hud) ride.paused = true;
        ride.lateral = lateralAt;
        if (speedAt >= 0.0f) {
            ride.autoSpeedKmh = speedAt;
            ride.speed = speedAt / 3.6f;  // em pausa: so serve para a inclinacao
        }
        // HUD e pausa: o ciclista a 40% do trilho (ou no --follow) e as
        // estatisticas como se tivesse andado ate la (DEPOIS do --follow e do --speed).
        if (shot == Shot::End) {  // no fim, como se tivesse feito o trilho todo em piloto automatico
            ride.s = trail.length();
            ride.finished = true;
            simulateStatsTo(ride.s);
        }
        if (shot == Shot::Hud || shot == Shot::Pause) {
            if (followAt < 0.0f) ride.s = 0.4f * trail.length();
            ride.paused = false;
            if (shot == Shot::Hud && speedAt < 0.0f) ride.speed = ride.autoSpeedKmh / 3.6f;
            simulateStatsTo(ride.s);
        }
        Input::printHelp();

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
            if (followAt >= 0.0f) {  // zoom num troco (debug: spline vs GPX)
                c = trail.pointAt(std::min(followAt, trail.length()));
                half = 0.5f * topSize;
                lo.y = c.y - 50.0f;
                hi.y = c.y + 50.0f;
            }
            float H = half / std::tan(glm::radians(camera.fovDeg * 0.5f));
            camera.setPosition(glm::vec3(c.x, hi.y + H, c.z + 0.02f * H));
            camera.lookAt(glm::vec3(c.x, lo.y, c.z));
            fogDensity = 0.0f;  // sem nevoeiro: e uma vista "de mapa"
        } else if (shot == Shot::Aerial) {
            // Vista de "drone" (Fase 10): 260 m atras e 70 m ao lado do ponto s, 150 m
            // acima dele, a olhar para 120 m a frente: floresta e trilho em perspetiva
            // obliqua (vistos de cima na vertical, os impostores ficariam de lado).
            float s0 = followAt >= 0.0f ? std::min(followAt, trail.length()) : 0.1f * trail.length();
            glm::vec3 p = trail.pointAt(s0), t = trail.tangentAt(s0);
            glm::vec3 f = glm::normalize(glm::vec3(t.x, 0, t.z)), side = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0)));
            glm::vec3 eye = p - f * 260.0f + side * 70.0f;
            eye.y = std::max(p.y, terrain.heightAt(eye.x, eye.z)) + 150.0f;
            camera.setPosition(eye);
            camera.lookAt(trail.pointAt(std::min(s0 + 120.0f, trail.length())));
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

        // Texturas e uniforms do terreno (mascara do trilho, relva, terra):
        // iguais para a camara principal e para o minimapa.
        auto setTerrainUniforms = [&](GLSLProgram& tp) {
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
            glActiveTexture(GL_TEXTURE4);  // a 3 e do cubemap da skybox
            glBindTexture(GL_TEXTURE_2D, rockTex);
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, dryTex);
            tp.setUniform("uRockTex", 4);
            tp.setUniform("uDryTex", 5);
            tp.setUniform("uRealLook", realLook);
            tp.setUniform("uRockTiling", 6.0f);
            tp.setUniform("uDryTiling", 8.0f);
            tp.setUniform("uAltRange", glm::vec2(terrain.minHeight(), terrain.maxHeight()));
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, canopyTex);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_2D, forestFloorTex);
            glActiveTexture(GL_TEXTURE0);
            tp.setUniform("uHasCanopy", canopyTex != 0);
            tp.setUniform("uCanopyTex", 6);
            tp.setUniform("uCanopySize", float(canopyN));
            tp.setUniform("uForestFloorTex", 7);
            tp.setUniform("uForestTiling", 5.0f);
            tp.setUniform("uMapView", false);
        };
        bool minimapFullTerrain = false;  // --bench: comparar com o terreno inteiro

        // --bench: configuracoes medidas em sequencia (60 frames de aquecimento
        // + 400 medidos cada), sem vsync. Tempo de frame no CPU (relogio) e
        // tempo de GPU de cada passagem (queries).
        // Fase 10: arvores com varias distancias de LOD (modelo -> impostor) e
        // maximas; a ultima linha desenha so modelos 3D (sem impostores) ate 3 km.
        struct BenchPhase { const char* name; bool hud; float hz; bool full; bool trees; float lod, maxd; };
        const BenchPhase phases[] = {
            {"sem HUD, sem arvores", false, 20.0f, false, false, 160.0f, 3000.0f},
            {"sem HUD, arvores (LOD 160 m, max 3 km)", false, 20.0f, false, true, 160.0f, 3000.0f},
            {"HUD, sem arvores", true, 20.0f, false, false, 160.0f, 3000.0f},
            {"HUD, arvores (LOD 160 m, max 3 km)", true, 20.0f, false, true, 160.0f, 3000.0f},
            {"HUD, arvores, LOD 80 m", true, 20.0f, false, true, 80.0f, 3000.0f},
            {"HUD, arvores, LOD 300 m", true, 20.0f, false, true, 300.0f, 3000.0f},
            {"HUD, arvores, max 1,5 km", true, 20.0f, false, true, 160.0f, 1500.0f},
            {"HUD, arvores, max 5 km", true, 20.0f, false, true, 160.0f, 5000.0f},
            {"HUD, so modelos 3D ate 3 km (sem impostores)", true, 20.0f, false, true, 3000.0f, 3000.0f},
        };
        const int nPhases = int(sizeof(phases) / sizeof(phases[0]));
        int benchPhase = 0, benchFrame = 0;
        double benchStart = 0.0;
        size_t miniTris = 0;
        GpuTimer gpuScene, gpuMini;
        if (bench) {
            gpuScene.init();
            gpuMini.init();
        }
        struct BenchResult { double frameMs, sceneMs, miniMs; size_t tris; Forest::Stats trees; };
        BenchResult results[16];

        bool wireframe = false;
        double lastTime = glfwGetTime(), fpsTimer = lastTime;
        int frames = 0, frameCount = 0;
        float fps = 0.0f;
        double collisionUntil = -1.0;  // "COLISAO" no titulo ate este instante
        bool collisionShown = false;

        // Volta ao inicio do trilho, parado (menu inicial e "Recomecar").
        auto resetRide = [&]() {
            ride.restart();
            ride.speed = 0.0f;
            ride.lateral = ride.latVel = 0.0f;
            ride.paused = false;
            stats.reset();
            hudDisplay = Hud::Display{};
        };
        TrailMap trailMap;
        Menus::RideSummary lastSummary;  // o painel da pausa desvanece com os valores que tinha
        Menus::Results lastResults;      // idem, painel do fim do trilho
        float endTimer = 0.0f;           // s desde que o ciclista chegou ao fim (JOGO)
        Camera savedCamera = camera;  // camara de jogo guardada ao abrir a pausa
        if (startInMenu) resetRide();

        // Transicao para o jogo (do menu, ou "Recomecar" na pausa): o ciclista
        // volta ao inicio, parado; a pose FINAL e a da camara de jogo nesse
        // ponto, calculada com uma COPIA da camara (assim, no fim, a camara de
        // jogo comeca exatamente onde a transicao acabou: sem salto).
        CameraTransition transition;
        const float kTransitionTime = 2.5f, kMenuFadeTime = 0.4f, kLaunchTime = 3.0f;
        // De onde veio a transicao: decide o painel que desvanece e se o nevoeiro
        // tem de voltar aos poucos (so da pausa, onde estava desligado).
        enum class TransFrom { Menu, Pause, End };
        TransFrom transitionFrom = TransFrom::Menu;
        auto beginTransition = [&](TransFrom source) {
            transitionFrom = source;
            resetRide();
            if (bike.loaded()) bike.update(trail, ride, 0.0f);  // bicicleta no inicio
            CameraPose from = camera.pose();
            // Durante a transicao a camara e uma perspetiva comandada por
            // setPose (o modo Showcase nao faz mais nada; o TopDown da pausa era
            // ortografico e a pose dele ja e a perspetiva equivalente).
            camera.setMode(CameraMode::Showcase);
            Camera target = camera;
            target.setMode(trailView);
            if (trailView == CameraMode::ThirdPerson)
                target.followBike(bike, terrain, 1.0f / 60.0f, glm::vec2(0.0f), 1e9);
            else
                target.followTrail(trail, ride, 1.0f / 60.0f, glm::vec2(0.0f), 1e9, showBike ? &bike : nullptr);
            transition.begin(from, target.pose(), terrain, kTransitionTime);
        };

        // ---------------- Ciclo principal ----------------
        bool firstFrame = true;
        while (!glfwWindowShouldClose(window)) {
            double now = glfwGetTime();
            if (firstFrame) {  // tempo de arranque (glfwGetTime conta desde o glfwInit)
                std::printf("Arranque: %.0f ms ate ao primeiro frame\n", now * 1000.0);
                firstFrame = false;
            }
            float dt = float(now - lastTime);
            lastTime = now;
            // Screenshots deterministas: dt fixo (com o dt real, o screenshot do
            // HUD, em que o ciclista anda, dependia da velocidade da maquina).
            if (shot != Shot::None) dt = 1.0f / 60.0f;
            gs.update(dt);
            if (bench) {
                const BenchPhase& ph = phases[benchPhase];
                showHud = ph.hud;
                minimap.rateHz = ph.hz;
                minimapFullTerrain = ph.full;
                showTrees = ph.trees;
                forest.lodDistance = ph.lod;
                forest.maxDistance = ph.maxd;
                ride.paused = false;
                if (benchFrame == 60) {
                    benchStart = now;
                    gpuScene.reset();
                    gpuMini.reset();
                }
                if (benchFrame == 460) {
                    results[benchPhase] = {1000.0 * (now - benchStart) / 400.0, gpuScene.avg(), gpuMini.avg(), miniTris,
                                           ph.trees ? forest.stats() : Forest::Stats{}};
                    benchFrame = 0;
                    if (++benchPhase == nPhases) {
                        std::printf("\n=== --bench (%dx%d, sem vsync, 400 frames por linha) ===\n",
                                    Input::framebufferWidth(), Input::framebufferHeight());
                        std::printf("%-46s %9s %7s %11s %13s %12s %9s %10s %6s\n", "configuracao", "frame ms", "FPS",
                                    "GPU cena ms", "GPU minimapa", "tri. minimapa", "modelos", "impostores",
                                    "draws");
                        for (int i = 0; i < nPhases; ++i)
                            std::printf("%-46s %9.2f %7.0f %11.2f %10.2f ms %12zu %9zu %10zu %6d\n", phases[i].name,
                                        results[i].frameMs, 1000.0 / results[i].frameMs, results[i].sceneMs,
                                        results[i].miniMs, phases[i].hud ? results[i].tris : size_t(0),
                                        results[i].trees.models, results[i].trees.impostors,
                                        results[i].trees.drawCalls);
                        glfwSetWindowShouldClose(window, GLFW_TRUE);
                    }
                }
                ++benchFrame;
            }
            const bool playing = gs.is(AppState::Playing);
            // Cursor preso no jogo e na transicao, livre nos menus (screenshots: sempre livre).
            Input::setCursorCaptured(gs.cursorCaptured() && shot == Shot::None);

            // ---- Input -> acoes (mapeamento em Input.cpp) ----
            // As teclas de JOGO so contam no estado JOGO. O wasPressed vem sempre
            // primeiro no '&&': consome o evento mesmo fora do jogo (senao um P
            // carregado no menu ficava guardado e disparava ao entrar no jogo).
            // As teclas de visualizacao (K, U, F, R, H, M, T, G, B, N) contam sempre.
            glfwPollEvents();
            using Input::Action;
            // Esc: no jogo abre a PAUSA (congela a simulacao); na pausa volta ao jogo.
            // (Ate a Fase 5 o Esc saia da app; agora sai-se com "Sair" na pausa.)
            bool escPressed = Input::wasPressed(Action::Menu);
            bool pauseRequested = escPressed && playing;
            bool resumeRequested = escPressed && gs.is(AppState::Paused);
            if (shot == Shot::Pause && playing) pauseRequested = true;
            const bool confirmPressed = Input::wasPressed(Action::Confirm);
            bool startPressed = confirmPressed && gs.is(AppState::Menu);
            if (Input::wasPressed(Action::Help)) Input::printHelp();
            if (Input::wasPressed(Action::Wireframe)) {
                wireframe = !wireframe;
                glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
            }
            if (Input::wasPressed(Action::ReloadShaders) && programs.reload()) std::printf("Shaders recarregados.\n");
            if (Input::wasPressed(Action::TrailRenderMode)) {
                mode = mode == TrailMode::Mask ? TrailMode::Ribbon
                     : mode == TrailMode::Ribbon ? TrailMode::Both : TrailMode::Mask;
                std::printf("Trilho: %s\n", modeName(mode));
            }
            if (Input::wasPressed(Action::TrailDebug)) showDebug = !showDebug;
            if (Input::wasPressed(Action::Carve)) {
                toggleCarve(terrain, trail);
                profile.build(trail);  // o relevo mudou: o perfil tambem
            }
            if (Input::wasPressed(Action::ToggleBob)) {
                camera.bobEnabled = !camera.bobEnabled;
                std::printf("Camera bobbing %s\n", camera.bobEnabled ? "ligado" : "desligado");
            }
            if (Input::wasPressed(Action::ToggleSkybox) && skybox.loaded()) {
                showSky = !showSky;
                std::printf("Skybox %s\n", showSky ? "ligada" : "desligada (fundo liso)");
            }

            // Camara: Tab alterna trilho <-> livre. A livre herda posicao e
            // orientacao (estado partilhado na Camera) -> sem saltos.
            if (Input::wasPressed(Action::ToggleCamera) && playing) {
                bool toFree = camera.mode() != CameraMode::Free;
                camera.setMode(toFree ? CameraMode::Free : trailView);
                std::printf("Camara: %s\n", Camera::modeName(camera.mode()));
            }
            // V: 1a <-> 3a pessoa (so com a camara do trilho; na livre nao faz nada).
            if (Input::wasPressed(Action::ToggleView) && playing && camera.mode() != CameraMode::Free && bike.loaded()) {
                trailView = trailView == CameraMode::FollowTrail ? CameraMode::ThirdPerson : CameraMode::FollowTrail;
                camera.setMode(trailView);
                std::printf("Camara: %s\n", Camera::modeName(camera.mode()));
            }
            if (Input::wasPressed(Action::ToggleHud) && playing) {
                showHud = !showHud;
                std::printf("HUD %s\n", showHud ? "visivel" : "escondido");
            }
            if (Input::wasPressed(Action::ToggleNorthUp) && playing) {
                northUp = !northUp;
                std::printf("Minimapa: %s para cima\n", northUp ? "norte" : "rumo");
            }
            if (Input::wasPressed(Action::ToggleLivery) && bike.hasLivery()) {
                bike.useLivery = !bike.useLivery;
                std::printf("Bicicleta: %s\n", bike.useLivery ? "livery UBI" : "cores originais");
            }
            if (Input::wasPressed(Action::ToggleTrees) && forest.loaded()) {
                showTrees = !showTrees;
                std::printf("Arvores %s\n", showTrees ? "visiveis" : "escondidas");
            }
            if (Input::wasPressed(Action::ToggleBike) && bike.loaded()) {
                showBike = !showBike;
                std::printf("Bicicleta %s\n", showBike ? "visivel" : "escondida (camara do enunciado, 3.1)");
            }

            // Simulacao do trilho
            if (Input::wasPressed(Action::ToggleAutopilot) && playing) ride.toggleDrive();
            if (Input::wasPressed(Action::SpeedUp) && playing) ride.changeAutoSpeed(+2.0f);
            if (Input::wasPressed(Action::SpeedDown) && playing) ride.changeAutoSpeed(-2.0f);
            if (Input::wasPressed(Action::Pause) && playing) ride.paused = !ride.paused;
            if (Input::wasPressed(Action::Restart) && playing) {
                ride.restart();
                stats.reset();
            }
            if (Input::wasPressed(Action::ToggleLoop) && playing) {
                ride.loop = !ride.loop;
                std::printf("Loop %s\n", ride.loop ? "ligado" : "desligado");
            }

            // "No trilho" = 1a ou 3a pessoa (no jogo): W/S/A/D conduzem a bicicleta.
            const bool onTrail = playing && camera.mode() != CameraMode::Free;
            // Meia largura do trilho = limite das colisoes: a do trilho VISIVEL
            // (mascara: 1 m; so a fita: 0.75 m). As bordas do debug (T) usam a mesma.
            const float trailHalfWidth = mode == TrailMode::Ribbon ? 0.5f * trail.ribbonWidth : kMaskHalfWidth;
            trail.setDebugEdgeHalfWidth(trailHalfWidth);
            // W/S/A/D so conduzem a bicicleta quando se esta na camara do trilho;
            // na livre movem a camara (e o Ride continua no modo em que estava).
            float steer = onTrail ? float(Input::isDown(Action::Right)) - float(Input::isDown(Action::Left)) : 0.0f;
            // A simulacao so anda no estado JOGO (no menu a bicicleta esta parada).
            if (gs.simulationRuns()) {
                ride.update(dt, onTrail && Input::isDown(Action::Forward), onTrail && Input::isDown(Action::Back),
                            steer, trail.length(), trailHalfWidth);
                stats.update(dt, ride, trail, !ride.paused && !ride.finished);
            }
            if (ride.collided) {
                collisionUntil = now + 0.5;
                std::printf("COLISAO com a borda %s (%.1f km/h)\n", ride.lateral > 0.0f ? "direita" : "esquerda",
                            ride.speed * 3.6f);
            }

            glm::vec2 md = Input::consumeMouseDelta();
            if (shot != Shot::None || !playing) md = glm::vec2(0.0f);  // screenshots: imagem determinista
            // A bicicleta anima-se sempre (tambem vista da camara livre).
            if (bike.loaded()) bike.update(trail, ride, dt);

            // ---- Estados ----
            // MENU: bicicleta parada no inicio, camara de apresentacao com o
            // enquadramento desviado para a parte do ecra a direita do painel.
            int fbW0 = Input::framebufferWidth(), fbH0 = Input::framebufferHeight();
            if (gs.is(AppState::Menu)) {
                if (camera.mode() != CameraMode::Showcase) camera.setMode(CameraMode::Showcase);
                glm::vec4 panel = Menus::startPanel(float(fbW0), float(fbH0));
                float freeCenter = 0.5f * (panel.x + panel.z + float(fbW0));  // px
                camera.lensShift = 2.0f * freeCenter / float(std::max(fbW0, 1)) - 1.0f;
                camera.showcase(bike, terrain, gs.timeInState());
                if (shot == Shot::Transition) startPressed = true;  // screenshot do meio da transicao
                if (startPressed && gs.go(AppState::Transition)) beginTransition(TransFrom::Menu);
            }
            // JOGO -> PAUSA: guarda a camara de jogo (para voltar sem salto) e
            // passa para a vista de cima.
            if (pauseRequested && gs.go(AppState::Paused)) {
                savedCamera = camera;
                camera.setMode(CameraMode::TopDown);
            }
            if (resumeRequested && gs.go(AppState::Playing)) camera = savedCamera;
            // JOGO -> FIM: chegou ao fim do trilho sem loop. Espera 0.8 s (ve-se a
            // bicicleta parar) e mostra os resultados; a camara de jogo fica parada.
            if (gs.is(AppState::Playing)) {
                endTimer = ride.finished && !ride.loop ? endTimer + dt : 0.0f;
                if ((endTimer > 0.8f || (shot == Shot::End && ride.finished)) && gs.go(AppState::Finished))
                    endTimer = 0.0f;
            }
            // PAUSA: o estado atual visto de CIMA, na vertical (TopDown,
            // ortografica), centrado no ciclista e com o trilho todo visivel na
            // parte do ecra a direita do painel (lens shift, como no menu).
            if (gs.is(AppState::Paused)) {
                glm::vec3 c = trail.pointAt(ride.s, ride.lateral);
                float dxMax = 1.0f, dzMax = 1.0f;
                for (const TrailSample& smp : trail.samples()) {
                    dxMax = std::max(dxMax, std::fabs(smp.pos.x - c.x));
                    dzMax = std::max(dzMax, std::fabs(smp.pos.z - c.z));
                }
                // O mapa tambem enquadra os pontos de referencia (a cidade fica
                // ~2 km a leste do trilho e as Penhas a norte).
                for (const Landmark& l : landmarks.places()) {
                    dxMax = std::max(dxMax, std::fabs(l.pos.x - c.x));
                    dzMax = std::max(dzMax, std::fabs(l.pos.z - c.z));
                }
                glm::vec4 panel = Menus::pausePanel(float(fbW0), float(fbH0));
                float aspect = float(fbW0) / float(std::max(fbH0, 1));
                float left = 2.0f * (panel.x + panel.z) / float(std::max(fbW0, 1)) - 1.0f;  // NDC do fim do painel
                float halfW = 0.5f * (1.0f - left);  // meia largura (NDC) da zona livre
                // Meia altura (m) para caber: |dz| <= 0.9 h e |dx| <= 0.9 * halfW * h * aspect.
                float h = std::max(dzMax / 0.9f, dxMax / (0.9f * halfW * aspect));
                camera.topDown(c, h);
                camera.lensShift = left + halfW;  // centro da zona livre
            }
            // TRANSICAO: a camara segue a curva (Bezier + slerp); no fim passa
            // para a camara de jogo e o ciclista arranca suavemente.
            if (gs.is(AppState::Transition)) {
                if (shot == Shot::Transition) gs.setTimeInState(std::min(transitionAt, 0.999f) * kTransitionTime);
                float t = gs.timeInState();
                if (!transition.done(t)) {
                    camera.setPose(transition.at(t));
                } else {
                    camera.setMode(trailView);
                    ride.startRamp(kLaunchTime);
                    gs.go(AppState::Playing);
                }
            }

            if (camera.mode() == CameraMode::Showcase) {
                // (ja posicionada acima)
            } else if (camera.mode() == CameraMode::FollowTrail) {
                camera.followTrail(trail, ride, dt, md, Input::secondsSinceMouseMoved(), showBike ? &bike : nullptr);
            } else if (camera.mode() == CameraMode::ThirdPerson) {
                camera.followBike(bike, terrain, dt, md, Input::secondsSinceMouseMoved());
            } else {
                float fwd = float(Input::isDown(Action::Forward)) - float(Input::isDown(Action::Back));
                float right = float(Input::isDown(Action::Right)) - float(Input::isDown(Action::Left));
                float up = float(Input::isDown(Action::Up)) - float(Input::isDown(Action::Down));
                camera.move(fwd, right, up, dt, Input::isDown(Action::Fast));
                camera.rotate(md.x, md.y);
                // Nao deixar a camara livre entrar no terreno.
                glm::vec3 cp = camera.position();
                float ground = terrain.heightAt(cp.x, cp.z) + 2.0f;
                if (cp.y < ground) camera.setPosition(glm::vec3(cp.x, ground, cp.z));
            }

            // Titulo (2x por segundo; a cada frame seria ilegivel): modo de camara,
            // auto/manual, velocidade, distancia, desvio lateral (manual), altitude,
            // FPS. Atualizado tambem logo ao bater e quando o "COLISAO" expira.
            ++frames;
            const bool showCollision = now < collisionUntil;
            if (now - fpsTimer >= 0.5 || showCollision != collisionShown) {
                if (now - fpsTimer >= 0.5) {
                    fps = float(frames / (now - fpsTimer));
                    frames = 0;
                    fpsTimer = now;
                }
                collisionShown = showCollision;
                float alt = onTrail ? trail.pointAt(ride.s, ride.lateral).y : camera.position().y;
                char lat[32] = "";
                if (ride.drive == Ride::Drive::Manual) std::snprintf(lat, sizeof(lat), " | d %+.2f m", ride.lateral);
                char title[320];
                std::snprintf(title, sizeof(title),
                              "BikeTrail | camara %s | %s%s%s | %.1f km/h | %.2f / %.2f km%s | alt %.0f m | %.0f FPS%s",
                              Camera::modeName(camera.mode()),
                              ride.drive == Ride::Drive::Auto ? "auto" : "manual",
                              ride.paused ? " (pausa)" : ride.finished ? " (fim)" : "", ride.loop ? " loop" : "",
                              ride.speed * 3.6f, ride.s / 1000.0f, trail.length() / 1000.0f, lat, alt, fps,
                              showCollision ? " | COLIS\u00C3O!" : "");  // titulo em UTF-8
                if (!playing) std::snprintf(title, sizeof(title), "BikeTrail | %s", GameState::name(gs.state()));
                glfwSetWindowTitle(window, title);
            }

            // ---- Minimapa (Fase 7): vista de cima -> FBO (render-to-texture) ----
            // So no JOGO com o HUD visivel, e no maximo minimap.rateHz vezes por
            // segundo (a imagem guardada continua a ser mostrada entre atualizacoes).
            // Desenha-se so a regiao do terreno por baixo do minimapa (renderRegion).
            const bool hudOn = showHud && gs.is(AppState::Playing) && minimapOk;
            if (hudOn && minimap.due(now)) {
                glm::vec3 rc = bike.loaded() ? bike.toWorld(glm::vec3(0.6f, 0.0f, 0.0f)) : trail.pointAt(ride.s);
                if (bench) gpuMini.begin();
                minimap.begin(rc, now);
                const Fog noFog{0.0f, kSkyColor, false, glm::vec4(0.0f), 0.0f};
                GLSLProgram& mp = *programs.terrain;
                mp.use();
                setSceneUniforms(mp, minimap.view(rc), minimap.projection(), rc + glm::vec3(0, 3000, 0), noFog);
                setTerrainUniforms(mp);
                mp.setUniform("uMapView", true);  // o pinhal como manchas verde-escuras
                const float h = 0.5f * minimap.sideMeters + 20.0f;
                if (minimapFullTerrain) {
                    terrain.render();
                    miniTris = terrain.triangleCount();
                } else {
                    miniTris = terrain.renderRegion(rc.x - h, rc.z - h, rc.x + h, rc.z + h);
                }
                miniTrail.draw(*programs.map, minimap.viewProj(rc), trail, ride.s, rc,
                               bike.loaded() ? bike.forward() : trail.tangentAt(ride.s), minimap.metersPerPixel());
                minimap.end(Input::framebufferWidth(), Input::framebufferHeight());
                if (bench) gpuMini.end();
            }

            // ---- Render ----
            int fbW = Input::framebufferWidth(), fbH = Input::framebufferHeight();
            if (fbW == 0 || fbH == 0) continue;  // janela minimizada
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glm::mat4 proj = camera.projection(float(fbW) / float(fbH));
            // Vista de cima (pausa): sem nevoeiro, como um mapa. Na transicao que
            // sai da pausa ("Recomecar") o nevoeiro volta aos poucos (mesmo u da
            // camara): sem isso, a 12 km de altura a imagem ficava de repente branca.
            float frameFog = gs.is(AppState::Paused) ? 0.0f : fogDensity;
            if (gs.is(AppState::Transition) && transitionFrom == TransFrom::Pause)
                frameFog = fogDensity * CameraTransition::ease(gs.timeInState() / kTransitionTime);
            const Fog fog{frameFog, kSkyColor, showSky,
                          glm::vec4(terrain.minX(), terrain.minZ(), terrain.minX() + terrain.width(),
                                    terrain.minZ() + terrain.depth()),
                          frameFog > 0.0f ? edgeFade : 0.0f};
            // O cubemap fica sempre na sua unidade (o nevoeiro dos shaders le-o).
            glActiveTexture(GL_TEXTURE0 + kSkyUnit);
            glBindTexture(GL_TEXTURE_CUBE_MAP, skybox.texture());

            if (bench) gpuScene.begin();
            // Terreno (com a mascara do trilho se o modo a incluir)
            GLSLProgram& tp = *programs.terrain;
            tp.use();
            setSceneUniforms(tp, camera, proj, fog);
            setTerrainUniforms(tp);
            tp.setUniform("uMapView", gs.is(AppState::Paused));  // vista de cima da pausa = mapa
            terrain.render();

            // Fita: 5 cm acima do terreno + glPolygonOffset. O offset puxa a
            // profundidade da fita para a camara ao nivel do depth buffer: ao
            // longe, a precisao do depth e de dezenas de cm e os 5 cm sozinhos
            // nao evitavam z-fighting (cintilar entre fita e relva).
            if (mode != TrailMode::Mask) {
                GLSLProgram& rp = *programs.trail;
                rp.use();
                setSceneUniforms(rp, camera, proj, fog);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, dirtTex);
                rp.setUniform("uDirtTex", 1);
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(-1.0f, -2.0f);
                trail.render();
                glDisable(GL_POLYGON_OFFSET_FILL);
            }

            // Bicicleta: Phong com as mesmas luz/nevoeiro. Sem culling: o modelo
            // tem pecas finas (raios, cabos) cujas faces se veem dos dois lados.
            if (showBike) {
                GLSLProgram& bp = *programs.bike;
                bp.use();
                setSceneUniforms(bp, camera, proj, fog);
                glDisable(GL_CULL_FACE);
                bike.render(bp);
                glEnable(GL_CULL_FACE);
            }

            // Arvores (Fase 10): instancing por blocos, modelo perto e impostor longe.
            // Nao na vista de cima da pausa (ai o pinhal aparece como manchas no chao).
            if (showTrees && forest.loaded() && !gs.is(AppState::Paused)) {
                GLSLProgram& ep = *programs.tree;
                GLSLProgram& ip = *programs.impostor;
                ep.use();
                setSceneUniforms(ep, camera, proj, fog);
                ip.use();
                setSceneUniforms(ip, camera, proj, fog);
                // Menu: sem as arvores a menos de 30 m da camara (a copa atras da
                // bicicleta tapava o fundo); na transicao o raio desce ate 0.
                forest.nearCull = 0.0f;
                if (gs.is(AppState::Menu)) forest.nearCull = 30.0f;
                if (gs.is(AppState::Transition) && transitionFrom == TransFrom::Menu)
                    forest.nearCull = 30.0f * (1.0f - CameraTransition::ease(gs.timeInState() / kTransitionTime));
                forest.render(ep, ip, camera.view(), proj, camera.position(), float(now));
            }

            // Skybox: DEPOIS do terreno, para o early-z descartar os pixeis tapados.
            // view sem translacao (mat4(mat3(view))) -> o cubo acompanha a camara;
            // no vertex shader z = w -> profundidade 1.0, o plano de fundo. Com
            // GL_LEQUAL passa onde o depth buffer ainda tem o valor do clear (1.0).
            // Sem culling: vemos o cubo por dentro.
            if (showSky) {
                GLSLProgram& kp = *programs.sky;
                kp.use();
                kp.setUniform("uViewRot", glm::mat4(glm::mat3(camera.view())));
                kp.setUniform("uProjection", proj);
                kp.setUniform("uSkyTex", kSkyUnit);
                kp.setUniform("uFogLod", kFogLod);
                kp.setUniform("uFogElev", kFogElev);
                kp.setUniform("uHorizonFade", kHorizonFade);
                glDepthFunc(GL_LEQUAL);
                glDisable(GL_CULL_FACE);
                skybox.render();
                glEnable(GL_CULL_FACE);
                glDepthFunc(GL_LESS);
            }

            if (bench) gpuScene.end();

            // Debug por cima de tudo: sem depth test.
            if (showDebug) {
                int ptW, ptH;  // tamanho atual da janela em pontos
                glfwGetWindowSize(window, &ptW, &ptH);
                float pixelScale = ptW > 0 ? float(fbW) / float(ptW) : 1.0f;  // 2 no Retina
                glDisable(GL_DEPTH_TEST);
                glm::vec3 rider = trail.pointAt(ride.s, ride.lateral) + glm::vec3(0, 0.2f, 0);
                trail.renderDebug(*programs.debug, proj * camera.view(), pixelScale, &rider);
                glEnable(GL_DEPTH_TEST);
            }

            // Pausa: o trilho como num mapa (percorrido / por percorrer, seta do
            // ciclista), por cima do terreno visto de cima.
            if (gs.is(AppState::Paused)) {
                float mpp = 2.0f * camera.orthoHalfHeight() / float(fbH);  // metros por pixel
                glm::vec3 rp = bike.loaded() ? bike.toWorld(glm::vec3(0.6f, 0.0f, 0.0f)) : trail.pointAt(ride.s);
                glm::vec3 rd = bike.loaded() ? bike.forward() : trail.tangentAt(ride.s);
                trailMap.draw(*programs.map, proj * camera.view(), trail, ride.s, rp, rd, mpp);
            }

            // ---- UI 2D por cima da cena ----
            // O clique do rato e lido (e consumido) sempre, para nao ficar guardado.
            bool clicked = Input::mouseClicked();
            if (gs.is(AppState::Menu)) {
                ui.begin(fbW, fbH, shot == Shot::None ? Input::cursorPos() : glm::vec2(-1), Input::mouseDown(), clicked);
                if (Menus::drawStart(ui, 1.0f) && gs.go(AppState::Transition)) beginTransition(TransFrom::Menu);
                ui.end();
            } else if (gs.is(AppState::Paused)) {
                Menus::RideSummary sum;
                sum.distance = ride.s;
                sum.total = trail.length();
                sum.odometer = stats.odometer;
                sum.time = stats.time;
                sum.altitude = trail.pointAt(ride.s, ride.lateral).y;
                lastSummary = sum;
                ui.begin(fbW, fbH, shot == Shot::None ? Input::cursorPos() : glm::vec2(-1), Input::mouseDown(), clicked);
                landmarks.drawOnMap(ui, proj * camera.view(), 1.0f);
                Landmarks::drawAttribution(ui, cfg.georeferenced, 1.0f);
                Menus::PauseChoice choice = Menus::drawPause(ui, sum, 1.0f);
                ui.end();
                if (choice == Menus::PauseChoice::Continue && gs.go(AppState::Playing)) camera = savedCamera;
                if (choice == Menus::PauseChoice::Restart && gs.go(AppState::Transition)) beginTransition(TransFrom::Pause);
                if (choice == Menus::PauseChoice::MainMenu && gs.go(AppState::Menu)) {
                    resetRide();
                    camera.setMode(CameraMode::Showcase);
                }
                if (choice == Menus::PauseChoice::Quit) glfwSetWindowShouldClose(window, GLFW_TRUE);
            } else if (gs.is(AppState::Finished)) {
                Menus::Results res;
                res.time = stats.time;
                res.distance = ride.s;
                res.odometer = stats.odometer;
                res.maxSpeed = stats.maxSpeed;
                res.gain = stats.gain;
                res.loss = stats.loss;
                lastResults = res;
                float a = shot != Shot::None ? 1.0f : std::clamp(gs.timeInState() / 0.4f, 0.0f, 1.0f);
                ui.begin(fbW, fbH, shot == Shot::None ? Input::cursorPos() : glm::vec2(-1), Input::mouseDown(), clicked);
                Menus::EndChoice choice = Menus::drawResults(ui, res, a);
                ui.end();
                if (confirmPressed) choice = Menus::EndChoice::Restart;
                if (choice == Menus::EndChoice::Restart && gs.go(AppState::Transition)) beginTransition(TransFrom::End);
                if (choice == Menus::EndChoice::MainMenu && gs.go(AppState::Menu)) {
                    resetRide();
                    camera.setMode(CameraMode::Showcase);
                }
            } else if (hudOn) {
                // HUD: entra com fade (0.5 s) sempre que se entra no JOGO.
                float a = std::clamp(gs.timeInState() / 0.5f, 0.0f, 1.0f);
                if (shot != Shot::None) a = 1.0f;
                glm::vec3 rp = bike.loaded() ? bike.toWorld(glm::vec3(0.6f, 0.0f, 0.0f)) : trail.pointAt(ride.s);
                glm::vec3 rd = bike.loaded() ? bike.forward() : trail.tangentAt(ride.s);
                ui.begin(fbW, fbH, glm::vec2(-1), false, false);
                Hud::drawMinimap(ui, minimap, rp, Hud::bearingDeg(rd), northUp, a, &landmarks.compass());
                Hud::drawDataPanel(ui, hudDisplay, stats, ride.paused || ride.finished ? 0.0f : ride.speed,
                                   trail.pointAt(ride.s, ride.lateral).y, ride.s, trail.length(), a);
                Hud::drawProfile(ui, profile, ride.s, a);
                ui.end();
            } else if (gs.is(AppState::Transition) && gs.timeInState() < kMenuFadeTime) {
                // O menu de onde se veio desvanece nos primeiros 0.4 s (sem rato).
                float a = 1.0f - gs.timeInState() / kMenuFadeTime;
                ui.begin(fbW, fbH, glm::vec2(-1), false, false);
                if (transitionFrom == TransFrom::Menu) Menus::drawStart(ui, a);
                else if (transitionFrom == TransFrom::Pause) Menus::drawPause(ui, lastSummary, a);
                else Menus::drawResults(ui, lastResults, a);
                ui.end();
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
        glDeleteTextures(1, &rockTex);
        glDeleteTextures(1, &forestFloorTex);
        if (canopyTex) glDeleteTextures(1, &canopyTex);
        glDeleteTextures(1, &dryTex);
    }  // <- terreno, trilho, mascara e programas destruidos aqui, com o contexto ainda valido

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
