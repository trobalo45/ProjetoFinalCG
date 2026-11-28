/*
 * Adaptado de "OpenGL 4 Shading Language Cookbook, 3rd Ed." (ingredients/cookbookogl.h)
 * Copyright (c) 2017 Packt - MIT License (ver src/LICENSE_COOKBOOK.txt)
 *
 * Alteracao: o original inclui o loader "glad"; aqui usamos GLEW (Homebrew).
 * Todos os modulos incluem este ficheiro em vez de <GL/glew.h> diretamente,
 * para garantir que o GLEW e sempre incluido antes de qualquer header GL/GLFW.
 */
#pragma once

#include <GL/glew.h>
