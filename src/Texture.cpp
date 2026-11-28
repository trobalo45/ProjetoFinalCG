/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/texture.cpp + stbimpl.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 */
#include "Texture.h"

// A implementacao do stb_image fica neste unico .cpp (como no stbimpl.cpp do Cookbook).
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cctype>
#include <cstdio>

GLuint Texture::loadTexture(const std::string& fName) {
    int width = 0, height = 0;
    unsigned char* data = loadPixels(fName, width, height);
    if (data == nullptr) {
        std::fprintf(stderr, "Erro ao carregar textura %s: %s\n", fName.c_str(), stbi_failure_reason());
        return 0;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    // glTexImage2D em vez de glTexStorage2D: este ultimo so existe a partir do GL 4.2.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    deletePixels(data);

    // Mipmaps + filtro trilinear: sem eles uma textura repetida centenas de
    // vezes no terreno produz aliasing (padrao "moire") ao longe.
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    // Filtragem anisotropica (extensao suportada no Mac): melhora muito o
    // terreno visto em angulo rasante.
    if (GLEW_EXT_texture_filter_anisotropic) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, maxAniso);
    }
    return tex;
}

unsigned char* Texture::loadPixels(const std::string& fName, int& width, int& height, bool flip) {
    int bytesPerPix = 0;
    stbi_set_flip_vertically_on_load(flip);
    return stbi_load(fName.c_str(), &width, &height, &bytesPerPix, 4);
}

void Texture::deletePixels(unsigned char* data) { stbi_image_free(data); }

bool Texture::loadGray(const std::string& fName, int& w, int& h,
                       std::vector<float>& out, int& bitsPerChannel) {
    // Sem flip: a linha 0 da imagem (topo = norte) fica em z minimo.
    stbi_set_flip_vertically_on_load(false);
    int comp = 0;
    if (stbi_is_16_bit(fName.c_str())) {
        stbi_us* d = stbi_load_16(fName.c_str(), &w, &h, &comp, 1);
        if (!d) return false;
        out.resize((size_t)w * h);
        for (size_t i = 0; i < out.size(); ++i) out[i] = d[i] / 65535.0f;
        stbi_image_free(d);
        bitsPerChannel = 16;
    } else {
        stbi_uc* d = stbi_load(fName.c_str(), &w, &h, &comp, 1);
        if (!d) return false;
        out.resize((size_t)w * h);
        for (size_t i = 0; i < out.size(); ++i) out[i] = d[i] / 255.0f;
        stbi_image_free(d);
        bitsPerChannel = 8;
    }
    return true;
}

bool Texture::saveScreenshot(const std::string& fName, int w, int h) {
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);  // linhas RGB sem padding
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    // O OpenGL tem a origem no canto inferior esquerdo; as imagens no superior.
    stbi_flip_vertically_on_write(1);
    // .jpg/.jpeg -> JPG de qualidade 90 (~10x mais pequeno, para nao encher o
    // repositorio); qualquer outra extensao -> PNG (sem perdas).
    std::string ext = fName.size() >= 4 ? fName.substr(fName.find_last_of('.') + 1) : "";
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext == "jpg" || ext == "jpeg") return stbi_write_jpg(fName.c_str(), w, h, 3, px.data(), 90) != 0;
    return stbi_write_png(fName.c_str(), w, h, 3, px.data(), w * 3) != 0;
}
