#include "Forest.h"

#include "Shader.h"
#include "Terrain.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>

namespace {
// Margem do atlas: a vista cobre [-1.05, 1.05] do raio da copa e [0, 1.03] da
// altura, para as folhas da ponta nao tocarem no bordo da celula (nos mipmaps
// uma vista "sangrava" para a vizinha). O quad do impostor tem a mesma margem.
const glm::vec2 kPad(1.05f, 1.03f);
// Unidades de textura do atlas (0-5 terreno/trilho, 3 e o cubemap da skybox).
const int kAlbedoUnit = 8, kNormalUnit = 9;

// Plano de corte do frustum (a, b, c, d): ponto dentro se a x + b y + c z + d >= 0.
// Extraidos da matriz projection * view (Gribb & Hartmann).
void frustumPlanes(const glm::mat4& m, glm::vec4 out[6]) {
    glm::vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]), r1(m[0][1], m[1][1], m[2][1], m[3][1]);
    glm::vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]), r3(m[0][3], m[1][3], m[2][3], m[3][3]);
    out[0] = r3 + r0;
    out[1] = r3 - r0;
    out[2] = r3 + r1;
    out[3] = r3 - r1;
    out[4] = r3 + r2;
    out[5] = r3 - r2;
}
// AABB fora do frustum se o vertice mais "positivo" estiver fora de algum plano.
bool boxVisible(const glm::vec4 pl[6], const glm::vec3& lo, const glm::vec3& hi) {
    for (int i = 0; i < 6; ++i) {
        glm::vec3 p(pl[i].x >= 0 ? hi.x : lo.x, pl[i].y >= 0 ? hi.y : lo.y, pl[i].z >= 0 ? hi.z : lo.z);
        if (pl[i].x * p.x + pl[i].y * p.y + pl[i].z * p.z + pl[i].w < 0.0f) return false;
    }
    return true;
}
// Numero pseudo-aleatorio fixo em [0,1) (rotacao de cada arvore).
float hash01(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return float(x & 0xffffff) / float(0x1000000);
}
}  // namespace

Forest::~Forest() {
    for (Species& s : species_) {
        if (s.meshVbo) glDeleteBuffers(1, &s.meshVbo);
        if (s.instVbo) glDeleteBuffers(1, &s.instVbo);
        if (s.meshVao) glDeleteVertexArrays(1, &s.meshVao);
        if (s.quadVao) glDeleteVertexArrays(1, &s.quadVao);
        if (s.albedo) glDeleteTextures(1, &s.albedo);
        if (s.normal) glDeleteTextures(1, &s.normal);
    }
    if (quadVbo_) glDeleteBuffers(1, &quadVbo_);
}

bool Forest::loadMesh(const std::string& path, Species& sp) {
    std::ifstream in(path, std::ios::binary);
    char magic[4];
    uint32_t version = 0, n = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, "BTMS", 4) != 0 || !in.read((char*)&version, 4) ||
        !in.read((char*)&n, 4) || version != 1) {
        std::fprintf(stderr, "Arvores: malha invalida %s\n", path.c_str());
        return false;
    }
    std::vector<float> v(size_t(n) * 7);
    if (!in.read((char*)v.data(), std::streamsize(v.size() * sizeof(float)))) return false;
    glGenVertexArrays(1, &sp.meshVao);
    glGenBuffers(1, &sp.meshVbo);
    glBindVertexArray(sp.meshVao);
    glBindBuffer(GL_ARRAY_BUFFER, sp.meshVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    const GLsizei stride = 7 * sizeof(float);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glBindVertexArray(0);
    sp.meshVerts = GLsizei(n);
    return true;
}

// Atributos por instancia (mat4 nas localizacoes 3..6 + vec4 na 7) a comecar na
// instancia 'first' do VBO: e assim que cada bloco escolhe as suas arvores sem
// glDrawArraysInstancedBaseInstance (GL 4.2).
void Forest::bindInstances(GLuint vao, GLuint vbo, GLint first) {
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const size_t base = size_t(first) * sizeof(Instance);
    for (int i = 0; i < 5; ++i) {
        glVertexAttribPointer(GLuint(3 + i), 4, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)(base + size_t(i) * 16));
        glEnableVertexAttribArray(GLuint(3 + i));
        glVertexAttribDivisor(GLuint(3 + i), 1);  // avanca 1 vez por instancia, nao por vertice
    }
}

