/*
 * Forest - as arvores reais do LiDAR (Fase 10): ~282 mil, de assets/real/trees.bin
 * (tools/canopy.py).
 *
 * Como se desenham centenas de milhares de arvores a 60+ FPS:
 *   1. INSTANCING (Cookbook cap. 10, sceneparticlesinstanced, MIT): 2 malhas
 *      low-poly (pinheiro e folhosa, Kenney CC0) enviadas uma vez; cada arvore e
 *      uma INSTANCIA com uma matriz (posicao, yaw aleatorio, escala = raio e
 *      altura reais) e um vec4 (cor, fase do vento, yaw, altura). Um draw call
 *      desenha milhares de arvores.
 *   2. BLOCOS de 128 x 128 m: as instancias estao ordenadas por bloco no VBO;
 *      cada bloco tem a sua caixa (AABB). Por frame, no CPU: frustum culling dos
 *      blocos e distancia minima/maxima a camara -> so os blocos visiveis e
 *      dentro da distancia sao desenhados (GL 4.1 nao tem base instance: o
 *      inicio dos atributos de instancia muda por bloco com glVertexAttribPointer).
 *   3. LOD: perto, o modelo 3D; longe, um IMPOSTOR (um quad virado para a camara
 *      com a imagem do proprio modelo, gerada no arranque em 8 vistas a volta
 *      do eixo vertical, com albedo + normal para ser iluminado como o modelo).
 *      A passagem e POR ARVORE no vertex shader, numa banda com dithering
 *      complementar (Bayer 4x4): nunca piscam nem aparecem os dois.
 *   4. Ao longe as arvores desvanecem (alpha-to-coverage) ate maxDistance; o
 *      chao do pinhal (canopy.png, mais escuro) continua a mostrar a floresta.
 */
#pragma once

#include "GLCommon.h"

#include <glm/glm.hpp>
#include <string>
#include <vector>

class GLSLProgram;
class Terrain;

class Forest {
public:
    Forest() = default;
    Forest(const Forest&) = delete;
    Forest& operator=(const Forest&) = delete;
    ~Forest();

    // trees.bin + as duas malhas (.mesh, tools/prepare_trees.py). A altura de
    // cada arvore vem do terreno.
    bool load(const std::string& treesPath, const std::string& pineMesh, const std::string& broadleafMesh,
              const Terrain& terrain);
    // Atlas dos impostores (FBO com 2 texturas: albedo e normal), desenhado com
    // o programa das arvores 3D em modo uBake. Chamar uma vez depois de load().
    bool bakeImpostors(GLSLProgram& treeProg);

    // Desenha os blocos visiveis. Os programas ja tem a luz e o nevoeiro
    // (setSceneUniforms no main); aqui pom-se o resto (LOD, vento, atlas).
    void render(GLSLProgram& treeProg, GLSLProgram& impostorProg, const glm::mat4& view, const glm::mat4& proj,
                const glm::vec3& camPos, float time);

    bool loaded() const { return total_ > 0; }
    size_t count() const { return total_; }

    // Contadores do ultimo render (para o --bench).
    struct Stats { int blocks = 0, modelBlocks = 0, impostorBlocks = 0, drawCalls = 0; size_t models = 0, impostors = 0; };
    const Stats& stats() const { return stats_; }

    float lodDistance = 160.0f;   // m: modelo 3D ate aqui (centro da banda)
    float lodBand = 30.0f;        // m: largura do cross-fade modelo <-> impostor
    float maxDistance = 3000.0f;  // m: alem disto nao ha arvores (o chao do pinhal continua)
    float farFade = 600.0f;       // m: desvanecimento antes de maxDistance
    float blockSize = 128.0f;     // m
    float nearCull = 0.0f;        // m: arvores mais perto da camara escondidas (menu); 0 = nenhuma
    float windAmp = 0.012f;       // fracao da altura que o topo oscila
    glm::vec2 windDir = glm::normalize(glm::vec2(0.8f, 0.6f));

private:
    struct Instance { glm::mat4 model; glm::vec4 extra; };  // 80 bytes
    struct Block {
        glm::vec3 lo{1e9f}, hi{-1e9f};
        GLint first[2] = {0, 0};
        GLsizei count[2] = {0, 0};
    };
    struct Species {
        GLuint meshVao = 0, meshVbo = 0, quadVao = 0, instVbo = 0;
        GLsizei meshVerts = 0;
        GLuint albedo = 0, normal = 0;  // atlas do impostor
        glm::vec3 leaf{0.0f}, bark{0.0f};
    };
    bool loadMesh(const std::string& path, Species& sp);
    void bindInstances(GLuint vao, GLuint vbo, GLint first);

    Species species_[2];
    std::vector<Block> blocks_;
    size_t total_ = 0;
    GLuint quadVbo_ = 0;
    Stats stats_;
    static constexpr int kViews = 8;
    static constexpr int kCellW = 160, kCellH = 256;  // pixeis de cada vista no atlas
};
