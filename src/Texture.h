/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/texture.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Carregamento de imagens com stb_image (do mesmo repositorio).
 * Alteracoes: GLEW; glTexStorage2D (GL 4.2) trocado por glTexImage2D (GL 4.1);
 * mipmaps + GL_REPEAT para texturas repetidas (tiling); novo loadGray para
 * heightmaps de 16 bits; saveScreenshot (stb_image_write); removidos os cubemaps (voltam com a skybox).
 */
#pragma once

#include "GLCommon.h"

#include <cstdint>
#include <string>
#include <vector>

class Texture {
public:
    // Textura RGBA8 com mipmaps e wrap GL_REPEAT. Devolve 0 em caso de erro.
    static GLuint loadTexture(const std::string& fName);

    // Pixeis RGBA 8 bits (libertar com deletePixels).
    static unsigned char* loadPixels(const std::string& fName, int& w, int& h, bool flip = true);
    static void deletePixels(unsigned char* data);

    // Imagem de 1 canal normalizada para [0,1]. Aceita PNG de 8 OU 16 bits:
    // se o ficheiro for de 16 bits usa stbi_load_16 (65536 niveis de altura),
    // caso contrario stbi_load (256 niveis). bitsPerChannel indica qual foi.
    static bool loadGray(const std::string& fName, int& w, int& h,
                         std::vector<float>& out, int& bitsPerChannel);

    // Le o framebuffer atual (glReadPixels) e grava em PNG, ou em JPG (qualidade 90)
    // se o nome acabar em .jpg/.jpeg. Util para o relatorio.
    static bool saveScreenshot(const std::string& fName, int w, int h);
};
