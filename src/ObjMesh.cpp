/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/objmesh.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 */
#include "ObjMesh.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_map>

namespace {
// Era Utils::trimString (ingredients/utils.h).
void trimString(std::string& str) {
    const char* whiteSpace = " \t\n\r";
    size_t location = str.find_first_not_of(whiteSpace);
    str.erase(0, location);
    location = str.find_last_not_of(whiteSpace);
    str.erase(location + 1);
}
}  // namespace

std::unique_ptr<ObjMesh> ObjMesh::load(const std::string& fileName, bool genTangents) {
    std::unique_ptr<ObjMesh> mesh(new ObjMesh());

    ObjMeshData meshData;
    if (!meshData.load(fileName, mesh->bboxMin, mesh->bboxMax)) return nullptr;
    meshData.generateNormalsIfNeeded();
    if (genTangents && !meshData.texCoords.empty()) meshData.generateTangents();

    GlMeshData glMesh;
    toGlMesh(meshData, glMesh);
    mesh->initBuffers(&glMesh.faces, &glMesh.points, &glMesh.normals,
                      glMesh.texCoords.empty() ? nullptr : &glMesh.texCoords,
                      glMesh.tangents.empty() ? nullptr : &glMesh.tangents);
    return mesh;
}

bool ObjMesh::ObjMeshData::load(const std::string& fileName, glm::vec3& lo, glm::vec3& hi) {
    std::ifstream objStream(fileName);
    if (!objStream) {
        std::fprintf(stderr, "Erro ao abrir o OBJ %s\n", fileName.c_str());
        return false;
    }
    lo = glm::vec3(std::numeric_limits<float>::max());
    hi = -lo;
    std::string line, token;
    while (std::getline(objStream, line)) {
        // Remover comentarios
        size_t pos = line.find_first_of('#');
        if (pos != std::string::npos) line = line.substr(0, pos);
        trimString(line);
        if (line.empty()) continue;

        std::istringstream lineStream(line);
        lineStream >> token;
        if (token == "v") {
            glm::vec3 p;
            lineStream >> p.x >> p.y >> p.z;
            points.push_back(p);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        } else if (token == "vt") {
            glm::vec2 t;
            lineStream >> t.x >> t.y;
            texCoords.push_back(t);
        } else if (token == "vn") {
            glm::vec3 n;
            lineStream >> n.x >> n.y >> n.z;
            normals.push_back(n);
        } else if (token == "f") {
            std::vector<std::string> parts;
            std::string s;
            while (lineStream >> s) parts.push_back(s);
            // Triangular em leque (0,1,2), (0,2,3), ...
            if (parts.size() > 2) {
                ObjVertex first(parts[0], *this);
                for (size_t i = 2; i < parts.size(); ++i) {
                    faces.push_back(first);
                    faces.emplace_back(parts[i - 1], *this);
                    faces.emplace_back(parts[i], *this);
                }
            }
        }
        // o, s, g, usemtl, mtllib: ignorados
    }
    return !faces.empty();
}

// "p", "p/t", "p//n" ou "p/t/n"; indices a partir de 1, negativos = relativos ao fim.
ObjMesh::ObjMeshData::ObjVertex::ObjVertex(const std::string& vertString, const ObjMeshData& mesh) {
    size_t slash1 = vertString.find('/');
    pIdx = std::stoi(vertString.substr(0, slash1));
    pIdx = pIdx < 0 ? pIdx + (int)mesh.points.size() : pIdx - 1;
    if (slash1 != std::string::npos) {
        size_t slash2 = vertString.find('/', slash1 + 1);
        if (slash2 != std::string::npos && slash2 > slash1 + 1) {
            tcIdx = std::stoi(vertString.substr(slash1 + 1, slash2 - slash1 - 1));
            tcIdx = tcIdx < 0 ? tcIdx + (int)mesh.texCoords.size() : tcIdx - 1;
        } else if (slash2 == std::string::npos) {  // "p/t"
            tcIdx = std::stoi(vertString.substr(slash1 + 1));
            tcIdx = tcIdx < 0 ? tcIdx + (int)mesh.texCoords.size() : tcIdx - 1;
        }
        if (slash2 != std::string::npos) {
            nIdx = std::stoi(vertString.substr(slash2 + 1));
            nIdx = nIdx < 0 ? nIdx + (int)mesh.normals.size() : nIdx - 1;
        }
    }
}

