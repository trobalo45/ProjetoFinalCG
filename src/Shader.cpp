/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/glslprogram.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 */
#include "Shader.h"

#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <sstream>
#include <vector>

namespace {
const std::map<std::string, GLSLShader::GLSLShaderType> kExtensions = {
    {".vs", GLSLShader::VERTEX},          {".vert", GLSLShader::VERTEX},
    {".gs", GLSLShader::GEOMETRY},        {".geom", GLSLShader::GEOMETRY},
    {".tcs", GLSLShader::TESS_CONTROL},   {".tes", GLSLShader::TESS_EVALUATION},
    {".fs", GLSLShader::FRAGMENT},        {".frag", GLSLShader::FRAGMENT},
};
}

GLSLProgram::~GLSLProgram() {
    if (handle == 0) return;
    detachAndDeleteShaderObjects();
    glDeleteProgram(handle);
}

// Depois do link os shader objects ja nao sao precisos (o programa tem o binario).
void GLSLProgram::detachAndDeleteShaderObjects() {
    GLint numShaders = 0;
    glGetProgramiv(handle, GL_ATTACHED_SHADERS, &numShaders);
    std::vector<GLuint> shaderNames((size_t)numShaders);
    glGetAttachedShaders(handle, numShaders, nullptr, shaderNames.data());
    for (GLuint shader : shaderNames) {
        glDetachShader(handle, shader);
        glDeleteShader(shader);
    }
}

std::string GLSLProgram::getExtension(const char* name) {
    std::string s(name);
    size_t dot = s.find_last_of('.');
    return dot == std::string::npos ? "" : s.substr(dot);
}

void GLSLProgram::compileShader(const char* fileName) {
    auto it = kExtensions.find(getExtension(fileName));
    if (it == kExtensions.end())
        throw GLSLProgramException(std::string("Extensao de shader desconhecida: ") + fileName);
    compileShader(fileName, it->second);
}

void GLSLProgram::compileShader(const char* fileName, GLSLShader::GLSLShaderType type) {
    std::ifstream inFile(fileName);
    if (!inFile) throw GLSLProgramException(std::string("Nao foi possivel abrir: ") + fileName);
    std::stringstream code;
    code << inFile.rdbuf();
    compileShader(code.str(), type, fileName);
}

void GLSLProgram::compileShader(const std::string& source, GLSLShader::GLSLShaderType type,
                                const char* fileName) {
    if (handle == 0) {
        handle = glCreateProgram();
        if (handle == 0) throw GLSLProgramException("Nao foi possivel criar o programa GLSL.");
    }

    GLuint shaderHandle = glCreateShader(type);
    const char* c_code = source.c_str();
    glShaderSource(shaderHandle, 1, &c_code, nullptr);
    glCompileShader(shaderHandle);

    int result = 0;
    glGetShaderiv(shaderHandle, GL_COMPILE_STATUS, &result);
    if (result == GL_FALSE) {
        // Juntar o log do compilador a mensagem: e o que aparece na consola ao carregar em R.
        std::string msg = std::string(fileName ? fileName : "shader") + ": erro de compilacao\n";
        int length = 0;
        glGetShaderiv(shaderHandle, GL_INFO_LOG_LENGTH, &length);
        if (length > 0) {
            std::string log((size_t)length, ' ');
            glGetShaderInfoLog(shaderHandle, length, nullptr, &log[0]);
            msg += log;
        }
        glDeleteShader(shaderHandle);
        throw GLSLProgramException(msg);
    }
    glAttachShader(handle, shaderHandle);
}

void GLSLProgram::link() {
    if (linked) return;
    if (handle == 0) throw GLSLProgramException("O programa ainda nao foi compilado.");

    glLinkProgram(handle);
    int status = 0;
    glGetProgramiv(handle, GL_LINK_STATUS, &status);
    std::string errString;
    if (status == GL_FALSE) {
        int length = 0;
        glGetProgramiv(handle, GL_INFO_LOG_LENGTH, &length);
        errString = "Falha no link do programa:\n";
        if (length > 0) {
            std::string log((size_t)length, ' ');
            glGetProgramInfoLog(handle, length, nullptr, &log[0]);
            errString += log;
        }
    } else {
        findUniformLocations();
        linked = true;
    }
    detachAndDeleteShaderObjects();
    if (status == GL_FALSE) throw GLSLProgramException(errString);
}

// Versao OpenGL 4.1 (glGetActiveUniform), a unica disponivel no macOS.
void GLSLProgram::findUniformLocations() {
    uniformLocations.clear();
    GLint numUniforms = 0, maxLen = 0;
    glGetProgramiv(handle, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxLen);
    glGetProgramiv(handle, GL_ACTIVE_UNIFORMS, &numUniforms);

    std::vector<GLchar> name((size_t)maxLen + 1);
    for (GLint i = 0; i < numUniforms; ++i) {
        GLint size;
        GLenum type;
        glGetActiveUniform(handle, (GLuint)i, maxLen, nullptr, &size, &type, name.data());
        uniformLocations[name.data()] = glGetUniformLocation(handle, name.data());
    }
}

GLint GLSLProgram::getUniformLocation(const char* name) {
    auto pos = uniformLocations.find(name);
    if (pos == uniformLocations.end()) {
        GLint loc = glGetUniformLocation(handle, name);  // -1 se o uniform nao existir/nao for usado
        uniformLocations[name] = loc;
        return loc;
    }
    return pos->second;
}

void GLSLProgram::use() {
    if (handle == 0 || !linked) throw GLSLProgramException("O shader nao esta linkado.");
    glUseProgram(handle);
}

void GLSLProgram::setUniform(const char* name, float x, float y, float z) { glUniform3f(getUniformLocation(name), x, y, z); }
void GLSLProgram::setUniform(const char* name, const glm::vec2& v) { glUniform2f(getUniformLocation(name), v.x, v.y); }
void GLSLProgram::setUniform(const char* name, const glm::vec3& v) { glUniform3f(getUniformLocation(name), v.x, v.y, v.z); }
void GLSLProgram::setUniform(const char* name, const glm::vec4& v) { glUniform4f(getUniformLocation(name), v.x, v.y, v.z, v.w); }
void GLSLProgram::setUniform(const char* name, const glm::mat4& m) { glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, glm::value_ptr(m)); }
void GLSLProgram::setUniform(const char* name, const glm::mat3& m) { glUniformMatrix3fv(getUniformLocation(name), 1, GL_FALSE, glm::value_ptr(m)); }
void GLSLProgram::setUniform(const char* name, float val) { glUniform1f(getUniformLocation(name), val); }
void GLSLProgram::setUniform(const char* name, int val) { glUniform1i(getUniformLocation(name), val); }
void GLSLProgram::setUniform(const char* name, bool val) { glUniform1i(getUniformLocation(name), val ? 1 : 0); }
