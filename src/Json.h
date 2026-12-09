/*
 * Json - leitor minimo de JSON (Fase 9: assets/real/landmarks.json).
 *
 * O TerrainConfig::loadJson da Fase 8 so le pares "chave": numero de um objeto
 * plano; o ficheiro dos pontos de referencia tem listas de objetos, por isso
 * aqui ha um parser recursivo completo mas pequeno (objetos, listas, texto
 * com escapes \uXXXX -> UTF-8, numeros, true/false/null). Sem dependencias
 * externas; os erros devolvem false com a posicao.
 */
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<JsonValue> arr;
    std::map<std::string, JsonValue> obj;

    bool isObject() const { return type == Type::Object; }
    bool isArray() const { return type == Type::Array; }
    // Membro de um objeto (ou um valor Null se nao existir / nao for objeto).
    const JsonValue& operator[](const std::string& key) const;
    const JsonValue& operator[](size_t i) const;
    size_t size() const { return isArray() ? arr.size() : obj.size(); }
    double number(double def = 0.0) const { return type == Type::Number ? num : def; }
    const std::string& string() const { return str; }
};

// Le e analisa um ficheiro. error recebe a mensagem (com a posicao) se falhar.
bool parseJsonFile(const std::string& path, JsonValue& out, std::string* error = nullptr);
bool parseJson(const std::string& text, JsonValue& out, std::string* error = nullptr);
