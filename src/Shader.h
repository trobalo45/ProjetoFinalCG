/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/glslprogram.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Encapsula um programa GLSL: compila shaders a partir de ficheiros (o tipo e
 * deduzido pela extensao .vert/.frag/...), faz link e guarda em cache as
 * localizacoes dos uniforms (evita chamar glGetUniformLocation a cada frame).
 *
 * Alteracoes face ao original: GLEW em vez de glad; removidos os ramos
 * GL >= 4.3 (glGetProgramResource*) e o tipo COMPUTE, que nao existem no
 * OpenGL 4.1 do macOS; removidas funcoes de debug nao usadas.
 */
#pragma once

#include "GLCommon.h"

#include <glm/glm.hpp>
#include <map>
#include <stdexcept>
#include <string>

class GLSLProgramException : public std::runtime_error {
public:
    explicit GLSLProgramException(const std::string& msg) : std::runtime_error(msg) {}
};

namespace GLSLShader {
enum GLSLShaderType {
    VERTEX = GL_VERTEX_SHADER,
    FRAGMENT = GL_FRAGMENT_SHADER,
    GEOMETRY = GL_GEOMETRY_SHADER,
    TESS_CONTROL = GL_TESS_CONTROL_SHADER,
    TESS_EVALUATION = GL_TESS_EVALUATION_SHADER
};
}

class GLSLProgram {
private:
    GLuint handle = 0;
    bool linked = false;
    std::map<std::string, int> uniformLocations;

    GLint getUniformLocation(const char* name);
    void detachAndDeleteShaderObjects();
    static std::string getExtension(const char* fileName);

public:
    GLSLProgram() = default;
    ~GLSLProgram();
    // Nao-copiavel: o handle GL so pode ter um dono.
    GLSLProgram(const GLSLProgram&) = delete;
    GLSLProgram& operator=(const GLSLProgram&) = delete;

    void compileShader(const char* fileName);  // tipo deduzido pela extensao
    void compileShader(const char* fileName, GLSLShader::GLSLShaderType type);
    void compileShader(const std::string& source, GLSLShader::GLSLShaderType type,
                       const char* fileName = nullptr);
    void link();
    void use();

    GLuint getHandle() const { return handle; }
    bool isLinked() const { return linked; }

    void setUniform(const char* name, float x, float y, float z);
    void setUniform(const char* name, const glm::vec2& v);
    void setUniform(const char* name, const glm::vec3& v);
    void setUniform(const char* name, const glm::vec4& v);
    void setUniform(const char* name, const glm::mat4& m);
    void setUniform(const char* name, const glm::mat3& m);
    void setUniform(const char* name, float val);
    void setUniform(const char* name, int val);
    void setUniform(const char* name, bool val);

    void findUniformLocations();
};
