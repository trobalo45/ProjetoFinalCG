/*
 * Terrain - converte um heightmap (PNG 8/16 bits) numa malha de triangulos.
 *
 * Sistema de coordenadas (mundo, em metros):
 *   - Y para cima (altura);
 *   - o terreno fica centrado na origem em XZ: x em [-width/2, width/2],
 *     z em [-depth/2, depth/2];
 *   - o pixel (col, row) da imagem corresponde a x = minX + col*mpp,
 *     z = minZ + row*mpp (linha 0 da imagem = norte = z minimo).
 *
 * Alem da malha para a GPU, guarda uma copia das alturas e normais no CPU,
 * porque o trilho e a camara vao precisar de consultar o terreno
 * (heightAt / normalAt) sem ler nada de volta da GPU.
 */
#pragma once

#include "TriangleMesh.h"

#include <glm/glm.hpp>
#include <string>
#include <vector>

struct TerrainConfig {
    float metersPerPixel = 10.0f;  // distancia horizontal entre pixeis (resolucao do MDT)
    // Altitude = minHeight + valor * (maxHeight - minHeight), valor em [0,1]
    // (preto = minHeight, branco = maxHeight). Provisorio: 0..1000 m.
    float minHeight = 0.0f;
    float maxHeight = 1000.0f;
    // Terreno real (Fase 8): centro do recorte em EPSG:3763 (ETRS89/PT-TM06).
    // x local = X - centerX, z local = -(Y - centerY). 0 = sem georreferencia.
    double centerX = 0.0, centerY = 0.0;
    bool georeferenced = false;

    // Le o JSON escrito por tools/dem_to_heightmap.py (meters_per_pixel,
    // min_altitude, max_altitude, center_x, center_y). Devolve false se o
    // ficheiro nao existir ou nao tiver a escala (fica a config por omissao).
    bool loadJson(const std::string& path);
};

class Terrain : public TriangleMesh {
public:
    // Carrega o heightmap e cria os buffers na GPU. Devolve false se falhar.
    bool load(const std::string& heightmapPath, const TerrainConfig& cfg);

    // Altura (m) num ponto qualquer do mundo, com interpolacao bilinear entre
    // os 4 pixeis vizinhos. Fora do terreno faz clamp ao bordo.
    float heightAt(float x, float z) const;

    // Normal (unitaria) num ponto qualquer, interpolada bilinearmente a partir
    // das normais dos vertices (as mesmas que se usam na iluminacao).
    glm::vec3 normalAt(float x, float z) const;

    // Altura EXATA da superficie desenhada: interpola no mesmo triangulo que a
    // GPU (cada celula = 2 triangulos, diagonal de (c+1,r) a (c,r+1)). Difere da
    // bilinear em ate ~1 m em celulas de 10 m com relevo torcido; usa-se para
    // pousar a fita do trilho a 5 cm da superficie sem ela ficar enterrada.
    float surfaceHeightAt(float x, float z) const;

    bool contains(float x, float z) const;

    // Desenha so as celulas dentro do retangulo [x0,x1] x [z0,z1] (Fase 7:
    // minimapa). No index buffer as celulas de cada LINHA da grelha sao
    // contiguas (6 indices por celula), por isso basta um intervalo de indices
    // por linha: glMultiDrawElements com (linhas) intervalos. Devolve o numero de
    // triangulos desenhados. Resolucao total, sem malha nova.
    size_t renderRegion(float x0, float z0, float x1, float z1) const;
    size_t triangleCount() const { return size_t(w_ - 1) * size_t(h_ - 1) * 2; }

    // Alterar o relevo (ex. escavar o trilho): substitui as alturas, recalcula
    // as normais e reenvia posicoes+normais para a GPU (glBufferSubData; o
    // index buffer nao muda porque a topologia e a mesma).
    const std::vector<float>& heights() const { return heights_; }
    void setHeights(const std::vector<float>& h);
    void restoreOriginalHeights();  // volta ao heightmap carregado
    bool isModified() const { return modified_; }

    int gridWidth() const { return w_; }   // numero de vertices em X
    int gridHeight() const { return h_; }  // numero de vertices em Z
    float width() const { return (w_ - 1) * cfg_.metersPerPixel; }   // metros em X
    float depth() const { return (h_ - 1) * cfg_.metersPerPixel; }   // metros em Z
    float minX() const { return -0.5f * width(); }
    float minZ() const { return -0.5f * depth(); }
    float minHeight() const { return minH_; }
    float maxHeight() const { return maxH_; }
    const TerrainConfig& config() const { return cfg_; }

private:
    // Normais por diferencas centrais sobre a grelha de alturas. Isolada numa
    // funcao para, numa maquina com GL >= 4.3, poder passar para um compute shader.
    void computeNormals();

    void buildVertexData(std::vector<GLfloat>& pos, std::vector<GLfloat>& nor) const;
    void uploadVertexData();
    // Converte (x,z) do mundo para celula (c,r) e fracoes (fx,fz) dentro dela.
    void toCell(float x, float z, int& c, int& r, float& fx, float& fz) const;

    float heightAtGrid(int col, int row) const;      // com clamp aos bordos
    glm::vec3 normalAtGrid(int col, int row) const;  // com clamp aos bordos

    TerrainConfig cfg_;
    int w_ = 0, h_ = 0;
    float minH_ = 0.0f, maxH_ = 0.0f;
    std::vector<float> heights_;       // w_*h_ alturas em metros (linha a linha)
    std::vector<float> original_;      // copia do heightmap carregado (para desfazer)
    bool modified_ = false;
    std::vector<glm::vec3> normals_;   // w_*h_ normais unitarias
};