bool Forest::load(const std::string& treesPath, const std::string& pineMesh, const std::string& broadleafMesh,
                  const Terrain& terrain) {
    std::ifstream in(treesPath, std::ios::binary);
    char magic[4];
    uint32_t version = 0, n = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, "BTRE", 4) != 0 || !in.read((char*)&version, 4) ||
        !in.read((char*)&n, 4) || version != 1) {
        std::fprintf(stderr, "Arvores: %s em falta ou invalido\n", treesPath.c_str());
        return false;
    }
    struct Rec { int16_t x, z; uint8_t h, r, sp, seed; };
    static_assert(sizeof(Rec) == 8, "registo de 8 bytes");
    std::vector<Rec> recs(n);
    if (!in.read((char*)recs.data(), std::streamsize(recs.size() * sizeof(Rec)))) return false;
    if (!loadMesh(pineMesh, species_[0]) || !loadMesh(broadleafMesh, species_[1])) return false;
    // Cores reais (as do Kenney sao estilizadas): pinheiro-bravo verde-escuro e
    // casca castanho-avermelhada; folhosa (carvalho/castanheiro) mais clara.
    species_[0].leaf = glm::vec3(0.16f, 0.27f, 0.11f);
    species_[0].bark = glm::vec3(0.38f, 0.25f, 0.17f);
    species_[1].leaf = glm::vec3(0.24f, 0.34f, 0.12f);
    species_[1].bark = glm::vec3(0.38f, 0.31f, 0.23f);

    // Grelha de blocos sobre o terreno.
    const float x0 = terrain.minX(), z0 = terrain.minZ();
    const int gw = int(std::ceil(terrain.width() / blockSize)), gh = int(std::ceil(terrain.depth() / blockSize));
    blocks_.assign(size_t(gw * gh), Block{});
    std::vector<std::pair<int, Instance>> per[2];
    for (size_t i = 0; i < recs.size(); ++i) {
        const Rec& rc = recs[i];
        float x = rc.x * 0.1f, z = rc.z * 0.1f, h = rc.h * 0.2f, r = rc.r * 0.05f;
        if (!terrain.contains(x, z) || h < 0.5f) continue;
        // Base 0.3 m abaixo do chao: numa encosta o tronco nao fica com um lado no ar.
        float y = terrain.surfaceHeightAt(x, z) - 0.3f;
        float yaw = hash01(uint32_t(i) * 2654435761U ^ rc.seed) * 6.2831853f;
        Instance inst;
        inst.model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)) *
                     glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1.0f), glm::vec3(r, h, r));
        inst.extra = glm::vec4(rc.seed / 255.0f, yaw * 1.7f + x * 0.05f, yaw, h);
        int bx = std::clamp(int((x - x0) / blockSize), 0, gw - 1), bz = std::clamp(int((z - z0) / blockSize), 0, gh - 1);
        int b = bz * gw + bx;
        Block& bl = blocks_[size_t(b)];
        bl.lo = glm::min(bl.lo, glm::vec3(x - r, y, z - r));
        bl.hi = glm::max(bl.hi, glm::vec3(x + r, y + h, z + r));
        per[rc.sp & 1].emplace_back(b, inst);
    }
    // Ordenar por bloco: as arvores de um bloco ficam seguidas no VBO.
    for (int s = 0; s < 2; ++s) {
        std::stable_sort(per[s].begin(), per[s].end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<Instance> data(per[s].size());
        for (size_t i = 0; i < per[s].size(); ++i) {
            data[i] = per[s][i].second;
            Block& bl = blocks_[size_t(per[s][i].first)];
            if (bl.count[s] == 0) bl.first[s] = GLint(i);
            ++bl.count[s];
        }
        glGenBuffers(1, &species_[s].instVbo);
        glBindBuffer(GL_ARRAY_BUFFER, species_[s].instVbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(Instance)), data.data(), GL_STATIC_DRAW);
        total_ += data.size();
    }
    // Blocos vazios fora; os outros ficam com a caixa das suas arvores.
    blocks_.erase(std::remove_if(blocks_.begin(), blocks_.end(),
                                 [](const Block& b) { return b.count[0] + b.count[1] == 0; }),
                  blocks_.end());
    // Quad do impostor: x em [-1, 1], y em [0, 1] (triangle strip).
    const float quad[] = {-1, 0, 1, 0, -1, 1, 1, 1};
    glGenBuffers(1, &quadVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    for (Species& sp : species_) {
        glGenVertexArrays(1, &sp.quadVao);
        glBindVertexArray(sp.quadVao);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
        bindInstances(sp.quadVao, sp.instVbo, 0);
        bindInstances(sp.meshVao, sp.instVbo, 0);
    }
    glBindVertexArray(0);
    std::printf("Arvores: %zu (%zu pinheiros, %zu folhosas) em %zu blocos de %.0f m; %d + %d triangulos por modelo\n",
                total_, per[0].size(), per[1].size(), blocks_.size(), blockSize, species_[0].meshVerts / 3,
                species_[1].meshVerts / 3);
    return total_ > 0;
}

