#include "Terrain.h"

#include "Texture.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

bool Terrain::load(const std::string& path, const TerrainConfig& cfg) {
    cfg_ = cfg;

    // 1) Ler a imagem como valores em [0,1] (8 ou 16 bits, detetado automaticamente).
    std::vector<float> gray;
    int bits = 0;
    if (!Texture::loadGray(path, w_, h_, gray, bits)) {
        std::fprintf(stderr, "Erro ao carregar heightmap %s\n", path.c_str());
        return false;
    }
    if (w_ < 2 || h_ < 2) return false;

    // 2) Converter para metros: altura = valor_normalizado * desnivel.
    heights_.resize(gray.size());
    for (size_t i = 0; i < gray.size(); ++i) heights_[i] = gray[i] * cfg_.maxHeight;
    auto mm = std::minmax_element(heights_.begin(), heights_.end());
    minH_ = *mm.first;
    maxH_ = *mm.second;

    // 3) Normais no CPU (precisamos delas tambem para normalAt()).
    computeNormals();

    // 4) Construir os arrays de vertices: um vertice por pixel.
    const size_t n = (size_t)w_ * h_;
    std::vector<GLfloat> pos, nor, uv;
    pos.reserve(n * 3);
    nor.reserve(n * 3);
    uv.reserve(n * 2);
    for (int r = 0; r < h_; ++r) {
        for (int c = 0; c < w_; ++c) {
            pos.push_back(minX() + c * cfg_.metersPerPixel);
            pos.push_back(heightAtGrid(c, r));
            pos.push_back(minZ() + r * cfg_.metersPerPixel);

            const glm::vec3& nn = normals_[(size_t)r * w_ + c];
            nor.insert(nor.end(), {nn.x, nn.y, nn.z});

            // UV em [0,1] sobre o terreno inteiro: assim servem tambem para
            // mapas "globais" (ex. ortofoto). A repeticao (tiling) da relva
            // faz-se no fragment shader multiplicando por uTiling.
            uv.push_back(c / float(w_ - 1));
            uv.push_back(r / float(h_ - 1));
        }
    }

    // 5) Index buffer: cada quadrado da grelha = 2 triangulos (6 indices).
    //    Com indices, cada vertice e partilhado por ate 6 triangulos em vez de
    //    ser repetido (4x menos memoria do que triangulos soltos).
    //    Ordem anti-horaria vista de cima (+Y) => face da frente virada para cima.
    std::vector<GLuint> idx;
    idx.reserve((size_t)(w_ - 1) * (h_ - 1) * 6);
    for (int r = 0; r < h_ - 1; ++r) {
        for (int c = 0; c < w_ - 1; ++c) {
            GLuint i0 = (GLuint)(r * w_ + c);  // canto (c, r)
            GLuint i1 = i0 + 1;                // (c+1, r)
            GLuint i2 = i0 + (GLuint)w_;       // (c, r+1)
            GLuint i3 = i2 + 1;                // (c+1, r+1)
            idx.insert(idx.end(), {i0, i2, i1});
            idx.insert(idx.end(), {i1, i2, i3});
        }
    }

    initBuffers(&idx, &pos, &nor, &uv);

    std::printf("Terreno: %s (%dx%d, %d bits) -> %.1f x %.1f km, alturas %.0f..%.0f m, %zu triangulos\n",
                path.c_str(), w_, h_, bits, width() / 1000.0f, depth() / 1000.0f, minH_, maxH_,
                idx.size() / 3);
    return true;
}

// Normal de uma superficie y = h(x,z): n = normalize(-dh/dx, 1, -dh/dz).
// As derivadas aproximam-se por diferencas centrais:
//   dh/dx ~ (h[c+1] - h[c-1]) / (2*mpp)
// Nos bordos so existe um vizinho, logo usa-se diferenca para a frente/tras
// (dividindo pela distancia real, 1*mpp em vez de 2*mpp).
void Terrain::computeNormals() {
    normals_.assign((size_t)w_ * h_, glm::vec3(0, 1, 0));
    const float mpp = cfg_.metersPerPixel;
    for (int r = 0; r < h_; ++r) {
        int r0 = std::max(r - 1, 0), r1 = std::min(r + 1, h_ - 1);
        for (int c = 0; c < w_; ++c) {
            int c0 = std::max(c - 1, 0), c1 = std::min(c + 1, w_ - 1);
            float dhdx = (heightAtGrid(c1, r) - heightAtGrid(c0, r)) / ((c1 - c0) * mpp);
            float dhdz = (heightAtGrid(c, r1) - heightAtGrid(c, r0)) / ((r1 - r0) * mpp);
            normals_[(size_t)r * w_ + c] = glm::normalize(glm::vec3(-dhdx, 1.0f, -dhdz));
        }
    }
}

float Terrain::heightAtGrid(int c, int r) const {
    c = std::clamp(c, 0, w_ - 1);
    r = std::clamp(r, 0, h_ - 1);
    return heights_[(size_t)r * w_ + c];
}

glm::vec3 Terrain::normalAtGrid(int c, int r) const {
    c = std::clamp(c, 0, w_ - 1);
    r = std::clamp(r, 0, h_ - 1);
    return normals_[(size_t)r * w_ + c];
}

bool Terrain::contains(float x, float z) const {
    return x >= minX() && x <= minX() + width() && z >= minZ() && z <= minZ() + depth();
}

// Interpolacao bilinear: converte (x,z) para coordenadas de grelha fracionarias
// (gx, gz), encontra a celula (c, r) e mistura os 4 cantos com pesos (fx, fz).
// Nota: a GPU desenha cada celula como 2 triangulos (interpolacao linear por
// triangulo), por isso pode haver diferencas de centimetros face a malha;
// a bilinear e mais suave e chega para pousar o trilho/camara.
float Terrain::heightAt(float x, float z) const {
    if (heights_.empty()) return 0.0f;
    float gx = std::clamp((x - minX()) / cfg_.metersPerPixel, 0.0f, float(w_ - 1));
    float gz = std::clamp((z - minZ()) / cfg_.metersPerPixel, 0.0f, float(h_ - 1));
    int c = std::min((int)gx, w_ - 2);
    int r = std::min((int)gz, h_ - 2);
    float fx = gx - c, fz = gz - r;

    float h00 = heightAtGrid(c, r), h10 = heightAtGrid(c + 1, r);
    float h01 = heightAtGrid(c, r + 1), h11 = heightAtGrid(c + 1, r + 1);
    float top = h00 + (h10 - h00) * fx;
    float bottom = h01 + (h11 - h01) * fx;
    return top + (bottom - top) * fz;
}

glm::vec3 Terrain::normalAt(float x, float z) const {
    if (normals_.empty()) return glm::vec3(0, 1, 0);
    float gx = std::clamp((x - minX()) / cfg_.metersPerPixel, 0.0f, float(w_ - 1));
    float gz = std::clamp((z - minZ()) / cfg_.metersPerPixel, 0.0f, float(h_ - 1));
    int c = std::min((int)gx, w_ - 2);
    int r = std::min((int)gz, h_ - 2);
    float fx = gx - c, fz = gz - r;

    glm::vec3 top = glm::mix(normalAtGrid(c, r), normalAtGrid(c + 1, r), fx);
    glm::vec3 bottom = glm::mix(normalAtGrid(c, r + 1), normalAtGrid(c + 1, r + 1), fx);
    // A media de vetores unitarios nao e unitaria -> renormalizar.
    return glm::normalize(glm::mix(top, bottom, fz));
}
