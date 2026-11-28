/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/skybox.{h,cpp}
 * e Texture::loadCubeMap de ingredients/texture.cpp)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Skybox: cubo centrado na camara, texturado com um cubemap (6 faces).
 *
 * Alteracoes em relacao ao Cookbook:
 *   - GLEW; o cubemap usa glTexImage2D por face (glTexStorage2D e do GL 4.2);
 *   - mipmaps + filtro trilinear + GL_TEXTURE_CUBE_MAP_SEAMLESS: o nevoeiro
 *     le um mip pequeno do cubemap como "cor do horizonte" (ver NOTAS.md);
 *   - faces LDR em sRGB (JPG), sem a correcao de gama do skybox.frag original;
 *   - cubo de lado 2 (so a direcao interessa: e desenhado com a view sem
 *     translacao e com z = w, no plano de fundo).
 */
#pragma once

#include "TriangleMesh.h"

#include <string>

class Skybox : public TriangleMesh {
public:
    explicit Skybox(float size = 2.0f);
    ~Skybox() override;

    // Le <baseName>_posx<ext>, _negx, _posy, _negy, _posz, _negz.
    bool load(const std::string& baseName, const std::string& extension);

    GLuint texture() const { return tex_; }
    bool loaded() const { return tex_ != 0; }

private:
    GLuint tex_ = 0;
};