bool Forest::bakeImpostors(GLSLProgram& prog) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    GLfloat clear[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    const int W = kViews * kCellW, H = kCellH;
    GLuint fbo = 0, depth = 0;
    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    bool ok = true;
    prog.use();
    prog.setUniform("uBake", true);
    prog.setUniform("uNearCull", 0.0f);
    for (Species& sp : species_) {
        GLuint* texs[2] = {&sp.albedo, &sp.normal};
        for (GLuint* t : texs) {
            glGenTextures(1, t);
            glBindTexture(GL_TEXTURE_2D, *t);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sp.albedo, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, sp.normal, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        const GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, bufs);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            ok = false;
            break;
        }
        // Fundo transparente e PRETO: nos mipmaps a cor fica pre-multiplicada pela
        // cobertura (o impostor.frag divide pelo alfa).
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        prog.setUniform("uLeafColor", sp.leaf);
        prog.setUniform("uBarkColor", sp.bark);
        // Sem atributos de instancia: valores constantes = matriz identidade.
        glBindVertexArray(sp.meshVao);
        for (int i = 3; i <= 7; ++i) glDisableVertexAttribArray(GLuint(i));
        glVertexAttrib4f(3, 1, 0, 0, 0);
        glVertexAttrib4f(4, 0, 1, 0, 0);
        glVertexAttrib4f(5, 0, 0, 1, 0);
        glVertexAttrib4f(6, 0, 0, 0, 1);
        glVertexAttrib4f(7, 0.5f, 0, 0, 1);
        for (int k = 0; k < kViews; ++k) {
            // Vista k: camara ORTOGRAFICA no azimute 2 pi k / N a volta do eixo
            // (de fora para o tronco), X da camara = (cos a, 0, -sin a).
            float a = 6.2831853f * float(k) / float(kViews);
            glm::mat4 view = glm::lookAt(glm::vec3(3.0f * std::sin(a), 0.0f, 3.0f * std::cos(a)), glm::vec3(0.0f),
                                         glm::vec3(0, 1, 0));
            glm::mat4 proj = glm::ortho(-kPad.x, kPad.x, 0.0f, kPad.y, 0.1f, 10.0f);
            prog.setUniform("uView", view);
            prog.setUniform("uProjection", proj);
            glViewport(k * kCellW, 0, kCellW, kCellH);
            glDrawArrays(GL_TRIANGLES, 0, sp.meshVerts);
        }
        for (GLuint* t : texs) {
            glBindTexture(GL_TEXTURE_2D, *t);
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        bindInstances(sp.meshVao, sp.instVbo, 0);  // de volta aos atributos por instancia
    }
    prog.setUniform("uBake", false);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteRenderbuffers(1, &depth);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    glEnable(GL_CULL_FACE);
    if (!ok) std::fprintf(stderr, "Arvores: FBO do atlas incompleto\n");
    return ok;
}

