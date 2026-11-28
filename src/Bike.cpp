#include "Bike.h"

#include "Ride.h"
#include "Shader.h"
#include "Terrain.h"
#include "Texture.h"
#include "Trail.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <sstream>

namespace {
const char* kPartFile[Bike::NumParts] = {"quadro", "direcao", "roda_frente", "roda_tras",
                                         "pedaleiro", "pedal_esq", "pedal_dir"};
const float kGravity = 9.81f;
}  // namespace

// ------------------------------------------------------------------ rig
bool BikeRig::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    int found = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        glm::vec3 v(0.0f);
        if (key == "wheelbase") { ls >> wheelbase; ++found; continue; }
        if (key == "wheel_radius") { ls >> wheelRadius; ++found; continue; }
        ls >> v.x >> v.y >> v.z;
        if (key == "roda_tras") rearAxle = v;
        else if (key == "roda_frente") frontAxle = v;
        else if (key == "pedaleiro") crank = v;
        else if (key == "pedal_esq") pedalL = v;
        else if (key == "pedal_dir") pedalR = v;
        else if (key == "direcao") steerPivot = v;
        else if (key == "direcao_eixo") steerAxis = glm::normalize(v);
        else continue;
        ++found;
    }
    return found == 9;
}

// ------------------------------------------------------------------ carregar
Bike::~Bike() {
    GLuint t[] = {texColor_, texLivery_, texRough_, texMetal_};
    for (GLuint x : t)
        if (x) glDeleteTextures(1, &x);
}

bool Bike::load(const std::string& dir) {
    if (!rig_.load(dir + "/bike_rig.txt")) {
        std::fprintf(stderr, "Bicicleta: erro no %s/bike_rig.txt\n", dir.c_str());
        return false;
    }
    size_t tris = 0;
    for (int i = 0; i < NumParts; ++i) {
        // Tangentes geradas ja (atributo 3): preparam o normal mapping (extra futuro).
        parts_[i] = ObjMesh::load(dir + "/bike_" + kPartFile[i] + ".obj", true);
        if (!parts_[i]) return false;
        tris += parts_[i]->numTriangles();
    }
    texColor_ = Texture::loadTexture(dir + "/bike_base_color_original.jpg");
    // A livery e opcional: sem ela fica a cor original (e a tecla U nao faz nada).
    texLivery_ = Texture::loadTexture(dir + "/bike_base_color_ubi.png");
    if (!texLivery_) useLivery = false;
    texRough_ = Texture::loadTexture(dir + "/bike_roughness.jpg");
    texMetal_ = Texture::loadTexture(dir + "/bike_metallic.jpg");
    if (!texColor_ || !texRough_ || !texMetal_) return false;
    loaded_ = true;
    std::printf("Bicicleta: %d pecas, %zu triangulos, entre-eixos %.2f m, raio da roda %.3f m\n",
                int(NumParts), tris, rig_.wheelbase, rig_.wheelRadius);
    return true;
}

// ------------------------------------------------------------------ contacto
// O terreno desenhado e linear por triangulos (celulas de 10 m): nao tem
// degraus, mas a inclinacao muda de repente em cada aresta. Com a altura num
// unico ponto, a VELOCIDADE de pitch da bicicleta saltava quando uma roda
// passava uma aresta (aceleracao angular ate ~2900 graus/s^2: solavancos na
// 3a pessoa). A media numa janela (filtro "caixa") de uma funcao linear por
// trocos tem derivada CONTINUA (cada vincao passa a uma parabola com a largura
// da janela): a velocidade de pitch deixa de saltar.
// Medido (NOTAS.md, Fase 6): o MAXIMO numa janela de +-18 cm (a primeira ideia)
// nao resolvia (o maximo de retas continua a ter vincos) e numa encosta
// levantava a roda ate 4.5 cm (escolhe o ponto mais acima); a media em
// +-0.5 m reduz o pico 7x com o pneu a +-2 mm do chao (p99).
glm::vec3 Bike::wheelContact(const Trail& trail, float x, float lateral) const {
    const Terrain* terrain = trail.terrain();
    glm::vec3 p = trail.pointAtExtended(x, lateral);
    if (!terrain || contactSamples < 2) return p;
    float sum = 0.0f;
    for (int i = 0; i < contactSamples; ++i) {
        float u = -contactHalfWindow + 2.0f * contactHalfWindow * float(i) / float(contactSamples - 1);
        glm::vec3 q = trail.pointAtExtended(x + u, lateral);
        sum += terrain->surfaceHeightAt(q.x, q.z);
    }
    p.y = sum / float(contactSamples);
    return p;
}

