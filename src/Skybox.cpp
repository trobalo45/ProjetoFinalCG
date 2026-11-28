/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/skybox.cpp
 * e Texture::loadCubeMap de ingredients/texture.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 */
#include "Skybox.h"

#include "Texture.h"

#include <cstdio>
#include <vector>

Skybox::Skybox(float size) {
    float side2 = size * 0.5f;
    std::vector<GLfloat> v = {
        // Front
        -side2, -side2, side2,  side2, -side2, side2,  side2, side2, side2,  -side2, side2, side2,
        // Right
        side2, -side2, side2,  side2, -side2, -side2,  side2, side2, -side2,  side2, side2, side2,
        // Back
        -side2, -side2, -side2,  -side2, side2, -side2,  side2, side2, -side2,  side2, -side2, -side2,
        // Left
        -side2, -side2, side2,  -side2, side2, side2,  -side2, side2, -side2,  -side2, -side2, -side2,
        // Bottom
        -side2, -side2, side2,  -side2, -side2, -side2,  side2, -side2, -side2,  side2, -side2, side2,
        // Top
        -side2, side2, side2,  side2, side2, side2,  side2, side2, -side2,  -side2, side2, -side2,
    };
    // A skybox nao e iluminada: as normais nao sao usadas.
    std::vector<GLfloat> n(v.size(), 0.0f);
    std::vector<GLuint> el = {
        0, 2, 1, 0, 3, 2,
        4, 6, 5, 4, 7, 6,
        8, 10, 9, 8, 11, 10,
        12, 14, 13, 12, 15, 14,
        16, 18, 17, 16, 19, 18,
        20, 22, 21, 20, 23, 22,
    };
    initBuffers(&el, &v, &n);
}

Skybox::~Skybox() {
    if (tex_) glDeleteTextures(1, &tex_);
}

bool Skybox::load(const std::string& baseName, const std::string& extension) {
    const char* suffixes[] = {"posx", "negx", "posy", "negy", "posz", "negz"};
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, tex);
    for (int f = 0; f < 6; ++f) {
        std::string name = baseName + "_" + suffixes[f] + extension;
        int w = 0, h = 0;
        // Sem flip: a linha 0 da imagem e t = 0 da face (tabela 8.19 da especificacao),
        // a convencao usada por tools/hdri_to_cubemap.py.
        unsigned char* data = Texture::loadPixels(name, w, h, false);
        if (!data || w != h) {
            std::fprintf(stderr, "Skybox: erro ao ler %s\n", name.c_str());
            if (data) Texture::deletePixels(data);
            glDeleteTextures(1, &tex);
            return false;
        }
        // glTexImage2D por face (o Cookbook usa glTexStorage2D, que e do GL 4.2).
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        Texture::deletePixels(data);
    }
    // Mipmaps: o nevoeiro le um nivel pequeno (horizonte "desfocado").
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    if (tex_) glDeleteTextures(1, &tex_);
    tex_ = tex;
    std::printf("Skybox: %s_*%s\n", baseName.c_str(), extension.c_str());
    return true;
}
