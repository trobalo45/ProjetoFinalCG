/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/drawable.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Interface minima para tudo o que se desenha (terreno, trilho, skybox...).
 */
#pragma once

class Drawable {
public:
    virtual ~Drawable() = default;
    virtual void render() const = 0;
};