// ------------------------------------------------------------------ animacao
void Bike::update(const Trail& trail, const Ride& ride, float dt) {
    const glm::vec3 worldUp(0, 1, 0);
    const float s = ride.s, v = std::fabs(ride.speed);
    const bool jumped = !init_ || std::fabs(s - lastS_) > 5.0f || dt > 0.5f;

    // ---- Matriz da bicicleta: assente nas duas rodas ----
    // Desvio lateral (Fase 4): as duas rodas acompanham o offset d; a da frente
    // usa o d PREVISTO a frente (d + L * vd/v), por isso a bicicleta aponta para
    // onde se esta a desviar (o mesmo criterio do alvo da camara).
    float aheadLat = ride.lateral;
    if (v > 0.5f) aheadLat += std::clamp(ride.latVel / v, -0.3f, 0.3f) * rig_.wheelbase;
    glm::vec3 rear = wheelContact(trail, s, ride.lateral);
    glm::vec3 front = wheelContact(trail, s + rig_.wheelbase, aheadLat);
    glm::vec3 f = front - rear;  // inclui o pitch do terreno
    f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(1, 0, 0);
    glm::vec3 r0 = glm::normalize(glm::cross(f, worldUp));  // direita, horizontal
    glm::vec3 u0 = glm::cross(r0, f);                       // cima, perpendicular a f

    // ---- Guiador e inclinacao a partir da curvatura ----
    // Curvatura do trilho (spline, horizontal) a meio da bicicleta, mais a do
    // desvio lateral: o rumo relativo ao trilho e psi = atan(vd / v), e
    // d(psi)/ds = d(psi)/dt / v (vd > 0 = a ir para a direita = curva a direita).
    float kappa = trail.curvatureAt(s + 0.5f * rig_.wheelbase, curvatureWindow);
    float heading = v > 0.5f ? std::atan2(ride.latVel, v) : 0.0f;
    if (!jumped && !ride.paused && v > 0.5f && dt > 0.0f) kappa -= (heading - lastHeading_) / (v * dt);
    lastHeading_ = heading;
    // Modelo cinematico da bicicleta: tan(delta) = L * kappa (L = entre-eixos).
    float steerTarget = std::atan(rig_.wheelbase * kappa);
    // Inclinacao de equilibrio numa curva: tan(phi) = v^2 * kappa / g
    // (a resultante do peso e da forca centripeta passa pelo contacto das rodas).
    float leanTarget = std::atan(v * v * kappa / kGravity);
    const float maxSteer = glm::radians(maxSteerDeg), maxLean = glm::radians(maxLeanDeg);
    steerTarget = std::clamp(steerTarget, -maxSteer, maxSteer);
    leanTarget = std::clamp(leanTarget, -maxLean, maxLean);

    if (jumped) {
        steer_ = steerTarget;
        lean_ = leanTarget;
    } else if (!ride.paused) {
        // Filtro de 1.a ordem, independente dos FPS (como o olhar da Fase 3).
        steer_ += (steerTarget - steer_) * (1.0f - std::exp(-dt / steerTau));
        lean_ += (leanTarget - lean_) * (1.0f - std::exp(-dt / leanTau));
        // Rodas: angulo += (v / r) dt (rolar sem escorregar). Com sinal: em
        // marcha-atras rodam ao contrario.
        wheelAngle_ = std::fmod(wheelAngle_ + ride.speed / rig_.wheelRadius * dt, 6.28318531f);
    }
    // Pedaleiro: metade da fase da pedalada (Ride::cadencePhase em [0, 4pi)),
    // a mesma do camera bobbing: o "sobe e desce" coincide com cada pedalada.
    crankAngle_ = 0.5f * ride.cadencePhase;
    init_ = true;
    lastS_ = s;

    // Inclinar (roll) em torno do eixo frente: + = para a esquerda (o "cima"
    // roda para -direita). Continuam ortonormados: u.r = -cs + sc = 0.
    float c = std::cos(lean_), sn = std::sin(lean_);
    glm::vec3 u = u0 * c - r0 * sn;
    glm::vec3 r = r0 * c + u0 * sn;
    // Colunas = eixos da bicicleta no mundo (X frente, Y cima, Z direita); a
    // origem (chao por baixo do eixo de tras) fica no contacto da roda de tras.
    // Inclinar em torno do contacto e o que uma bicicleta real faz.
    frame_ = glm::mat4(glm::vec4(f, 0.0f), glm::vec4(u, 0.0f), glm::vec4(r, 0.0f), glm::vec4(rear, 1.0f));
}

