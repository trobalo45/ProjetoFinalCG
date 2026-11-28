/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/objmesh.{h,cpp},
 * aabb.h e utils.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Malha lida de um ficheiro Wavefront .obj (v, vt, vn, f). Cada combinacao
 * distinta "posicao/UV/normal" de uma face passa a ser um vertice do VBO
 * (toGlMesh); as faces com mais de 3 vertices sao trianguladas em leque.
 *
 * Alteracoes em relacao ao Cookbook:
 *   - GLEW; sem a versao "com adjacencia" (GL_TRIANGLES_ADJACENCY, so para
 *     geometry shaders) nem o centrar pela caixa envolvente;
 *   - em caso de erro devolve nullptr em vez de exit(1);
 *   - tangentes protegidas contra UVs degenerados (divisao por zero -> NaN);
 *   - caixa envolvente guardada em bboxMin/bboxMax (era a classe Aabb).
 */
#pragma once

#include "TriangleMesh.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class ObjMesh : public TriangleMesh {
public:
    // genTangents: gera tangentes (atributo 3, vec4 com a "handedness" em w)
    // para normal mapping. Precisa de UVs.
    static std::unique_ptr<ObjMesh> load(const std::string& fileName, bool genTangents = false);

    glm::vec3 bboxMin{0.0f}, bboxMax{0.0f};
    size_t numTriangles() const { return nVerts / 3; }

protected:
    ObjMesh() = default;

    // Dados lidos do ficheiro (indices separados para posicao, UV e normal).
    struct ObjMeshData {
        struct ObjVertex {
            int pIdx = -1, nIdx = -1, tcIdx = -1;
            ObjVertex() = default;
            ObjVertex(const std::string& vertString, const ObjMeshData& mesh);
            std::string str() const {
                return std::to_string(pIdx) + "/" + std::to_string(tcIdx) + "/" + std::to_string(nIdx);
            }
        };
        std::vector<glm::vec3> points, normals;
        std::vector<glm::vec2> texCoords;
        std::vector<ObjVertex> faces;  // 3 por triangulo
        std::vector<glm::vec4> tangents;

        bool load(const std::string& fileName, glm::vec3& lo, glm::vec3& hi);
        void generateNormalsIfNeeded();
        void generateTangents();
    };

    // Dados no formato do OpenGL (um indice para tudo).
    struct GlMeshData {
        std::vector<GLfloat> points, normals, texCoords, tangents;
        std::vector<GLuint> faces;
    };

    static void toGlMesh(const ObjMeshData& in, GlMeshData& out);
};
