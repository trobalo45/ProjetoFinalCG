/*
 * Trail - trilho de BTT sobre o terreno.
 *
 * Pipeline:
 *   ficheiro (x z por linha) -> pontos de controlo com y = surfaceHeightAt(x,z)
 *   -> Spline P(t) (interface; por omissao Catmull-Rom centripeta)
 *   -> reamostragem a cada ~1 m de comprimento de arco (tFromDistance)
 *   -> cada amostra "assente" no terreno: y = surfaceHeightAt(x,z)
 *   -> fita (ribbon), mascara (TrailMask), estatisticas, debug.
 *
 * Porque reassentar as amostras: a spline so conhece a altura nos pontos de
 * controlo (afastados ate ~900 m); entre eles interpola a direito no ar,
 * atravessando morros e passando por cima de vales. O trilho real segue o
 * chao, por isso a altura de cada amostra vem do terreno, nao da spline.
 *
 * Altura usada: Terrain::surfaceHeightAt (a altura EXATA dos triangulos
 * desenhados), para o trilho, a mascara, a fita e a camara estarem todos
 * sobre a mesma superficie que se ve no ecra.
 */
#pragma once

#include "Drawable.h"
#include "Spline.h"
#include "TriangleMesh.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class Terrain;
class GLSLProgram;

struct TrailSample {
    glm::vec3 pos;      // posicao assente no terreno
    glm::vec3 splineT;  // tangente da spline T(t) (para a orientacao lateral da fita)
    float s;            // distancia 3D percorrida no trilho assente (m)
    float sH;           // distancia horizontal percorrida (m), para o declive
};

struct TrailStats {
    float splineLength = 0;  // comprimento da curva P(t) (no ar)
    float length = 0;        // comprimento do trilho assente (3D)
    float up = 0, down = 0;  // desnivel positivo / negativo acumulado (D+ / D-)
    float maxSlope = 0;      // declive maximo (fracao), janela de 10 m horizontais
    float maxSlopeAt = 0;    // onde ocorre (m desde o inicio)
    float minAlt = 0, maxAlt = 0;
};

// Malha da fita: so existe para dar acesso ao initBuffers protegido de TriangleMesh.
class RibbonMesh : public TriangleMesh {
public:
    void build(std::vector<GLuint>& idx, std::vector<GLfloat>& pos,
               std::vector<GLfloat>& nor, std::vector<GLfloat>& uv) {
        initBuffers(&idx, &pos, &nor, &uv);
    }
};

class Trail : public Drawable {
public:
    Trail() = default;
    Trail(const Trail&) = delete;
    Trail& operator=(const Trail&) = delete;
    ~Trail() override;

    // Le os pontos de controlo, constroi a spline e assenta o trilho no terreno.
    bool load(const std::string& path, const Terrain& terrain,
              const std::string& splineKind = "natural");

    // Volta a assentar as amostras e a reconstruir fita/debug (apos mudar o terreno).
    void drape(const Terrain& terrain);

    // Alturas do terreno com o trilho "escavado": numa faixa de halfBand metros
    // para cada lado, os vertices ficam a altura do eixo do trilho (corte
    // transversal plano); ate 1 pixel mais longe ha uma transicao suave.
    std::vector<float> carvedHeights(const Terrain& terrain, float halfBand = 1.5f) const;

    void render() const override;  // fita
    // marker (opcional): posicao do ciclista, desenhada como um ponto.
    void renderDebug(GLSLProgram& prog, const glm::mat4& viewProj, float pixelScale,
                     const glm::vec3* marker = nullptr) const;
    // Meia largura das bordas desenhadas no debug (= limite das colisoes).
    // Reconstroi a geometria de debug so se mudar.
    void setDebugEdgeHalfWidth(float halfWidth);
    // Tracado de referencia so para o debug (T), desenhado a magenta: o GPX
    // limpo (Fase 8, assets/trails/real_gpx.txt), para comparar com a spline.
    // Mesmo formato "x z"; a altura vem do terreno. Devolve false se nao existir.
    bool loadReference(const std::string& path);
    void printStats() const;

    // ---- Consultas para a camara (Fase 3) ----
    // s = comprimento de arco da spline (m), em [0, length()]. O ponto e
    // P(t) com t = tFromDistance(s), mas com y = altura exata do terreno:
    // e o trilho ASSENTE, nao a curva "no ar".
    float length() const { return spline_ ? spline_->length() : 0.0f; }
    glm::vec3 pointAt(float s) const;
    // Direcao do trilho assente em s (inclui o declive), por diferenca central.
    glm::vec3 tangentAt(float s) const;
    // Lado direito HORIZONTAL do trilho em s: B = normalize(T x up).
    glm::vec3 rightAt(float s) const;
    // Ponto desviado 'lateral' metros para a direita do eixo (negativo =
    // esquerda), com a altura do terreno NESSE ponto (nao a do eixo).
    glm::vec3 pointAt(float s, float lateral) const;
    // Como pointAt(s, lateral), mas prolongado em linha reta (tangente final)
    // para s > length(): a frente da bicicleta e o alvo da camara nao "colam"
    // ao ultimo ponto.
    glm::vec3 pointAtExtended(float s, float lateral = 0.0f) const;
    // Curvatura HORIZONTAL com sinal em s (1/m; + = curva para a esquerda):
    // variacao do rumo entre s-h e s+h a dividir por 2h. Raio = 1/|k|.
    float curvatureAt(float s, float h = 3.0f) const;
    const Terrain* terrain() const { return terrain_; }

    const std::vector<TrailSample>& samples() const { return samples_; }
    const std::vector<glm::vec3>& controlPoints() const { return control_; }
    const TrailStats& stats() const { return stats_; }

    float ribbonWidth = 1.5f;      // m
    float ribbonLift = 0.05f;      // m acima da superficie
    float sampleSpacing = 1.0f;    // m entre amostras

private:
    void buildRibbon(const Terrain& terrain);
    void buildDebugGeometry();
    void computeStats();

    const Terrain* terrain_ = nullptr;  // para pointAt() (y = altura do terreno)
    std::vector<glm::vec3> control_;
    std::unique_ptr<Spline> spline_;
    std::string splineKind_;
    std::vector<TrailSample> samples_;
    TrailStats stats_;
    RibbonMesh ribbon_;

    // Debug: um VBO com [pontos de controlo | curva P(t) no ar | trilho assente]
    GLuint debugVao_ = 0, debugVbo_ = 0;
    GLsizei nCtrl_ = 0, nCurve_ = 0, nDraped_ = 0, nEdge_ = 0;  // + 2 bordas de nEdge_ pontos
    std::vector<glm::vec2> reference_;  // tracado de referencia (x, z)
    GLsizei nRef_ = 0;                  // no fim do VBO de debug
    GLsizei nAlt_ = 0;                  // curva da OUTRA spline (comparacao), depois da referencia
    float edgeHalfWidth_ = 1.0f;
    mutable GLuint markerVao_ = 0, markerVbo_ = 0;  // 1 vertice: o ciclista (criado no 1.o render)
};
