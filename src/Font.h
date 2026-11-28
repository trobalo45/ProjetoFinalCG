/*
 * Font - texto com stb_truetype (Fase 6): glifos rasterizados num ATLAS (uma
 * textura R8) e desenhados como quads texturados.
 *
 * Porque um atlas por tamanho: o stb_truetype rasteriza cada glifo para um
 * tamanho em pixeis concreto. Esticar um atlas de outro tamanho deixa o texto
 * desfocado (maior) ou com aliasing (menor). Como a UI escala com a janela
 * (e o Retina tem 2x pixeis), cada tamanho em pixeis pedido e rasterizado
 * uma vez e guardado (cache); ao redimensionar a janela criam-se os novos.
 *
 * Caracteres: ASCII, Latin-1 (acentos portugueses: a~, c-cedilha, e', ...),
 * pontuacao geral (travessao, aspas curvas, ponto central, reticencias) e
 * setas. O texto e UTF-8.
 */
#pragma once

#include "GLCommon.h"

#include <map>
#include <memory>
#include <string>
#include <vector>


class Font {
public:
    struct Atlas {
        GLuint tex = 0;
        int w = 0, h = 0;
        float pixelSize = 0.0f;
        float ascent = 0.0f, descent = 0.0f, lineGap = 0.0f;  // pixeis (descent < 0)
        std::vector<int> rangeFirst, rangeCount, rangeOffset;  // codepoint -> indice em chars
        // stbtt_packedchar[] guardado como bytes: no stb e um typedef de uma struct
        // anonima, que nao se pode declarar antecipadamente neste .h.
        std::vector<unsigned char> chars;
        ~Atlas();
    };
    // Quad de um glifo, em pixeis (x0,y0 canto superior esquerdo) e UVs no atlas.
    struct Quad { float x0, y0, x1, y1, s0, t0, s1, t1; };

    Font() = default;
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    bool load(const std::string& ttfPath);
    const std::string& name() const { return name_; }

    // Atlas para um tamanho em pixeis (arredondado ao inteiro; criado na 1a vez).
    const Atlas& atlas(float pixelSize);

    // Percorre a string UTF-8 e devolve os quads a partir da linha de base em
    // (x, baseline). Devolve a largura total (avanco).
    float layout(const Atlas& a, const std::string& utf8, float x, float baseline, std::vector<Quad>* out) const;
    float measure(float pixelSize, const std::string& utf8) { return layout(atlas(pixelSize), utf8, 0, 0, nullptr); }

    static std::vector<unsigned> decodeUtf8(const std::string& s);

private:
    std::string name_;
    std::vector<unsigned char> ttf_;  // o ficheiro tem de viver enquanto houver atlas a criar
    std::map<int, std::unique_ptr<Atlas>> cache_;
};