void ObjMesh::ObjMeshData::generateNormalsIfNeeded() {
    if (!normals.empty()) return;
    // Normal de cada vertice = media das normais das faces que o usam.
    normals.assign(points.size(), glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        const glm::vec3& p1 = points[faces[i].pIdx];
        const glm::vec3& p2 = points[faces[i + 1].pIdx];
        const glm::vec3& p3 = points[faces[i + 2].pIdx];
        glm::vec3 n = glm::cross(p2 - p1, p3 - p1);  // nao normalizada: pesa pela area
        for (int k = 0; k < 3; ++k) {
            normals[faces[i + k].pIdx] += n;
            faces[i + k].nIdx = faces[i + k].pIdx;
        }
    }
    for (glm::vec3& n : normals) n = glm::length(n) > 0.0f ? glm::normalize(n) : glm::vec3(0, 1, 0);
}

// Tangente (direcao de u crescente na superficie) por triangulo, a partir das
// arestas q1, q2 e das diferencas de UV (s, t):
//   [q1 q2] = [T B] * [[s1 s2], [t1 t2]]  ->  T = (t2*q1 - t1*q2) / (s1*t2 - s2*t1)
// Depois Gram-Schmidt com a normal e a "handedness" em w (sinal de B).
void ObjMesh::ObjMeshData::generateTangents() {
    std::vector<glm::vec3> tan1(points.size(), glm::vec3(0.0f)), tan2(points.size(), glm::vec3(0.0f));
    tangents.assign(points.size(), glm::vec4(1, 0, 0, 1));
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        if (faces[i].tcIdx < 0 || faces[i + 1].tcIdx < 0 || faces[i + 2].tcIdx < 0) continue;
        const glm::vec3& p1 = points[faces[i].pIdx];
        const glm::vec3& p2 = points[faces[i + 1].pIdx];
        const glm::vec3& p3 = points[faces[i + 2].pIdx];
        const glm::vec2& tc1 = texCoords[faces[i].tcIdx];
        const glm::vec2& tc2 = texCoords[faces[i + 1].tcIdx];
        const glm::vec2& tc3 = texCoords[faces[i + 2].tcIdx];
        glm::vec3 q1 = p2 - p1, q2 = p3 - p1;
        float s1 = tc2.x - tc1.x, s2 = tc3.x - tc1.x;
        float t1 = tc2.y - tc1.y, t2 = tc3.y - tc1.y;
        float det = s1 * t2 - s2 * t1;
        if (std::fabs(det) < 1e-12f) continue;  // UVs degenerados (o Cookbook dava NaN)
        float r = 1.0f / det;
        glm::vec3 t = (t2 * q1 - t1 * q2) * r;
        glm::vec3 b = (s1 * q2 - s2 * q1) * r;
        for (int k = 0; k < 3; ++k) {
            tan1[faces[i + k].pIdx] += t;
            tan2[faces[i + k].pIdx] += b;
        }
    }
    for (size_t i = 0; i < points.size(); ++i) {
        const glm::vec3& n = normals[std::min(i, normals.size() - 1)];
        glm::vec3 t = tan1[i] - glm::dot(n, tan1[i]) * n;
        if (glm::length(t) < 1e-12f) continue;
        tangents[i] = glm::vec4(glm::normalize(t), glm::dot(glm::cross(n, tan1[i]), tan2[i]) < 0.0f ? -1.0f : 1.0f);
    }
}

void ObjMesh::toGlMesh(const ObjMeshData& in, GlMeshData& out) {
    out = GlMeshData{};
    // Mapa "p/t/n" -> indice no VBO: vertices repetidos sao partilhados.
    // (unordered_map em vez do std::map do Cookbook: procura O(1) em vez de O(log n).)
    std::unordered_map<std::string, GLuint> vertexMap;
    vertexMap.reserve(in.faces.size());
    for (const auto& vert : in.faces) {
        std::string key = vert.str();
        auto it = vertexMap.find(key);
        if (it != vertexMap.end()) {
            out.faces.push_back(it->second);
            continue;
        }
        GLuint idx = (GLuint)(out.points.size() / 3);
        const glm::vec3& p = in.points[vert.pIdx];
        out.points.insert(out.points.end(), {p.x, p.y, p.z});
        const glm::vec3& n = in.normals[vert.nIdx >= 0 ? vert.nIdx : vert.pIdx];
        out.normals.insert(out.normals.end(), {n.x, n.y, n.z});
        if (!in.texCoords.empty()) {
            glm::vec2 t = vert.tcIdx >= 0 ? in.texCoords[vert.tcIdx] : glm::vec2(0.0f);
            out.texCoords.insert(out.texCoords.end(), {t.x, t.y});
        }
        if (!in.tangents.empty()) {
            const glm::vec4& t = in.tangents[vert.pIdx];  // tangente por posicao (como no Cookbook)
            out.tangents.insert(out.tangents.end(), {t.x, t.y, t.z, t.w});
        }
        out.faces.push_back(idx);
        vertexMap.emplace(std::move(key), idx);
    }
}
