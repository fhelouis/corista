// FCP CORISTA - scrittore JSON minimo (oggetti piatti o annidati, numeri e testi).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace corista {

class JsonWriter {
public:
    void begin(const char* key = nullptr) { sep(); if (key) keyOut(key); s_ += "{"; first_ = true; ++depth_; }
    void end() { --depth_; s_ += "\n" + indent() + "}"; first_ = false; }
    void beginArray(const char* key) { sep(); keyOut(key); s_ += "["; first_ = true; ++depth_; }
    void endArray() { --depth_; s_ += "\n" + indent() + "]"; first_ = false; }
    void num(const char* key, double v) {
        sep();
        if (key) keyOut(key);
        if (!std::isfinite(v)) { s_ += "null"; return; }
        char b[64];
        std::snprintf(b, sizeof b, "%.4g", v);
        if (std::fabs(v) >= 1000 && std::fabs(v) < 1e9) std::snprintf(b, sizeof b, "%.1f", v);
        s_ += b;
    }
    void text(const char* key, const std::string& v) {
        sep();
        if (key) keyOut(key);
        s_ += quote(v);
    }
    void raw(const char* key, const std::string& v) { sep(); if (key) keyOut(key); s_ += v; }
    const std::string& str() const { return s_; }

    static std::string quote(const std::string& v) {
        std::string o = "\"";
        for (char c : v) {
            if (c == '"' || c == '\\') { o += '\\'; o += c; }
            else if (c == '\n') o += "\\n";
            else if ((unsigned char)c < 0x20) o += ' ';
            else o += c;
        }
        return o + "\"";
    }

private:
    std::string s_;
    bool first_ = true;
    int depth_ = 0;
    std::string indent() const { return std::string(size_t(depth_) * 2, ' '); }
    void sep() {
        if (depth_ == 0) return;
        s_ += first_ ? "\n" : ",\n";
        s_ += indent();
        first_ = false;
    }
    void keyOut(const char* k) { s_ += quote(k) + ": "; }
};

// Valore JSON letto da testo (per i comandi a righe JSON del servizio).
struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<JsonValue> arr;
    std::vector<std::pair<std::string, JsonValue>> obj;

    const JsonValue* get(const std::string& k) const {
        for (const auto& kv : obj) if (kv.first == k) return &kv.second;
        return nullptr;
    }
    double number(const std::string& k, double def) const { const JsonValue* v = get(k); return v && v->type == Number ? v->num : def; }
    bool boolean(const std::string& k, bool def) const { const JsonValue* v = get(k); return v && v->type == Bool ? v->b : def; }
    std::string string(const std::string& k, const std::string& def = "") const { const JsonValue* v = get(k); return v && v->type == String ? v->str : def; }

    static bool parse(const std::string& s, JsonValue& out, std::string& err) {
        size_t i = 0;
        if (!parseValue(s, i, out, err, 0)) return false;
        ws(s, i);
        if (i != s.size()) { err = "testo dopo il JSON"; return false; }
        return true;
    }

private:
    static void ws(const std::string& s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
        else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    }
    static bool parseString(const std::string& s, size_t& i, std::string& o, std::string& err) {
        ++i;  // "
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) break;
            char e = s[i++];
            switch (e) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'u': {
                    if (i + 4 > s.size()) { err = "\\u incompleto"; return false; }
                    unsigned cp = unsigned(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
                    i += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        unsigned lo = unsigned(std::strtoul(s.substr(i + 2, 4).c_str(), nullptr, 16));
                        if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); i += 6; }
                    }
                    utf8(o, cp);
                    break;
                }
                default: o += e;
            }
        }
        if (i >= s.size()) { err = "testo non chiuso"; return false; }
        ++i;
        return true;
    }
    static bool parseValue(const std::string& s, size_t& i, JsonValue& v, std::string& err, int depth) {
        if (depth > 32) { err = "JSON troppo annidato"; return false; }
        ws(s, i);
        if (i >= s.size()) { err = "JSON vuoto o incompleto"; return false; }
        char c = s[i];
        if (c == '{') {
            v.type = Object;
            ++i;
            ws(s, i);
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            for (;;) {
                ws(s, i);
                if (i >= s.size() || s[i] != '"') { err = "attesa una chiave"; return false; }
                std::string k;
                if (!parseString(s, i, k, err)) return false;
                ws(s, i);
                if (i >= s.size() || s[i] != ':') { err = "attesi i due punti"; return false; }
                ++i;
                JsonValue child;
                if (!parseValue(s, i, child, err, depth + 1)) return false;
                v.obj.emplace_back(std::move(k), std::move(child));
                ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return true; }
                err = "attesa , o }";
                return false;
            }
        }
        if (c == '[') {
            v.type = Array;
            ++i;
            ws(s, i);
            if (i < s.size() && s[i] == ']') { ++i; return true; }
            for (;;) {
                JsonValue child;
                if (!parseValue(s, i, child, err, depth + 1)) return false;
                v.arr.push_back(std::move(child));
                ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; return true; }
                err = "attesa , o ]";
                return false;
            }
        }
        if (c == '"') { v.type = String; return parseString(s, i, v.str, err); }
        if (s.compare(i, 4, "true") == 0) { v.type = Bool; v.b = true; i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { v.type = Bool; v.b = false; i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { v.type = Null; i += 4; return true; }
        const char* st = s.c_str() + i;
        char* en = nullptr;
        double d = std::strtod(st, &en);
        if (en == st) { err = "valore JSON non valido"; return false; }
        v.type = Number;
        v.num = d;
        i += size_t(en - st);
        return true;
    }
};

// JSON compatto di un valore (stato dell'interfaccia salvato nel progetto)
inline std::string jsonDump(const JsonValue& v) {
    switch (v.type) {
        case JsonValue::Null: return "null";
        case JsonValue::Bool: return v.b ? "true" : "false";
        case JsonValue::Number: {
            if (!std::isfinite(v.num)) return "0";
            char b[32];
            std::snprintf(b, sizeof b, "%.10g", v.num);
            return b;
        }
        case JsonValue::String: return JsonWriter::quote(v.str);
        case JsonValue::Array: {
            std::string o = "[";
            for (size_t i = 0; i < v.arr.size(); ++i) o += (i ? "," : "") + jsonDump(v.arr[i]);
            return o + "]";
        }
        case JsonValue::Object: {
            std::string o = "{";
            for (size_t i = 0; i < v.obj.size(); ++i) o += (i ? "," : "") + JsonWriter::quote(v.obj[i].first) + ":" + jsonDump(v.obj[i].second);
            return o + "}";
        }
    }
    return "null";
}

}  // namespace corista
