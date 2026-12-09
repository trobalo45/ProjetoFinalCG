/*
 * Spline - interface de uma curva parametrica 3D P(t), t em [0,1] (enunciado).
 *
 * O resto da aplicacao (Trail, e na Fase 3 a camara) so conhece esta
 * interface. Para usar outra curva (foi assim que entrou a spline natural do
 * professor, NaturalCubicSpline, na Fase 9) basta:
 *   1. criar uma subclasse que implemente P(t) (e, opcionalmente, T(t));
 *   2. chamar buildArcLengthTable() no fim do construtor;
 *   3. acrescentar um caso em makeSpline() (Spline.cpp).
 * Nada mais muda.
 *
 * Parametrizacao por comprimento de arco: t NAO e proporcional a distancia
 * percorrida (ver NOTAS.md). A classe base guarda uma tabela t <-> s que serve
 * todas as implementacoes, para que a camara possa avancar a velocidade
 * constante: t = tFromDistance(s), com s = v * tempo.
 */
#pragma once

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class Spline {
public:
    virtual ~Spline() = default;

    // Posicao na curva, t em [0,1] (t=0 primeiro ponto, t=1 ultimo).
    virtual glm::vec3 P(float t) const = 0;

    // Tangente unitaria T(t) = P'(t) / |P'(t)|. Por omissao usa uma diferenca
    // central numerica, que funciona para qualquer P(t); uma subclasse pode
    // fornecer a derivada analitica.
    virtual glm::vec3 T(float t) const;

    // Comprimento total da curva (m), aproximado pela tabela.
    virtual float length() const;

    // Inverso de s(t): o parametro t a que corresponde a distancia s (m) desde
    // o inicio. Pesquisa binaria na tabela + interpolacao linear.
    virtual float tFromDistance(float s) const;

protected:
    // Amostra P(t) em 'samples' intervalos iguais de t e acumula o comprimento
    // das cordas: s_i = s_{i-1} + |P(t_i) - P(t_{i-1})|.
    void buildArcLengthTable(int samples);

private:
    std::vector<float> tableT_;  // t_i (crescente)
    std::vector<float> tableS_;  // s(t_i) (crescente)
};

// Fabrica: "natural" (spline cubica natural do professor, por omissao desde a
// Fase 9) ou "catmull" (Catmull-Rom centripeta, Fases 2-8). Ponto unico onde se
// escolhe a implementacao.
std::unique_ptr<Spline> makeSpline(const std::string& kind, const std::vector<glm::vec3>& controlPoints);
