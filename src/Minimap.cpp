#include "Minimap.h"

#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>

Minimap::~Minimap() {
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (tex_) glDeleteTextures(1, &tex_);
    if (depth_) glDeleteRenderbuffers(1, &depth_);
}

bool Minimap::init(int size) {
    size_ = size;
    // Textura de cor (o que se vai ler depois) com espaco para os mipmaps: o
    // circulo no ecra e menor do que 512 px, e com mipmaps a reducao nao cintila.
    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    // Profundidade num renderbuffer: so e usada durante o desenho (nunca se le
    // como textura), por isso nao precisa de ser textura.
    glGenRenderbuffers(1, &depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "Minimapa: FBO incompleto (0x%x)\n", st);
        return false;
    }
    std::printf("Minimapa: FBO %dx%d (cor RGBA8 + mipmaps, profundidade 24 bits), %.0f m de lado\n", size, size,
                sideMeters);
    return true;
}

// Igual a camara TopDown da pausa: na vertical, norte (-Z) para cima, a 3 km
// de altura (acima de todo o terreno, que tem < 1 km de desnivel).
static const float kAbove = 3000.0f;

glm::mat4 Minimap::view(const glm::vec3& c) const {
    return glm::lookAt(c + glm::vec3(0.0f, kAbove, 0.0f), c, glm::vec3(0, 0, -1));
}

glm::mat4 Minimap::projection() const {
    const float h = 0.5f * sideMeters;
    return glm::ortho(-h, h, -h, h, 1.0f, 2.0f * kAbove);
}

void Minimap::begin(const glm::vec3& center, double now) {
    center_ = center;
    lastUpdate_ = now;
    glGetFloatv(GL_COLOR_CLEAR_VALUE, savedClear_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, size_, size_);
    glClearColor(0.12f, 0.16f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Minimap::end(int restoreW, int restoreH) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, restoreW, restoreH);
    glClearColor(savedClear_[0], savedClear_[1], savedClear_[2], savedClear_[3]);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    valid_ = true;
}

glm::vec2 Minimap::uvCenter(const glm::vec3& cur) const {
    // Norte para cima: +X -> +u, -Z -> +v (a textura tem v para cima).
    glm::vec2 d(cur.x - center_.x, -(cur.z - center_.z));
    return glm::vec2(0.5f) + d / sideMeters;
}
