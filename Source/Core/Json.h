// RANDOMIZER - ANKS Labs
// Petit lecteur/écrivain JSON autonome (sans JUCE), pour les recettes de style
// et la sauvegarde du rack.
#pragma once

#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace rr
{
struct Json
{
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o; // ordre conservé

    Json() = default;
    Json (double v) : type (Type::Number), n (v) {}
    Json (int v) : type (Type::Number), n (v) {}
    Json (bool v) : type (Type::Bool), b (v) {}
    Json (const char* v) : type (Type::String), s (v) {}
    Json (std::string v) : type (Type::String), s (std::move (v)) {}

    static Json array() { Json j; j.type = Type::Array; return j; }
    static Json object() { Json j; j.type = Type::Object; return j; }

    bool isNull() const { return type == Type::Null; }
    bool isNumber() const { return type == Type::Number; }
    bool isBool() const { return type == Type::Bool; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    double num (double def = 0.0) const
    {
        if (type == Type::Number) return n;
        if (type == Type::Bool) return b ? 1.0 : 0.0;
        return def;
    }
    std::string str (const std::string& def = {}) const { return type == Type::String ? s : def; }
    size_t size() const { return type == Type::Array ? a.size() : (type == Type::Object ? o.size() : 0); }

    const Json& operator[] (size_t i) const
    {
        static const Json nil;
        return (type == Type::Array && i < a.size()) ? a[i] : nil;
    }

    const Json& get (const std::string& key) const
    {
        static const Json nil;
        if (type != Type::Object) return nil;
        for (auto& kv : o)
            if (kv.first == key) return kv.second;
        return nil;
    }

    bool has (const std::string& key) const { return ! get (key).isNull(); }

    // Accès par chemin pointé : "kick.params.DECAY"
    const Json& path (const std::string& dotted) const
    {
        static const Json nil;
        const Json* cur = this;
        size_t start = 0;
        while (start <= dotted.size())
        {
            auto dot = dotted.find ('.', start);
            auto key = dotted.substr (start, dot == std::string::npos ? std::string::npos : dot - start);
            const Json& next = cur->get (key);
            if (next.isNull()) return nil;
            cur = &next;
            if (dot == std::string::npos) break;
            start = dot + 1;
        }
        return *cur;
    }

    Json& set (const std::string& key, Json v)
    {
        if (type != Type::Object) { type = Type::Object; o.clear(); }
        for (auto& kv : o)
            if (kv.first == key) { kv.second = std::move (v); return kv.second; }
        o.emplace_back (key, std::move (v));
        return o.back().second;
    }

    Json& push (Json v)
    {
        if (type != Type::Array) { type = Type::Array; a.clear(); }
        a.push_back (std::move (v));
        return a.back();
    }

    // Fusion clé par clé (objets fusionnés, le reste remplacé)
    void merge (const Json& other)
    {
        if (! other.isObject() || ! isObject()) { *this = other; return; }
        for (auto& kv : other.o)
        {
            bool found = false;
            for (auto& mine : o)
                if (mine.first == kv.first)
                {
                    if (mine.second.isObject() && kv.second.isObject()) mine.second.merge (kv.second);
                    else mine.second = kv.second;
                    found = true;
                    break;
                }
            if (! found) o.push_back (kv);
        }
    }

    // ---------------------------------------------------------------- écriture
    std::string dump (bool pretty = false, int indent = 0) const
    {
        std::ostringstream os;
        write (os, pretty, indent);
        return os.str();
    }

    void write (std::ostringstream& os, bool pretty, int indent) const
    {
        auto nl = [&] (int ind) { if (pretty) { os << '\n'; for (int i = 0; i < ind; ++i) os << "  "; } };
        switch (type)
        {
            case Type::Null: os << "null"; break;
            case Type::Bool: os << (b ? "true" : "false"); break;
            case Type::Number:
            {
                if (! std::isfinite (n)) { os << 0; break; }
                char buf[40];
                if (std::abs (n - std::round (n)) < 1e-9 && std::abs (n) < 1e15) std::snprintf (buf, sizeof (buf), "%lld", (long long) std::llround (n));
                else std::snprintf (buf, sizeof (buf), "%.6g", n);
                os << buf;
                break;
            }
            case Type::String: writeString (os, s); break;
            case Type::Array:
            {
                os << '[';
                for (size_t i = 0; i < a.size(); ++i)
                {
                    if (i) os << ',';
                    a[i].write (os, false, indent + 1);
                }
                os << ']';
                break;
            }
            case Type::Object:
            {
                os << '{';
                for (size_t i = 0; i < o.size(); ++i)
                {
                    if (i) os << ',';
                    nl (indent + 1);
                    writeString (os, o[i].first);
                    os << (pretty ? ": " : ":");
                    o[i].second.write (os, pretty, indent + 1);
                }
                if (! o.empty()) nl (indent);
                os << '}';
                break;
            }
        }
    }

    static void writeString (std::ostringstream& os, const std::string& str)
    {
        os << '"';
        for (unsigned char c : str)
        {
            switch (c)
            {
                case '"': os << "\\\""; break;
                case '\\': os << "\\\\"; break;
                case '\n': os << "\\n"; break;
                case '\r': os << "\\r"; break;
                case '\t': os << "\\t"; break;
                default:
                    if (c < 0x20) { char buf[8]; std::snprintf (buf, sizeof (buf), "\\u%04x", c); os << buf; }
                    else os << (char) c;
            }
        }
        os << '"';
    }

    // ---------------------------------------------------------------- lecture
    static Json parse (const std::string& text, std::string* error = nullptr)
    {
        Parser p { text, 0, {} };
        Json result;
        p.skip();
        if (! p.value (result, 0)) { if (error) *error = p.err; return Json(); }
        p.skip();
        if (p.pos != text.size()) { if (error) *error = "texte en trop apres le JSON"; return Json(); }
        return result;
    }

private:
    struct Parser
    {
        const std::string& t;
        size_t pos;
        std::string err;

        void skip()
        {
            for (;;)
            {
                while (pos < t.size() && (t[pos] == ' ' || t[pos] == '\n' || t[pos] == '\r' || t[pos] == '\t')) ++pos;
                // commentaires // autorisés dans les recettes
                if (pos + 1 < t.size() && t[pos] == '/' && t[pos + 1] == '/')
                {
                    while (pos < t.size() && t[pos] != '\n') ++pos;
                    continue;
                }
                break;
            }
        }

        bool fail (const std::string& m)
        {
            if (err.empty())
            {
                int line = 1;
                for (size_t i = 0; i < pos && i < t.size(); ++i) if (t[i] == '\n') ++line;
                err = m + " (ligne " + std::to_string (line) + ")";
            }
            return false;
        }

        bool value (Json& out, int depth)
        {
            if (depth > 64) return fail ("imbrication trop profonde");
            skip();
            if (pos >= t.size()) return fail ("fin de texte inattendue");
            char c = t[pos];
            if (c == '{') return object (out, depth);
            if (c == '[') return arrayv (out, depth);
            if (c == '"') { out.type = Type::String; return string (out.s); }
            if (t.compare (pos, 4, "true") == 0) { pos += 4; out = Json (true); return true; }
            if (t.compare (pos, 5, "false") == 0) { pos += 5; out = Json (false); return true; }
            if (t.compare (pos, 4, "null") == 0) { pos += 4; out = Json(); return true; }
            return number (out);
        }

        bool number (Json& out)
        {
            size_t start = pos;
            if (pos < t.size() && (t[pos] == '-' || t[pos] == '+')) ++pos;
            while (pos < t.size() && (std::isdigit ((unsigned char) t[pos]) || t[pos] == '.' || t[pos] == 'e' || t[pos] == 'E' || t[pos] == '-' || t[pos] == '+')) ++pos;
            if (start == pos) return fail ("valeur invalide");
            try { out = Json (std::stod (t.substr (start, pos - start))); }
            catch (...) { return fail ("nombre invalide"); }
            return true;
        }

        bool string (std::string& out)
        {
            ++pos; // "
            out.clear();
            while (pos < t.size() && t[pos] != '"')
            {
                char c = t[pos++];
                if (c == '\\' && pos < t.size())
                {
                    char e = t[pos++];
                    switch (e)
                    {
                        case 'n': out += '\n'; break;
                        case 't': out += '\t'; break;
                        case 'r': out += '\r'; break;
                        case 'u':
                        {
                            if (pos + 4 > t.size()) return fail ("echappement invalide");
                            unsigned code = (unsigned) std::stoul (t.substr (pos, 4), nullptr, 16);
                            pos += 4;
                            if (code < 0x80) out += (char) code;
                            else if (code < 0x800) { out += (char) (0xC0 | (code >> 6)); out += (char) (0x80 | (code & 0x3F)); }
                            else { out += (char) (0xE0 | (code >> 12)); out += (char) (0x80 | ((code >> 6) & 0x3F)); out += (char) (0x80 | (code & 0x3F)); }
                            break;
                        }
                        default: out += e;
                    }
                }
                else out += c;
            }
            if (pos >= t.size()) return fail ("texte non ferme");
            ++pos;
            return true;
        }

        bool arrayv (Json& out, int depth)
        {
            out = Json::array();
            ++pos;
            skip();
            if (pos < t.size() && t[pos] == ']') { ++pos; return true; }
            for (;;)
            {
                Json v;
                if (! value (v, depth + 1)) return false;
                out.a.push_back (std::move (v));
                skip();
                if (pos < t.size() && t[pos] == ',') { ++pos; skip(); if (pos < t.size() && t[pos] == ']') { ++pos; return true; } continue; }
                if (pos < t.size() && t[pos] == ']') { ++pos; return true; }
                return fail ("virgule ou ] attendu");
            }
        }

        bool object (Json& out, int depth)
        {
            out = Json::object();
            ++pos;
            skip();
            if (pos < t.size() && t[pos] == '}') { ++pos; return true; }
            for (;;)
            {
                skip();
                if (pos >= t.size() || t[pos] != '"') return fail ("nom de cle attendu");
                std::string key;
                if (! string (key)) return false;
                skip();
                if (pos >= t.size() || t[pos] != ':') return fail (": attendu");
                ++pos;
                Json v;
                if (! value (v, depth + 1)) return false;
                out.o.emplace_back (std::move (key), std::move (v));
                skip();
                if (pos < t.size() && t[pos] == ',') { ++pos; skip(); if (pos < t.size() && t[pos] == '}') { ++pos; return true; } continue; }
                if (pos < t.size() && t[pos] == '}') { ++pos; return true; }
                return fail ("virgule ou } attendu");
            }
        }
    };
};
} // namespace rr
