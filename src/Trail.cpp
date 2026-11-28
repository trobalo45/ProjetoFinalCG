// Trail - FASE 1: implementacao vazia (stubs), so para a interface compilar.
#include "Trail.h"

#include "Terrain.h"

bool Trail::load(const std::string&, const Terrain&) { return false; }
void Trail::render() const {}
float Trail::length() const { return 0.0f; }
glm::vec3 Trail::pointAt(float) const { return glm::vec3(0.0f); }
glm::vec3 Trail::tangentAt(float) const { return glm::vec3(0.0f, 0.0f, -1.0f); }
