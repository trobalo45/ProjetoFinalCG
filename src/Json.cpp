#include "Json.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

const JsonValue kNull{};

struct Parser {
    const std::string& s;
    size_t i = 0;
    std::string err;

    void ws() {
        while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    }
    bool fail(const char* what) {
        if (err.empty()) err = std::string(what) + " na posicao " + std::to_string(i);
        return false;
    }
    bool lit(const char* word) {
        size_t n = std::char_traits<char>::length(word);
        if (s.compare(i, n, word) != 0) return fail("literal invalido");
        i += n;
        return true;
    }
    // Codifica um ponto de codigo Unicode em UTF-8 (1 a 4 bytes).
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) {
            o += char(cp);
        } else if (cp < 0x800) {
            o += char(0xC0 | (cp >> 6));
            o += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            o += char(0xE0 | (cp >> 12));
            o += char(0x80 | ((cp >> 6) & 0x3F));
            o += char(0x80 | (cp & 0x3F));
        } else {
            o += char(0xF0 | (cp >> 18));
            o += char(0x80 | ((cp >> 12) & 0x3F));
            o += char(0x80 | ((cp >> 6) & 0x3F));
            o += char(0x80 | (cp & 0x3F));
        }
    }
    bool hex4(unsigned& v) {
        if (i + 4 > s.size()) return fail("\\u incompleto");
        v = unsigned(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
        i += 4;
        return true;
    }
    bool str(std::string& o) {
        if (s[i] != '"') return fail("esperava texto");
        ++i;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') {
                o += c;  // UTF-8 do ficheiro passa tal e qual
                continue;
            }
            if (i >= s.size()) return fail("escape incompleto");
            char e = s[i++];
            switch (e) {
                case '"': o += '"'; break;
                case '\\': o += '\\'; break;
                case '/': o += '/'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'n': o += '\n'; break;
                case 'r': o += '\r'; break;
                case 't': o += '\t'; break;
                case 'u': {
                    unsigned cp;
                    if (!hex4(cp)) return false;
                    // Par substituto (caracteres fora do plano basico, ex. emojis).
                    if (cp >= 0xD800 && cp < 0xDC00 && s.compare(i, 2, "\\u") == 0) {
                        i += 2;
                        unsigned lo;
                        if (!hex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp);
                    break;
                }
                default: return fail("escape desconhecido");
            }
        }
        if (i >= s.size()) return fail("texto sem fim");
        ++i;
        return true;
    }
    bool value(JsonValue& v) {
        ws();
        if (i >= s.size()) return fail("fim inesperado");
        char c = s[i];
        if (c == '{') {
            v.type = JsonValue::Type::Object;
            ++i;
            ws();
            if (i < s.size() && s[i] == '}') return ++i, true;
            for (;;) {
                ws();
                std::string key;
                if (!str(key)) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return fail("esperava ':'");
                ++i;
                if (!value(v.obj[key])) return false;
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') return ++i, true;
                return fail("esperava ',' ou '}'");
            }
        }
        if (c == '[') {
            v.type = JsonValue::Type::Array;
            ++i;
            ws();
            if (i < s.size() && s[i] == ']') return ++i, true;
            for (;;) {
                v.arr.emplace_back();
                if (!value(v.arr.back())) return false;
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') return ++i, true;
                return fail("esperava ',' ou ']'");
            }
        }
        if (c == '"') {
            v.type = JsonValue::Type::String;
            return str(v.str);
        }
        if (c == 't') { v.type = JsonValue::Type::Bool; v.b = true; return lit("true"); }
        if (c == 'f') { v.type = JsonValue::Type::Bool; v.b = false; return lit("false"); }
        if (c == 'n') { v.type = JsonValue::Type::Null; return lit("null"); }
        // Numero: strtod aceita o formato do JSON (sinal, decimais, expoente).
        const char* b = s.c_str() + i;
        char* e = nullptr;
        v.num = std::strtod(b, &e);
        if (e == b) return fail("valor invalido");
        v.type = JsonValue::Type::Number;
        i += size_t(e - b);
        return true;
    }
};

}  // namespace

const JsonValue& JsonValue::operator[](const std::string& key) const {
    if (!isObject()) return kNull;
    auto it = obj.find(key);
    return it == obj.end() ? kNull : it->second;
}

const JsonValue& JsonValue::operator[](size_t i) const { return isArray() && i < arr.size() ? arr[i] : kNull; }

bool parseJson(const std::string& text, JsonValue& out, std::string* error) {
    Parser p{text};
    out = JsonValue{};
    bool ok = p.value(out);
    if (ok) {
        p.ws();
        if (p.i != text.size()) ok = p.fail("texto a mais");
    }
    if (!ok && error) *error = p.err;
    return ok;
}

bool parseJsonFile(const std::string& path, JsonValue& out, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "nao abre " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return parseJson(ss.str(), out, error);
}
