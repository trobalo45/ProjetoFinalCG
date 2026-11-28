/*
 * TrailMask - "pinta" o trilho no proprio terreno atraves de uma textura R8.
 *
 * Em vez de geometria extra, o fragment shader do terreno le esta mascara (com
 * os UV globais [0,1] do terreno) e mistura relva com terra. Sao os
 * "triangulos do trilho" do enunciado: os do proprio terreno, cobertos pela mascara.
 *
 * A mascara guarda uma DISTANCIA ao eixo do trilho, nao uma cobertura 0/1:
 *   texel = 255 * (1 - min(d, maxDist) / maxDist)
 * A distancia varia linearmente no espaco, por isso a interpolacao bilinear da
 * GPU reconstroi-a bem entre texels, e o shader decide a largura e a suavidade
 * da borda com smoothstep (sem refazer a textura). Com uma cobertura 0/1, a
 * bilinear daria bordas "em degraus" com o tamanho do texel.
 */
#pragma once

#include "GLCommon.h"

class Trail;
class Terrain;

class TrailMask {
public:
    TrailMask() = default;
    TrailMask(const TrailMask&) = delete;
    TrailMask& operator=(const TrailMask&) = delete;
    ~TrailMask();

    // resolution x resolution texels sobre o terreno inteiro.
    void build(const Trail& trail, const Terrain& terrain, int resolution, float maxDist);

    GLuint texture() const { return tex_; }
    float maxDist() const { return maxDist_; }
    int resolution() const { return res_; }

private:
    GLuint tex_ = 0;
    float maxDist_ = 8.0f;
    int res_ = 0;
};
