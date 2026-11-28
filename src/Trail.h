/*
 * Trail - trilho de BTT sobre o terreno. FASE 1: so a interface.
 *
 * Ideia para a fase 2: ler uma lista de pontos (ex. GPX convertido em
 * tools/), pousa-los no terreno com Terrain::heightAt(), suavizar com uma
 * spline e desenhar como uma fita com a orientacao de Terrain::normalAt().
 * A camara "segue o trilho" vai usar pointAt()/tangentAt() parametrizados
 * pela distancia percorrida.
 */
#pragma once

#include "Drawable.h"

#include <glm/glm.hpp>
#include <string>

class Terrain;

class Trail : public Drawable {
public:
    // Carrega os pontos do trilho e assenta-os no terreno.
    bool load(const std::string& path, const Terrain& terrain);

    void render() const override;

    float length() const;                  // comprimento total (m)
    glm::vec3 pointAt(float s) const;      // posicao a distancia s do inicio
    glm::vec3 tangentAt(float s) const;    // direcao (unitaria) a distancia s
};
