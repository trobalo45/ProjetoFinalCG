/*
 * Landmarks - pontos de referencia reais (Fase 9): UBI, centro, estacao...
 *
 * Lidos de assets/real/landmarks.json (gerado por tools/osm_landmarks.py a
 * partir do OpenStreetMap; (c) OpenStreetMap contributors, ODbL). A altura de
 * cada ponto vem do terreno, como a do trilho. A partida e a chegada do
 * trilho juntam-se a lista (so nos mapas).
 *
 * Onde aparecem (tecla X mostra/esconde tudo):
 *   - minimapa (Hud::drawMinimap): disco + nome dentro do circulo; fora dele,
 *     uma seta no bordo na direcao do ponto;
 *   - bussola: "Torre" (fora do recorte) na direcao real, com a distancia;
 *   - mapa da pausa: disco + nome, projetados com a mesma view/projection;
 *   - mundo 3D: um poste fino (billboard virado para a camara, sem nevoeiro,
 *     por isso ve-se por cima dele) com o nome por cima, ate maxDistance.
 * Os nomes sao sempre desenhados pela UI 2D (texto direito), em todos os casos.
 */
#pragma once

#include "GLCommon.h"

#include <glm/glm.hpp>
#include <string>
#include <vector>

class GLSLProgram;
class Terrain;
class Trail;
class UI;

struct Landmark {
    enum class Kind { Place, Start, Finish, Compass };
    std::string name, type, osm;
    glm::vec3 pos{0.0f};  // coordenadas locais; y = altura do terreno
    Kind kind = Kind::Place;
};

class Landmarks {
public:
    Landmarks() = default;
    Landmarks(const Landmarks&) = delete;
    Landmarks& operator=(const Landmarks&) = delete;
    ~Landmarks();

    // Pontos do recorte ("landmarks") e da bussola ("compass"). false se o
    // ficheiro nao existir (ex. terreno provisorio): fica so a partida/chegada.
    bool load(const std::string& path, const Terrain& terrain);
    void setTrailEnds(const Trail& trail);  // "Partida" e "Chegada"

    const std::vector<Landmark>& places() const { return places_; }   // inclui partida/chegada
    const std::vector<Landmark>& compass() const { return compass_; }
    // Caixa (x0, z0, x1, z1) dos pontos do mapa, para a pausa os enquadrar.
    glm::vec4 bounds() const;

    // ---- Mundo 3D ----
    // Postes: um quad por ponto, virado para a camara a volta do eixo vertical,
    // com largura constante em pixeis (proj11 = projection[1][1] = 1/tan(fov/2)).
    void renderPoles(GLSLProgram& mapProg, const glm::mat4& viewProj, const glm::vec3& camPos, float proj11,
                     float fbH, float alpha);
    // Nomes por cima dos postes (UI ja em begin()). Escondidos se o topo do
    // poste estiver tapado pelo terreno (raio camara -> topo amostrado).
    void drawLabels3D(UI& ui, const glm::mat4& viewProj, const glm::vec3& camPos, const Terrain& terrain,
                      float alpha) const;

    // ---- Mapa da pausa (vista de cima) ----
    void drawOnMap(UI& ui, const glm::mat4& viewProj, float alpha) const;
    // Atribuicao dos dados (canto inferior direito do mapa da pausa).
    static void drawAttribution(UI& ui, bool osm, float alpha);

    // Cor de cada tipo (a partida/chegada iguais as do TrailMap).
    static glm::vec4 color(Landmark::Kind k);
    // Etiqueta: texto num "comprimido" escuro (legivel sobre relva e ceu).
    // anchor = ponto de referencia; o texto fica a direita (dx > 0) ou a
    // esquerda (dx < 0), centrado na vertical.
    static void label(UI& ui, glm::vec2 anchor, float dx, const std::string& text, float size, float alpha);
    // As duas metades de label(): o retangulo (x0, y0, x1, y1) que a etiqueta
    // ocuparia (dy desloca na vertical) e o desenho nesse retangulo. Servem para
    // quem chama testar sobreposicoes antes de desenhar (minimapa).
    static glm::vec4 labelRect(UI& ui, glm::vec2 anchor, float dx, float dy, const std::string& text, float size);
    static void drawLabel(UI& ui, const glm::vec4& rect, const std::string& text, float size, float alpha);
    // "2,6 km" / "850 m"
    static std::string distanceText(float meters);

    float poleHeight = 60.0f;      // m acima do terreno
    float poleWidthPx = 3.0f;      // px do framebuffer (x2 no Retina pela escala da UI)
    float maxDistance = 9000.0f;   // m: alem disto o poste e o nome desaparecem
    float fadeStart = 0.75f;       // fracao de maxDistance onde comeca o desvanecimento

private:
    float fadeAt(float d) const;
    std::vector<Landmark> places_, compass_;
    struct Vertex { glm::vec3 pos; glm::vec4 color; };
    std::vector<Vertex> verts_;
    GLuint vao_ = 0, vbo_ = 0;
};
