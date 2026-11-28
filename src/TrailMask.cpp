#include "TrailMask.h"

#include "Terrain.h"
#include "Trail.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/glm.hpp>
#include <vector>

TrailMask::~TrailMask() {
    if (tex_) glDeleteTextures(1, &tex_);
}

// Rasterizacao no CPU: para cada segmento do trilho (amostras a 1 m), percorre
// os texels da sua caixa envolvente alargada de maxDist e guarda a menor
// distancia texel->segmento. Como o valor codificado DIMINUI com a distancia,
// "menor distancia" = "maior byte" e basta um max().
void TrailMask::build(const Trail& trail, const Terrain& terrain, int resolution, float maxDist) {
    res_ = resolution;
    maxDist_ = maxDist;
    const int N = resolution;
    std::vector<uint8_t> img((size_t)N * N, 0);  // 0 = longe do trilho

    // Texel (i,j) tem centro em u = (i+0.5)/N, igual ao que a GPU amostra com os
    // UV do terreno (u = 0 em minX, u = 1 em minX + width).
    const float texW = terrain.width() / N, texD = terrain.depth() / N;
    const auto& S = trail.samples();
    for (size_t k = 0; k + 1 < S.size(); ++k) {
        glm::vec2 a(S[k].pos.x, S[k].pos.z), b(S[k + 1].pos.x, S[k + 1].pos.z);
        glm::vec2 ab = b - a;
        float ab2 = std::max(glm::dot(ab, ab), 1e-9f);
        int i0 = std::max(0, int(std::floor((std::min(a.x, b.x) - maxDist - terrain.minX()) / texW)));
        int i1 = std::min(N - 1, int(std::ceil((std::max(a.x, b.x) + maxDist - terrain.minX()) / texW)));
        int j0 = std::max(0, int(std::floor((std::min(a.y, b.y) - maxDist - terrain.minZ()) / texD)));
        int j1 = std::min(N - 1, int(std::ceil((std::max(a.y, b.y) + maxDist - terrain.minZ()) / texD)));
        for (int j = j0; j <= j1; ++j) {
            for (int i = i0; i <= i1; ++i) {
                glm::vec2 p(terrain.minX() + (i + 0.5f) * texW, terrain.minZ() + (j + 0.5f) * texD);
                float u = std::clamp(glm::dot(p - a, ab) / ab2, 0.0f, 1.0f);
                float d = glm::length(p - (a + u * ab));
                if (d >= maxDist) continue;
                auto v = (uint8_t)std::lround(255.0f * (1.0f - d / maxDist));
                uint8_t& dst = img[(size_t)j * N + i];
                dst = std::max(dst, v);
            }
        }
    }

    if (!tex_) glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);  // linhas de 1 byte/texel: sem padding de 4
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, N, N, 0, GL_RED, GL_UNSIGNED_BYTE, img.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    // Mipmaps: ao longe o trilho continua visivel e sem cintilar.
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    std::printf("Mascara do trilho: %dx%d R8 (%.2f m/texel), distancia codificada ate %.0f m\n",
                N, N, texW, maxDist);
}
