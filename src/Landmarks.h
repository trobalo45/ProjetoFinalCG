/*
 * Landmarks - pontos de referencia reais (Fase 9): UBI, centro, estacao...
 *
 * Lidos de assets/real/landmarks.json (gerado por tools/osm_landmarks.py a
 * partir do OpenStreetMap; (c) OpenStreetMap contributors, ODbL). A altura de
 * cada ponto vem do terreno, como a do trilho. A partida e a chegada do
 * trilho juntam-se a lista.
 *
 * Onde aparecem:
 *   - mapa da pausa: disco + nome, projetados com a mesma view/projection;
 *   - bussola do minimapa: "Torre" (fora do recorte) na direcao real, com a
 *     distancia (desenhada por Hud::drawMinimap a partir de compass()).
 * Os nomes sao desenhados pela UI 2D (texto sempre direito).
 * (Na Fase 10 sairam, por opcao estetica, os marcadores do minimapa, os postes
 * 3D na paisagem e a tecla X: ver NOTAS.md.)
 */
#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>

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
    // Pontos do recorte ("landmarks") e da bussola ("compass"). false se o
    // ficheiro nao existir (ex. terreno provisorio): fica so a partida/chegada.
    bool load(const std::string& path, const Terrain& terrain);
    void setTrailEnds(const Trail& trail);  // "Partida" e "Chegada"

    const std::vector<Landmark>& places() const { return places_; }   // inclui partida/chegada
    const std::vector<Landmark>& compass() const { return compass_; }

    // ---- Mapa da pausa (vista de cima) ----
    void drawOnMap(UI& ui, const glm::mat4& viewProj, float alpha) const;
    // Atribuicao dos dados (canto inferior direito do mapa da pausa).
    static void drawAttribution(UI& ui, bool osm, float alpha);

    // Cor de cada tipo (a partida/chegada iguais as do TrailMap).
    static glm::vec4 color(Landmark::Kind k);
    // Etiqueta: texto num "comprimido" escuro (legivel sobre relva e ceu).
    // labelRect: o retangulo (x0, y0, x1, y1) que ocuparia, com o anchor a
    // esquerda (dx > 0), a direita (dx < 0) ou ao centro (dx == 0) do texto e
    // dy na vertical; drawLabel: o desenho nesse retangulo. Separados para
    // quem chama poder testar sobreposicoes antes de desenhar.
    static glm::vec4 labelRect(UI& ui, glm::vec2 anchor, float dx, float dy, const std::string& text, float size);
    static void drawLabel(UI& ui, const glm::vec4& rect, const std::string& text, float size, float alpha);
    // "2,6 km" / "850 m"
    static std::string distanceText(float meters);

private:
    std::vector<Landmark> places_, compass_;
};
