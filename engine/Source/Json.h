// Tiny JSON reader and writer helpers for the engine's text protocol (no dependencies, so it also builds on Android without JUCE).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace le
{
struct Json
{
    enum class T { Null, Bool, Num, Str, Arr, Obj };
    T t = T::Null; bool b = false; double n = 0; std::string s;
    std::vector<Json> a;                                  // array items
    std::vector<std::pair<std::string, Json>> o;          // object members, in file order

    bool isObj() const { return t == T::Obj; }
    bool isArr() const { return t == T::Arr; }
    bool isStr() const { return t == T::Str; }
    bool isNum() const { return t == T::Num; }
    bool isBool() const { return t == T::Bool; }
    const Json* get (const char* key) const
    {
        if (t != T::Obj) return nullptr;
        for (const auto& kv : o) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    // number from a number, a bool or a numeric string; def for anything else
    double num (double def = 0.0) const
    {
        if (t == T::Num) return n;
        if (t == T::Bool) return b ? 1.0 : 0.0;
        if (t == T::Str && ! s.empty()) { char* e = nullptr; const double v = std::strtod (s.c_str(), &e); return e != s.c_str() ? v : def; }
        return def;
    }
    double num (const char* key, double def) const { const Json* j = get (key); return j ? j->num (def) : def; }
    bool boolean (const char* key, bool def) const { const Json* j = get (key); return j ? (j->t == T::Bool ? j->b : (j->t == T::Num ? j->n != 0.0 : def)) : def; }
    std::string str (const char* key, const std::string& def = {}) const { const Json* j = get (key); return j && j->t == T::Str ? j->s : def; }
};

class JsonParser
{
public:
    static bool parse (const std::string& text, Json& out)
    {
        JsonParser p { text.data(), text.data() + text.size() };
        p.ws();
        if (! p.value (out, 0)) return false;
        p.ws();
        return p.c == p.e;
    }

private:
    const char* c; const char* e;
    JsonParser (const char* b, const char* end) : c (b), e (end) {}
    void ws() { while (c < e && (*c == ' ' || *c == '\n' || *c == '\r' || *c == '\t')) ++c; }
    bool lit (const char* w) { const char* p = c; while (*w) { if (p >= e || *p != *w) return false; ++p; ++w; } c = p; return true; }
    static void utf8 (std::string& s, uint32_t cp)
    {
        if (cp < 0x80) s += (char) cp;
        else if (cp < 0x800) { s += (char) (0xC0 | (cp >> 6)); s += (char) (0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s += (char) (0xE0 | (cp >> 12)); s += (char) (0x80 | ((cp >> 6) & 0x3F)); s += (char) (0x80 | (cp & 0x3F)); }
        else { s += (char) (0xF0 | (cp >> 18)); s += (char) (0x80 | ((cp >> 12) & 0x3F)); s += (char) (0x80 | ((cp >> 6) & 0x3F)); s += (char) (0x80 | (cp & 0x3F)); }
    }
    bool hex4 (uint32_t& v)
    {
        if (e - c < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char h = *c++; v <<= 4;
            if (h >= '0' && h <= '9') v |= (uint32_t) (h - '0'); else if (h >= 'a' && h <= 'f') v |= (uint32_t) (h - 'a' + 10); else if (h >= 'A' && h <= 'F') v |= (uint32_t) (h - 'A' + 10); else return false;
        }
        return true;
    }
    bool string (std::string& out)
    {
        if (c >= e || *c != '"') return false;
        ++c;
        while (c < e)
        {
            const char ch = *c++;
            if (ch == '"') return true;
            if (ch != '\\') { out += ch; continue; }
            if (c >= e) return false;
            const char x = *c++;
            switch (x)
            {
                case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
                case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break; case 'r': out += '\r'; break; case 't': out += '\t'; break;
                case 'u':
                {
                    uint32_t cp; if (! hex4 (cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && e - c >= 6 && c[0] == '\\' && c[1] == 'u') { c += 2; uint32_t lo; if (! hex4 (lo)) return false; cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); }
                    utf8 (out, cp); break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool value (Json& v, int depth)
    {
        if (depth > 64 || c >= e) return false;
        const char ch = *c;
        if (ch == '{')
        {
            ++c; v.t = Json::T::Obj; ws();
            if (c < e && *c == '}') { ++c; return true; }
            for (;;)
            {
                ws(); std::string k; if (! string (k)) return false;
                ws(); if (c >= e || *c != ':') return false; ++c; ws();
                Json item; if (! value (item, depth + 1)) return false;
                v.o.emplace_back (std::move (k), std::move (item));
                ws(); if (c >= e) return false;
                if (*c == ',') { ++c; continue; }
                if (*c == '}') { ++c; return true; }
                return false;
            }
        }
        if (ch == '[')
        {
            ++c; v.t = Json::T::Arr; ws();
            if (c < e && *c == ']') { ++c; return true; }
            for (;;)
            {
                ws(); Json item; if (! value (item, depth + 1)) return false;
                v.a.push_back (std::move (item));
                ws(); if (c >= e) return false;
                if (*c == ',') { ++c; continue; }
                if (*c == ']') { ++c; return true; }
                return false;
            }
        }
        if (ch == '"') { v.t = Json::T::Str; return string (v.s); }
        if (ch == 't') { v.t = Json::T::Bool; v.b = true; return lit ("true"); }
        if (ch == 'f') { v.t = Json::T::Bool; v.b = false; return lit ("false"); }
        if (ch == 'n') { v.t = Json::T::Null; return lit ("null"); }
        if (ch == '-' || (ch >= '0' && ch <= '9'))
        {
            char* end = nullptr; const double d = std::strtod (c, &end);
            if (end == c || end > e) return false;
            c = end; v.t = Json::T::Num; v.n = d; return true;
        }
        return false;
    }
};

inline std::string jsonQuote (const std::string& s)
{
    std::string r = "\"";
    for (const unsigned char ch : s)
    {
        if (ch == '"') r += "\\\""; else if (ch == '\\') r += "\\\\"; else if (ch == '\n') r += "\\n"; else if (ch == '\r') r += "\\r"; else if (ch == '\t') r += "\\t";
        else if (ch < 0x20) { char b[8]; std::snprintf (b, sizeof b, "\\u%04x", ch); r += b; }
        else r += (char) ch;
    }
    return r + "\"";
}
inline std::string jsonNum (double v, const char* fmt = "%.6g")
{
    if (! (v == v) || v > 1e300 || v < -1e300) return "0";
    char b[48]; std::snprintf (b, sizeof b, fmt, v); return b;
}
}
