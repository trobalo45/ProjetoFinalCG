/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/trianglemesh.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 */
#include "TriangleMesh.h"

// Cria um VBO, copia os dados para a GPU e regista-o em 'buffers'.
static GLuint makeBuffer(GLenum target, const void* data, size_t bytes, std::vector<GLuint>& list) {
    GLuint b = 0;
    glGenBuffers(1, &b);
    glBindBuffer(target, b);
    glBufferData(target, (GLsizeiptr)bytes, data, GL_STATIC_DRAW);  // STATIC: o terreno nao muda
    list.push_back(b);
    return b;
}

void TriangleMesh::initBuffers(std::vector<GLuint>* indices,
                               std::vector<GLfloat>* points,
                               std::vector<GLfloat>* normals,
                               std::vector<GLfloat>* texCoords,
                               std::vector<GLfloat>* tangents) {
    if (!buffers.empty()) deleteBuffers();
    if (indices == nullptr || points == nullptr || normals == nullptr) return;

    nVerts = (GLuint)indices->size();

    GLuint indexBuf = makeBuffer(GL_ELEMENT_ARRAY_BUFFER, indices->data(), indices->size() * sizeof(GLuint), buffers);
    GLuint posBuf   = makeBuffer(GL_ARRAY_BUFFER, points->data(),  points->size()  * sizeof(GLfloat), buffers);
    GLuint normBuf  = makeBuffer(GL_ARRAY_BUFFER, normals->data(), normals->size() * sizeof(GLfloat), buffers);
    GLuint tcBuf = 0, tangentBuf = 0;
    if (texCoords) tcBuf = makeBuffer(GL_ARRAY_BUFFER, texCoords->data(), texCoords->size() * sizeof(GLfloat), buffers);
    if (tangents)  tangentBuf = makeBuffer(GL_ARRAY_BUFFER, tangents->data(), tangents->size() * sizeof(GLfloat), buffers);

    // O VAO "memoriza" o EBO ligado e o formato de cada atributo.
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuf);

    glBindBuffer(GL_ARRAY_BUFFER, posBuf);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, normBuf);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);

    if (tcBuf) {
        glBindBuffer(GL_ARRAY_BUFFER, tcBuf);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(2);
    }
    if (tangentBuf) {
        glBindBuffer(GL_ARRAY_BUFFER, tangentBuf);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(3);
    }
    glBindVertexArray(0);
}

void TriangleMesh::render() const {
    if (vao == 0) return;
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, (GLsizei)nVerts, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

TriangleMesh::~TriangleMesh() { deleteBuffers(); }

void TriangleMesh::deleteBuffers() {
    if (!buffers.empty()) {
        glDeleteBuffers((GLsizei)buffers.size(), buffers.data());
        buffers.clear();
    }
    if (vao != 0) {
        glDeleteVertexArrays(1, &vao);
        vao = 0;
    }
    nVerts = 0;
}
