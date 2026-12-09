/*
 * Hud - informacao por cima do jogo (Fase 7), desenhada com a UI da Fase 6.
 *
 *   canto inferior esquerdo: painel de dados (velocidade grande, declive com
 *                           sinal e cor, altitude, distancia, tempo, D+/D-).
 *   em baixo, ao centro:     perfil de elevacao do trilho todo (area, parte
 *                           percorrida noutra cor, marcador, alt. min/max, total).
 *   canto superior direito: minimapa circular (textura do FBO do Minimap) com
 *                           uma bussola a volta (N/E/S/O, marcas a cada 30
 *                           graus) e o rumo por cima ("NE 47°"); heading-up por
 *                           omissao (o mapa e o anel rodam), north-up com O.
 *
 * So aparece no estado JOGO; entra com fade (alpha). Tamanhos em pontos de
 * desenho x UI::scale() -> adapta-se a janela e ao Retina.
 */
#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>

class UI;
class Minimap;
class Ride;
class Trail;
class Landmarks;

namespace Hud {

// Estatisticas do percurso, acumuladas enquanto se anda (estado JOGO):
// usadas pelo painel de dados, pelo resumo da pausa e pelo fim do trilho.
struct Stats {
    // Acumuladores em double (Fase 8): somar dt = 1/144 s a ~1300 s em float
    // perdia ~0.2% (ulp de 1.2e-4 a cada soma).
    double time = 0.0;       // s a andar
    double odometer = 0.0;   // m percorridos (|v| dt: conta voltas e marcha-atras)
    float gain = 0.0f;       // D+ (m)
    float loss = 0.0f;       // D- (m)
    float maxSpeed = 0.0f;   // m/s
    float slope = 0.0f;      // fracao, suavizada; + = a subir no sentido do movimento
    bool started = false;
    float lastAlt = 0.0f, lastS = 0.0f;

    void reset() { *this = Stats{}; }
    // moving: simulacao a andar (JOGO, sem Espaco nem fim do trilho).
    void update(float dt, const Ride& ride, const Trail& trail, bool moving);
};

// Declive do trilho em s (fracao): diferenca central da altura do trilho
// assente em +-halfWindow metros, a dividir pela distancia HORIZONTAL.
float slopeAt(const Trail& trail, float s, float halfWindow = 5.0f);

// Valores mostrados com histerese (o ultimo digito nao treme): so mudam quando
// o valor verdadeiro se afasta mais de 0.6 unidades do mostrado.
struct Display {
    bool init = false;
    int speed = 0, alt = 0, slope = 0;
};

// Painel de dados (canto inferior esquerdo).
void drawDataPanel(UI& ui, Display& disp, const Stats& st, float speedMs, float altitude, float distance,
                   float total, float alpha);

// Perfil de elevacao: polilinha (distancia, altitude) calculada UMA vez ao
// carregar o trilho, com a mesma distancia s do ciclista (comprimento de arco
// da spline), por isso o marcador e o ponto de corte sao exatos.
struct Profile {
    std::vector<glm::vec2> pts;  // (s, altitude) em metros
    float minAlt = 0.0f, maxAlt = 1.0f, total = 1.0f;
    void build(const Trail& trail, int n = 300);
    float altitudeAt(float s) const;  // interpolacao linear na polilinha
};

// Perfil em baixo ao centro (encolhe se a janela for estreita, sem tapar o painel).
void drawProfile(UI& ui, const Profile& prof, float s, float alpha);

// Rumo (graus, 0 = norte, sentido horario) de uma direcao no mundo
// (norte = -Z, este = +X): atan2(x, -z).
float bearingDeg(const glm::vec3& dir);
// "NE 47°": ponto cardeal/colateral (rosa dos ventos de 8 pontos) + graus.
std::string headingLabel(float bearing);

// Minimapa + bussola. riderPos: posicao atual do ciclista (o mapa compensa o
// que andou desde a ultima atualizacao do FBO); bearing: rumo em graus.
// landmarks (Fase 9, opcional): pontos de referencia no mapa (setas no bordo
// para os que estao fora do circulo) e a Torre na bussola.
void drawMinimap(UI& ui, const Minimap& map, const glm::vec3& riderPos, float bearing, bool northUp, float alpha,
                 const Landmarks* landmarks = nullptr);

// Retangulo (x, y, w, h) ocupado pelo minimapa (para os outros elementos nao o taparem).
glm::vec4 minimapRect(float fbW, float fbH);

}  // namespace Hud