void Forest::render(GLSLProgram& tp, GLSLProgram& ip, const glm::mat4& view, const glm::mat4& proj,
                    const glm::vec3& camPos, float time) {
    stats_ = Stats{};
    if (!loaded()) return;
    glm::vec4 planes[6];
    frustumPlanes(proj * view, planes);
    const glm::vec2 lod(lodDistance - 0.5f * lodBand, lodDistance + 0.5f * lodBand);
    const glm::vec2 far(maxDistance - farFade, maxDistance);
    // Blocos visiveis e a sua distancia (horizontal) minima e maxima a camara.
    struct Vis { const Block* b; float dmin, dmax; };
    std::vector<Vis> vis;
    vis.reserve(blocks_.size());
    for (const Block& b : blocks_) {
        glm::vec2 c(camPos.x, camPos.z);
        glm::vec2 q = glm::clamp(c, glm::vec2(b.lo.x, b.lo.z), glm::vec2(b.hi.x, b.hi.z));
        float dmin = glm::length(c - q);
        if (dmin > maxDistance) continue;
        glm::vec2 fx(std::max(std::fabs(c.x - b.lo.x), std::fabs(c.x - b.hi.x)),
                     std::max(std::fabs(c.y - b.lo.z), std::fabs(c.y - b.hi.z)));
        if (!boxVisible(planes, b.lo, b.hi)) continue;
        vis.push_back({&b, dmin, glm::length(fx)});
    }
    stats_.blocks = int(vis.size());
    glDisable(GL_CULL_FACE);  // folhas finas e malhas low-poly: ver os dois lados

    // 1) Modelos 3D (perto).
    tp.use();
    tp.setUniform("uBake", false);
    tp.setUniform("uView", view);
    tp.setUniform("uProjection", proj);
    tp.setUniform("uTime", time);
    tp.setUniform("uWindDir", windDir);
    tp.setUniform("uWindAmp", windAmp);
    tp.setUniform("uLodRange", lod);
    tp.setUniform("uNearCull", nearCull);
    for (int s = 0; s < 2; ++s) {
        Species& sp = species_[s];
        tp.setUniform("uLeafColor", sp.leaf);
        tp.setUniform("uBarkColor", sp.bark);
        for (const Vis& v : vis) {
            if (v.dmin >= lod.y || v.b->count[s] == 0) continue;
            bindInstances(sp.meshVao, sp.instVbo, v.b->first[s]);
            glDrawArraysInstanced(GL_TRIANGLES, 0, sp.meshVerts, v.b->count[s]);
            stats_.models += size_t(v.b->count[s]);
            ++stats_.modelBlocks;
            ++stats_.drawCalls;
        }
    }

    // 2) Impostores (longe), com alpha-to-coverage nas bordas (MSAA 4x).
    ip.use();
    ip.setUniform("uView", view);
    ip.setUniform("uProjection", proj);
    ip.setUniform("uTime", time);
    ip.setUniform("uWindDir", windDir);
    ip.setUniform("uWindAmp", windAmp);
    ip.setUniform("uLodRange", lod);
    ip.setUniform("uFarRange", far);
    ip.setUniform("uViews", kViews);
    ip.setUniform("uPad", kPad);
    ip.setUniform("uAlbedoAtlas", kAlbedoUnit);
    ip.setUniform("uNormalAtlas", kNormalUnit);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    for (int s = 0; s < 2; ++s) {
        Species& sp = species_[s];
        glActiveTexture(GL_TEXTURE0 + kAlbedoUnit);
        glBindTexture(GL_TEXTURE_2D, sp.albedo);
        glActiveTexture(GL_TEXTURE0 + kNormalUnit);
        glBindTexture(GL_TEXTURE_2D, sp.normal);
        for (const Vis& v : vis) {
            if (v.dmax <= lod.x || v.b->count[s] == 0) continue;
            bindInstances(sp.quadVao, sp.instVbo, v.b->first[s]);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, v.b->count[s]);
            stats_.impostors += size_t(v.b->count[s]);
            ++stats_.impostorBlocks;
            ++stats_.drawCalls;
        }
    }
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}
