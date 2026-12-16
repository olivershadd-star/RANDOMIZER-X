// RANDOMIZER - ANKS Labs
// La recette d'un style et ce qui va avec : le dé (Rng), la lecture des clés (plages, poids, chances),
// l'ouverture (0.2.0), la réserve des fragments et les mauvais tirages signalés.
#pragma once

#include "Json.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace rr
{

struct Rng
{
    std::mt19937 g;
    explicit Rng (uint32_t s) : g (s) {}
    // tirage identique sur tous les systèmes (uniform_real_distribution change selon le compilateur)
    float uni() { return (float) (g() >> 8) * (1.0f / 16777216.0f); }
    float range (float a, float b) { return a + (b - a) * uni(); }
    bool chance (float p) { return uni() < p; }
    int below (int n) { return n <= 1 ? 0 : (int) (g() % (uint32_t) n); }
    int between (int a, int b) { return a + below (b - a + 1); }
    uint32_t next() { return g(); }
    int pick3 (int a, int b, int c) { int k = below (3); return k == 0 ? a : (k == 1 ? b : c); }
    int weighted (std::initializer_list<float> w)
    {
        float t = 0; for (float x : w) t += x;
        float x = uni() * t; int i = 0;
        for (float v : w) { x -= v; if (x <= 0) return i; ++i; }
        return i - 1;
    }
};

using Weights = std::vector<std::pair<std::string, double>>;

// ============================================================ recette
struct Recipe
{
    Json j;
    std::string file; // chemin d'origine (vide = style intégré)

    std::string id() const { return j.get ("id").str ("SANS_NOM"); }
    std::string name() const { return j.get ("name").str (id()); }
    std::string family() const { return j.get ("family").str ("AUTRES"); }
    std::string colour() const { return j.get ("colour").str ("#d08a3c"); }
    std::string description() const { return j.get ("description").str(); }

    const Json& at (const std::string& key) const { return j.path (key); }

    bool trait (const std::string& t) const
    {
        auto& tr = j.get ("traits");
        for (size_t i = 0; i < tr.size(); ++i) if (tr[i].str() == t) return true;
        return false;
    }

    float num (const std::string& key, float def) const { auto& v = at (key); return v.isNumber() ? (float) v.num() : def; }

    // Ouverture (0.2.0) : valeur tirée une fois par morceau. Elle élargit les plages et rapproche les poids
    // des choix rares des choix fréquents. Elle ne touche jamais au socle ni aux réglages globaux.
    float openness() const { return (float) j.get ("_ouverture").num (0.0); }
    bool openable (const std::string& key) const
    {
        static const char* closed[] = { "master", "mix", "tempo", "key", "reverb", "delay", "bus", "extras", "surprises",
                                        "variantes", "ouverture", "fragments", "socle", "harmony" };
        const std::string head = key.substr (0, key.find ('.'));
        for (auto* c : closed) if (head == c) return false;
        auto& s = j.get ("_socle");
        for (size_t i = 0; i < s.size(); ++i) if (s[i].str() == head) return false;
        return true;
    }

    // Probabilité : nombre 0..1
    bool chance (Rng& r, const std::string& key, float def) const { return r.chance (num (key, def)); }

    // Plage : [a, b] → tirage ; nombre → valeur fixe
    struct Rg { float lo, hi, v; };
    Rg range (Rng& r, const std::string& key, float lo, float hi) const
    {
        auto& v = at (key);
        if (v.isArray() && v.size() >= 2) { lo = (float) v[0].num(); hi = (float) v[1].num(); }
        else if (v.isNumber()) { lo = hi = (float) v.num(); }
        if (hi < lo) std::swap (lo, hi);
        const float f = openness();
        if (f > 0.0f && hi > lo && openable (key))
        {
            const float l0 = lo, h0 = hi, w = (hi - lo) * f * 0.5f;
            lo -= w; hi += w;
            if (l0 >= 0.0f) lo = std::max (0.0f, lo);
            if (l0 >= 0.0f && h0 <= 1.0f) hi = std::min (1.0f, hi);
        }
        return { lo, hi, r.range (lo, hi) };
    }

    // Nom : "acid" ; ["acid","techno"] (répétitions = plus probable) ; {"acid":2,"techno":1}
    std::string pick (Rng& r, const std::string& key, const Weights& defaults) const
    {
        auto& v = at (key);
        if (v.isString()) return v.str();
        Weights w;
        if (v.isArray()) for (size_t i = 0; i < v.size(); ++i) { if (v[i].isString()) w.emplace_back (v[i].str(), 1.0); }
        else if (v.isObject()) for (auto& kv : v.o) w.emplace_back (kv.first, kv.second.num());
        if (w.empty()) w = defaults;
        const float f = openness();
        if (f > 0.0f && w.size() > 1 && openable (key))
        {
            double sum = 0; int n = 0;
            for (auto& e : w) if (e.second > 0) { sum += e.second; ++n; }
            const double mean = n > 0 ? sum / n : 0.0;
            for (auto& e : w) if (e.second > 0) e.second = e.second * (1.0 - f) + mean * f; // un choix interdit (0) le reste
        }
        double total = 0;
        for (auto& e : w) total += std::max (0.0, e.second);
        if (total <= 0) return w.empty() ? std::string() : w.front().first;
        double x = r.uni() * total;
        for (auto& e : w) { x -= std::max (0.0, e.second); if (x <= 0) return e.first; }
        return w.back().first;
    }

    // Liste de nombres : on en tire un
    int pickInt (Rng& r, const std::string& key, const std::vector<int>& defaults) const
    {
        auto& v = at (key);
        std::vector<int> l;
        if (v.isArray()) for (size_t i = 0; i < v.size(); ++i) if (v[i].isNumber()) l.push_back ((int) v[i].num());
        if (v.isNumber()) return (int) v.num();
        if (l.empty()) l = defaults;
        return l.empty() ? 0 : l[(size_t) r.below ((int) l.size())];
    }
};

// ============================================================ fragments de recettes (0.7.0)
// Un fragment est un morceau de recette rangé dans son propre fichier (Styles/Fragments) : une façon de faire
// une partie (« basse FM sale », « percs de métal frappé », « nappe d'accords Plaits »...). Chaque partie peut
// en tirer un, compatible avec son rôle et la famille du style, qui s'ajoute à la recette pour cette partie seulement.
inline std::vector<Recipe>& fragmentStore() { static std::vector<Recipe> f; return f; }
inline bool isFragment (const Json& j) { return j.get ("fragment").isString(); }

// ============================================================ mauvais tirages (0.2.0)
// Ce que le bouton « Mauvais tirage » a noté : clé → nombre de signalements.
// Clés : "STYLE|variante" et "STYLE|variante|surprise". Un mélange signalé sort de moins en moins souvent,
// sans jamais être interdit (le système reste ouvert).
inline std::map<std::string, int>& badStore() { static std::map<std::string, int> b; return b; }
inline int badCount (const std::string& k) { auto& b = badStore(); auto it = b.find (k); return it == b.end() ? 0 : it->second; }

} // namespace rr
