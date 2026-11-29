#include "Font.h"

// A implementacao do stb_truetype fica neste unico .cpp (como o stb_image em Texture.cpp).
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace {
// Intervalos de codepoints rasterizados (primeiro, ultimo).
const unsigned kRanges[][2] = {
    {0x20, 0x7E},      // ASCII
    {0xA0, 0xFF},      // Latin-1: acentos, "·" (U+00B7), "º", "ª"
    {0x2013, 0x2026},  // travessoes, aspas curvas, "•", "…"
    {0x2190, 0x2199},  // setas (inclui as diagonais do declive no HUD)
    {0x2212, 0x2212},  // sinal de menos (D-, declives negativos)
};
}  // namespace

Font::Atlas::~Atlas() {
    if (tex) glDeleteTextures(1, &tex);
}

bool Font::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "Fonte: nao consegui abrir %s\n", path.c_str());
        return false;
    }
    ttf_.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf_.data(), stbtt_GetFontOffsetForIndex(ttf_.data(), 0))) {
        std::fprintf(stderr, "Fonte: %s nao e um TrueType/OpenType valido\n", path.c_str());
        return false;
    }
    name_ = path.substr(path.find_last_of('/') + 1);
    cache_.clear();
    return true;
}

const Font::Atlas& Font::atlas(float pixelSize) {
    int key = std::max(4, int(std::lround(pixelSize)));
    auto it = cache_.find(key);
    if (it != cache_.end()) return *it->second;

    auto a = std::make_unique<Atlas>();
    a->pixelSize = float(key);
    int total = 0;
    for (const auto& r : kRanges) {
        a->rangeFirst.push_back(int(r[0]));
        a->rangeCount.push_back(int(r[1] - r[0] + 1));
        a->rangeOffset.push_back(total);
        total += int(r[1] - r[0] + 1);
    }
    std::vector<stbtt_packedchar> chars(total);

    // Empacotar (stbtt_Pack*: rectangle packing) num atlas que vai crescendo ate caber.
    // Oversampling 2x2 abaixo de 40 px: o glifo e rasterizado com o dobro da
    // resolucao em x e y e o filtro bilinear da GPU posiciona-o com precisao de
    // sub-pixel (texto pequeno mais nitido e sem "saltos" de 1 pixel).
    const int over = key < 40 ? 2 : 1;
    std::vector<unsigned char> bitmap;
    for (int size = 256; size <= 4096; size *= 2) {
        bitmap.assign(size_t(size) * size, 0);
        stbtt_pack_context pc;
        if (!stbtt_PackBegin(&pc, bitmap.data(), size, size, 0, 1, nullptr)) break;
        stbtt_PackSetOversampling(&pc, over, over);
        std::vector<stbtt_pack_range> ranges;
        for (size_t i = 0; i < a->rangeFirst.size(); ++i) {
            stbtt_pack_range r{};
            r.font_size = float(key);
            r.first_unicode_codepoint_in_range = a->rangeFirst[i];
            r.num_chars = a->rangeCount[i];
            r.chardata_for_range = chars.data() + a->rangeOffset[i];
            ranges.push_back(r);
        }
        int ok = stbtt_PackFontRanges(&pc, ttf_.data(), 0, ranges.data(), int(ranges.size()));
        stbtt_PackEnd(&pc);
        if (ok) {
            a->w = a->h = size;
            break;
        }
    }
    if (a->w == 0) std::fprintf(stderr, "Fonte %s: os glifos de %d px nao cabem num atlas 4096^2\n", name_.c_str(), key);

    stbtt_fontinfo info;
    stbtt_InitFont(&info, ttf_.data(), stbtt_GetFontOffsetForIndex(ttf_.data(), 0));
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    // A mesma escala que o PackFontRanges usa para font_size > 0 (altura asc - desc).
    float sc = stbtt_ScaleForPixelHeight(&info, float(key));
    a->ascent = asc * sc;
    a->descent = desc * sc;
    a->lineGap = gap * sc;

    glGenTextures(1, &a->tex);
    glBindTexture(GL_TEXTURE_2D, a->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, a->w, a->h, 0, GL_RED, GL_UNSIGNED_BYTE, bitmap.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    // Sem mipmaps: o texto desenha-se 1:1 (o atlas foi feito para este tamanho).
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    const unsigned char* raw = reinterpret_cast<const unsigned char*>(chars.data());
    a->chars.assign(raw, raw + chars.size() * sizeof(stbtt_packedchar));

    // Ao redimensionar a janela criam-se tamanhos novos: limitar a cache.
    if (cache_.size() >= 24) cache_.clear();
    Atlas& ref = *a;
    cache_[key] = std::move(a);
    return ref;
}

std::vector<unsigned> Font::decodeUtf8(const std::string& s) {
    std::vector<unsigned> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        unsigned cp = 0;
        int n = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 0x6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 0xE) { cp = c & 0x0F; n = 3; }
        else if ((c >> 3) == 0x1E) { cp = c & 0x07; n = 4; }
        else { ++i; continue; }  // byte invalido: ignorar
        if (i + n > s.size()) break;
        for (int k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

float Font::layout(const Atlas& a, const std::string& utf8, float x, float baseline, std::vector<Quad>* out) const {
    if (a.w == 0) return 0.0f;
    const auto* chars = reinterpret_cast<const stbtt_packedchar*>(a.chars.data());
    const float x0 = x;
    float y = baseline;
    for (unsigned cp : decodeUtf8(utf8)) {
        int idx = -1;
        for (size_t r = 0; r < a.rangeFirst.size(); ++r) {
            int k = int(cp) - a.rangeFirst[r];
            if (k >= 0 && k < a.rangeCount[r]) {
                idx = a.rangeOffset[r] + k;
                break;
            }
        }
        if (idx < 0) idx = int('?') - a.rangeFirst[0];  // caracter fora dos intervalos
        stbtt_aligned_quad q;
        // align_to_integer = 0: posicoes de sub-pixel (com o oversampling fica nitido).
        stbtt_GetPackedQuad(chars, a.w, a.h, idx, &x, &y, &q, 0);
        if (out) out->push_back(Quad{q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1});
    }
    return x - x0;
}
