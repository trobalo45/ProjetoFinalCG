/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/trianglemesh.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Malha de triangulos indexada: um VBO por atributo + um index buffer (EBO),
 * tudo guardado num VAO. Layout dos atributos (tem de bater certo com os shaders):
 *   location 0 = posicao (vec3), 1 = normal (vec3), 2 = UV (vec2), 3 = tangente (vec4)
 *
 * Alteracoes face ao original: GLEW em vez de glad, membros inicializados,
 * nao-copiavel (evita apagar o mesmo VAO duas vezes).
 */
#pragma once

#include <vector>

#include "GLCommon.h"
#include "Drawable.h"

class TriangleMesh : public Drawable {
protected:
    GLuint nVerts = 0;  // numero de indices a desenhar
    GLuint vao = 0;     // Vertex Array Object
    std::vector<GLuint> buffers;  // [0]=EBO, [1]=posicoes, [2]=normais, [3]=UVs, ...

    virtual void initBuffers(std::vector<GLuint>* indices,
                             std::vector<GLfloat>* points,
                             std::vector<GLfloat>* normals,
                             std::vector<GLfloat>* texCoords = nullptr,
                             std::vector<GLfloat>* tangents = nullptr);
    virtual void deleteBuffers();

public:
    TriangleMesh() = default;
    TriangleMesh(const TriangleMesh&) = delete;
    TriangleMesh& operator=(const TriangleMesh&) = delete;
    ~TriangleMesh() override;

    void render() const override;
    GLuint getVao() const { return vao; }
    GLuint getNumVerts() const { return nVerts; }
};