// ------------------------------------------------------------------ hierarquia
glm::mat4 Bike::partMatrix(Part p) const {
    const glm::vec3 Z(0, 0, 1);
    // As rodas e os pedais rodam no sentido NEGATIVO de Z: com +X para a
    // frente e +Y para cima, rolar para a frente e rodar no sentido horario
    // visto da direita (+Z), ou seja, Rz(-angulo).
    switch (p) {
        case Frame:
            return frame_;
        case RearWheel:
            return glm::rotate(glm::translate(frame_, rig_.rearAxle), -wheelAngle_, Z);
        case Crank:
            return glm::rotate(glm::translate(frame_, rig_.crank), -crankAngle_, Z);
        case PedalL:
        case PedalR: {
            // Pedal = filho do pedaleiro (vai na ponta do braco), mas com a
            // rotacao inversa: R(-a) * R(+a) = I -> fica sempre horizontal.
            glm::vec3 arm = (p == PedalL ? rig_.pedalL : rig_.pedalR) - rig_.crank;
            return glm::rotate(glm::translate(partMatrix(Crank), arm), crankAngle_, Z);
        }
        case Steering:
            // Rodar em torno do eixo da direcao (inclinado ~69 graus), que passa no pivo.
            return glm::rotate(glm::translate(frame_, rig_.steerPivot), steer_, rig_.steerAxis);
        case FrontWheel:
            // Filho da direcao: vira com o guiador e roda em torno do seu eixo.
            return glm::rotate(glm::translate(partMatrix(Steering), rig_.frontAxle - rig_.steerPivot),
                               -wheelAngle_, Z);
        default:
            return frame_;
    }
}

void Bike::render(GLSLProgram& prog) const {
    if (!loaded_) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, useLivery && texLivery_ ? texLivery_ : texColor_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, texRough_);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, texMetal_);
    prog.setUniform("uBaseColor", 0);
    prog.setUniform("uRoughness", 1);
    prog.setUniform("uMetallic", 2);
    for (int i = 0; i < NumParts; ++i) {
        glm::mat4 m = partMatrix(Part(i));
        prog.setUniform("uModel", m);
        // So rotacoes + translacao (sem escala): a inversa transposta da parte
        // 3x3 e ela propria. Fica a formula geral por clareza (custo desprezavel).
        prog.setUniform("uNormalMatrix", glm::mat3(glm::transpose(glm::inverse(m))));
        parts_[i]->render();
    }
}
