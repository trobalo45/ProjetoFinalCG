/*
 * Bike - bicicleta 3D (Fase 5, extra): 7 pecas .obj + rig, animadas e
 * colocadas no trilho com uma HIERARQUIA de transformacoes.
 *
 * Modelo: "MTB Mongoose Tyax" de Saushkin (Sketchfab, CC BY 4.0), separado
 * em pecas por tools/prepare_bike.py. Espaco da bicicleta (o dos .obj e do
 * bike_rig.txt): +X frente, +Y cima, +Z direita, metros, origem no chao por
 * baixo do eixo de tras. Cada .obj tem a origem no seu eixo de rotacao.
 *
 * Hierarquia (cada linha multiplica a de cima; M = matriz da bicicleta):
 *   quadro       M
 *   roda_tras    M * T(eixo_tras)  * Rz(-rodas)
 *   pedaleiro    M * T(pedaleiro)  * Rz(-pedal)
 *   pedal_esq/dir  ... pedaleiro   * T(pedal - pedaleiro) * Rz(+pedal)   (fica horizontal)
 *   direcao      M * T(pivo)       * R(eixo_direcao, guiador)
 *   roda_frente    ... direcao     * T(eixo_frente - pivo) * Rz(-rodas)
 * M = [frente | cima | direita | P(s)]: assente nas duas rodas (tras em P(s),
 * frente em P(s + entre-eixos)), com o pitch do terreno e a inclinacao (roll)
 * nas curvas. Ver NOTAS.md, Fase 5.
 */
#pragma once

#include "ObjMesh.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>

class Trail;
class Ride;
class GLSLProgram;

struct BikeRig {
    float wheelbase = 1.2f, wheelRadius = 0.378f;
    glm::vec3 rearAxle{0.0f}, frontAxle{0.0f}, crank{0.0f}, pedalL{0.0f}, pedalR{0.0f};
    glm::vec3 steerPivot{0.0f}, steerAxis{0, 1, 0};
    bool load(const std::string& path);
};

class Bike {
public:
    enum Part { Frame, Steering, FrontWheel, RearWheel, Crank, PedalL, PedalR, NumParts };

    Bike() = default;
    Bike(const Bike&) = delete;
    Bike& operator=(const Bike&) = delete;
    ~Bike();

    // dir: pasta com bike_rig.txt, bike_<peca>.obj e as texturas.
    bool load(const std::string& dir);
    bool loaded() const { return loaded_; }

    // Posicao, orientacao e animacao a partir do estado do ciclista.
    void update(const Trail& trail, const Ride& ride, float dt);
    // Desenha as pecas; prog ja tem os uniforms de cena (luz, camara, nevoeiro).
    void render(GLSLProgram& prog) const;

    glm::mat4 partMatrix(Part p) const;  // matriz completa (hierarquia) de uma peca
    const glm::mat4& frame() const { return frame_; }
    glm::vec3 toWorld(const glm::vec3& local) const { return glm::vec3(frame_ * glm::vec4(local, 1.0f)); }
    glm::vec3 eyeWorld() const { return toWorld(eyeLocal); }
    glm::vec3 forward() const { return glm::vec3(frame_[0]); }
    float lean() const { return lean_; }    // rad, + = inclinada para a esquerda
    float steer() const { return steer_; }  // rad, + = guiador virado para a esquerda
    const BikeRig& rig() const { return rig_; }

    // Livery (Fase 6): Base_Color com as cores e os autocolantes da UBI
    // (bike_base_color_ubi.png, tools/livery_bike/) ou a original do modelo.
    bool useLivery = true;
    bool hasLivery() const { return texLivery_ != 0; }

    // Olhos do ciclista (1.a pessoa), no espaco da bicicleta: por cima do
    // tubo superior, entre o selim e o guiador.
    glm::vec3 eyeLocal{0.30f, 1.50f, 0.0f};
    float maxSteerDeg = 30.0f;
    float maxLeanDeg = 35.0f;
    float steerTau = 0.2f;   // s, suavizacao do guiador
    float leanTau = 0.3f;    // s, suavizacao da inclinacao
    float curvatureWindow = 3.0f;  // m, meia janela da curvatura do trilho
    // Contacto das rodas (Fase 6): altura = MEDIA do terreno em contactSamples
    // pontos ao longo do trilho, em [-contactHalfWindow, +contactHalfWindow]
    // a volta do ponto de contacto (filtro "caixa"). Ver wheelContact e NOTAS.md.
    float contactHalfWindow = 0.5f;  // m
    int contactSamples = 11;

private:
    // Ponto de contacto de uma roda a distancia x do trilho (desvio 'lateral'),
    // com a altura media do terreno na janela (ver contactHalfWindow).
    glm::vec3 wheelContact(const Trail& trail, float x, float lateral) const;

    BikeRig rig_;
    std::unique_ptr<ObjMesh> parts_[NumParts];
    GLuint texColor_ = 0, texLivery_ = 0, texRough_ = 0, texMetal_ = 0;
    bool loaded_ = false;

    glm::mat4 frame_{1.0f};
    float wheelAngle_ = 0.0f;  // rad, acumulado (v / r) dt
    float crankAngle_ = 0.0f;  // rad, = fase da pedalada / 2
    float steer_ = 0.0f, lean_ = 0.0f;
    float lastS_ = 0.0f, lastHeading_ = 0.0f;
    bool init_ = false;
};
