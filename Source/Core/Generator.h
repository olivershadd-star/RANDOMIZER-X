// RANDOMIZER - ANKS Labs
// Le générateur : lit une recette de style et construit le rack (parties,
// modules, câbles, réglages), puis fabrique les 8 variantes de chaque partie.
// Même principe que MODURAND : du hasard tenu en laisse par la recette
// (probabilités, plages de valeurs, listes pondérées, blocs nommés).
#pragma once

#include "RackModel.h"
#include "Beats.h"

#include <cctype>
#include <cmath>
#include <map>
#include <random>

namespace rr
{
// ============================================================ hasard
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

// ============================================================ générateur
class Generator
{
public:
    enum class Mode { Replace, Add, Solo };

    // ---------------------------------------------------------------- Random
    static Model random (const Recipe& base, uint32_t seed, const Model* keepLocked = nullptr)
    {
        Rng r (seed);
        Rng rv (seed ^ 0x51a7e5u);
        std::string variante;
        float ouverture = 0.0f;
        Recipe R = drawRecipe (base, r, rv, variante, ouverture);
        Model m;
        bool hasLocked = false;
        if (keepLocked)
            for (auto& pt : keepLocked->parts) hasLocked |= kept (pt);

        if (hasLocked)
        {
            m = *keepLocked;
            for (int i = (int) m.parts.size() - 1; i >= 0; --i)
                if (! kept (m.parts[(size_t) i])) m.removePart (i);
            keepGlobals (m, R, r);
        }
        else
        {
            setupGlobals (m, R, r);
        }
        m.styleId = R.id();
        m.styleName = R.name();
        m.seed = seed;
        m.variante = variante;
        m.ouverture = ouverture;

        const auto roles = partList (R, r);
        const auto surprise = surpriseMask (R, roles, m, rv);
        for (size_t ri = 0; ri < roles.size(); ++ri)
        {
            const auto& role = roles[ri];
            if ((int) m.parts.size() >= kMaxTracks) break;
            bool lockedRole = false;
            for (auto& pt : m.parts) lockedRole |= (kept (pt) && pt.role == role);
            if (lockedRole) continue;
            int pi = buildPart (m, R, role, r.next(), surprise[ri]);
            finishPart (m, R, pi);
        }
        resoundFixed (m, R, r);
        linkTracks (m, R, r);
        return m;
    }

    // ---------------------------------------------------------------- pistes choisies (0.5.0)
    // Tire un rack avec exactement ces pistes, dans cet ordre. Si 'keep' est donné, ses pistes verrouillées
    // restent à leur place (roles doit alors suivre l'ordre de ses pistes).
    static Model fromRoles (const Recipe& base, uint32_t seed, std::vector<std::string> roles, const Model* keep = nullptr)
    {
        Rng r (seed);
        Rng rv (seed ^ 0x51a7e5u);
        std::string variante;
        float ouverture = 0.0f;
        Recipe R = drawRecipe (base, r, rv, variante, ouverture);
        if ((int) roles.size() > kMaxTracks) roles.resize ((size_t) kMaxTracks);
        Model m;
        bool hasLocked = false;
        if (keep) for (auto& pt : keep->parts) hasLocked |= kept (pt);
        if (hasLocked)
        {
            m = *keep;
            for (int i = (int) m.parts.size() - 1; i >= 0; --i)
                if (! kept (m.parts[(size_t) i])) m.removePart (i);
            keepGlobals (m, R, r);
        }
        else setupGlobals (m, R, r);
        m.styleId = R.id();
        m.styleName = R.name();
        m.seed = seed;
        m.variante = variante;
        m.ouverture = ouverture;
        const int n = (int) roles.size();
        std::vector<int> at ((size_t) n, -1);
        if (hasLocked)
        {
            int li = 0;
            for (int i = 0; i < n; ++i)
                if (i < (int) keep->parts.size() && kept (keep->parts[(size_t) i])) at[(size_t) i] = li++;
        }
        // construction dans l'ordre des rôles (le kick d'abord : il pilote le sidechain), puis rangement dans ton ordre
        std::vector<int> todo;
        for (int i = 0; i < n; ++i) if (at[(size_t) i] < 0 && roleIndex (roles[(size_t) i]) >= 0) todo.push_back (i);
        std::stable_sort (todo.begin(), todo.end(), [&] (int a, int b) { return roleIndex (roles[(size_t) a]) < roleIndex (roles[(size_t) b]); });
        std::vector<std::string> todoRoles;
        for (int pos : todo) todoRoles.push_back (roles[(size_t) pos]);
        const auto surprise = surpriseMask (R, todoRoles, m, rv);
        for (size_t ti = 0; ti < todo.size(); ++ti)
        {
            const int pos = todo[ti];
            const int pi = buildPart (m, R, roles[(size_t) pos], r.next(), surprise[ti]);
            finishPart (m, R, pi);
            at[(size_t) pos] = pi;
        }
        std::vector<int> perm;
        for (int v : at) if (v >= 0) perm.push_back (v);
        if (perm.size() == m.parts.size()) m.reorderParts (perm);
        resoundFixed (m, R, r);
        linkTracks (m, R, r);
        return m;
    }

    // Notes figées (1.3.0) : une piste gardée par RANDOM (verrouillée, ou notes figées)
    static bool kept (const Part& pt) { return pt.locked || pt.notesFixed; }

    // Le tempo d'un style : zones pondérées [[min, max, poids], ...]
    static double pickTempo (const Recipe& R, Rng& r)
    {
        auto& zones = R.at ("tempo");
        double lo = 124, hi = 132;
        if (zones.isArray() && zones.size() > 0)
        {
            double total = 0;
            for (size_t i = 0; i < zones.size(); ++i) total += zones[i][2].num (1.0);
            double x = r.uni() * total;
            for (size_t i = 0; i < zones.size(); ++i)
            {
                x -= zones[i][2].num (1.0);
                if (x <= 0 || i + 1 == zones.size()) { lo = zones[i][0].num (lo); hi = zones[i][1].num (hi); break; }
            }
        }
        return std::round (r.range ((float) lo, (float) hi));
    }

    // Plage de tempo d'un style (pour l'alerte quand Ableton n'y est pas)
    static std::pair<double, double> tempoRange (const Recipe& R)
    {
        auto& zones = R.at ("tempo");
        double lo = 1e9, hi = 0;
        for (size_t i = 0; i < zones.size(); ++i) { lo = std::min (lo, zones[i][0].num (lo)); hi = std::max (hi, zones[i][1].num (hi)); }
        if (hi <= 0) return { 124.0, 132.0 };
        return { lo, hi };
    }

    // RANDOM en gardant des pistes : le tempo suit le style quand on en change, le beat est retiré
    // sauf si une batterie gardée en dépend
    static void keepGlobals (Model& m, const Recipe& R, Rng& r)
    {
        if (m.styleId != R.id()) m.tempo = pickTempo (R, r);
        bool drums = false;
        for (auto& pt : m.parts) drums |= roleIndex (pt.role) >= 0 && roleIndex (pt.role) <= 3;
        if (! drums) { m.beat.clear(); m.beatStyle.clear(); }
    }

    // Pistes aux notes figées : RANDOM change leur son mais garde leur séquenceur et leurs notes (les 8 variantes).
    // Le nouveau son est tiré jusqu'à tomber sur le même genre de séquenceur ; sinon la piste reste telle quelle.
    static void resoundFixed (Model& m, const Recipe& R, Rng& r)
    {
        for (int pi = 0; pi < (int) m.parts.size(); ++pi)
            if (m.parts[(size_t) pi].notesFixed && ! m.parts[(size_t) pi].locked) resoundOne (m, R, r, pi);
    }

    static bool resoundOne (Model& m, const Recipe& R, Rng& r, int pi)
    {
        {
            const Part old = m.parts[(size_t) pi];
            if (old.noteModule < 0) return false;
            const ModuleState seq = m.modules[(size_t) old.noteModule];
            int kOld = -1;
            for (size_t k = 0; k < old.modules.size(); ++k) if (old.modules[k] == old.noteModule) kOld = (int) k;
            for (int attempt = 0; attempt < 12; ++attempt)
            {
                Model tmp = m;
                tmp.removePart (pi);
                const int npi = buildPart (tmp, R, old.role, r.next());
                finishPart (tmp, R, npi);
                auto& np = tmp.parts[(size_t) npi];
                if (np.noteModule < 0 || tmp.modules[(size_t) np.noteModule].type != seq.type) continue;
                auto& ns = tmp.modules[(size_t) np.noteModule];
                ns.p = seq.p; ns.data = seq.data; ns.range = seq.range;
                for (size_t k = 0; k < np.modules.size(); ++k)
                    if (np.modules[k] == np.noteModule)
                        for (int s = 0; s < kNumSlots; ++s)
                            if (kOld >= 0 && kOld < (int) old.slots[(size_t) s].p.size() && k < np.slots[(size_t) s].p.size())
                            {
                                np.slots[(size_t) s].p[k] = old.slots[(size_t) s].p[(size_t) kOld];
                                np.slots[(size_t) s].data[k] = old.slots[(size_t) s].data[(size_t) kOld];
                            }
                np.notesFixed = true;
                np.midiIn = old.midiIn; np.mute = old.mute; np.solo = old.solo; np.glide = old.glide;
                np.blocks = old.blocks;
                np.locked = old.locked;
                tmp.movePart (npi, pi);
                m = std::move (tmp);
                return true;
            }
        }
        return false;
    }

    // Refait une piste (même rôle, même place) ; garde volume, muet, solo, glissé
    static void rerollTrack (Model& m, const Recipe& base, int pi, uint32_t seed)
    {
        if (pi < 0 || pi >= (int) m.parts.size()) return;
        Rng r (seed);
        Recipe R = withAlternates (base, r);
        forModel (R, base, m);
        const Part old = m.parts[(size_t) pi];
        const float level = old.outModule >= 0 ? m.getParam (old.outModule, "LEVEL") : 0.0f;
        if (old.notesFixed && resoundOne (m, R, r, pi)) { setLevel (m, pi, level); return; }
        m.removePart (pi);
        const int npi = buildPart (m, R, old.role, r.next(), trackSurprise (R, m, old.role, seed));
        finishPart (m, R, npi);
        auto& pt = m.parts[(size_t) npi];
        pt.locked = old.locked; pt.mute = old.mute; pt.solo = old.solo; pt.glide = old.glide; pt.midiIn = old.midiIn;
        setLevel (m, npi, level);
        m.movePart (npi, pi);
    }

    // Ajoute une piste d'un rôle donné, à la fin
    static int addTrack (Model& m, const Recipe& base, const std::string& role, uint32_t seed)
    {
        if ((int) m.parts.size() >= kMaxTracks || roleIndex (role) < 0) return -1;
        Rng r (seed);
        Recipe R = withAlternates (base, r);
        if (m.clockModule < 0) { setupGlobals (m, R, r); m.styleId = R.id(); m.styleName = R.name(); }
        forModel (R, base, m);
        const int pi = buildPart (m, R, role, r.next(), trackSurprise (R, m, role, seed));
        finishPart (m, R, pi);
        return pi;
    }

    static void setLevel (Model& m, int pi, float db)
    {
        auto& pt = m.parts[(size_t) pi];
        if (pt.outModule < 0) return;
        m.setParam (pt.outModule, "LEVEL", db);
        for (size_t k = 0; k < pt.modules.size(); ++k)
            if (pt.modules[k] == pt.outModule)
                for (auto& sl : pt.slots) if (k < sl.p.size()) sl.p[k] = m.modules[(size_t) pt.outModule].p;
    }

    // ---------------------------------------------------------------- boutons de partie
    static void rollPart (Model& m, const Recipe& base, const std::string& role, Mode mode, uint32_t seed)
    {
        Rng r (seed);
        Recipe R = withAlternates (base, r);
        if (m.clockModule < 0) setupGlobals (m, R, r);
        forModel (R, base, m);
        if (mode == Mode::Solo)
            for (int i = (int) m.parts.size() - 1; i >= 0; --i) m.removePart (i);
        if (mode == Mode::Replace)
            for (int i = (int) m.parts.size() - 1; i >= 0; --i)
                if (m.parts[(size_t) i].role == role && ! m.parts[(size_t) i].locked) m.removePart (i);
        int pi = buildPart (m, R, role, r.next(), trackSurprise (R, m, role, seed));
        finishPart (m, R, pi);
    }

    // ---------------------------------------------------------------- retouches à la main (0.4.0)
    struct SoundOption { std::string label, merge; const char* needs; };

    // Les sons possibles pour un rôle : moteur et voix (ce que « Changer le son » propose)
    static std::vector<SoundOption> soundOptions (const std::string& role)
    {
        const std::string k = lowerS (role);
        auto eng = [&] (const char* e, const char* extra = "") { return std::string ("{\"") + k + "\":{\"engine\":\"" + e + "\"" + extra + "}}"; };
        auto tone = [&] (const char* cat) { return std::string ("{\"") + k + "\":{\"engine\":\"tone\",\"tone\":[\"" + cat + "\"]}}"; };
        std::vector<SoundOption> v;
        if (role == "KICK" || role == "SNARE" || role == "CLAP" || role == "HAT" || role == "CYMBAL")
        {
            v.push_back ({ "Synthese d'origine (RANDOMIZER)", eng ("classic"), nullptr });
            v.push_back ({ "Kit de batterie RMC7", eng ("kit"), "KIT" });
        }
        else if (role == "PERC")
        {
            v.push_back ({ "Percussion FM", "{\"perc\":{\"voice\":\"fm\"}}", nullptr });
            v.push_back ({ "Oscillateur + porte vactrol", "{\"perc\":{\"voice\":\"lpg\"}}", nullptr });
            v.push_back ({ "Bruit filtre", "{\"perc\":{\"voice\":\"noise\"}}", nullptr });
            v.push_back ({ "MODULAR : excitation metal + resonateur", "{\"perc\":{\"voice\":\"modular\",\"reso\":\"metal\"}}", "RESONATOR" });
            v.push_back ({ "MODULAR : excitation bois + resonateur", "{\"perc\":{\"voice\":\"modular\",\"reso\":\"bois\"}}", "RESONATOR" });
            v.push_back ({ "MODULAR : choc + resonateur", "{\"perc\":{\"voice\":\"modular\",\"reso\":\"choc\"}}", "RESONATOR" });
            v.push_back ({ "Kit de batterie RMC7", "{\"perc\":{\"voice\":\"kit\"}}", "KIT" });
        }
        else if (role == "BASS" || role == "LEAD")
        {
            v.push_back ({ "Oscillateur VCO (d'origine)", eng ("classic", ",\"voice\":\"vco\""), nullptr });
            v.push_back ({ "Voix acid 303 (d'origine)", eng ("classic", ",\"voice\":\"acid\""), nullptr });
            v.push_back ({ "Voix FM (d'origine)", eng ("classic", ",\"voice\":\"fm\""), nullptr });
            if (role == "BASS") v.push_back ({ "Sub (d'origine)", eng ("classic", ",\"voice\":\"sub\""), nullptr });
            else v.push_back ({ "Supersaw (d'origine)", eng ("classic", ",\"voice\":\"super\""), nullptr });
            if (role == "BASS") v.push_back ({ "Reese : basse sombre qui bat", eng ("classic", ",\"voice\":\"reese\""), "REESE" });
            else v.push_back ({ "Voix sombre (formants)", eng ("classic", ",\"voice\":\"formant\""), "FORMANT" });
            if (role == "BASS") { v.push_back ({ "RMC7 : son BASS", tone ("BASS"), "TONE" }); v.push_back ({ "RMC7 : son SEQ", tone ("SEQ"), "TONE" }); }
            else { v.push_back ({ "RMC7 : son LEAD", tone ("LEAD"), "TONE" }); v.push_back ({ "RMC7 : son SEQ", tone ("SEQ"), "TONE" }); v.push_back ({ "RMC7 : son PLUCK", tone ("PLUCK"), "TONE" }); }
        }
        else if (role == "CHORD" || role == "PAD")
        {
            v.push_back ({ "Nappe 4 voix DRIFT (d'origine)", eng ("classic", ",\"voice\":\"drift\""), nullptr });
            if (role == "CHORD") v.push_back ({ "Triade de VCO (d'origine)", eng ("classic", ",\"voice\":\"triad\""), nullptr });
            v.push_back ({ "Supersaw (d'origine)", eng ("classic", ",\"voice\":\"super\""), nullptr });
            v.push_back ({ "Choeur sombre (formants)", eng ("classic", ",\"voice\":\"choir\""), "FORMANT" });
            if (role == "CHORD") { v.push_back ({ "RMC7 : son KEYS", tone ("KEYS"), "TONE" }); v.push_back ({ "RMC7 : son PLUCK", tone ("PLUCK"), "TONE" }); v.push_back ({ "RMC7 : son BELL", tone ("BELL"), "TONE" }); }
            else v.push_back ({ "RMC7 : son PAD", tone ("PAD"), "TONE" });
            v.push_back ({ "RMC7 : son STRINGS", tone ("STRINGS"), "TONE" });
        }
        else
        {
            auto mod = [&] (const char* kind) { return std::string ("{\"") + k + "\":{\"engine\":\"modular\",\"modular\":\"" + kind + "\"},\"budget\":99}"; };
            v.push_back ({ "Synthese d'origine (RANDOMIZER)", eng ("classic"), nullptr });
            if (role == "FX")
            {
                v.push_back ({ "MODULAR : resonateur frappe", "{\"fx\":{\"engine\":\"modular\"},\"budget\":99}", "RESONATOR" });
                v.push_back ({ "RMC7 : son FX", tone ("FX"), "TONE" });
            }
            else
            {
                v.push_back ({ "Choeur sombre (formants)", eng ("choir"), "FORMANT" });
                v.push_back ({ "MODULAR : grains", mod ("grain"), "GRANULAR" });
                v.push_back ({ "MODULAR : cordes soufflees", mod ("souffle"), "RESONATOR" });
                v.push_back ({ "MODULAR : resonance + gel", mod ("gel"), "RESONATOR" });
                v.push_back ({ "MODULAR : table d'onde semi-modulaire", mod ("table"), "SEMI" });
                v.push_back ({ "MODULAR : peignes accordes (Surge)", mod ("peigne"), "COMBULATOR" });
                v.push_back ({ "RMC7 : son PAD", tone ("PAD"), "TONE" });
                v.push_back ({ "RMC7 : son STRINGS", tone ("STRINGS"), "TONE" });
            }
        }
        // Plaits (0.7.0)
        auto pl = [&] (const char* engNum) { return std::string ("{\"") + k + "\":{\"engine\":\"plaits\",\"plaits\":\"" + engNum + "\"}}"; };
        auto plv = [&] (const char* engNum) { return std::string ("{\"perc\":{\"voice\":\"plaits\",\"plaits\":\"") + engNum + "\"}}"; };
        if (role == "KICK") v.push_back ({ "Plaits : grosse caisse", pl ("21"), "PLAITS" });
        else if (role == "SNARE" || role == "CLAP") { v.push_back ({ "Plaits : caisse claire", pl ("22"), "PLAITS" }); v.push_back ({ "Plaits : bruit filtre", pl ("17"), "PLAITS" }); }
        else if (role == "HAT" || role == "CYMBAL") { v.push_back ({ "Plaits : charleston", pl ("23"), "PLAITS" }); v.push_back ({ "Plaits : bruit filtre", pl ("17"), "PLAITS" }); }
        else if (role == "PERC")
        {
            v.push_back ({ "Plaits : modal (resonateur)", plv ("20"), "PLAITS" });
            v.push_back ({ "Plaits : corde inharmonique", plv ("19"), "PLAITS" });
            v.push_back ({ "Plaits : FM 2 op.", plv ("10"), "PLAITS" });
        }
        else if (role == "BASS")
        {
            v.push_back ({ "Plaits : analogique + filtre", pl ("0"), "PLAITS" });
            v.push_back ({ "Plaits : waveshaping", pl ("9"), "PLAITS" });
            v.push_back ({ "Plaits : FM 2 op.", pl ("10"), "PLAITS" });
            v.push_back ({ "Plaits : FM 6 op.", pl ("3"), "PLAITS" });
        }
        else if (role == "LEAD")
        {
            v.push_back ({ "Plaits : analogique + filtre", pl ("0"), "PLAITS" });
            v.push_back ({ "Plaits : distorsion de phase", pl ("1"), "PLAITS" });
            v.push_back ({ "Plaits : FM 6 op.", pl ("3"), "PLAITS" });
            v.push_back ({ "Plaits : table d'onde", pl ("13"), "PLAITS" });
            v.push_back ({ "Plaits : chiptune", pl ("7"), "PLAITS" });
        }
        else if (role == "CHORD" || role == "PAD")
        {
            v.push_back ({ "Plaits : accords", pl ("14"), "PLAITS" });
            v.push_back ({ "Plaits : string machine", pl ("6"), "PLAITS" });
            v.push_back ({ "Plaits : essaim de scies", pl ("16"), "PLAITS" });
        }
        else if (role == "ATMOS" || role == "DRONE")
        {
            v.push_back ({ "Plaits : particules", pl ("18"), "PLAITS" });
            v.push_back ({ "Plaits : essaim de scies", pl ("16"), "PLAITS" });
            v.push_back ({ "Plaits : terrain d'onde", pl ("5"), "PLAITS" });
            v.push_back ({ "Plaits : formants", pl ("11"), "PLAITS" });
        }
        else
        {
            v.push_back ({ "Plaits : voix parlee", pl ("15"), "PLAITS" });
            v.push_back ({ "Plaits : particules", pl ("18"), "PLAITS" });
        }
        return v;
    }

    // Refait le son d'une partie (autre moteur ou autre voix) en gardant son rythme et ses notes,
    // son volume, son verrou, son muet et son solo. Renvoie l'index de la nouvelle partie.
    static int changeSound (Model& m, const Recipe& base, int pi, const std::string& mergeJson)
    {
        if (pi < 0 || pi >= (int) m.parts.size()) return -1;
        const Part old = m.parts[(size_t) pi];
        Recipe R = recipeFor (base, m);
        R.j.merge (Json::parse (mergeJson));
        R.j.merge (Json::parse ("{\"budget\": 99, \"retired\": 1}")); // choisi à la main : pas de limite de moteurs lourds
        // ce qu'on garde
        ModuleState seqState;
        std::array<std::vector<float>, kNumSlots> seqP, seqD;
        int seqK = -1;
        if (old.noteModule >= 0)
        {
            seqState = m.modules[(size_t) old.noteModule];
            for (size_t k = 0; k < old.modules.size(); ++k) if (old.modules[k] == old.noteModule) seqK = (int) k;
            for (int s = 0; s < kNumSlots; ++s)
                if (seqK >= 0 && seqK < (int) old.slots[(size_t) s].p.size()) { seqP[(size_t) s] = old.slots[(size_t) s].p[(size_t) seqK]; seqD[(size_t) s] = old.slots[(size_t) s].data[(size_t) seqK]; }
        }
        const float level = old.outModule >= 0 ? m.getParam (old.outModule, "LEVEL") : 0.0f;

        m.removePart (pi);
        const int npi = buildPart (m, R, old.role, old.seed);
        finishPart (m, R, npi);
        auto& pt = m.parts[(size_t) npi];
        pt.locked = old.locked; pt.mute = old.mute; pt.glide = old.glide; pt.solo = old.solo;
        pt.midiIn = old.midiIn;
        // même rythme et mêmes notes si le séquenceur est du même type
        // (atmos et drone : une simple note tenue, qu'on laisse au nouveau son, qui peut la relancer à chaque mesure)
        const bool held = old.role == "ATMOS" || old.role == "DRONE";
        if (! held && pt.noteModule >= 0 && seqK >= 0 && m.modules[(size_t) pt.noteModule].type == seqState.type)
        {
            pt.notesFixed = old.notesFixed;
            auto& ns = m.modules[(size_t) pt.noteModule];
            ns.p = seqState.p; ns.data = seqState.data; ns.range = seqState.range;
            for (size_t k = 0; k < pt.modules.size(); ++k)
                if (pt.modules[k] == pt.noteModule)
                    for (int s = 0; s < kNumSlots; ++s)
                        if (k < pt.slots[(size_t) s].p.size() && ! seqP[(size_t) s].empty())
                        { pt.slots[(size_t) s].p[k] = seqP[(size_t) s]; pt.slots[(size_t) s].data[k] = seqD[(size_t) s]; }
        }
        setLevel (m, npi, level);
        m.movePart (npi, pi);
        return pi;
    }

    // Nouvelles notes, même son (0.8.0) : tire un nouveau motif du même genre de séquenceur et le met
    // à la place de l'ancien, dans les 8 variantes ; le son ne bouge pas. false si impossible.
    static bool rerollNotes (Model& m, const Recipe& base0, int pi, uint32_t seed)
    {
        const Recipe base = recipeFor (base0, m);
        if (pi < 0 || pi >= (int) m.parts.size()) return false;
        const int nm = m.parts[(size_t) pi].noteModule;
        if (nm < 0 || nm >= (int) m.modules.size()) return false;
        const std::string seqType = m.modules[(size_t) nm].type;
        const std::string role = m.parts[(size_t) pi].role;
        int kOld = -1;
        for (size_t k = 0; k < m.parts[(size_t) pi].modules.size(); ++k) if (m.parts[(size_t) pi].modules[k] == nm) kOld = (int) k;
        auto& current = m.parts[(size_t) pi];
        if (current.straightKick && seqType == "TRIGSEQ")
        {
            auto& seq = m.modules[(size_t) nm];
            seq.data = trigPattern (16, { 0, 4, 8, 12 });
            for (const char* param : { "DIV", "SHIFT", "SWING", "ALIVE" })
                m.setRange (nm, param, 0, 0, 0);
            m.setRange (nm, "CHANCE", 1, 1, 1);
            for (auto& slot : current.slots)
                if (kOld >= 0 && (size_t) kOld < slot.p.size() && (size_t) kOld < slot.data.size())
                {
                    slot.p[(size_t) kOld] = seq.p;
                    slot.data[(size_t) kOld] = seq.data;
                }
            return true;
        }
        Recipe R = base;
        R.j.merge (Json::parse ("{\"retired\": 1, \"budget\": 99}"));
        Rng r (seed);
        for (int attempt = 0; attempt < 16; ++attempt)
        {
            Model tmp = m;
            if (roleIndex (role) >= 0 && roleIndex (role) <= 3) tmp.beat.clear();   // une batterie : un autre beat de la famille
            const int npi = buildPart (tmp, R, role, r.next());
            finishPart (tmp, R, npi, true);
            const auto& np = tmp.parts[(size_t) npi];
            if (np.noteModule < 0 || tmp.modules[(size_t) np.noteModule].type != seqType) continue;
            const auto& src = tmp.modules[(size_t) np.noteModule];
            auto& dst = m.modules[(size_t) nm];
            dst.p = src.p; dst.data = src.data; dst.range = src.range;
            int kNew = -1;
            for (size_t k = 0; k < np.modules.size(); ++k) if (np.modules[k] == np.noteModule) kNew = (int) k;
            auto& pt = m.parts[(size_t) pi];
            for (int s = 0; s < kNumSlots; ++s)
            {
                auto& so = pt.slots[(size_t) s];
                const auto& sn = np.slots[(size_t) s];
                if (kOld < 0 || kOld >= (int) so.p.size()) continue;
                if (kNew >= 0 && kNew < (int) sn.p.size()) { so.p[(size_t) kOld] = sn.p[(size_t) kNew]; so.data[(size_t) kOld] = sn.data[(size_t) kNew]; }
                else { so.p[(size_t) kOld] = src.p; so.data[(size_t) kOld] = src.data; }
            }
            return true;
        }
        return false;
    }

    // Les effets qu'on peut insérer avant la sortie d'une partie
    static bool chainIsStereo (const Model& m, int pi)
    {
        const int out = m.parts[(size_t) pi].outModule;
        if (out < 0) return true;
        auto* od = findModule ("OUT");
        for (auto& c : m.cables)
            if (c.dst == out && od && c.dstPort == od->in ("IN")) return false;
        return true;
    }

    static bool isRemovable (const Model& m, int mi)
    {
        if (mi < 0 || mi >= (int) m.modules.size() || m.modules[(size_t) mi].part < 0) return false;
        static const char* const ok[] = { "DIST", "CRUSH", "FOLD", "VCF", "FILTER", "CHORUS", "PHASER", "SHAPER", "MFX", "FXR", "SCATTER", "DELAY", "REVERB",
                                          "GRANULAR", "FREEZE", "COMBULATOR", "FRAGMENT", "STEPLFO", "MACRO", "FOLLOW" };
        const auto& t = m.modules[(size_t) mi].type;
        for (auto* o : ok) if (t == o) return true;
        auto* d = findModule (t);
        // tous les effets stéréo de Surge (catégorie Effets, entrée et sortie L/R)
        return d && d->category == "Effets" && d->in ("L") >= 0 && d->out ("L") >= 0;
    }

    // Insère un effet juste avant la sortie de la partie (ou un envoi delay / réverbe). Renvoie l'index du module, -1 si impossible.
    static int insertEffect (Model& m, int pi, const std::string& type)
    {
        if (pi < 0 || pi >= (int) m.parts.size()) return -1;
        const ModuleDesc* d = findModule (type);
        const int out = m.parts[(size_t) pi].outModule;
        if (! d || out < 0) return -1;
        auto* od = findModule ("OUT");
        const int inIN = od->in ("IN"), inL = od->in ("L"), inR = od->in ("R");
        // le son sec qui arrive sur la sortie (pas les retours de delay / réverbe)
        std::vector<Cable> dry;
        for (auto& c : m.cables)
        {
            if (c.dst != out) continue;
            const auto& st = m.modules[(size_t) c.src].type;
            if (st == "DELAY" || st == "REVERB") continue;
            dry.push_back (c);
        }
        if (dry.empty()) return -1;
        const bool stereoChain = ! chainIsStereo (m, pi) ? false : true;
        const bool send = type == "DELAY" || type == "REVERB";
        const bool fxStereo = d->in ("L") >= 0 && d->in ("R") >= 0;
        if (! send && ! fxStereo && stereoChain) return -1; // effet mono sur un son stéréo : refusé

        ModuleState ms;
        ms.type = type;
        ms.part = pi;
        ms.label = std::string (kRoleNames[(size_t) std::max (0, roleIndex (m.parts[(size_t) pi].role))]) + " · " + d->type + " (ajoute)";
        for (auto& pd : d->params) { ms.p.push_back (pd.def); ms.range.emplace_back (pd.def, pd.def); }
        auto setP = [&] (const char* n, float v) { int k = d->param (n); if (k >= 0) ms.p[(size_t) k] = ms.range[(size_t) k].first = ms.range[(size_t) k].second = v; };
        if (type == "SCATTER") setP ("ON", 1.0f);
        if (type == "SHAPER") setP ("MIX", 0.7f);
        if (type == "DIST") setP ("MIX", 0.7f);
        const int at = m.insertModule (out, ms);
        const int o = out + 1; // la sortie a été décalée
        {
            Rng r (m.parts[(size_t) pi].seed ^ (uint32_t) ((uint32_t) at * 2654435761u));
            styleFx (m, r, at, m.parts[(size_t) pi].role, false);
            if (type == "FRAGMENT") m.setParam (at, "REPEAT", 1.0f); // ajouté à la main : on l'entend tout de suite
            if (type == "SCATTER") m.setParam (at, "ON", 1.0f);
            for (auto& sl : m.parts[(size_t) pi].slots) if (! sl.p.empty()) sl.p.back() = m.modules[(size_t) at].p;
        }
        for (auto& c : dry) { c.dst = (c.dst >= at ? c.dst + 1 : c.dst); if (c.src >= at) c.src += 1; }

        if (send)
        {
            for (auto& c : dry) m.cables.push_back ({ c.src, c.srcPort, at, d->in ("IN"), 0.35f });
            m.connect (at, "L", o, "L");
            m.connect (at, "R", o, "R");
            return at;
        }
        // on débranche le son sec de la sortie et on le fait passer par l'effet
        std::vector<Cable> kept;
        for (auto& c : m.cables)
        {
            bool isDry = false;
            for (auto& dc : dry) isDry |= (c.src == dc.src && c.srcPort == dc.srcPort && c.dst == o && c.dstPort == dc.dstPort);
            if (! isDry) kept.push_back (c);
        }
        m.cables = std::move (kept);
        for (auto& c : dry)
        {
            if (fxStereo)
            {
                if (c.dstPort == inIN) { m.cables.push_back ({ c.src, c.srcPort, at, d->in ("L"), c.amt }); m.cables.push_back ({ c.src, c.srcPort, at, d->in ("R"), c.amt }); }
                else if (c.dstPort == inL) m.cables.push_back ({ c.src, c.srcPort, at, d->in ("L"), c.amt });
                else if (c.dstPort == inR) m.cables.push_back ({ c.src, c.srcPort, at, d->in ("R"), c.amt });
            }
            else m.cables.push_back ({ c.src, c.srcPort, at, d->in ("IN"), c.amt });
        }
        if (fxStereo) { m.connect (at, "L", o, "L"); m.connect (at, "R", o, "R"); }
        else m.connect (at, d->outs[0], o, "IN");
        return at;
    }

    // ---------------------------------------------------------------- Variation
    // Modifie la variante en cours de chaque partie non verrouillée
    static void variation (Model& m, const Recipe& R0, float amount, uint32_t seed, const std::vector<int>& currentSlots)
    {
        const Recipe R = recipeFor (R0, m);
        Rng r (seed);
        for (size_t pi = 0; pi < m.parts.size(); ++pi)
        {
            if (m.parts[pi].locked || m.parts[pi].straightKick) continue;
            int slot = pi < currentSlots.size() ? currentSlots[pi] : 0;
            m.applySlot ((int) pi, slot);
            mutatePart (m, R, (int) pi, amount, r, false);
            m.captureSlot ((int) pi, slot);
            m.applySlot ((int) pi, 0);
            for (auto& rt : m.parts[pi].routes)
            {
                float& d = rt.depth[(size_t) std::max (0, std::min (kNumSlots - 1, slot))];
                if (std::abs (d) < 1e-4f) { if (r.chance (amount * 0.3f)) d = r.range (-0.35f, 0.35f); }
                else if (r.chance (amount * 0.2f)) d = 0.0f;
                else if (r.chance (amount * 0.6f)) d = clampf (d * r.range (0.5f, 1.8f), -1.0f, 1.0f);
            }
        }
    }

    // Arrange (1.0.0) : « Varier » un bloc. La variante src est recopiée dans dst puis modifiée (rythme, réglages, modulations).
    static void varySlot (Model& m, const Recipe& R, int pi, int src, int dst, float amount, uint32_t seed)
    {
        if (pi < 0 || pi >= (int) m.parts.size()) return;
        Rng r (seed);
        src = std::max (0, std::min (kNumSlots - 1, src));
        dst = std::max (0, std::min (kNumSlots - 1, dst));
        m.applySlot (pi, src);
        const bool straight = m.parts[(size_t) pi].straightKick;
        if (! straight) mutatePart (m, R, pi, amount, r, false);
        m.captureSlot (pi, dst);
        m.applySlot (pi, 0);
        for (auto& rt : m.parts[(size_t) pi].routes)
        {
            float d = rt.depth[(size_t) src];
            if (straight) { rt.depth[(size_t) dst] = d; continue; }
            if (std::abs (d) < 1e-4f) { if (r.chance (amount * 0.3f)) d = r.range (-0.35f, 0.35f); }
            else if (r.chance (amount * 0.6f)) d = clampf (d * r.range (0.5f, 1.8f), -1.0f, 1.0f);
            rt.depth[(size_t) dst] = d;
        }
    }

    // Pistes liées (1.2.0) : la cible laisse la place à la source
    static void avoidTrack (Model& m, int target, int source) { avoidSteps (m, target, source); }
    static void varyBeatPublic (std::vector<float>& d, const std::string& role, Rng& r, float amount) { varyBeat (d, role, r, amount); }   // tests

    // Retire tous les réglages (pas les câbles) de la variante en cours
    static void randomKnobs (Model& m, uint32_t seed, const std::vector<int>& currentSlots)
    {
        Rng r (seed);
        for (size_t pi = 0; pi < m.parts.size(); ++pi)
        {
            if (m.parts[pi].locked || m.parts[pi].straightKick) continue;
            int slot = pi < currentSlots.size() ? currentSlots[pi] : 0;
            m.applySlot ((int) pi, slot);
            for (int mi : m.parts[pi].modules) redrawKnobs (m, mi, r, 1.0f);
            m.captureSlot ((int) pi, slot);
            m.applySlot ((int) pi, 0);
        }
    }

    // Ajoute une source de modulation à une partie (bouton « + Modulation »)
    static int addModSourcePublic (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type)
    {
        if (pi < 0 || pi >= (int) m.parts.size()) return -1;
        const int mi = addModSource (m, R, r, pi, type);
        if (mi < 0) return -1;
        // la nouvelle source a les mêmes réglages dans toutes les variantes
        auto& pt = m.parts[(size_t) pi];
        for (auto& sl : pt.slots)
            if (! sl.p.empty()) { sl.p.push_back (m.modules[(size_t) mi].p); sl.data.push_back (m.modules[(size_t) mi].data); }
        return mi;
    }

    // Refait les variantes B à H d'une partie à partir de A
    static void makeSlots (Model& m, const Recipe& R, int pi, uint32_t seed)
    {
        Rng r (seed);
        m.applySlot (pi, 0);
        m.captureSlot (pi, 0);
        if (m.parts[(size_t) pi].straightKick)
        {
            for (int s = 1; s < kNumSlots; ++s) m.captureSlot (pi, s);
            return;
        }
        static const float amounts[kNumSlots] = { 0.0f, 0.2f, 0.25f, 0.45f, 0.5f, 0.8f, 0.9f, 0.0f };
        for (int s = 1; s < kNumSlots; ++s)
        {
            m.applySlot (pi, 0);
            if (s == kNumSlots - 1) thinPart (m, pi, r);
            else mutatePart (m, R, pi, amounts[s], r, true);
            // SCATTER : coupé en A, B, C et H ; souvent allumé dans les variantes fortes
            for (int mi : m.parts[(size_t) pi].modules)
            {
                const auto& t = m.modules[(size_t) mi].type;
                if (t == "SCATTER")
                    m.setParam (mi, "ON", (s >= 3 && s <= 6 && r.chance (s >= 5 ? 0.7f : 0.35f)) ? 1.0f : 0.0f);
                else if (t == "FRAGMENT")
                    m.setParam (mi, "REPEAT", (s >= 2 && s <= 6 && r.chance (s >= 4 ? 0.65f : 0.35f)) ? 1.0f : 0.0f);
                else if (t == "FREEZE")
                    m.setParam (mi, "HOLD", (s >= 3 && s <= 6 && r.chance (0.45f)) ? 1.0f : 0.0f);
            }
            m.captureSlot (pi, s);
        }
        m.applySlot (pi, 0);
        const auto& part = m.parts[(size_t) pi];
        if (std::none_of (part.modules.begin(), part.modules.end(), [&] (int mi)
            { return m.modules[(size_t) mi].type == "ACID"; }))
            slotDepths (m.parts[(size_t) pi], r);
    }

    // Recette d'un morceau déjà tiré (0.2.0) : la variante et l'ouverture du morceau, socle protégé
    static Recipe recipeFor (const Recipe& base, const Model& m)
    {
        Recipe R = base;
        forModel (R, base, m);
        return R;
    }

    // Le socle d'une recette (0.2.0) : ce qui ne se tire jamais autrement (ta béchamel).
    // Par défaut : tempo, gamme, mix ; plus le kick pour la techno.
    static std::vector<std::string> socleOf (const Recipe& R)
    {
        std::vector<std::string> s;
        auto& js = R.j.get ("socle");
        if (js.isArray())
        {
            for (size_t i = 0; i < js.size(); ++i) if (js[i].isString()) s.push_back (js[i].str());
            return s;
        }
        s = { "tempo", "key", "mix" };
        if (R.family() == "TECHNO" || R.id() == "INDUS_TECHNO") s.push_back ("kick");
        return s;
    }

    static bool inSocle (const Recipe& R, const std::string& what)
    {
        for (auto& k : socleOf (R)) if (k == what) return true;
        return false;
    }

    // Les variantes de la recette (0.2.0) : "variantes": [{ "nom": "...", "poids": 1, "merge": {...} }]
    static std::string varName (const Json& v, size_t i) { return v.get ("nom").str ("variante " + std::to_string (i + 1)); }

private:
    // ================================================================ global
    static void keepSocle (Recipe& out, const Recipe& base)
    {
        for (auto& k : socleOf (base)) out.j.set (k, base.j.get (k));
    }

    static void applyVariante (Recipe& R, const Recipe& base, const std::string& name)
    {
        if (name.empty()) return;
        auto& vs = base.j.get ("variantes");
        for (size_t i = 0; i < vs.size(); ++i)
            if (varName (vs[i], i) == name) { R.j.merge (vs[i].get ("merge")); break; }
        keepSocle (R, base);
    }

    static void setOpenness (Recipe& R, const Recipe& base, const std::string& variante, float f)
    {
        Json s = Json::array();
        for (auto& k : socleOf (base)) s.push (Json (k));
        R.j.set ("_socle", s);
        R.j.set ("_ouverture", (double) f);
        R.j.set ("_variante", variante);
    }

    static void forModel (Recipe& R, const Recipe& base, const Model& m)
    {
        if (m.styleId != base.id()) { setOpenness (R, base, {}, 0.0f); return; }
        applyVariante (R, base, m.variante);
        setOpenness (R, base, m.variante, m.ouverture);
    }

    // Tire la recette d'un nouveau morceau : variante (une seule, pour tout le morceau) et ouverture.
    // Ces tirages ont leur propre suite (rv) : une recette sans variante ni ouverture tire comme avant.
    static Recipe drawRecipe (const Recipe& base, Rng& r, Rng& rv, std::string& variante, float& ouverture)
    {
        Recipe R = withAlternates (base, r);
        variante.clear();
        auto& vs = base.j.get ("variantes");
        if (vs.size() > 0)
        {
            const std::string sid = base.id();
            std::vector<std::pair<std::string, double>> w;
            w.emplace_back (std::string(), std::max (0.0f, base.num ("variante_base", 1.0f)) * std::pow (0.5, badCount (sid + "|")));
            for (size_t i = 0; i < vs.size(); ++i)
            {
                const auto name = varName (vs[i], i);
                w.emplace_back (name, std::max (0.0, vs[i].get ("poids").num (1.0)) * std::pow (0.5, badCount (sid + "|" + name)));
            }
            double tot = 0;
            for (auto& e : w) tot += e.second;
            if (tot > 0)
            {
                double x = rv.uni() * tot;
                for (auto& e : w) { x -= e.second; if (x <= 0) { variante = e.first; break; } }
            }
        }
        applyVariante (R, base, variante);
        ouverture = 0.0f;
        auto& oj = base.j.get ("ouverture");
        if (oj.isArray() && oj.size() >= 2) ouverture = rv.range ((float) oj[0].num(), (float) oj[1].num());
        else if (oj.isNumber()) ouverture = (float) oj.num();
        ouverture = std::max (0.0f, std::min (1.0f, ouverture));
        setOpenness (R, base, variante, ouverture);
        return R;
    }

    // Les surprises comptées (0.2.0) : de 0 à "surprises.max" par morceau (2 par défaut), sur des pistes
    // tirées au hasard. Jamais sur le socle (le kick techno) ni sur une piste gardée.
    static std::vector<bool> surpriseMask (const Recipe& R, const std::vector<std::string>& roles, const Model& m, Rng& rv)
    {
        std::vector<bool> mask (roles.size(), false);
        const int mx = std::max (0, (int) R.num ("surprises.max", 2.0f));
        const float ch = std::min (1.0f, R.num ("surprises.chance", 0.6f) + R.openness() * 0.3f);
        int n = 0;
        for (int i = 0; i < mx; ++i) if (rv.chance (ch)) ++n;
        std::vector<int> ok;
        for (size_t i = 0; i < roles.size(); ++i)
        {
            if (roles[i] == "KICK" && inSocle (R, "kick")) continue;
            bool locked = false;
            for (auto& pt : m.parts) locked |= kept (pt) && pt.role == roles[i];
            if (! locked) ok.push_back ((int) i);
        }
        while (n-- > 0 && ! ok.empty())
        {
            const int k = rv.below ((int) ok.size());
            mask[(size_t) ok[(size_t) k]] = true;
            ok.erase (ok.begin() + k);
        }
        return mask;
    }

    // Une piste refaite ou ajoutée à la main : une surprise possible, tant que le morceau n'a pas atteint le maximum
    static bool trackSurprise (const Recipe& R, const Model& m, const std::string& role, uint32_t seed)
    {
        if (role == "KICK" && inSocle (R, "kick")) return false;
        int used = 0;
        for (auto& pt : m.parts) used += pt.surprise.empty() ? 0 : 1;
        if (used >= (int) R.num ("surprises.max", 2.0f)) return false;
        Rng r (seed ^ 0x3c6ef372u);
        return r.chance (R.num ("surprises.chance", 0.6f) * 0.5f);
    }

    static Recipe withAlternates (const Recipe& base, Rng& r)
    {
        Recipe R = base;
        auto& alts = base.j.get ("alternates");
        for (size_t i = 0; i < alts.size(); ++i)
            if (r.chance ((float) alts[i].get ("p").num (0.0))) R.j.merge (alts[i].get ("merge"));
        return R;
    }

    static void setupGlobals (Model& m, const Recipe& R, Rng& r)
    {
        m = Model();
        // tempo : zones pondérées [[min, max, poids], ...]
        m.tempo = pickTempo (R, r);
        m.root = R.pickInt (r, "key.roots", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }) % 12;
        m.scale = Scale::indexByName (R.pick (r, "key.scales", { { "minor", 3 }, { "phrygian", 1 }, { "dorian", 2 } }));
        auto gl = R.range (r, "master.glue", 0.3f, 0.5f);
        m.glue = gl.v;
        // bus A : réverbe, bus B : delay synchronisé (réglés par la recette)
        {
            const float size = R.range (r, "reverb.size", 0.45f, 0.85f).v;
            if (m.buses[0].type == "REVERB2")
            {
                m.setBusParam (0, "Room Size", size * 2.0f - 1.0f);
                m.setBusParam (0, "Decay Time", r.range (0.3f, 1.2f) + size * 1.5f);
                m.setBusParam (0, "HF Damping", r.range (0.2f, 0.6f));
                m.setBusParam (0, "MIX", 1.0f);
            }
            else { m.setBusParam (0, "SIZE", size); m.setBusParam (0, "DAMP", r.range (0.3f, 0.7f)); m.setBusParam (0, "WIDTH", r.range (0.7f, 1.0f)); }
            const std::string bd = has ("DUBDELAY") ? R.pick (r, "bus.delay", { { "DELAY", 3 }, { "DUBDELAY", R.trait ("dub") ? 6.0 : 1.0 } }) : std::string ("DELAY");
            if (bd == "DUBDELAY")
            {
                // bus B en delay dub : bande, filtres et saturation dans la boucle
                const ModuleDesc* dd = findModule ("DUBDELAY");
                ModuleState bs;
                bs.type = "DUBDELAY";
                bs.label = "Bus B";
                for (auto& pd : dd->params) { bs.p.push_back (pd.def); bs.range.emplace_back (pd.def, pd.def); }
                m.buses[1] = bs;
                m.setBusParam (1, "TIME", (float) R.pickInt (r, "delay.times", { 3, 3, 4, 2, 6 }));
                m.setBusParam (1, "FDBK", R.range (r, "delay.feedback", 0.5f, 0.85f).v);
                m.setBusParam (1, "TONE", r.range (1500, 3500));
                m.setBusParam (1, "LOWCUT", r.range (150, 400));
                m.setBusParam (1, "WOW", r.range (0.2f, 0.55f));
                m.setBusParam (1, "DRIVE", r.range (0.2f, 0.5f));
                m.setBusParam (1, "SPREAD", r.range (0.4f, 0.9f));
                m.setBusParam (1, "MIX", 1.0f);
            }
            else
            {
                m.setBusParam (1, "TIME", (float) R.pickInt (r, "delay.times", { 2, 2, 3, 4, 6 }));
                m.setBusParam (1, "FDBK", R.range (r, "delay.feedback", 0.25f, 0.6f).v);
                m.setBusParam (1, "TONE", r.range (1500, 6000));
                m.setBusParam (1, "PINGPONG", r.chance (0.6f) ? 1.0f : 0.0f);
            }
            m.busDb[0] = R.num ("mix.busA", -3.0f);
            m.busDb[1] = R.num ("mix.busB", -6.0f);
        }
        m.clockModule = m.addModule ("CLOCK", -1, "Horloge");

        if (R.trait ("harmonic") || R.chance (r, "harmony.p", 0.5f))
        {
            int h = m.addModule ("HARMONY", -1, "Harmonie");
            m.harmonyModule = h;
            static const std::vector<std::vector<int>> defs { { 0, 5, 3, 4 }, { 0, 6, 5, 6 }, { 0, 3, 0, 4 }, { 0, 2, 5, 4 }, { 0, 5, 2, 6 }, { 0, 0, 3, 3 }, { 0, 6, 0, 6 } };
            std::vector<std::vector<int>> progs;
            auto& pj = R.at ("harmony.progressions");
            for (size_t i = 0; i < pj.size(); ++i)
            {
                std::vector<int> p;
                for (size_t k = 0; k < pj[i].size() && k < 8; ++k) p.push_back ((int) pj[i][k].num());
                if (! p.empty()) progs.push_back (p);
            }
            if (progs.empty()) progs = defs;
            auto& prog = progs[(size_t) r.below ((int) progs.size())];
            auto& d = m.modules[(size_t) h].data;
            d.push_back ((float) prog.size());
            d.push_back ((float) R.pickInt (r, "harmony.bars", { 2, 4 }));
            for (int x : prog) d.push_back ((float) x);
            m.setParam (h, "TYPE", (float) R.pickInt (r, "harmony.types", { 0, 0, 1, 2 }));
        }
    }

    static std::vector<std::string> partList (const Recipe& R, Rng& r)
    {
        std::vector<std::string> roles;
        auto& parts = R.at ("parts");
        if (! parts.isArray() || parts.size() == 0)
        {
            static const std::vector<std::pair<const char*, float>> defs { { "KICK", 1 }, { "HAT", 0.9f }, { "CLAP", 0.6f }, { "PERC", 0.6f }, { "BASS", 0.9f }, { "LEAD", 0.4f }, { "ATMOS", 0.3f } };
            for (auto& d : defs) if (r.chance (d.second)) roles.push_back (d.first);
        }
        else
        {
            for (size_t i = 0; i < parts.size(); ++i)
            {
                auto& e = parts[i];
                if (e.isArray() && e.size() >= 1)
                {
                    std::string role = e[0].str();
                    if (roleIndex (role) >= 0 && r.chance ((float) e[1].num (1.0))) roles.push_back (role);
                }
                else if (e.isObject() && e.has ("either"))
                {
                    if (! r.chance ((float) e.get ("p").num (1.0))) continue;
                    auto& two = e.get ("either");
                    std::string role = r.chance ((float) e.get ("first").num (0.5)) ? two[0].str() : two[1].str();
                    if (roleIndex (role) >= 0) roles.push_back (role);
                }
            }
        }
        // ordre de construction : le kick d'abord (il pilote le sidechain)
        std::stable_sort (roles.begin(), roles.end(), [] (const std::string& a, const std::string& b) { return roleIndex (a) < roleIndex (b); });
        if (roles.empty()) roles.push_back ("KICK");
        return roles;
    }

    // ================================================================ outils motifs
    static std::vector<float> trigPattern (int len, const std::vector<int>& hits, float vel = 1.0f)
    {
        std::vector<float> d (65, 0.0f);
        d[0] = (float) len;
        for (int h : hits) if (h >= 0 && h < len) d[(size_t) h + 1] = vel;
        return d;
    }

public:
    // Motif de départ d'un module posé à la main dans le Rack (0.9.0) : on l'entend tout de suite
    static std::vector<float> defaultData (const std::string& type)
    {
        if (type == "TRIGSEQ") return trigPattern (16, { 0, 4, 8, 12 });
        if (type == "STEPSEQ")
        {
            auto d = emptySteps (16);
            static const int semi[8] = { 0, 0, 7, 0, 12, 0, 3, 0 };
            for (int i = 0; i < 16; i += 2) setStep (d, i, semi[i / 2], i % 8 == 0);
            return d;
        }
        if (type == "RANDOM")
        {
            std::vector<float> d (33, 0.0f);
            d[0] = 16;
            static const int deg[16] = { 0, 2, 4, 0, 5, 4, 2, 0, 0, 3, 4, 6, 4, 2, 1, 0 };
            for (int i = 0; i < 16; ++i) { d[(size_t) (1 + i * 2)] = (float) deg[i]; d[(size_t) (2 + i * 2)] = i % 3 == 1 ? 0.0f : 1.0f; }
            return d;
        }
        if (type == "STEPLFO")
        {
            std::vector<float> d { 1.0f, -0.5f, 0.25f, -1.0f, 0.75f, 0.0f, -0.25f, 0.5f, 1.0f, -0.75f, 0.5f, 0.0f, -0.5f, 0.25f, 0.75f, -1.0f };
            return d;
        }
        return {};
    }

private:
    static std::vector<float> emptySteps (int len)
    {
        std::vector<float> d (1 + 64 * 4, 0.0f);
        d[0] = (float) len;
        return d;
    }

    static void setStep (std::vector<float>& d, int idx, int semi, bool acc = false, bool slide = false)
    {
        if (idx < 0 || idx >= 64) return;
        size_t k = 1 + (size_t) idx * 4;
        d[k] = 1.0f; d[k + 1] = (float) semi; d[k + 2] = acc ? 1.0f : 0.0f; d[k + 3] = slide ? 1.0f : 0.0f;
    }

    static int semiOf (const Model& m, int degree) { return Scale::byIndex (m.scale).degreeToSemi (degree); }

    // ================================================================ parties
    static int newPart (Model& m, const std::string& role, uint32_t seed, const std::string& desc)
    {
        Part pt;
        pt.role = role;
        pt.seed = seed;
        pt.desc = desc;
        m.parts.push_back (pt);
        return (int) m.parts.size() - 1;
    }

    static std::string label (const std::string& role, const std::string& what)
    {
        int ri = roleIndex (role);
        return std::string (ri >= 0 ? kRoleNames[(size_t) ri] : role.c_str()) + " · " + what;
    }

    // Règle un module depuis une clé de recette ("kick.params.DECAY" → [a,b])
    static void knob (Model& m, const Recipe& R, Rng& r, int mod, const std::string& key, const std::string& param, float lo, float hi)
    {
        auto rg = R.range (r, key, lo, hi);
        m.setRange (mod, param, rg.lo, rg.hi, rg.v);
    }

    // Les banques expérimentales ont leur propre tirage. Ajouter une carte ne change pas
    // les poids relatifs des fragments historiques, ni la suite aléatoire du générateur.
    static const Json* extraCard (const Recipe& R, const std::string& role, const char* bankType,
                                  uint32_t seed, float defaultChance)
    {
        Rng draw (seed);
        if (! draw.chance (R.num (std::string ("extras.") + bankType, defaultChance))) return nullptr;
        std::vector<const Json*> compatible;
        const auto family = upper (R.family());
        for (const auto& fragment : fragmentStore())
        {
            const auto& bank = fragment.j;
            if (bank.get ("bank").str() != bankType || bank.get ("role").str() != role) continue;
            const auto& cards = bank.get ("cards");
            for (size_t i = 0; i < cards.size(); ++i)
            {
                const auto& families = cards[i].get ("families");
                for (size_t f = 0; f < families.size(); ++f)
                    if (families[f].str() == family) { compatible.push_back (&cards[i]); break; }
            }
        }
        if (compatible.empty()) return nullptr;
        return compatible[(size_t) draw.below ((int) compatible.size())];
    }

    // Carte de jeu X (surprise "jeu") : si elle ne peut pas jouer sur cette piste, la surprise est rendue
    static void applyPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly)
    {
        auto& part = m.parts[(size_t) pi];
        if (part.surprise != "jeu") return;
        if (tryPlayCard (m, R, pi, notesOnly)) return;
        part.surprise.clear();
        const auto at = part.desc.find (" · [Jeu X]");
        if (at != std::string::npos) part.desc.erase (at, std::string (" · [Jeu X]").size());
    }

    static bool tryPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly)
    {
        const auto& part = m.parts[(size_t) pi];
        if (part.noteModule < 0 || (! notesOnly && R.num ("retired", 0.0f) > 0.5f)) return false;
        auto& seq = m.modules[(size_t) part.noteModule];
        const bool drums = seq.type == "TRIGSEQ";
        if (! drums && seq.type != "STEPSEQ") return false;

        // Un beat écrit garde ses trois lignes liées. Le reroll peut en détacher la piste choisie.
        if (drums && ! notesOnly && findBeat (m.beat)
            && (part.role == "KICK" || part.role == "SNARE" || part.role == "CLAP" || part.role == "HAT")) return false;

        if (part.surprise != "jeu") return false; // une carte de jeu n'arrive que comme surprise comptée (0.2.0)
        const auto* card = extraCard (R, part.role, "play", part.seed ^ 0x7d21062bu, 1.0f);
        if (! card || card->get ("type").str() != seq.type) return false;
        const auto& steps = card->get ("steps");
        const int div = (int) card->get ("div").num (-1);
        if (steps.size() == 0 || steps.size() > 64 || (div != 0 && div != 3)) return false;

        auto data = drums ? trigPattern ((int) steps.size(), {}) : emptySteps ((int) steps.size());
        bool hasAttack = false;
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const auto& step = steps[i];
            if (drums)
            {
                const double velocity = step.num (-1);
                if (velocity < 0 || velocity > 1) return false;
                data[i + 1] = (float) velocity;
                hasAttack |= velocity > 0.01;
            }
            else if (! step.isNull())
            {
                if (! step.isArray() || step.size() != 3) return false;
                const int semi = (int) step[0].num (100);
                const int length = (int) step[1].num();
                const int accent = (int) step[2].num (-1);
                if (semi < -24 || semi > 24 || length < 1 || i + (size_t) length > steps.size()
                    || accent < 0 || accent > 1 || data[1 + i * 4] != 0.0f) return false;
                setStep (data, (int) i, semi, accent != 0);
                for (int held = 1; held < length; ++held) data[1 + (i + (size_t) held) * 4] = 2.0f;
                hasAttack = true;
            }
        }
        if (! hasAttack) return false;
        seq.data = std::move (data);
        m.setRange (part.noteModule, "DIV", (float) div, (float) div, (float) div);
        m.setRange (part.noteModule, "SWING", 0, 0, 0);
        return true;
    }

    static bool isStraightKick (const Recipe& R, const std::string& role)
    {
        return role == "KICK" && (R.family() == "TECHNO" || R.id() == "INDUS_TECHNO");
    }

    // La surprise d'une partie (0.2.0) : seulement si le morceau lui en a donné une (surprises comptées).
    // Trois sortes : un fragment de recette, une carte son X, une carte de jeu X (appliquée après la construction).
    // Les mélanges signalés par « Mauvais tirage » sortent moins souvent.
    static Recipe withFragment (const Recipe& R, const std::string& role, uint32_t seed, std::string& name, bool surprise, std::string& kind)
    {
        name.clear();
        kind.clear();
        auto& store = fragmentStore();
        if (! surprise || isStraightKick (R, role) || store.empty() || R.num ("retired", 0.0f) > 0.5f) return R; // choix à la main : pas de fragment
        Rng r (seed ^ 0x9e3779b9u);
        const std::string pre = R.id() + "|" + R.j.get ("_variante").str() + "|";
        const double wFrag = std::max (0.0f, R.num ("surprises.fragment", 2.0f));
        const double wSon = std::max (0.0f, R.num ("surprises.son", R.num ("extras.sound", 1.0f))) * std::pow (0.6, badCount (pre + "son"));
        const double wJeu = std::max (0.0f, R.num ("surprises.jeu", R.num ("extras.play", 1.0f))) * std::pow (0.6, badCount (pre + "jeu"));
        const double tot = wFrag + wSon + wJeu;
        double x = r.uni() * (tot > 0 ? tot : 1.0);
        int sort = 0; // 0 fragment, 1 son, 2 jeu
        if (tot > 0) { if (x < wSon) sort = 1; else if (x < wSon + wJeu) sort = 2; }
        if (sort == 1)
            if (const auto* card = extraCard (R, role, "sound", seed ^ 0xa904aa5du, 1.0f))
            {
                Recipe out = R;
                out.j.merge (card->get ("recipe"));
                out.j.merge (Json::parse ("{\"plaits\":{\"share\":{\"" + role + "\":0}}}"));
                name = "Son X";
                kind = "son";
                return out;
            }
        if (sort == 2 && (role == "KICK" || role == "SNARE" || role == "CLAP" || role == "HAT" || role == "PERC" || role == "BASS" || role == "LEAD"))
        {
            name = "Jeu X";
            kind = "jeu";
            return R;
        }
        const std::string fam = upper (R.j.get ("family").str());
        std::vector<const Recipe*> cand;
        std::vector<double> wts;
        for (auto& f : store)
        {
            auto& j = f.j;
            if (j.get ("bank").isString()) continue;
            bool ok = false;
            auto& roles = j.get ("roles");
            for (size_t i = 0; i < roles.size(); ++i) ok |= upper (roles[i].str()) == role;
            if (! ok) continue;
            auto& fams = j.get ("families");
            if (fams.size() > 0)
            {
                bool f2 = false;
                for (size_t i = 0; i < fams.size(); ++i) f2 |= upper (fams[i].str()) == fam;
                if (! f2) continue;
            }
            bool skip = false;
            auto& need = j.get ("traits");
            for (size_t i = 0; i < need.size(); ++i) skip |= ! R.trait (need[i].str());
            auto& avoid = j.get ("avoid");
            for (size_t i = 0; i < avoid.size(); ++i) skip |= R.trait (avoid[i].str());
            if (skip) continue;
            double w = j.get ("weight").isNumber() ? j.get ("weight").num() : 1.0;
            w *= R.num ("fragments.weights." + j.get ("fragment").str(), 1.0f);
            w *= std::pow (0.4, badCount (pre + "fragment:" + j.get ("fragment").str()));
            if (w <= 0) continue;
            cand.push_back (&f);
            wts.push_back (w);
        }
        if (cand.empty()) return R;
        double tw = 0;
        for (double w : wts) tw += w;
        double y = r.uni() * tw;
        size_t k = 0;
        for (; k + 1 < cand.size(); ++k) { y -= wts[k]; if (y <= 0) break; }
        Recipe out = R;
        out.j.merge (cand[k]->j.get ("recipe"));
        keepSocle (out, R);
        name = cand[k]->j.get ("name").str (cand[k]->j.get ("fragment").str());
        kind = "fragment:" + cand[k]->j.get ("fragment").str();
        return out;
    }

    static int buildPart (Model& m, const Recipe& R0, const std::string& role, uint32_t seed, bool surprise = false)
    {
        std::string fragName, kind;
        const Recipe R = withFragment (R0, role, seed, fragName, surprise, kind);
        Rng r (seed);
        int pi = -1, dry = -1;
        if (role == "KICK") dry = buildKick (m, R, r, pi, seed);
        else if (role == "SNARE" || role == "CLAP") dry = buildSnareClap (m, R, r, pi, seed, role);
        else if (role == "HAT" || role == "CYMBAL") dry = buildHat (m, R, r, pi, seed, role);
        else if (role == "PERC") dry = buildPerc (m, R, r, pi, seed);
        else if (role == "BASS") dry = buildBass (m, R, r, pi, seed);
        else if (role == "LEAD") dry = buildLead (m, R, r, pi, seed);
        else if (role == "CHORD" || role == "PAD") dry = buildChordPad (m, R, r, pi, seed, role);
        else if (role == "ATMOS") dry = buildAtmos (m, R, r, pi, seed);
        else if (role == "DRONE") dry = buildDrone (m, R, r, pi, seed);
        else dry = buildFx (m, R, r, pi, seed);
        auto& part = m.parts[(size_t) pi];
        part.surprise = kind;
        part.stableDrumSound = roleIndex (role) >= 0 && roleIndex (role) <= 5 && isStraightKick (R, "KICK");
        if (part.stableDrumSound)
        {
            // Le générateur choisit le son une fois. Le rack reste éditable à la main.
            const int out = m.addModule ("OUT", pi, label (role, "sortie"));
            part.outModule = out;
            static constexpr float trim[] = { 0, -1, -3, 3, 1, -7 };
            m.setParam (out, "TRIM", trim[roleIndex (role)]);
            m.setParam (out, "LEVEL", R.num ("mix.db." + role, 0.0f));
            if (isStereo (m, dry))
            {
                m.connect (dry, "L", out, "L");
                m.connect (dry, "R", out, "R");
            }
            else m.connect (dry, outName (m, dry), out, "IN");
            return pi;
        }
        finishChain (m, R, r, pi, dry);
        Rng rc (seed ^ 0x5bd1e995u);
        characterize (m, R, rc, pi);
        Rng rm (seed ^ 0x27d4eb2fu);
        addModulations (m, R, rm, pi);
        if (! fragName.empty()) m.parts[(size_t) pi].desc += " · [" + fragName + "]";
        return pi;
    }

    // Réglages de caractère des modules d'origine (0.3.0) : type de filtre MS1, déformation de phase,
    // unison, filtre de la nappe et de la voix acid. Tirés une fois par rack ; Variation ne change pas le type.
    static void characterize (Model& m, const Recipe& R, Rng& r, int pi)
    {
        const bool ind = R.trait ("industrial"), soft = R.trait ("soft");
        const std::string role = m.parts[(size_t) pi].role;
        for (int k = 0; k < (int) m.modules.size(); ++k)
        {
            auto& ms = m.modules[(size_t) k];
            if (ms.part != pi) continue;
            auto fixed = [&] (const char* param, float v) { m.setRange (k, param, v, v, v); };
            // 0.6.0 : une partie des filtres d'origine devient un filtre de Surge (15 modèles)
            if (ms.type == "VCF" && has ("FILTER") && r.chance (R.num ("filter.surge", 0.6f)))
            {
                retype (m, k, "FILTER");
                const bool low = role == "BASS" || role == "KICK";
                // 0 Classique, 1 Ladder, 2 OB-Xd 24, 3 OB-Xd 12, 4 Xpander, 5 K35, 6 Diode, 7 Vintage Ladder,
                // 8 Cutoff Warp, 9 Resonance Warp, 10 Tri-pole, 11 SVF, 12 Cascade SVF, 13 Comb, 14 Echant.-bloqueur
                Weights def = ind ? Weights { { "5", 3 }, { "6", 3 }, { "8", 3 }, { "9", 2 }, { "10", 2 }, { "7", 2 }, { "1", 1 }, { "13", low ? 0.0 : 1.0 }, { "14", low ? 0.0 : 1.0 } }
                            : soft ? Weights { { "7", 3 }, { "2", 2 }, { "3", 2 }, { "11", 2 }, { "0", 1 }, { "4", 1 }, { "12", 1 } }
                                   : Weights { { "7", 3 }, { "1", 2 }, { "2", 2 }, { "5", 2 }, { "6", 2 }, { "4", 1 }, { "8", 1 }, { "11", 1 }, { "10", 1 }, { "13", low ? 0.0 : 0.5 } };
                const int model = std::atoi (R.pick (r, "filter.models", def).c_str());
                fixed ("MODEL", (float) model);
                if (! soft && m.getParam (k, "DRIVE") < 0.01f && r.chance (ind ? 0.6f : 0.3f))
                    m.setRange (k, "DRIVE", 0.0f, ind ? 0.8f : 0.5f, r.range (0.1f, ind ? 0.6f : 0.35f));
                static const char* names[] = { "Surge", "Ladder", "OB-Xd 24", "OB-Xd 12", "Xpander", "K35", "Diode", "Vintage", "Warp", "Res Warp", "Tri-pole", "SVF", "Cascade", "Comb", "S&H" };
                m.parts[(size_t) pi].desc += std::string (" · filtre ") + names[std::max (0, std::min (14, model))];
            }
            else if (ms.type == "VCO" && role != "PERC" && role != "ATMOS" && has ("OSC") && r.chance (R.num ("osc.surge", 0.45f)))
            {
                retype (m, k, "OSC");
                const bool wide = role == "LEAD" || role == "CHORD" || role == "PAD" || role == "DRONE";
                if (r.chance (R.num ("osc.unison." + role, wide ? 0.5f : (role == "BASS" ? 0.15f : 0.25f))))
                {
                    const int uni = role == "BASS" ? 2 : r.between (2, 5);
                    fixed ("UNISON", (float) uni);
                    m.setRange (k, "DETUNE", 0.05f, role == "BASS" ? 0.2f : 0.5f, r.range (0.08f, role == "BASS" ? 0.15f : 0.35f));
                }
                if ((role == "LEAD" || role == "BASS" || role == "FX") && r.chance (R.num ("osc.sync", ind ? 0.35f : 0.15f)))
                {
                    m.setParam (k, "WAVE", 2.0f);
                    m.setRange (k, "SYNC", 0.0f, 24.0f, r.range (4.0f, 16.0f)); // les variantes déplacent la synchro
                }
                m.setParam (k, "DRIFT", soft ? r.range (0.3f, 0.7f) : r.range (0.1f, 0.4f));
                m.parts[(size_t) pi].desc += " · oscillateur Surge";
            }
            else if (ms.type == "VCF")
            {
                Weights def = ind ? Weights { { "echelle", 3 }, { "diode", 3 }, { "sale", 3 }, { "cascade", 2 }, { "propre", 1 } }
                            : soft ? Weights { { "echelle", 4 }, { "propre", 2 }, { "cascade", 1 }, { "diode", 1 } }
                                   : Weights { { "echelle", 4 }, { "diode", 2 }, { "sale", 2 }, { "cascade", 2 }, { "propre", 1 } };
                const std::string t = R.pick (r, "filter.types", def);
                const int ti = t == "propre" ? 0 : t == "diode" ? 2 : t == "sale" ? 3 : t == "cascade" ? 4 : 1;
                fixed ("TYPE", (float) ti);
                if (ti != 0 && ! soft && m.getParam (k, "DRIVE") < 0.01f && r.chance (ind ? 0.6f : 0.3f))
                    m.setRange (k, "DRIVE", 0.0f, ind ? 0.8f : 0.5f, r.range (0.1f, ind ? 0.6f : 0.35f));
            }
            else if (ms.type == "VCO" && role != "PERC")
            {
                if (r.chance (R.num ("osc.warp", ind ? 0.45f : 0.3f)))
                {
                    Weights def = ind ? Weights { { "3", 3 }, { "4", 2 }, { "7", 2 }, { "6", 2 }, { "9", 1 }, { "5", 1 } }
                                      : Weights { { "1", 2 }, { "2", 2 }, { "3", 2 }, { "5", 2 }, { "8", 2 }, { "9", 1 }, { "4", 1 } };
                    fixed ("WMODE", (float) std::atoi (R.pick (r, "osc.warpModes", def).c_str()));
                    m.setRange (k, "WARP", 0.0f, 0.85f, r.range (0.15f, 0.6f));
                }
                m.setParam (k, "DRIFT", soft ? r.range (0.3f, 0.7f) : r.range (0.1f, 0.4f));
            }
            else if (ms.type == "SUPER")
            {
                Weights def { { "2", 4 }, { "1", 2 }, { "0", 1 }, { "3", 1 }, { "4", ind ? 2.0 : 1.0 }, { "7", ind ? 1.0 : 0.0 } };
                fixed ("UMODE", (float) std::atoi (R.pick (r, "super.modes", def).c_str()));
            }
            else if (ms.type == "DRIFT") fixed ("FTYPE", (float) r.weighted ({ 4.0f, 1.0f, ind ? 2.0f : 1.0f, 1.0f }));
            else if (ms.type == "ACID") fixed ("FTYPE", r.chance (0.8f) ? 0.0f : 1.0f);
        }
    }

    // ================================================================ moteurs externes
    static bool has (const char* type) { return findModule (type) != nullptr; }
    static bool isStereo (const Model& m, int mod)
    {
        auto* d = findModule (m.modules[(size_t) mod].type);
        return d && d->out ("L") >= 0 && d->out ("R") >= 0 && d->type != "DELAY" && d->type != "REVERB";
    }

    // Modules lourds (moteurs de MODULAR) : au-delà du budget de la recette, on prend plus léger
    static bool isHeavy (const std::string& t)
    {
        return t == "MS1" || t == "RESO" || t == "RESONATOR" || t == "GRANULAR" || t == "FREEZE" || t == "SEMI" || t == "WTABLE" || t == "COMBULATOR";
    }
    static int heavyCount (const Model& m)
    {
        int n = 0;
        for (auto& ms : m.modules) n += isHeavy (ms.type) ? 1 : 0;
        return n;
    }

    static std::string pickW (Rng& r, const Weights& w)
    {
        double total = 0;
        for (auto& e : w) total += std::max (0.0, e.second);
        if (w.empty() || total <= 0) return {};
        double x = r.uni() * total;
        for (auto& e : w) { x -= std::max (0.0, e.second); if (x <= 0) return e.first; }
        return w.back().first;
    }

    // Tire un moteur pondéré parmi ceux qui sont disponibles.
    // 0.6.0 : MS1, les kits de RMC7 et l'ancien moteur complet de MODULAR (RESO) ne sont plus tirés.
    // Les recettes qui les demandent sont redirigées : ms1 → tone (ligne de son de RMC7) ou modular
    // (modules éclatés de MODULAR pour les textures), reso → modular, kit → synthèse d'origine.
    static std::string pickAvail (const Model& m, const Recipe& R, Rng& r, const std::string& key, Weights defaults)
    {
        const bool full = heavyCount (m) >= (int) R.num ("budget", 5.0f);
        const bool texture = key.rfind ("atmos", 0) == 0 || key.rfind ("drone", 0) == 0 || key.rfind ("fx", 0) == 0;
        const bool perc = key == "perc.voice";
        const bool retired = R.num ("retired", 0.0f) > 0.5f; // choix à la main : les anciens moteurs restent possibles
        auto canon = [&] (const std::string& n, double w) -> std::pair<std::string, double>
        {
            if (retired) return { n, w };
            if (n == "kit") return { perc ? "fm" : "classic", w };
            if (n == "reso") return { "modular", w };
            if (n == "ms1") return texture ? std::pair<std::string, double> { "modular", w * 0.7 } : std::pair<std::string, double> { "tone", w * 0.6 };
            return { n, w };
        };
        auto avail = [full] (const std::string& n)
        {
            if (n == "kit") return has ("KIT");
            if (n == "ms1") return has ("MS1");
            if (n == "reso") return has ("RESO") && ! full;
            if (n == "tone") return has ("TONE");
            if (n == "modular") return has ("RESONATOR") && ! full;
            if (n == "plaits") return has ("PLAITS");
            return true;
        };
        auto norm = [&] (const Weights& in)
        {
            Weights out;
            for (auto& e : in)
            {
                auto c = canon (e.first, e.second);
                if (c.second <= 0 || ! avail (c.first)) continue;
                bool merged = false;
                for (auto& o : out) if (o.first == c.first) { o.second += c.second; merged = true; }
                if (! merged) out.push_back (c);
            }
            return out;
        };
        auto& v = R.at (key);
        Weights w;
        if (v.isObject()) for (auto& kv : v.o) w.emplace_back (kv.first, kv.second.num());
        else if (v.isString()) w.emplace_back (v.str(), 1.0);
        Weights ok = norm (w.empty() ? defaults : w);
        if (ok.empty()) ok = norm (defaults);
        // 0.7.0 : Plaits a sa part dans toutes les recettes (plaits.share.<RÔLE>), sauf choix à la main
        if (! retired && has ("PLAITS"))
        {
            const std::string role = upper (key.substr (0, key.find ('.')));
            static const std::map<std::string, float> share { { "KICK", 0.08f }, { "SNARE", 0.12f }, { "CLAP", 0.1f }, { "HAT", 0.12f }, { "CYMBAL", 0.08f },
                { "PERC", 0.25f }, { "BASS", 0.2f }, { "LEAD", 0.25f }, { "CHORD", 0.25f }, { "PAD", 0.25f }, { "ATMOS", 0.3f }, { "DRONE", 0.3f }, { "FX", 0.3f } };
            bool listed = false;
            double total = 0;
            for (auto& e : ok) { listed |= e.first == "plaits"; total += e.second; }
            const float sh = R.num ("plaits.share." + role, R.num ("plaits.share", 1.0f) * (share.count (role) ? share.at (role) : 0.0f));
            if (! listed && sh > 0 && total > 0 && sh < 1.0f) ok.emplace_back ("plaits", total * sh / (1.0 - sh));
        }
        if (ok.empty()) return perc ? "fm" : "classic";
        return pickW (r, ok);
    }

    static std::vector<std::string> strings (const Recipe& R, const std::string& key, std::vector<std::string> defaults)
    {
        auto& v = R.at (key);
        std::vector<std::string> out;
        if (v.isArray()) for (size_t i = 0; i < v.size(); ++i) if (v[i].isString()) out.push_back (v[i].str());
        if (v.isString()) out.push_back (v.str());
        return out.empty() ? defaults : out;
    }

    static std::string upper (std::string s) { for (auto& c : s) c = (char) std::toupper ((unsigned char) c); return s; }
    static std::string lowerS (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

    // Un son de la banque d'un moteur, dans une des catégories voulues
    static int bankPick (Rng& r, const std::string& module, const std::vector<std::string>& cats)
    {
        auto it = banks().find (module);
        if (it == banks().end() || it->second.empty()) return 0;
        auto& b = it->second;
        std::vector<int> idx;
        for (size_t i = 0; i < b.size(); ++i)
            for (auto& c : cats)
                if (upper (b[i].category) == upper (c) && upper (b[i].category) != "INIT") { idx.push_back ((int) i); break; }
        if (idx.empty())
            for (size_t i = 0; i < b.size(); ++i) if (upper (b[i].category) != "INIT") idx.push_back ((int) i);
        return idx.empty() ? 0 : idx[(size_t) r.below ((int) idx.size())];
    }

    static std::string bankName (const std::string& module, int i)
    {
        auto it = banks().find (module);
        if (it == banks().end() || i < 0 || i >= (int) it->second.size()) return module;
        return it->second[(size_t) i].name;
    }

    // Voix d'un synthé importé (MS1 ou TONE de RMC7) : notes simples ou accords (chordSrc = HARMONY)
    static int engineVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& engine,
                            int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int chordSrc, int octave,
                            std::vector<std::string> catsMs1 = {}, std::vector<std::string> catsTone = {})
    {
        const std::string key = lowerS (role);
        const bool ind = R.trait ("industrial");
        int mod;
        if (engine == "plaits")
        {
            mod = plaitsModule (m, R, r, pi, role, pitchSrc >= 0 || chordSrc >= 0);
            if (octave != 0) m.setParam (mod, "TUNE", (float) (octave * 12));
        }
        else if (engine == "ms1")
        {
            std::vector<std::string> def;
            if (role == "BASS") def = { "BASSES", "TECHNO" };
            else if (role == "LEAD") def = { "LEADS", "PLUCKS", "ARPS", "TECHNO" };
            else if (role == "CHORD") def = { "PLUCKS", "ARPS", "PADS" };
            else if (role == "PAD") def = { "PADS", "TEXTURES", "VOCAL" };
            else if (role == "DRONE") def = { "DRONES", "TEXTURES" };
            else def = { "TEXTURES", "FX", "VOCAL" };
            if (ind) def.push_back ("INDUS");
            if (! catsMs1.empty()) def = catsMs1;
            const int preset = bankPick (r, "MS1", strings (R, key + ".ms1", def));
            mod = m.addModule ("MS1", pi, label (role, "MS1 " + bankName ("MS1", preset)));
            m.setParam (mod, "PRESET", (float) preset);
            m.setParam (mod, "MUTATE", R.range (r, key + ".mutate", 0.05f, 0.35f).v);
            m.setParam (mod, "SEED", (float) r.below (10000));
            // réglages visibles (0.4.0) : les variantes bougent le filtre, la table d'onde, la distorsion, l'enveloppe
            auto ofs = [&] (const char* k, float lo, float hi, float pAct) { m.setRange (mod, k, lo, hi, r.chance (pAct) ? r.range (lo * 0.5f, hi * 0.5f) : 0.0f); };
            ofs ("FILTRE", -0.35f, 0.35f, 0.5f);
            ofs ("TABLE", -0.35f, 0.35f, 0.5f);
            ofs ("ENVF", -0.3f, 0.3f, 0.3f);
            m.setRange (mod, "DISTO", 0.0f, ind ? 0.5f : 0.25f, r.chance (ind ? 0.4f : 0.15f) ? r.range (0.05f, ind ? 0.35f : 0.15f) : 0.0f);
            m.setRange (mod, "DECLIN", -0.3f, 0.3f, 0.0f);
            m.setParam (mod, "OCT", (float) octave);
            m.setParam (mod, "UNIMAX", chordSrc >= 0 ? 2.0f : 4.0f);
            m.parts[(size_t) pi].desc += " · MS1 " + bankName ("MS1", preset);
        }
        else
        {
            std::vector<std::string> def;
            if (role == "BASS") def = { "BASS" };
            else if (role == "LEAD") def = { "LEAD", "SEQ" };
            else if (role == "CHORD") def = { "KEYS", "PLUCK", "STRINGS" };
            else if (role == "PAD") def = { "PAD", "STRINGS" };
            else def = { "FX", "PAD" };
            if (! catsTone.empty()) def = catsTone;
            const int preset = bankPick (r, "TONE", strings (R, key + ".tone", def));
            mod = m.addModule ("TONE", pi, label (role, "RMC7 " + bankName ("TONE", preset)));
            m.setParam (mod, "PRESET", (float) preset);
            m.setRange (mod, "CUT", -0.4f, 0.4f, r.range (-0.2f, 0.2f));
            m.setRange (mod, "RES", -0.3f, 0.3f, r.range (-0.1f, 0.2f));
            m.setRange (mod, "DEC", -0.4f, 0.4f, r.range (-0.2f, 0.2f));
            m.setRange (mod, "ENV", -0.4f, 0.4f, r.range (-0.1f, 0.3f));
            m.setParam (mod, "OCT", (float) octave);
            m.setParam (mod, "LEVEL", 10.0f);
            m.parts[(size_t) pi].desc += " · RMC7 " + bankName ("TONE", preset);
        }
        if (chordSrc >= 0)
        {
            m.connect (chordSrc, "N1", mod, "PITCH");
            m.connect (chordSrc, "N2", mod, "P2");
            m.connect (chordSrc, "N3", mod, "P3");
            m.connect (chordSrc, "N4", mod, "P4");
        }
        else if (pitchSrc >= 0) m.connect (pitchSrc, pitchOut, mod, "PITCH");
        m.connect (gateSrc, gateOut, mod, "GATE");
        m.connect (gateSrc, gateOut, mod, "TRIG"); // Plaits
        return mod;
    }

    // ---------------------------------------------------------------- Plaits (0.7.0)
    // 0 VA+VCF 1 Dist. phase 2-4 FM 6 op. 5 Terrain 6 String machine 7 Chiptune 8 VA 9 Waveshaping 10 FM 2 op. 11 Formants
    // 12 Additif 13 Table 14 Accords 15 Voix 16 Essaim 17 Bruit 18 Particules 19 Corde 20 Modal 21 Grosse caisse 22 Caisse claire 23 Charleston
    static int plaitsModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, bool pitched)
    {
        const bool ind = R.trait ("industrial"), soft = R.trait ("soft");
        const double I = ind ? 1.0 : 0.0;
        Weights def;
        if (role == "KICK") def = { { "21", 1 } };
        else if (role == "SNARE" || role == "CLAP") def = { { "22", 3 }, { "17", 1 } };
        else if (role == "HAT" || role == "CYMBAL") def = { { "23", 3 }, { "17", 1 }, { "18", 0.5 } };
        else if (role == "PERC") def = { { "20", 3 }, { "19", 2 }, { "10", 1 + I }, { "18", 1 }, { "21", 0.5 }, { "22", 0.5 }, { "9", I } };
        else if (role == "BASS") def = { { "0", 3 }, { "8", 2 }, { "9", 2 + I }, { "10", 2 + I }, { "1", 1 }, { "3", 1 }, { "7", soft ? 0.0 : 0.5 } };
        else if (role == "LEAD") def = { { "0", 2 }, { "1", 2 }, { "3", 2 }, { "9", 2 }, { "10", 2 }, { "11", 1 }, { "13", 2 }, { "7", 1 }, { "15", 0.5 } };
        else if (role == "CHORD") def = { { "14", 3 }, { "6", 3 }, { "3", 1 }, { "12", 1 } };
        else if (role == "PAD") def = { { "6", 3 }, { "14", 2 }, { "16", 2 }, { "12", 1 }, { "5", 1 }, { "3", 1 } };
        else if (role == "ATMOS") def = { { "18", 3 }, { "17", 2 }, { "11", 2 }, { "16", 1 }, { "5", 1 }, { "15", 0.5 } };
        else if (role == "DRONE") def = { { "16", 3 }, { "5", 2 }, { "12", 2 }, { "13", 1 }, { "6", 1 }, { "17", 1 } };
        else def = { { "15", 2 }, { "18", 2 }, { "10", 2 }, { "5", 1 }, { "1", 1 }, { "17", 1 } };
        const int eng = std::max (0, std::min (23, std::atoi (R.pick (r, lowerS (role) + ".plaits", def).c_str())));
        static const char* names[24] = { "VA+filtre", "dist. de phase", "FM 6 op.", "FM 6 op.", "FM 6 op.", "terrain d'onde", "string machine", "chiptune",
                                         "analogique", "waveshaping", "FM", "formants", "additif", "table d'onde", "accords", "voix", "essaim", "bruit",
                                         "particules", "corde", "modal", "grosse caisse", "caisse claire", "charleston" };
        int p = m.addModule ("PLAITS", pi, label (role, std::string ("Plaits ") + names[eng]));
        m.setRange (p, "ENGINE", (float) eng, (float) eng, (float) eng);
        const bool drumEng = eng >= 19;
        const bool sustained = role == "PAD" || role == "DRONE" || role == "ATMOS" || (role == "CHORD" && r.chance (0.5f))
                            || (role == "LEAD" && r.chance (0.4f)) || (role == "BASS" && r.chance (0.3f));
        m.setParam (p, "MODE", sustained && ! drumEng ? 1.0f : 0.0f);
        auto set = [&] (const char* n, float lo, float hi) { m.setRange (p, n, lo, hi, r.range (lo, hi)); };
        // les trois boutons de caractère bougent d'une variante à l'autre
        set ("HARMO", 0.05f, 0.95f);
        set ("TIMBRE", 0.15f, 0.85f);
        set ("MORPH", 0.1f, 0.9f);
        set ("COLOR", 0.3f, 0.9f);
        const bool drum = roleIndex (role) <= 5;
        if (drum || role == "FX") set ("DECAY", drum ? 0.15f : 0.5f, drum ? 0.6f : 0.95f);
        else if (sustained) set ("DECAY", 0.6f, 0.95f);
        else set ("DECAY", 0.25f, 0.7f);
        float tune = 0.0f;
        if (! pitched)
        {
            if (role == "KICK") tune = (float) r.between (-18, -12);
            else if (role == "SNARE" || role == "CLAP") tune = (float) r.between (-2, 4);
            else if (role == "HAT" || role == "CYMBAL") tune = (float) r.between (12, 22);
            else tune = (float) (m.root - 12 + r.pick3 (0, 7, 12));
        }
        m.setRange (p, "TUNE", tune - 2, tune + 2, tune);
        if (eng == 21) { set ("HARMO", 0.1f, 0.6f); set ("TIMBRE", 0.15f, 0.6f); set ("MORPH", 0.35f, 0.8f); }
        else if (eng == 22) { set ("HARMO", 0.2f, 0.7f); set ("TIMBRE", 0.35f, 0.85f); set ("MORPH", 0.2f, 0.6f); }
        else if (eng == 23) { set ("HARMO", 0.2f, 0.8f); set ("TIMBRE", 0.5f, 0.95f); set ("MORPH", role == "CYMBAL" ? 0.5f : 0.05f, role == "CYMBAL" ? 0.9f : 0.4f); }
        else if (eng == 19 || eng == 20) set ("MORPH", role == "PERC" ? 0.25f : 0.5f, role == "PERC" ? 0.7f : 0.95f);
        m.setRange (p, "AUXMIX", 0.0f, 0.6f, r.chance (0.3f) ? r.range (0.1f, 0.5f) : 0.0f);
        m.setParam (p, "LEVEL", -3.0f);
        m.parts[(size_t) pi].desc += std::string (" · Plaits ") + names[eng];
        return p;
    }

    // Un instrument d'un kit de RMC7 (sans le brancher)
    static int kitModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int pad)
    {
        Weights def { { "ANKS KIT", 2 }, { "808 STYLE", 2 }, { "909 STYLE", 3 }, { "ELECTRO", 2 }, { "INDUS", R.trait ("industrial") ? 7.0 : 2.0 },
                      { "LO-FI", 1 }, { "PERCUSSION", 1 }, { "GLITCH", 1 }, { "MINIMAL", 1 } };
        const std::string roleKey = lowerS (role) + ".kits";
        const std::string kitName = R.at (roleKey).isNull() ? R.pick (r, "kits", def) : R.pick (r, roleKey, def);
        // les charlestons de MINIMAL et LO-FI sont trop doux pour tenir seuls
        const bool tooSoft = (role == "HAT" || role == "CYMBAL") && (kitName == "MINIMAL" || kitName == "LO-FI");
        const std::string useKit = tooSoft ? std::string ("909 STYLE") : kitName;
        int kit = 0;
        auto& b = banks()["KIT"];
        for (size_t i = 0; i < b.size(); ++i) if (b[i].name == useKit) kit = (int) i;
        int mod = m.addModule ("KIT", pi, label (role, "kit " + bankName ("KIT", kit)));
        m.setParam (mod, "KIT", (float) kit);
        m.setParam (mod, "PAD", (float) pad);
        const bool kick = role == "KICK";
        m.setRange (mod, "TUNE", kick ? -1.0f : -3.0f, kick ? 1.0f : 3.0f, (float) r.between (kick ? -1 : -2, kick ? 1 : 2));
        m.setRange (mod, "DECAY", 0.6f, 1.4f, r.range (0.8f, 1.2f));
        m.setRange (mod, "CUT", 0.55f, 1.0f, r.range (0.75f, 1.0f));
        m.setParam (mod, "FX", 1.0f); // l'effet du kit fait partie de son son (ex. la distorsion du kit INDUS)
        m.setParam (mod, "LEVEL", role == "HAT" || role == "CYMBAL" ? 12.0f : 8.0f);
        m.parts[(size_t) pi].desc += " · kit " + bankName ("KIT", kit);
        return mod;
    }

    static int kitVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int trigSrc, const std::string& trigOut, int pad)
    {
        int mod = kitModule (m, R, r, pi, role, pad);
        m.connect (trigSrc, trigOut, mod, "TRIG");
        return mod;
    }

    // Le moteur de MODULAR : 0 Metal, 1 Bois, 2 Grain, 3 Gel, 4 Peigne, 5 Choc
    static int resoVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int kind,
                          int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int tuneSemis)
    {
        static const char* kindNames[6] = { "metal", "bois", "grain", "gel", "peigne", "choc" };
        std::vector<std::string> cats;
        switch (kind)
        {
            case 0: cats = { "Metaux" }; break;
            case 1: cats = { "Bois et cordes" }; break;
            case 2: case 3: cats = { "Textures organiques", "Textures", "Souffles" }; break;
            case 5: cats = { "Classiques" }; break;
            default: cats = { "Metaux", "Classiques", "Bois et cordes" }; break;
        }
        const int exc = bankPick (r, "RESO", strings (R, lowerS (role) + ".excitations", cats));
        const bool ind = R.trait ("industrial");
        const bool sustained = kind == 2 || kind == 3;
        int mod = m.addModule ("RESO", pi, label (role, std::string ("MODULAR ") + kindNames[kind] + " " + bankName ("RESO", exc)));
        m.setParam (mod, "KIND", (float) kind);
        m.setParam (mod, "EXC", (float) exc);
        if (sustained) m.setRange (mod, "DECAY", 1.5f, 5.0f, r.range (2.0f, 4.0f));
        else m.setRange (mod, "DECAY", 0.15f, 2.0f, r.range (0.25f, role == "PERC" ? 1.0f : 1.8f));
        m.setRange (mod, "BRIGHT", 0.3f, 0.95f, r.range (0.45f, 0.9f));
        m.setRange (mod, "TONE", 1200, 14000, r.range (2500, 10000));
        m.setRange (mod, "DRIVE", 0.0f, ind ? 0.9f : 0.5f, r.range (0.0f, ind ? 0.7f : 0.3f));
        m.setRange (mod, "SIZE", 0.0f, 1.0f, r.uni());
        m.setParam (mod, "TUNE", (float) tuneSemis);
        if (pitchSrc >= 0) m.connect (pitchSrc, pitchOut, mod, "PITCH");
        m.connect (gateSrc, gateOut, mod, "GATE");
        m.parts[(size_t) pi].desc += std::string (" · MODULAR ") + kindNames[kind];
        return mod;
    }

    // Note tenue sur la tonique (suit l'harmonie si elle existe) : pour nappes, drones, textures
    static int holdSource (Model& m, int pi, const std::string& role, int oct)
    {
        int seq = m.addModule ("STEPSEQ", pi, label (role, "note tenue"));
        auto d = emptySteps (1);
        setStep (d, 0, 0);
        m.modules[(size_t) seq].data = d;
        m.setParam (seq, "DIV", 6);
        m.setParam (seq, "GATELEN", 1.0f);
        m.setParam (seq, "OCT", (float) oct);
        if (m.harmonyModule >= 0) m.connect (m.harmonyModule, "TRANS", seq, "TRANS");
        auto& pt = m.parts[(size_t) pi];
        pt.noteModule = seq; pt.notePitchPort = 0; pt.noteGatePort = 1;
        return seq;
    }

    // ---------------------------------------------------------------- KICK
    // ================================================================ beats complets (1.3.0)
    // Le beat du rack : tiré une fois par style (clé "beat" : familles ou beats précis, "free" = motifs séparés),
    // partagé par le kick, la caisse claire et le premier charleston
    static const BeatDef* beatOf (Model& m, const Recipe& R, Rng& r)
    {
        if (m.beatStyle == R.id() && ! m.beat.empty()) return m.beat == "-" ? nullptr : findBeat (m.beat);
        m.beatStyle = R.id();
        m.beat = "-";
        Rng extra (m.seed ^ 0x98ecc3e1u);
        if (R.family() == "TECHNO" && extra.chance (R.num ("extras.beat", 0.08f)))
        {
            std::vector<const BeatDef*> candidates;
            for (const auto& beat : beatLibrary())
                if (std::string (beat.family) == "x_techno") candidates.push_back (&beat);
            if (! candidates.empty())
            {
                const auto* beat = candidates[(size_t) extra.below ((int) candidates.size())];
                m.beat = beat->id;
                return beat;
            }
        }
        if (R.at ("beat").isNull()) return nullptr;
        const std::string pick = R.pick (r, "beat", { { "free", 1 } });
        if (const BeatDef* b = findBeat (pick)) { m.beat = b->id; return b; }
        std::vector<const BeatDef*> fam;
        for (auto& b : beatLibrary()) if (pick == b.family) fam.push_back (&b);
        if (fam.empty()) return nullptr;
        const BeatDef* b = fam[(size_t) r.below ((int) fam.size())];
        m.beat = b->id;
        return b;
    }

    // Petites différences d'un tirage à l'autre : le groove reste reconnaissable
    static void varyBeat (std::vector<float>& d, const std::string& role, Rng& r, float amount)
    {
        const int len = std::max (1, std::min (64, (int) d[0]));
        auto v = [&] (int i) -> float& { return d[(size_t) ((i % len + len) % len) + 1]; };
        auto freeAt = [&] (int i) { return v (i) <= 0.0f && v (i - 1) <= 0.0f && v (i + 1) <= 0.0f; };
        if (role == "KICK")
        {
            if (r.chance (0.5f * amount))
            {
                // un coup de la 2e mesure glisse d'un pas
                std::vector<int> cand;
                for (int i = len / 2; i < len; ++i) if (i % 4 != 0 && v (i) > 0.0f) cand.push_back (i);
                if (! cand.empty())
                {
                    const int i = cand[(size_t) r.below ((int) cand.size())], to = i + (r.chance (0.5f) ? 1 : -1);
                    if (to > len / 2 && to < len && v (to) <= 0.0f) { v (to) = v (i); v (i) = 0.0f; }
                }
            }
            if (r.chance (0.3f * amount))
                for (int t = 0; t < 4; ++t) { const int i = len - 1 - r.below (4); if (freeAt (i)) { v (i) = 0.42f; break; } }
        }
        else if (role == "SNARE" || role == "CLAP")
        {
            if (r.chance (0.4f * amount))
                for (int i = 0; i < len; ++i)
                    if (v (i) >= 0.95f && v (i - 1) <= 0.0f && r.chance (0.5f)) { v (i - 1) = 0.28f; break; }
            // retirer un coup léger, seulement s'il en reste au moins deux autres
            int hits = 0;
            for (int i = 0; i < len; ++i) hits += v (i) > 0.0f ? 1 : 0;
            if (hits >= 3 && r.chance (0.25f * amount))
                for (int i = 0; i < len; ++i) if (v (i) > 0.0f && v (i) < 0.5f && r.chance (0.5f)) { v (i) = 0.0f; break; }
        }
        else
        {
            for (int i = 0; i < len; ++i) if (v (i) > 0.0f) v (i) = clampf (v (i) + (r.uni() - 0.5f) * 0.16f * amount, 0.15f, 1.0f);
            if (r.chance (0.3f * amount))
                for (int t = 0; t < 4; ++t) { const int i = len / 2 + 1 + 2 * r.below (len / 4); if (i < len && v (i) <= 0.0f) { v (i) = 0.35f; break; } }
        }
    }

    static int buildKick (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        const bool straight = isStraightKick (R, "KICK");
        const BeatDef* beat = beatOf (m, R, r);
        std::string pat = beat ? std::string (beat->name) : R.pick (r, "kick.pattern", { { "four", 1 } });
        pi = newPart (m, "KICK", seed, straight ? "kick · quatre temps" : "kick · " + pat);
        m.parts[(size_t) pi].straightKick = straight;
        int seq = m.addModule ("TRIGSEQ", pi, label ("KICK", "sequenceur"));
        std::vector<float> d;
        if (straight)
            d = trigPattern (16, { 0, 4, 8, 12 });
        else if (beat)
        {
            d = beatData (beat->kick);
            varyBeat (d, "KICK", r, R.num ("beat.vary", 0.6f));
        }
        else
        {
            std::vector<int> hits;
            int len = 16;
            if (pat == "broken") hits = { 0, 3, 6, 10 };
            else if (pat == "half") hits = { 0, 10 };
            else if (pat == "electro") { hits = r.chance (0.5f) ? std::vector<int> { 0, 6, 10 } : std::vector<int> { 0, 3, 10, 13 }; }
            else if (pat == "industrial") hits = { 0, 4, 8, 12, 14, 15 };
            else if (pat == "sparse") { len = 32; hits = { 0, 22 }; }
            else if (pat == "idm")
            {
                len = r.pick3 (12, 14, 15);
                for (int i = 0; i < len; ++i) if (i == 0 || r.chance (0.22f)) hits.push_back (i);
            }
            else hits = { 0, 4, 8, 12 };
            d = trigPattern (len, hits);
            if (pat == "industrial") { d[15] = 0.6f; d[16] = 0.75f; }
            if (pat == "four" && R.chance (r, "kick.ghost", 0.15f)) d[(size_t) (r.chance (0.5f) ? 15 : 16)] = 0.55f;
        }
        m.modules[(size_t) seq].data = d;
        m.parts[(size_t) pi].noteModule = seq;
        m.parts[(size_t) pi].noteGatePort = 0;

        const std::string keng = straight && R.num ("retired", 0.0f) <= 0.5f ? "classic"
            : pickAvail (m, R, r, "kick.engine", { { "classic", 3 }, { "kit", 2 } });
        if (keng == "kit")
            return kitVoice (m, R, r, pi, "KICK", seq, "TRIG", R.chance (r, "kick.sub808", 0.15f) ? 15 : 0);
        if (keng == "plaits")
        {
            int pk = plaitsModule (m, R, r, pi, "KICK", false);
            m.connect (seq, "TRIG", pk, "TRIG");
            return pk;
        }

        int k = m.addModule ("KICK", pi, label ("KICK", "kick"));
        const bool ind = R.trait ("industrial");
        knob (m, R, r, k, "kick.params.PITCH", "PITCH", 44, 58);
        knob (m, R, r, k, "kick.params.SWEEP", "SWEEP", 0.3f, 0.7f);
        knob (m, R, r, k, "kick.params.PTIME", "PTIME", 20, 60);
        knob (m, R, r, k, "kick.params.DECAY", "DECAY", 0.3f, 0.6f);
        knob (m, R, r, k, "kick.params.CLICK", "CLICK", 0.1f, 0.5f);
        knob (m, R, r, k, "kick.params.DRIVE", "DRIVE", ind ? 0.4f : 0.0f, ind ? 0.9f : 0.3f);
        knob (m, R, r, k, "kick.params.TONE", "TONE", 3000, 9000);
        if (R.chance (r, "kick.tuned", 0.0f))
        {
            // queue tonale accordée sur la tonique du morceau (kick hardcore)
            float f = pitchToHz ((24.0f + (float) m.root) / 12.0f);
            while (f < 40.0f) f *= 2.0f;
            m.setRange (k, "PITCH", f, f, f);
            m.parts[(size_t) pi].desc += " accorde";
        }
        m.connect (seq, "TRIG", k, "TRIG");
        // grondement (rumble) : kick envoyé dans une réverbe filtrée
        if (! straight && R.chance (r, "kick.rumble", 0.0f))
        {
            int rv = m.addModule ("REVERB", pi, label ("KICK", "rumble"));
            m.setParam (rv, "SIZE", r.range (0.75f, 0.95f));
            m.setParam (rv, "DAMP", 0.9f);
            int f = m.addModule ("VCF", pi, label ("KICK", "filtre rumble"));
            m.setRange (f, "CUTOFF", 60, 180, r.range (70, 140));
            m.setParam (f, "RES", 0.2f);
            int d2 = m.addModule ("DIST", pi, label ("KICK", "disto rumble"));
            m.setRange (d2, "DRIVE", 6, 24, r.range (8, 18));
            m.connect (k, "OUT", rv, "IN");
            m.connect (rv, "L", f, "IN", 0.7f);
            m.connect (rv, "R", f, "IN", 0.7f);
            m.connect (f, "OUT", d2, "IN");
            m.parts[(size_t) pi].desc += " · rumble";
            int mix = m.addModule ("VCA", pi, label ("KICK", "somme"));
            m.setParam (mix, "GAIN", 0); m.setParam (mix, "BIAS", 1);
            m.connect (k, "OUT", mix, "IN");
            m.connect (d2, "OUT", mix, "IN", R.range (r, "kick.rumbleLevel", 0.5f, 0.9f).v);
            return mix;
        }
        return k;
    }

    // ---------------------------------------------------------------- SNARE / CLAP
    static int buildSnareClap (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
    {
        std::string key = role == "CLAP" ? "clap" : "snare";
        const BeatDef* beat = beatOf (m, R, r);
        // une caisse claire ou un clap existe déjà : celle-ci double seulement les coups forts du beat
        bool layer = false;
        for (auto& op : m.parts) layer |= op.role == "SNARE" || op.role == "CLAP";
        std::string pat = beat ? std::string (beat->name) + (layer ? " (doublure)" : "") : R.pick (r, key + ".pattern", { { "backbeat", 3 }, { "ghost", 1 } });
        pi = newPart (m, role, seed, (role == "CLAP" ? "clap · " : "snare · ") + pat);
        int seq = m.addModule ("TRIGSEQ", pi, label (role, "sequenceur"));
        int len = 16;
        std::vector<float> d;
        if (beat)
        {
            d = beatData (beat->snare);
            len = (int) d[0];
            if (layer)
            {
                // doublure : seulement les coups les plus forts du beat (jamais une piste vide)
                float top = 0.0f;
                for (int i = 0; i < len; ++i) top = std::max (top, d[(size_t) i + 1]);
                for (int i = 0; i < len; ++i)
                    if (d[(size_t) i + 1] < top - 0.05f) { d[(size_t) i + 1] = 0.0f; d[(size_t) (65 + i)] = 0.0f; d[(size_t) (129 + i)] = 0.0f; }
            }
            else varyBeat (d, role, r, R.num ("beat.vary", 0.6f));
        }
        else if (pat == "sparse") { len = 32; d = trigPattern (len, { 12, 28 }); if (r.chance (0.5f)) d[13] = 0; }
        else if (pat == "broken") d = trigPattern (16, { 4, 10, 12 });
        else if (pat == "offbeat") d = trigPattern (16, { 2, 6, 10, 14 }, 0.8f);
        else if (pat == "industrial") { d = trigPattern (16, { 4, 12 }); d[16] = 0.7f; }
        else if (pat == "roll") { len = 32; d = trigPattern (len, { 4, 12, 20, 28 }); for (int i = 26; i < 32; ++i) if (r.chance (0.6f)) d[(size_t) i + 1] = 0.5f + 0.08f * (float) (i - 26); }
        else if (pat == "idm") { len = r.pick3 (11, 13, 16); d = trigPattern (len, {}); for (int i = 0; i < len; ++i) if (r.chance (0.2f)) d[(size_t) i + 1] = r.range (0.4f, 1.0f); d[(size_t) std::min (len, 5)] = 1.0f; }
        else d = trigPattern (16, { 4, 12 });
        if (! beat && (pat == "ghost" || R.chance (r, key + ".ghosts", 0.0f)))
            for (int i = 0; i < len; ++i) if (d[(size_t) i + 1] == 0.0f && r.chance (0.12f)) d[(size_t) i + 1] = 0.3f;
        m.modules[(size_t) seq].data = d;
        m.parts[(size_t) pi].noteModule = seq;
        m.setParam (seq, "SWING", R.range (r, "groove.clapPush", 0.0f, 0.0f).v);

        const std::string seng = pickAvail (m, R, r, key + ".engine", { { "kit", 3 }, { "classic", 2 } });
        if (seng == "kit")
            return kitVoice (m, R, r, pi, role, seq, "TRIG", role == "CLAP" ? 2 : 1);
        if (seng == "plaits")
        {
            int ps = plaitsModule (m, R, r, pi, role, false);
            m.connect (seq, "TRIG", ps, "TRIG");
            return ps;
        }

        int v;
        if (role == "CLAP")
        {
            v = m.addModule ("CLAP", pi, label (role, "clap"));
            knob (m, R, r, v, "clap.params.DECAY", "DECAY", 0.12f, 0.35f);
            knob (m, R, r, v, "clap.params.TONE", "TONE", 900, 1800);
            knob (m, R, r, v, "clap.params.SPREAD", "SPREAD", 0.2f, 0.7f);
        }
        else
        {
            v = m.addModule ("SNARE", pi, label (role, "caisse claire"));
            knob (m, R, r, v, "snare.params.TUNE", "TUNE", 160, 240);
            knob (m, R, r, v, "snare.params.TONE", "TONE", 2000, 4500);
            knob (m, R, r, v, "snare.params.DECAY", "DECAY", 0.12f, 0.3f);
            knob (m, R, r, v, "snare.params.SNAPPY", "SNAPPY", 0.4f, 0.85f);
        }
        m.connect (seq, "TRIG", v, "TRIG");
        return v;
    }

    // ---------------------------------------------------------------- HAT / CYMBAL
    static int buildHat (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
    {
        const bool cym = role == "CYMBAL";
        std::string key = cym ? "cymbal" : "hat";
        // le premier charleston suit le beat complet du rack ; un second garde ses motifs à lui
        bool firstHat = ! cym;
        for (auto& op : m.parts) firstHat &= op.role != "HAT";
        const BeatDef* beat = firstHat ? beatOf (m, R, r) : nullptr;
        std::string pat = cym ? R.pick (r, "cymbal.pattern", { { "ride", 2 }, { "crash", 1 }, { "offbeat", 1 } })
                              : beat ? std::string ("beat") : R.pick (r, "hat.pattern", { { "offbeat", 3 }, { "sixteenths", 2 }, { "eighths", 1 }, { "random", 1 }, { "euclid", 1 } });
        pi = newPart (m, role, seed, (cym ? "cymbale · " : "hats · ") + (beat ? std::string (beat->name) : pat));
        const std::string heng = pickAvail (m, R, r, key + ".engine", { { "kit", 3 }, { "classic", 2 } });
        const bool useKit = heng == "kit", usePlaits = heng == "plaits";
        int v = useKit ? kitModule (m, R, r, pi, role, cym ? 12 : 3)
              : usePlaits ? plaitsModule (m, R, r, pi, role, false)
                          : m.addModule ("HATS", pi, label (role, cym ? "cymbale" : "hats"));
        int seqOut = -1;
        if (pat == "euclid")
        {
            int e = m.addModule ("EUCLID", pi, label (role, "euclidien"));
            int steps = R.pickInt (r, key + ".euclidSteps", { 16, 16, 12, 14 });
            m.setRange (e, "STEPS", (float) steps, (float) steps, (float) steps);
            m.setRange (e, "HITS", 3, (float) steps - 2, (float) r.between (5, steps - 3));
            m.setRange (e, "ROT", 0, 7, (float) r.below (8));
            m.connect (e, "TRIG", v, "TRIG");
            m.parts[(size_t) pi].noteModule = e;
            seqOut = e;
        }
        else
        {
            int seq = m.addModule ("TRIGSEQ", pi, label (role, "sequenceur"));
            std::vector<float> d (65, 0.0f);
            int len = 16;
            float dens = R.range (r, key + ".density", 0.55f, 0.9f).v;
            if (beat) { d = beatData (beat->hat); len = (int) d[0]; varyBeat (d, "HAT", r, R.num ("beat.vary", 0.6f)); }
            else if (pat == "sixteenths") { for (int i = 0; i < 16; ++i) if (i % 2 == 1 || r.chance (dens)) d[(size_t) i + 1] = (i % 4 == 2) ? 1.0f : r.range (0.4f, 0.75f); }
            else if (pat == "eighths") { for (int i = 0; i < 16; i += 2) d[(size_t) i + 1] = (i % 4 == 2) ? 1.0f : 0.6f; }
            else if (pat == "random") { for (int i = 0; i < 16; ++i) if (r.chance (dens * 0.6f)) d[(size_t) i + 1] = r.range (0.35f, 1.0f); }
            else if (pat == "ride") { for (int i = 0; i < 16; i += (r.chance (0.5f) ? 4 : 2)) d[(size_t) i + 1] = (i % 4 == 0) ? 0.9f : 0.6f; }
            else if (pat == "crash") { len = 64; d[1] = 1.0f; }
            else { for (int i = 2; i < 16; i += 4) d[(size_t) i + 1] = 1.0f; if (! cym && r.chance (0.35f)) for (int i = 0; i < 16; ++i) if (d[(size_t) i + 1] == 0 && r.chance (0.15f)) d[(size_t) i + 1] = 0.35f; }
            d[0] = (float) len;
            m.modules[(size_t) seq].data = d;
            m.connect (seq, "TRIG", v, "TRIG");
            m.parts[(size_t) pi].noteModule = seq;
            seqOut = seq;
            auto sw = R.at ("groove.swing");
            if (sw.isArray() && sw.size() >= 3 && r.chance ((float) sw[0].num()))
                m.setRange (seq, "SWING", (float) sw[1].num(), (float) sw[2].num(), r.range ((float) sw[1].num(), (float) sw[2].num()));
        }
        (void) seqOut;
        bool open = ! cym && (pat == "offbeat" && R.chance (r, "hat.open", 0.35f));
        if (beat)
        {
            // un charleston de beat peu dense (contretemps) peut être ouvert
            int hits = 0;
            if (pi >= 0 && m.parts[(size_t) pi].noteModule >= 0)
                for (int i = 0; i < 16; ++i) hits += m.modules[(size_t) m.parts[(size_t) pi].noteModule].data[(size_t) i + 1] > 0.3f ? 1 : 0;
            open = hits <= 4 && R.chance (r, "hat.open", 0.35f);
        }
        if (usePlaits)
        {
            // Plaits : MORPH = déclin du charleston
            if (m.getParam (v, "ENGINE") > 22.5f) m.setRange (v, "MORPH", open || cym ? 0.45f : 0.05f, open || cym ? 0.85f : 0.3f, r.range (open || cym ? 0.5f : 0.08f, open || cym ? 0.8f : 0.25f));
            else m.setRange (v, "DECAY", 0.05f, open || cym ? 0.6f : 0.3f, r.range (0.1f, open || cym ? 0.5f : 0.2f));
            if (open) m.parts[(size_t) pi].desc += " ouvert";
        }
        else if (cym)
        {
            knob (m, R, r, v, "cymbal.params.DECAY", "DECAY", pat == "crash" ? 0.9f : 0.3f, pat == "crash" ? 1.5f : 0.8f);
            knob (m, R, r, v, "cymbal.params.TONE", "TONE", 4000, 8000);
            knob (m, R, r, v, "cymbal.params.METAL", "METAL", 0.6f, 1.0f);
        }
        else
        {
            knob (m, R, r, v, open ? "hat.params.OPENDECAY" : "hat.params.DECAY", "DECAY", open ? 0.12f : 0.02f, open ? 0.35f : 0.08f);
            knob (m, R, r, v, "hat.params.TONE", "TONE", 6500, 11000);
            knob (m, R, r, v, "hat.params.METAL", "METAL", 0.2f, 0.8f);
            if (open) m.parts[(size_t) pi].desc += " ouvert";
        }
        if (useKit) m.setParam (v, "PAD", cym ? (pat == "crash" ? 12.0f : 4.0f) : (open ? 4.0f : 3.0f));
        return v;
    }

    // ---------------------------------------------------------------- PERC
    static int buildPerc (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        std::string seqKind = R.pick (r, "perc.seq", { { "euclid", 3 }, { "random", 2 }, { "tomloop", 1 } });
        std::string voice = pickAvail (m, R, r, "perc.voice", { { "fm", 3 }, { "lpg", 2 }, { "noise", 1 }, { "modular", 3 }, { "plaits", 2 } });
        pi = newPart (m, "PERC", seed, "perc · " + voice + " · " + seqKind);
        int trig = -1;
        std::string trigOut = "TRIG";
        if (seqKind == "euclid")
        {
            int e = m.addModule ("EUCLID", pi, label ("PERC", "euclidien"));
            int steps = R.chance (r, "perc.odd", 0.3f) ? r.pick3 (5, 7, 9) + r.below (2) * 6 : 16;
            m.setRange (e, "STEPS", (float) steps, (float) steps, (float) steps);
            m.setRange (e, "HITS", 2, (float) std::max (3, steps - 3), (float) r.between (2, std::max (3, steps / 2)));
            m.setRange (e, "ROT", 0, (float) steps - 1, (float) r.below (steps));
            trig = e;
        }
        else
        {
            int seq = m.addModule ("TRIGSEQ", pi, label ("PERC", "sequenceur"));
            std::vector<float> d (65, 0.0f);
            int len = 16;
            if (seqKind == "tomloop") { for (int i = 0; i < 16; ++i) if (r.chance (0.6f)) d[(size_t) i + 1] = r.range (0.5f, 1.0f); if (R.chance (r, "perc.loops.poly", 0.3f)) len = r.pick3 (3, 5, 7) + 6; }
            else
            {
                float dens = R.range (r, "perc.density", 0.15f, 0.4f).v;
                for (int i = 0; i < 16; ++i) if (i % 4 != 0 && r.chance (dens)) d[(size_t) i + 1] = r.range (0.4f, 1.0f);
                d[(size_t) (r.pick3 (3, 7, 11) + 1)] = 0.9f; // jamais de motif vide
                d[(size_t) (r.pick3 (6, 10, 14) + 1)] = 0.8f;
            }
            d[0] = (float) len;
            m.modules[(size_t) seq].data = d;
            trig = seq;
            auto sw = R.at ("groove.swing");
            if (sw.isArray() && sw.size() >= 3 && r.chance ((float) sw[0].num()))
                m.setRange (seq, "SWING", (float) sw[1].num(), (float) sw[2].num(), r.range ((float) sw[1].num(), (float) sw[2].num()));
        }
        m.parts[(size_t) pi].noteModule = trig;

        if (voice == "kit")
        {
            static const int pads[] = { 5, 6, 7, 8, 10, 13, 14 };
            int k = kitVoice (m, R, r, pi, "PERC", trig, trigOut, pads[r.below (7)]);
            if (seqKind == "tomloop") m.setRange (k, "TUNE", -7, 7, (float) r.between (-5, 5)); // les variantes changent la hauteur
            return k;
        }
        if (voice == "plaits")
        {
            int pp = plaitsModule (m, R, r, pi, "PERC", false);
            m.connect (trig, trigOut, pp, "TRIG");
            if (seqKind == "tomloop") m.setRange (pp, "TUNE", m.getParam (pp, "TUNE") - 7, m.getParam (pp, "TUNE") + 7, m.getParam (pp, "TUNE"));
            return pp;
        }
        if (voice == "modular" || voice == "reso")
        {
            const std::string kn = R.pick (r, "perc.reso", { { "metal", 3 }, { "bois", 2 }, { "choc", 2 }, { "peigne", 1 } });
            return modularStrike (m, R, r, pi, "PERC", kn, -1, "", trig, "TRIG", m.root - 9 + r.pick3 (-12, 0, 7), false);
        }

        int out;
        if (voice == "lpg")
        {
            int o = m.addModule ("VCO", pi, label ("PERC", "oscillateur"));
            m.setRange (o, "WAVE", 0, 1.5f, r.range (0, 1.5f));
            m.setRange (o, "TUNE", -12, 24, (float) r.between (-5, 19));
            int g = m.addModule ("LPG", pi, label ("PERC", "porte vactrol"));
            knob (m, R, r, g, "perc.params.DECAY", "DECAY", 0.06f, 0.3f);
            m.setRange (g, "COLOR", 0.3f, 0.9f, r.range (0.3f, 0.9f));
            m.connect (o, "MIX", g, "IN");
            m.connect (trig, trigOut, g, "CV");
            out = g;
        }
        else if (voice == "noise")
        {
            int nz = m.addModule ("NOISE", pi, label ("PERC", "bruit"));
            int f = m.addModule ("VCF", pi, label ("PERC", "filtre"));
            m.setParam (f, "MODE", 1);
            m.setRange (f, "CUTOFF", 800, 9000, r.range (1200, 7000));
            m.setRange (f, "RES", 0.3f, 0.85f, r.range (0.4f, 0.8f));
            int env = m.addModule ("ADSR", pi, label ("PERC", "enveloppe"));
            m.setParam (env, "MODE", 1);
            m.setRange (env, "DECAY", 0.03f, 0.25f, r.range (0.04f, 0.18f));
            int vca = m.addModule ("VCA", pi, label ("PERC", "VCA"));
            m.setParam (vca, "BIAS", 0);
            m.connect (nz, "WHITE", f, "IN");
            m.connect (trig, trigOut, env, "GATE");
            m.connect (f, "OUT", vca, "IN");
            m.connect (env, "ENV", vca, "CV");
            out = vca;
        }
        else
        {
            int p = m.addModule ("FMPERC", pi, label ("PERC", "percussion FM"));
            const bool tom = seqKind == "tomloop" || R.chance (r, "perc.tom", 0.3f);
            knob (m, R, r, p, "perc.params.PITCH", "PITCH", tom ? 70.0f : 150.0f, tom ? 200.0f : 900.0f);
            knob (m, R, r, p, "perc.params.RATIO", "RATIO", 0.7f, 3.5f);
            knob (m, R, r, p, "perc.params.INDEX", "INDEX", 0.1f, R.trait ("industrial") ? 1.8f : 1.0f);
            knob (m, R, r, p, "perc.params.DECAY", "DECAY", tom ? 0.12f : 0.04f, tom ? 0.35f : 0.18f);
            knob (m, R, r, p, "perc.params.SWEEP", "SWEEP", 0.0f, tom ? 0.6f : 0.3f);
            knob (m, R, r, p, "perc.params.NOISE", "NOISE", 0.0f, 0.3f);
            m.connect (trig, trigOut, p, "TRIG");
            if (seqKind == "tomloop" || R.chance (r, "perc.melodic", 0.25f))
            {
                // hauteur qui change à chaque coup : boucle de toms façon techno suédoise
                int nz = m.addModule ("NOISE", pi, label ("PERC", "hauteurs (S&H)"));
                m.connect (trig, trigOut, nz, "TRIG");
                m.connect (nz, "S&H", p, "PITCH", r.range (0.3f, 0.8f));
                m.parts[(size_t) pi].desc += " · hauteurs";
            }
            out = p;
        }
        return out;
    }

    // ---------------------------------------------------------------- phrases mélodiques
    static std::vector<float> phrase (const Model& m, Rng& r, const std::string& name, int& len)
    {
        auto d = emptySteps (16);
        len = 16;
        auto deg = [&] (int dg) { return semiOf (m, dg); };
        if (name == "acid")
        {
            for (int i = 0; i < 16; ++i)
                if (r.chance (0.72f))
                {
                    int dg = r.chance (0.4f) ? 0 : r.between (-2, 6);
                    int semi = deg (dg) + (r.chance (0.2f) ? 12 : 0);
                    setStep (d, i, semi, r.chance (0.3f), r.chance (0.25f));
                }
            setStep (d, 0, 0, true);
        }
        else if (name == "rolling")
        {
            for (int i = 0; i < 16; ++i) if (i % 4 != 0) setStep (d, i, r.chance (0.85f) ? 0 : deg (r.pick3 (4, 7, 2)));
        }
        else if (name == "electro")
        {
            static const int hits[] = { 0, 3, 6, 10, 11, 14 };
            for (int h : hits) if (h == 0 || r.chance (0.8f)) setStep (d, h, r.chance (0.6f) ? 0 : (r.chance (0.5f) ? 12 : deg (r.pick3 (2, 4, 6))), h == 0);
        }
        else if (name == "ebm")
        {
            len = 32;
            d[0] = 32;
            int second = deg (r.pick3 (3, 5, 6));
            for (int i = 0; i < 32; ++i) setStep (d, i, (i >= 16 && r.chance (0.7f)) ? second : 0, i % 4 == 0);
        }
        else if (name == "dub")
        {
            len = 32; d[0] = 32;
            setStep (d, 0, 0); setStep (d, 10, r.chance (0.5f) ? 0 : deg (4));
            setStep (d, 16, deg (r.pick3 (0, 3, 5))); if (r.chance (0.6f)) setStep (d, 27, deg (4));
        }
        else if (name == "melodic")
        {
            len = 32; d[0] = 32;
            int cur = 0;
            for (int i = 0; i < 32; i += (r.chance (0.5f) ? 2 : 4))
                if (r.chance (0.75f)) { cur = std::max (-3, std::min (9, cur + r.between (-2, 2))); setStep (d, i, deg (cur)); }
        }
        else if (name == "onenote")
        {
            for (int i = 2; i < 16; i += 4) setStep (d, i, 0);
        }
        else if (name == "arp")
        {
            static const int chordDeg[] = { 0, 2, 4, 7, 4, 2 };
            int dir = r.below (3), n = 0;
            for (int i = 0; i < 16; ++i)
            {
                int k = dir == 0 ? n % 4 : (dir == 1 ? 3 - n % 4 : n % 6);
                setStep (d, i, deg (chordDeg[k] + (k > 3 ? 0 : 0)), i % 4 == 0);
                ++n;
            }
        }
        else if (name == "berlin")
        {
            int cur = 0;
            for (int i = 0; i < 16; ++i) { cur = std::max (-2, std::min (8, cur + r.between (-2, 2))); setStep (d, i, deg (cur), i % 8 == 0); }
        }
        else if (name == "stab")
        {
            int n = r.between (2, 4);
            for (int k = 0; k < n; ++k) setStep (d, r.below (8) * 2 + (r.chance (0.6f) ? 1 : 0) , deg (r.pick3 (0, 2, 4)), r.chance (0.3f));
        }
        else // techno : contretemps qui roulent
        {
            for (int i = 2; i < 16; i += 4) setStep (d, i, 0);
            for (int i = 0; i < 16; ++i) if (i % 4 == 3 && r.chance (0.5f)) setStep (d, i, r.chance (0.5f) ? 0 : 12);
            if (r.chance (0.4f)) setStep (d, 14, deg (r.pick3 (4, 6, 3)));
        }
        return d;
    }

    // Chaîne de voix soustractive : oscillateur(s) → filtre → VCA, enveloppe
    static int subtractiveVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& key,
                                 int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, bool super, float cutLo, float cutHi)
    {
        int osc;
        if (super)
        {
            osc = m.addModule ("SUPER", pi, label (role, "supersaw"));
            m.setRange (osc, "DETUNE", 0.15f, 0.7f, r.range (0.2f, 0.6f));
            m.connect (pitchSrc, pitchOut, osc, "PITCH");
        }
        else
        {
            osc = m.addModule ("VCO", pi, label (role, "oscillateur"));
            m.setRange (osc, "WAVE", 1.6f, 3.0f, r.range (1.8f, 3.0f));
            m.setRange (osc, "PW", 0.2f, 0.8f, r.range (0.3f, 0.7f));
            m.connect (pitchSrc, pitchOut, osc, "PITCH");
        }
        int f = m.addModule ("VCF", pi, label (role, "filtre"));
        knob (m, R, r, f, key + ".cutoff", "CUTOFF", cutLo, cutHi);
        knob (m, R, r, f, key + ".res", "RES", 0.1f, R.trait ("soft") ? 0.4f : 0.7f);
        m.setRange (f, "CVAMT", 1, 4, r.range (1.5f, 3.5f));
        int env = m.addModule ("ADSR", pi, label (role, "enveloppe"));
        knob (m, R, r, env, key + ".attack", "ATTACK", 0.001f, 0.01f);
        knob (m, R, r, env, key + ".decay", "DECAY", 0.1f, 0.5f);
        knob (m, R, r, env, key + ".sustain", "SUSTAIN", 0.2f, 0.7f);
        knob (m, R, r, env, key + ".release", "RELEASE", 0.05f, 0.4f);
        int vca = m.addModule ("VCA", pi, label (role, "VCA"));
        m.setParam (vca, "BIAS", 0);
        m.connect (osc, super ? "OUT" : "MIX", f, "IN");
        m.connect (gateSrc, gateOut, env, "GATE");
        m.connect (env, "ENV", f, "CV");
        m.connect (f, "OUT", vca, "IN");
        m.connect (env, "ENV", vca, "CV");
        if (R.chance (r, key + ".lfo", 0.35f))
        {
            int l = m.addModule ("LFO", pi, label (role, "LFO filtre"));
            m.setRange (l, "RATE", 1, 6, (float) r.between (1, 5));
            m.setRange (l, "SHAPE", 0, 5, (float) r.below (6));
            m.setRange (l, "DEPTH", 0.2f, 0.8f, r.range (0.2f, 0.7f));
            m.connect (l, "OUT", f, "CV2");
        }
        return vca;
    }

    // ---------------------------------------------------------------- BASS
    static int buildBass (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        std::string ph = R.pick (r, "bass.phrase", { { "techno", 3 }, { "rolling", 2 }, { "acid", 1 }, { "electro", 1 }, { "turing", 0.4 } });
        std::string voice = R.pick (r, "bass.voice", { { "vco", 3 }, { "acid", ph == "acid" ? 4.0 : 1.0 }, { "fm", 1 }, { "sub", 1 }, { "reese", (R.trait ("industrial") || R.trait ("dark")) ? 1.2 : 0.4 } });
        if (ph == "turing" && voice == "acid") voice = "vco";   // la machine de Turing n'a pas de slide
        pi = newPart (m, "BASS", seed, "basse " + voice + " · " + ph);
        int seq;
        if (ph == "turing")
        {
            seq = m.addModule ("TURING", pi, label ("BASS", "machine de Turing"));
            m.setRange (seq, "LENGTH", 8, 16, (float) r.pick3 (8, 16, 16));
            m.setRange (seq, "LOCK", 0.8f, 1.0f, r.range (0.85f, 0.97f));
            m.setRange (seq, "RANGE", 3, 8, (float) r.between (4, 7));
            m.setRange (seq, "DENS", 0.45f, 0.9f, r.range (0.5f, 0.85f));
        }
        else
        {
            seq = m.addModule ("STEPSEQ", pi, label ("BASS", "sequenceur"));
            int len;
            m.modules[(size_t) seq].data = phrase (m, r, ph, len);
        }
        m.setParam (seq, "OCT", (float) R.pickInt (r, "bass.oct", { -1 }));
        if (R.at ("bass.div").isNumber() || R.at ("bass.div").isArray()) m.setParam (seq, "DIV", (float) R.pickInt (r, "bass.div", { 0 }));
        knob (m, R, r, seq, "bass.gate", "GATELEN", 0.25f, 0.6f);
        auto& pt = m.parts[(size_t) pi];
        pt.noteModule = seq; pt.notePitchPort = 0; pt.noteGatePort = 1;
        if (m.harmonyModule >= 0 && R.chance (r, "bass.follow", 0.6f)) m.connect (m.harmonyModule, "TRANS", seq, "TRANS");

        const std::string eng = voice == "reese" ? std::string ("classic")
                              : pickAvail (m, R, r, "bass.engine", (voice == "acid") ? Weights { { "classic", 5 }, { "ms1", 1 } }
                                                                                 : Weights { { "ms1", 3 }, { "tone", 2 }, { "classic", 2 } });
        if (eng == "ms1" || eng == "tone" || eng == "plaits")
            return engineVoice (m, R, r, pi, "BASS", eng, seq, "PITCH", seq, "GATE", -1, 0);

        if (voice == "reese")
        {
            // basse reese : trois scies qui battent lentement, sombre et large
            int rz = m.addModule ("REESE", pi, label ("BASS", "reese"));
            knob (m, R, r, rz, "bass.reese.DETUNE", "DETUNE", 0.3f, 0.85f);
            knob (m, R, r, rz, "bass.reese.MOVE", "MOVE", 0.1f, 0.6f);
            knob (m, R, r, rz, "bass.reese.CUT", "CUT", 300, 1800);
            knob (m, R, r, rz, "bass.reese.DRIVE", "DRIVE", 0.2f, R.trait ("industrial") ? 0.9f : 0.5f);
            m.setRange (rz, "SUB", 0.2f, 0.8f, r.range (0.3f, 0.7f));
            m.setRange (rz, "RES", 0.05f, 0.5f, r.range (0.1f, 0.4f));
            m.setRange (rz, "RELEASE", 0.05f, 0.5f, r.range (0.08f, 0.3f));
            m.connect (seq, "PITCH", rz, "PITCH");
            m.connect (seq, "GATE", rz, "GATE");
            return rz;
        }

        int out;
        if (voice == "acid")
        {
            int a = m.addModule ("ACID", pi, label ("BASS", "voix acid"));
            knob (m, R, r, a, "bass.acid.CUTOFF", "CUTOFF", 150, 700);
            knob (m, R, r, a, "bass.acid.RES", "RES", 0.55f, R.trait ("soft") ? 0.7f : 0.9f);
            knob (m, R, r, a, "bass.acid.ENVMOD", "ENVMOD", 0.3f, 0.8f);
            knob (m, R, r, a, "bass.acid.DECAY", "DECAY", 0.15f, 0.5f);
            knob (m, R, r, a, "bass.acid.DRIVE", "DRIVE", 0.1f, R.trait ("industrial") ? 0.8f : 0.45f);
            m.setRange (a, "WAVE", 0, 1, (float) r.below (2));
            m.connect (seq, "PITCH", a, "PITCH");
            m.connect (seq, "GATE", a, "GATE");
            m.connect (seq, "ACC", a, "ACC");
            m.connect (seq, "SLIDE", a, "SLIDE");
            out = a;
        }
        else if (voice == "fm")
        {
            int f = m.addModule ("FMVOICE", pi, label ("BASS", "voix FM"));
            m.setRange (f, "RATIO", 0.5f, 2.0f, (float) r.pick3 (1, 2, 1) * (r.chance (0.3f) ? 0.5f : 1.0f));
            knob (m, R, r, f, "bass.fm.INDEX", "INDEX", 0.3f, 1.6f);
            knob (m, R, r, f, "bass.fm.DECAY", "DECAY", 0.15f, 0.6f);
            knob (m, R, r, f, "bass.fm.IDECAY", "IDECAY", 0.03f, 0.2f);
            m.setRange (f, "FEEDBACK", 0, 0.5f, r.range (0, 0.4f));
            m.setRange (f, "SUSTAIN", 0, 0.5f, r.range (0.0f, 0.4f));
            m.connect (seq, "PITCH", f, "PITCH");
            m.connect (seq, "GATE", f, "GATE");
            out = f;
        }
        else if (voice == "sub")
        {
            int o = m.addModule ("VCO", pi, label ("BASS", "oscillateur sub"));
            m.setRange (o, "WAVE", 0, 1, r.range (0.0f, 0.6f));
            int env = m.addModule ("ADSR", pi, label ("BASS", "enveloppe"));
            m.setRange (env, "DECAY", 0.1f, 0.5f, r.range (0.15f, 0.4f));
            m.setRange (env, "SUSTAIN", 0.3f, 0.9f, r.range (0.4f, 0.8f));
            m.setRange (env, "RELEASE", 0.02f, 0.15f, 0.06f);
            int vca = m.addModule ("VCA", pi, label ("BASS", "VCA"));
            m.setParam (vca, "BIAS", 0);
            int ds = m.addModule ("DIST", pi, label ("BASS", "saturation"));
            m.setRange (ds, "DRIVE", 0, 14, r.range (2, 10));
            m.connect (seq, "PITCH", o, "PITCH");
            m.connect (seq, "GATE", env, "GATE");
            m.connect (o, "MIX", vca, "IN");
            m.connect (env, "ENV", vca, "CV");
            m.connect (vca, "OUT", ds, "IN");
            out = ds;
        }
        else
        {
            out = subtractiveVoice (m, R, r, pi, "BASS", "bass", seq, "PITCH", seq, "GATE", false, 140, 900);
            if (R.chance (r, "bass.sub", 0.4f))
            {
                // deuxième oscillateur une octave plus bas dans le même filtre
                int o2 = m.addModule ("VCO", pi, label ("BASS", "sub -12"));
                m.setParam (o2, "TUNE", -12);
                m.setRange (o2, "WAVE", 0, 1, r.range (0, 0.5f));
                m.setParam (o2, "LEVEL", 0.6f);
                m.connect (seq, "PITCH", o2, "PITCH");
                int fIdx = -1;
                for (int mi : m.parts[(size_t) pi].modules) if (m.modules[(size_t) mi].type == "VCF") fIdx = mi;
                m.connect (o2, "MIX", fIdx, "IN");
            }
        }
        return out;
    }

    // ---------------------------------------------------------------- LEAD
    static int buildLead (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        std::string ph = R.pick (r, "lead.phrase", { { "stab", 3 }, { "arp", 1 }, { "berlin", 1 }, { "random", 1 }, { "melodic", 1 }, { "turing", 0.6 }, { "arpharm", 0.5 } });
        std::string voice = R.pick (r, "lead.voice", { { "vco", 2 }, { "super", 1 }, { "fm", 2 }, { "acid", ph == "acid" ? 3.0 : 0.3 }, { "formant", (R.trait ("industrial") || R.trait ("dark")) ? 0.8 : 0.3 } });
        if ((ph == "turing" || ph == "arpharm") && voice == "acid") voice = "vco";
        pi = newPart (m, "LEAD", seed, "lead " + voice + " · " + ph);
        int seq;
        std::string pOut = "PITCH", gOut = "GATE";
        auto& pt0 = m.parts[(size_t) pi];
        (void) pt0;
        if (ph == "turing")
        {
            seq = m.addModule ("TURING", pi, label ("LEAD", "machine de Turing"));
            m.setRange (seq, "LENGTH", 5, 16, (float) R.pickInt (r, "lead.turingLen", { 8, 16, 5, 7, 12 }));
            m.setRange (seq, "LOCK", 0.7f, 1.0f, r.range (0.75f, 0.97f));
            m.setRange (seq, "RANGE", 4, 12, (float) r.between (5, 10));
            m.setRange (seq, "DENS", 0.3f, 0.85f, r.range (0.35f, 0.75f));
            m.setParam (seq, "OCT", (float) R.pickInt (r, "lead.oct", { 0, 0, 1 }));
            knob (m, R, r, seq, "lead.gate", "GATELEN", 0.2f, 0.6f);
            if (m.harmonyModule >= 0 && R.chance (r, "lead.follow", 0.7f)) m.connect (m.harmonyModule, "TRANS", seq, "TRANS");
        }
        else if (ph == "arpharm")
        {
            // arpège des notes de l'harmonie
            const int h = ensureHarmony (m, r);
            seq = m.addModule ("ARP", pi, label ("LEAD", "arpegiateur"));
            m.setRange (seq, "MODE", 0, 5, (float) r.below (5));
            m.setRange (seq, "OCTS", 1, 3, (float) r.between (1, 3));
            m.setRange (seq, "DENS", 0.6f, 1.0f, r.range (0.7f, 1.0f));
            m.setParam (seq, "DIV", (float) R.pickInt (r, "lead.arpDiv", { 0, 0, 1, 4 }));
            m.setParam (seq, "OCT", (float) R.pickInt (r, "lead.oct", { 0, 0, 1 }));
            knob (m, R, r, seq, "lead.gate", "GATELEN", 0.2f, 0.6f);
            static const char* ns[] = { "N1", "N2", "N3", "N4" };
            for (auto* nn : ns) m.connect (h, nn, seq, nn);
        }
        else if (ph == "random")
        {
            seq = m.addModule ("RANDOM", pi, label ("LEAD", "notes aleatoires"));
            std::vector<float> d (33, 0.0f);
            d[0] = (float) R.pickInt (r, "lead.randomLen", { 8, 16, 16 });
            for (int i = 0; i < 16; ++i) { d[(size_t) (1 + i * 2)] = (float) r.below (8); d[(size_t) (2 + i * 2)] = r.chance (0.6f) ? 1.0f : 0.0f; }
            m.modules[(size_t) seq].data = d;
            knob (m, R, r, seq, "lead.change", "CHANGE", 0.0f, 0.2f);
            m.setRange (seq, "DENS", 0.3f, 0.8f, r.range (0.4f, 0.75f));
            m.setParam (seq, "OCT", 0);
        }
        else
        {
            seq = m.addModule ("STEPSEQ", pi, label ("LEAD", "sequenceur"));
            int len;
            m.modules[(size_t) seq].data = phrase (m, r, ph, len);
            m.setParam (seq, "OCT", (float) R.pickInt (r, "lead.oct", { 0, 0, 1 }));
            knob (m, R, r, seq, "lead.gate", "GATELEN", ph == "melodic" ? 0.6f : 0.2f, ph == "melodic" ? 0.95f : 0.5f);
            if (m.harmonyModule >= 0 && R.chance (r, "lead.follow", 0.7f)) m.connect (m.harmonyModule, "TRANS", seq, "TRANS");
        }
        if (R.at ("lead.div").isNumber() || R.at ("lead.div").isArray()) m.setParam (seq, "DIV", (float) R.pickInt (r, "lead.div", { 0 }));
        auto& pt = m.parts[(size_t) pi];
        pt.noteModule = seq; pt.notePitchPort = 0; pt.noteGatePort = 1;

        const std::string eng = voice == "formant" ? std::string ("classic")
                              : pickAvail (m, R, r, "lead.engine", voice == "acid" ? Weights { { "classic", 5 }, { "ms1", 1 } }
                                                                                : Weights { { "ms1", 3 }, { "tone", 2 }, { "classic", 2 } });
        if (eng == "ms1" || eng == "tone" || eng == "plaits")
            return engineVoice (m, R, r, pi, "LEAD", eng, seq, pOut, seq, gOut, -1, 0);

        if (voice == "formant")
        {
            // voix sombre qui chante les notes, la voyelle bouge avec un LFO en pas
            int fm = m.addModule ("FORMANT", pi, label ("LEAD", "voix sombre"));
            m.setRange (fm, "ATTACK", 0.005f, 0.08f, r.range (0.01f, 0.05f));
            m.setRange (fm, "RELEASE", 0.1f, 0.8f, r.range (0.15f, 0.5f));
            m.setRange (fm, "VOWEL", 0, 4, r.range (0.0f, 3.0f));
            knob (m, R, r, fm, "lead.formant.DARK", "DARK", 0.3f, 0.9f);
            m.setRange (fm, "BUZZ", 0.2f, 0.9f, r.range (0.3f, 0.8f));
            m.setRange (fm, "CHOIR", 0.0f, 0.5f, r.range (0.0f, 0.35f));
            m.setRange (fm, "BREATH", 0.05f, 0.4f, r.range (0.08f, 0.3f));
            m.setRange (fm, "DRIVE", 0.0f, 0.7f, r.range (0.1f, R.trait ("industrial") ? 0.7f : 0.35f));
            m.setParam (fm, "TUNE", 12);
            m.connect (seq, pOut, fm, "PITCH");
            m.connect (seq, gOut, fm, "GATE");
            return fm;
        }

        if (voice == "acid")
        {
            int a = m.addModule ("ACID", pi, label ("LEAD", "voix acid"));
            knob (m, R, r, a, "lead.acid.CUTOFF", "CUTOFF", 300, 1500);
            m.setRange (a, "RES", 0.5f, 0.9f, r.range (0.55f, 0.85f));
            m.setRange (a, "ENVMOD", 0.3f, 0.8f, r.range (0.3f, 0.8f));
            m.connect (seq, pOut, a, "PITCH");
            m.connect (seq, gOut, a, "GATE");
            if (ph != "random") { m.connect (seq, "ACC", a, "ACC"); m.connect (seq, "SLIDE", a, "SLIDE"); }
            return a;
        }
        if (voice == "fm")
        {
            int f = m.addModule ("FMVOICE", pi, label ("LEAD", "voix FM"));
            m.setRange (f, "RATIO", 0.5f, 7.0f, (float) r.pick3 (2, 3, 7) * (r.chance (0.3f) ? 0.5f : 1.0f));
            knob (m, R, r, f, "lead.fm.INDEX", "INDEX", 0.3f, 1.8f);
            knob (m, R, r, f, "lead.fm.DECAY", "DECAY", 0.1f, 0.8f);
            knob (m, R, r, f, "lead.fm.IDECAY", "IDECAY", 0.03f, 0.4f);
            m.setRange (f, "FEEDBACK", 0, 0.6f, r.range (0, 0.5f));
            m.connect (seq, pOut, f, "PITCH");
            m.connect (seq, gOut, f, "GATE");
            return f;
        }
        return subtractiveVoice (m, R, r, pi, "LEAD", "lead", seq, pOut, seq, gOut, voice == "super", 600, 4500);
    }

    // ---------------------------------------------------------------- CHORD / PAD
    static int ensureHarmony (Model& m, Rng& r)
    {
        if (m.harmonyModule >= 0) return m.harmonyModule;
        int h = m.addModule ("HARMONY", -1, "Harmonie");
        m.harmonyModule = h;
        static const std::vector<std::vector<int>> defs { { 0, 5, 3, 4 }, { 0, 6, 5, 6 }, { 0, 3, 0, 4 }, { 0, 0, 3, 3 } };
        auto& prog = defs[(size_t) r.below ((int) defs.size())];
        auto& d = m.modules[(size_t) h].data;
        d = { (float) prog.size(), 2.0f };
        for (int x : prog) d.push_back ((float) x);
        return h;
    }

    static int buildChordPad (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
    {
        const bool pad = role == "PAD";
        const std::string key = pad ? "pad" : "chord";
        // l'harmonie est un module global : il doit exister avant la partie
        int h = ensureHarmony (m, r);
        std::string rhythm = pad ? "sustain" : R.pick (r, "chord.rhythm", { { "offbeat", 2 }, { "stab", 2 }, { "dub", 1 }, { "sustain", 1 } });
        std::string voice = R.pick (r, key + ".voice", pad ? Weights { { "drift", 3 }, { "super", 1 }, { "choir", (R.trait ("industrial") || R.trait ("dark")) ? 1.2 : 0.4 } }
                                                         : Weights { { "drift", 1 }, { "triad", 2 }, { "choir", 0.25 } });
        pi = newPart (m, role, seed, (pad ? "nappe " : "accords ") + voice + " · " + rhythm);

        // déclenchement : motif rythmique, ou porte tenue (gate) pour les nappes
        int seq = m.addModule ("TRIGSEQ", pi, label (role, "rythme"));
        std::vector<float> d (65, 0.0f);
        int len = 16;
        if (rhythm == "offbeat") { for (int i = 2; i < 16; i += 4) d[(size_t) i + 1] = 1.0f; }
        else if (rhythm == "stab") { int n = r.between (2, 4); for (int k = 0; k < n; ++k) d[(size_t) (r.below (16) + 1)] = r.range (0.6f, 1.0f); d[1] = 0; }
        else if (rhythm == "dub") { len = 32; d[(size_t) (r.pick3 (2, 3, 6) + 1)] = 1.0f; d[(size_t) (r.pick3 (18, 19, 22) + 1)] = 0.8f; }
        else { len = 2; d[1] = 1.0f; d[2] = 1.0f; }
        d[0] = (float) len;
        m.modules[(size_t) seq].data = d;
        if (rhythm == "sustain") { m.setParam (seq, "DIV", 6.0f); m.setParam (seq, "GATELEN", 0.95f); }
        auto& pt = m.parts[(size_t) pi];
        pt.noteModule = seq; pt.noteGatePort = 1; pt.notePitchPort = -1;
        pt.chordModule = h;

        const std::string eng = voice == "choir" ? std::string ("classic")
                              : pickAvail (m, R, r, key + ".engine", pad ? Weights { { "ms1", 3 }, { "tone", 1 }, { "classic", 1 } }
                                                                      : Weights { { "ms1", 2 }, { "tone", 2 }, { "classic", 1 } });
        if (voice == "choir")
        {
            // choeur sombre : deux voix de formants sur la fondamentale et la quinte de l'accord
            int mix = m.addModule ("VCA", pi, label (role, "choeur"));
            m.setParam (mix, "GAIN", 0); m.setParam (mix, "BIAS", 0.6f);
            const float vowel = r.range (0.0f, 2.5f);
            static const char* ns[] = { "N1", "N3" };
            for (int v = 0; v < 2; ++v)
            {
                int fm = m.addModule ("FORMANT", pi, label (role, std::string ("voix ") + ns[v]));
                m.setRange (fm, "VOWEL", 0, 4, vowel + r.range (-0.3f, 0.3f));
                knob (m, R, r, fm, key + ".choir.DARK", "DARK", 0.4f, 1.0f);
                m.setRange (fm, "CHOIR", 0.4f, 1.0f, r.range (0.5f, 0.9f));
                m.setRange (fm, "BREATH", 0.1f, 0.5f, r.range (0.15f, 0.4f));
                m.setRange (fm, "BUZZ", 0.0f, 0.6f, r.range (0.1f, 0.5f));
                const bool held = pad || rhythm == "sustain";
                m.setRange (fm, "ATTACK", held ? 0.4f : 0.005f, held ? 2.5f : 0.05f, held ? r.range (0.6f, 2.0f) : 0.01f);
                m.setRange (fm, "RELEASE", held ? 1.0f : 0.15f, held ? 5.0f : 1.2f, held ? r.range (1.5f, 4.0f) : r.range (0.2f, 0.8f));
                m.connect (h, ns[v], fm, "PITCH");
                m.connect (seq, "GATE", fm, "GATE");
                m.connect (fm, "OUT", mix, "IN");
            }
            // la voyelle glisse lentement
            int l = m.addModule ("LFO", pi, label (role, "LFO voyelle"));
            m.setRange (l, "RATE", 0, 2, (float) r.between (0, 1));
            m.setRange (l, "DEPTH", 0.2f, 0.7f, r.range (0.3f, 0.6f));
            for (int mi : m.parts[(size_t) pi].modules) if (m.modules[(size_t) mi].type == "FORMANT") m.connect (l, "OUT", mi, "VOWEL", 0.5f);
            m.parts[(size_t) pi].desc += " · choeur sombre";
            return mix;
        }
        if (eng == "ms1" || eng == "tone" || eng == "plaits")
        {
            const bool held = pad || rhythm == "sustain";
            return engineVoice (m, R, r, pi, role, eng, -1, "", seq, "GATE", h, 0,
                                held ? std::vector<std::string> { "PADS", "TEXTURES", "VOCAL" } : std::vector<std::string> { "PLUCKS", "ARPS", "LEADS" },
                                held ? std::vector<std::string> { "PAD", "STRINGS" } : std::vector<std::string> { "KEYS", "PLUCK", "BELL" });
        }

        int src;
        if (voice == "triad")
        {
            int mix = m.addModule ("VCA", pi, label (role, "melange"));
            m.setParam (mix, "GAIN", 0); m.setParam (mix, "BIAS", 0.5f);
            float wave = r.range (1.8f, 3.0f);
            static const char* ns[] = { "N1", "N2", "N3" };
            for (int v = 0; v < 3; ++v)
            {
                int o = m.addModule ("VCO", pi, label (role, std::string ("osc ") + ns[v]));
                m.setRange (o, "WAVE", 1.5f, 3.0f, wave);
                m.setRange (o, "FINE", -0.1f, 0.1f, r.range (-0.06f, 0.06f));
                m.connect (h, ns[v], o, "PITCH");
                m.connect (o, "MIX", mix, "IN");
            }
            src = mix;
        }
        else if (voice == "super")
        {
            src = m.addModule ("SUPER", pi, label (role, "supersaw"));
            m.setRange (src, "DETUNE", 0.2f, 0.8f, r.range (0.3f, 0.7f));
            m.connect (h, "N1", src, "PITCH");
        }
        else
        {
            src = m.addModule ("DRIFT", pi, label (role, "nappe 4 voix"));
            m.setRange (src, "DETUNE", 0.2f, 0.9f, r.range (0.3f, 0.8f));
            m.setRange (src, "BRIGHT", 0.2f, 0.8f, r.range (0.25f, 0.7f));
            m.setRange (src, "DRIFT", 0.2f, 1.0f, r.range (0.3f, 0.9f));
            static const char* ps[] = { "P1", "P2", "P3", "P4" };
            static const char* ns[] = { "N1", "N2", "N3", "N4" };
            for (int v = 0; v < 4; ++v) m.connect (h, ns[v], src, ps[v]);
        }

        int f = m.addModule ("VCF", pi, label (role, "filtre"));
        knob (m, R, r, f, key + ".cutoff", "CUTOFF", pad ? 500.0f : 700.0f, pad ? 2500.0f : 4000.0f);
        knob (m, R, r, f, key + ".res", "RES", 0.05f, 0.45f);
        int env = m.addModule ("ADSR", pi, label (role, "enveloppe"));
        if (pad || rhythm == "sustain")
        {
            m.setRange (env, "ATTACK", 0.3f, 2.5f, r.range (0.5f, 2.0f));
            m.setRange (env, "DECAY", 0.5f, 3.0f, r.range (0.8f, 2.0f));
            m.setRange (env, "SUSTAIN", 0.5f, 1.0f, r.range (0.6f, 0.9f));
            m.setRange (env, "RELEASE", 0.8f, 4.0f, r.range (1.0f, 3.0f));
        }
        else
        {
            m.setRange (env, "ATTACK", 0.001f, 0.02f, 0.003f);
            m.setRange (env, "DECAY", 0.08f, 0.6f, r.range (0.1f, rhythm == "dub" ? 0.6f : 0.3f));
            m.setRange (env, "SUSTAIN", 0.0f, 0.4f, r.range (0.0f, 0.3f));
            m.setRange (env, "RELEASE", 0.05f, 0.5f, r.range (0.08f, 0.3f));
        }
        int vca = m.addModule ("VCA", pi, label (role, "VCA"));
        m.setParam (vca, "BIAS", 0);
        m.connect (src, "OUT", f, "IN");
        m.connect (seq, "GATE", env, "GATE");
        m.connect (env, "ENV", f, "CV", 0.6f);
        m.connect (f, "OUT", vca, "IN");
        m.connect (env, "ENV", vca, "CV");
        if (pad || R.chance (r, key + ".lfo", 0.5f))
        {
            int l = m.addModule ("LFO", pi, label (role, "LFO filtre"));
            m.setRange (l, "RATE", 0, 4, (float) r.between (0, 3));
            m.setRange (l, "SHAPE", 0, 5, (float) r.pick3 (0, 1, 5));
            m.setRange (l, "DEPTH", 0.2f, 0.9f, r.range (0.3f, 0.8f));
            m.connect (l, "OUT", f, "CV2");
        }
        return vca;
    }

    // ---------------------------------------------------------------- ATMOS
    // Choeur sombre tenu (1.2.0) : voix de formants sur une note tenue, voyelle qui dérive
    static int choirTexture (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
    {
        pi = newPart (m, role, seed, std::string (role == "DRONE" ? "drone" : "atmos") + " · choeur sombre");
        const int hold = holdSource (m, pi, role, role == "DRONE" ? -1 : 0);
        int fm = m.addModule ("FORMANT", pi, label (role, "choeur sombre"));
        m.setRange (fm, "VOWEL", 0, 4, r.range (0.0f, 2.0f));
        knob (m, R, r, fm, lowerS (role) + ".choir.DARK", "DARK", 0.5f, 1.0f);
        m.setRange (fm, "CHOIR", 0.5f, 1.0f, r.range (0.6f, 1.0f));
        m.setRange (fm, "BREATH", 0.15f, 0.7f, r.range (0.2f, 0.6f));
        m.setRange (fm, "BUZZ", 0.0f, 0.7f, r.range (0.1f, 0.6f));
        m.setRange (fm, "ATTACK", 1.0f, 3.0f, r.range (1.2f, 2.8f));
        m.setRange (fm, "RELEASE", 2.0f, 6.0f, r.range (2.5f, 5.0f));
        m.setRange (fm, "DRIVE", 0.0f, 0.6f, r.range (0.05f, R.trait ("industrial") ? 0.6f : 0.25f));
        m.setParam (fm, "TUNE", role == "DRONE" ? -12.0f : 0.0f);
        m.setParam (hold, "GATELEN", 1.0f);
        m.connect (hold, "PITCH", fm, "PITCH");
        m.connect (hold, "GATE", fm, "GATE");
        int l = m.addModule ("MACRO", pi, label (role, "voyelle lente"));
        m.connect (l, "OUT", fm, "VOWEL", 0.7f);
        return fm;
    }

    // ================================================================ pistes liées (1.2.0)
    // Retire les notes d'une piste là où une autre frappe (la basse laisse la place au kick...)
    static void avoidSteps (Model& m, int target, int source)
    {
        if (target < 0 || source < 0 || target >= (int) m.parts.size() || source >= (int) m.parts.size()) return;
        const auto mask = drumMask (m, m.parts[(size_t) source].role.c_str());
        auto& pt = m.parts[(size_t) target];
        if (pt.noteModule < 0) return;
        const auto& type = m.modules[(size_t) pt.noteModule].type;
        if (type != "STEPSEQ" && type != "TRIGSEQ") return;
        if (m.modules[(size_t) pt.noteModule].p.empty() || std::lround (m.getParam (pt.noteModule, "DIV")) != 0) return;   // seulement en doubles croches
        auto fix = [&] (std::vector<float>& d)
        {
            if (d.empty()) return;
            const int len = std::max (1, std::min (64, (int) d[0]));
            int left = 0;
            for (int i = 0; i < len; ++i) left += type == "STEPSEQ" ? (d.size() > (size_t) (1 + i * 4) && d[(size_t) (1 + i * 4)] > 0.5f) : (d.size() > (size_t) i + 1 && d[(size_t) i + 1] > 0.0f);
            for (int i = 0; i < len && left > 2; ++i)
            {
                if (mask[(size_t) (i % 16)] < 0.5f) continue;
                if (type == "STEPSEQ") { const size_t k = 1 + (size_t) i * 4; if (k < d.size() && d[k] > 0.5f) { d[k] = 0.0f; --left; } }
                else { const size_t k = (size_t) i + 1; if (k < d.size() && d[k] > 0.0f) { d[k] = 0.0f; --left; } }
            }
        };
        fix (m.modules[(size_t) pt.noteModule].data);
        for (size_t k = 0; k < pt.modules.size(); ++k)
            if (pt.modules[k] == pt.noteModule)
                for (auto& sl : pt.slots) if (k < sl.data.size()) fix (sl.data[k]);
    }

    static void linkTracks (Model& m, const Recipe& R, Rng& r)
    {
        m.links.clear();
        auto all = [&] (std::initializer_list<const char*> roles)
        {
            std::vector<int> v;
            for (size_t i = 0; i < m.parts.size(); ++i)
                for (auto* ro : roles) if (m.parts[i].role == ro) { v.push_back ((int) i); break; }
            return v;
        };
        auto pick = [&] (const std::vector<int>& v) { return v.empty() ? -1 : v[(size_t) r.below ((int) v.size())]; };
        auto add = [&] (int from, int to, int kind, float lo, float hi)
        {
            if (from < 0 || to < 0 || from == to) return;
            for (auto& l : m.links) if (l.to == to && l.kind == kind) return;
            m.links.push_back ({ from, to, kind, r.range (lo, hi) });
        };
        const auto kicks = all ({ "KICK" });
        // pompe : une nappe, un atmos ou des accords qui respirent sur le kick
        if (! kicks.empty() && R.chance (r, "links.duck", 0.45f)) add (kicks[0], pick (all ({ "PAD", "ATMOS", "CHORD", "DRONE", "LEAD" })), 0, 0.45f, 0.85f);
        // hachée : un son tenu découpé par les hats ou une perc
        if (R.chance (r, "links.gate", 0.3f)) add (pick (all ({ "HAT", "PERC", "CLAP" })), pick (all ({ "PAD", "ATMOS", "DRONE", "CHORD" })), 1, 0.5f, 0.85f);
        // répond : le lead joue dans les trous de la basse, une perc répond à l'autre
        if (R.chance (r, "links.answer", 0.3f))
        {
            const auto percs = all ({ "PERC" });
            if (percs.size() >= 2 && r.chance (0.5f)) add (percs[0], percs[1], 2, 0.6f, 0.95f);
            else add (pick (all ({ "BASS" })), pick (all ({ "LEAD", "CHORD" })), 2, 0.5f, 0.9f);
        }
        // la basse laisse la place au kick
        const auto basses = all ({ "BASS" });
        if (! kicks.empty() && ! basses.empty() && ! m.parts[(size_t) basses[0]].notesFixed && R.chance (r, "bass.avoidKick", 0.3f)) avoidSteps (m, basses[0], kicks[0]);
    }

    static int buildAtmos (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        const std::string eng = pickAvail (m, R, r, "atmos.engine", { { "modular", 3 }, { "classic", 2 }, { "tone", 0.7 }, { "choir", (R.trait ("industrial") || R.trait ("dark")) ? 1.0 : 0.4 } });
        if (eng == "choir") return choirTexture (m, R, r, pi, seed, "ATMOS");
        if (eng == "modular" || eng == "tone" || eng == "plaits")
        {
            pi = newPart (m, "ATMOS", seed, "atmos");
            int hold = holdSource (m, pi, "ATMOS", 0);
            if (eng == "plaits") return engineVoice (m, R, r, pi, "ATMOS", "plaits", hold, "PITCH", hold, "GATE", -1, 0);
            if (eng == "tone") m.setParam (hold, "GATELEN", 0.95f); // relancé à chaque mesure : les sons qui ne tiennent pas rejouent
            if (eng == "tone") return engineVoice (m, R, r, pi, "ATMOS", "tone", hold, "PITCH", hold, "GATE", -1, 0, {}, { "PAD", "FX", "STRINGS" });
            return modularTexture (m, R, r, pi, "ATMOS", hold, 0);
        }
        std::string kind = R.pick (r, "atmos.kind", { { "noise", 2 }, { "dust", 2 }, { "crush", 1 } });
        pi = newPart (m, "ATMOS", seed, "atmos · " + kind);
        if (kind == "dust")
        {
            int e = m.addModule ("EUCLID", pi, label ("ATMOS", "poussiere"));
            int steps = r.pick3 (7, 11, 13);
            m.setRange (e, "STEPS", (float) steps, (float) steps, (float) steps);
            m.setRange (e, "HITS", 1, 4, (float) r.between (1, 3));
            m.setParam (e, "DIV", 3);
            m.parts[(size_t) pi].noteModule = e;
            int nz = m.addModule ("NOISE", pi, label ("ATMOS", "bruit"));
            int g = m.addModule ("LPG", pi, label ("ATMOS", "porte"));
            m.setRange (g, "DECAY", 0.02f, 0.12f, r.range (0.03f, 0.08f));
            m.setRange (g, "COLOR", 0.4f, 1.0f, r.range (0.5f, 1.0f));
            m.connect (nz, "WHITE", g, "IN");
            m.connect (e, "TRIG", g, "CV");
            return g;
        }
        if (kind == "crush")
        {
            int rs = m.addModule ("RANDOM", pi, label ("ATMOS", "notes"));
            std::vector<float> d (33, 0.0f);
            d[0] = 16;
            for (int i = 0; i < 16; ++i) { d[(size_t) (1 + i * 2)] = (float) r.below (10); d[(size_t) (2 + i * 2)] = 1.0f; }
            m.modules[(size_t) rs].data = d;
            m.setParam (rs, "DIV", 1);
            m.setParam (rs, "OCT", 1);
            m.setRange (rs, "CHANGE", 0.1f, 0.6f, r.range (0.2f, 0.5f));
            m.parts[(size_t) pi].noteModule = rs;
            m.parts[(size_t) pi].notePitchPort = 0; m.parts[(size_t) pi].noteGatePort = 1;
            int o = m.addModule ("VCO", pi, label ("ATMOS", "oscillateur"));
            m.setParam (o, "WAVE", 0.5f);
            m.setParam (o, "LEVEL", 0.4f);
            int c = m.addModule ("CRUSH", pi, label ("ATMOS", "crusher"));
            m.setRange (c, "BITS", 3, 8, r.range (3, 7));
            m.setRange (c, "RATE", 4, 24, (float) r.between (6, 20));
            m.connect (rs, "PITCH", o, "PITCH");
            m.connect (o, "MIX", c, "IN");
            return c;
        }
        int nz = m.addModule ("NOISE", pi, label ("ATMOS", "bruit"));
        int f = m.addModule ("VCF", pi, label ("ATMOS", "filtre"));
        m.setParam (f, "MODE", 1);
        m.setRange (f, "CUTOFF", 300, 5000, r.range (400, 3000));
        m.setRange (f, "RES", 0.4f, 0.9f, r.range (0.5f, 0.85f));
        int l = m.addModule ("LFO", pi, label ("ATMOS", "LFO"));
        m.setRange (l, "RATE", 0, 3, (float) r.below (4));
        m.setParam (l, "SHAPE", 5);
        int vca = m.addModule ("VCA", pi, label ("ATMOS", "VCA"));
        m.setParam (vca, "BIAS", 0.15f); m.setParam (vca, "GAIN", 0.5f);
        m.connect (nz, "PINK", f, "IN");
        m.connect (l, "OUT", f, "CV", 0.7f);
        m.connect (f, "OUT", vca, "IN");
        m.connect (l, "UNI", vca, "CV");
        m.parts[(size_t) pi].noteModule = -1;
        return vca;
    }

    // ---------------------------------------------------------------- DRONE
    static int buildDrone (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        const std::string eng = pickAvail (m, R, r, "drone.engine", { { "modular", 3 }, { "classic", 2 }, { "tone", 1 }, { "choir", (R.trait ("industrial") || R.trait ("dark")) ? 1.0 : 0.4 } });
        if (eng == "choir") return choirTexture (m, R, r, pi, seed, "DRONE");
        if (eng == "modular" || eng == "tone" || eng == "plaits")
        {
            pi = newPart (m, "DRONE", seed, "drone");
            int hold = holdSource (m, pi, "DRONE", -1);
            if (eng == "plaits") return engineVoice (m, R, r, pi, "DRONE", "plaits", hold, "PITCH", hold, "GATE", -1, 0);
            if (eng == "tone") m.setParam (hold, "GATELEN", 0.95f); // relancé à chaque mesure : les sons qui ne tiennent pas rejouent
            if (eng == "tone") return engineVoice (m, R, r, pi, "DRONE", "tone", hold, "PITCH", hold, "GATE", -1, 0, {}, { "PAD", "STRINGS", "BASS" });
            return modularTexture (m, R, r, pi, "DRONE", hold, -1);
        }
        std::string kind = R.pick (r, "drone.kind", { { "fold", 2 }, { "fm", 1 }, { "pulse", 1 } });
        pi = newPart (m, "DRONE", seed, "drone · " + kind);
        int o = m.addModule ("VCO", pi, label ("DRONE", "oscillateur"));
        if (m.harmonyModule >= 0 && r.chance (0.6f)) m.connect (m.harmonyModule, "ROOT", o, "PITCH");
        else m.setParam (o, "TUNE", (float) (m.root - 12 - (m.root > 6 ? 12 : 0)));
        int l = m.addModule ("LFO", pi, label ("DRONE", "LFO lent"));
        m.setRange (l, "RATE", 0, 3, (float) r.below (3));
        m.setParam (l, "SHAPE", 5);
        int out;
        if (kind == "fm")
        {
            int o2 = m.addModule ("VCO", pi, label ("DRONE", "modulateur"));
            m.setParam (o2, "WAVE", 0);
            m.setRange (o2, "TUNE", -12, 19, (float) r.pick3 (7, 12, 19));
            m.setParam (o, "WAVE", 0);
            m.setRange (o, "FMAMT", 0.1f, 1.2f, r.range (0.2f, 0.8f));
            m.connect (o2, "SIN", o, "FM");
            m.connect (l, "OUT", o, "FM", 0.3f);
            out = o;
        }
        else if (kind == "pulse")
        {
            m.setParam (o, "WAVE", 3);
            m.connect (l, "OUT", o, "PWM");
            int f = m.addModule ("VCF", pi, label ("DRONE", "filtre"));
            m.setRange (f, "CUTOFF", 120, 1200, r.range (150, 800));
            m.setRange (f, "RES", 0.2f, 0.8f, r.range (0.3f, 0.7f));
            m.connect (o, "MIX", f, "IN");
            m.connect (l, "OUT", f, "CV", 0.6f);
            out = f;
        }
        else
        {
            m.setParam (o, "WAVE", 1.2f);
            int fo = m.addModule ("FOLD", pi, label ("DRONE", "replieur"));
            m.setRange (fo, "AMOUNT", 0.1f, 0.8f, r.range (0.2f, 0.7f));
            m.connect (o, "MIX", fo, "IN");
            m.connect (l, "OUT", fo, "CV");
            int f = m.addModule ("VCF", pi, label ("DRONE", "filtre"));
            m.setRange (f, "CUTOFF", 200, 3000, r.range (300, 1500));
            m.connect (fo, "OUT", f, "IN");
            out = f;
        }
        int vca = m.addModule ("VCA", pi, label ("DRONE", "VCA"));
        m.setParam (vca, "BIAS", 0.35f); m.setParam (vca, "GAIN", 0.35f);
        m.connect (out, outName (m, out), vca, "IN");
        m.connect (l, "UNI", vca, "CV");
        m.parts[(size_t) pi].noteModule = -1;
        return vca;
    }

    // ---------------------------------------------------------------- FX
    static int buildFx (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
    {
        const std::string eng = pickAvail (m, R, r, "fx.engine", { { "modular", 3 }, { "classic", 2 }, { "tone", 1 } });
        if (eng == "modular" || eng == "tone" || eng == "plaits")
        {
            pi = newPart (m, "FX", seed, "fx");
            int seq = m.addModule ("TRIGSEQ", pi, label ("FX", "declenchements"));
            std::vector<float> d (65, 0.0f);
            m.parts[(size_t) pi].noteModule = seq;
            if (eng == "tone" || eng == "plaits")
            {
                // un son long toutes les 4 ou 8 mesures
                d[0] = (float) r.pick3 (4, 8, 8);
                d[(size_t) (r.below ((int) d[0]) + 1)] = 1.0f;
                m.modules[(size_t) seq].data = d;
                m.setParam (seq, "DIV", 6);
                m.setParam (seq, "GATELEN", 0.9f);
                return engineVoice (m, R, r, pi, "FX", eng, -1, "", seq, "GATE", -1, 0, {}, { "FX" });
            }
            d[0] = 32;
            for (int k = 0, n = r.between (1, 3); k < n; ++k) d[(size_t) (r.below (32) + 1)] = 1.0f;
            m.modules[(size_t) seq].data = d;
            const std::string kn = R.pick (r, "fx.reso", { { "metal", 2 }, { "peigne", 2 }, { "choc", 1 } });
            return modularStrike (m, R, r, pi, "FX", kn, -1, "", seq, "TRIG", m.root - 9 + r.pick3 (-12, 0, 12), true);
        }
        std::string kind = R.pick (r, "fx.kind", { { "riser", 2 }, { "zap", 2 }, { "sweep", 1 } });
        pi = newPart (m, "FX", seed, "fx · " + kind);
        if (kind == "zap")
        {
            int seq = m.addModule ("TRIGSEQ", pi, label ("FX", "declenchements"));
            std::vector<float> d (65, 0.0f);
            d[0] = 32;
            int n = r.between (1, 3);
            for (int k = 0; k < n; ++k) d[(size_t) (r.below (32) + 1)] = 1.0f;
            m.modules[(size_t) seq].data = d;
            m.parts[(size_t) pi].noteModule = seq;
            int f = m.addModule ("FMVOICE", pi, label ("FX", "zap FM"));
            m.setRange (f, "SWEEP", 0.8f, 2.0f, r.range (1.0f, 2.0f));
            m.setRange (f, "TUNE", -12, 24, (float) r.between (0, 24));
            m.setRange (f, "RATIO", 1, 7, r.range (1.5f, 6.0f));
            m.setRange (f, "INDEX", 0.5f, 3, r.range (0.8f, 2.5f));
            m.setRange (f, "DECAY", 0.05f, 0.3f, r.range (0.06f, 0.2f));
            m.connect (seq, "TRIG", f, "GATE");
            return f;
        }
        int src;
        if (kind == "riser")
        {
            src = m.addModule ("NOISE", pi, label ("FX", "bruit"));
        }
        else
        {
            src = m.addModule ("VCO", pi, label ("FX", "oscillateur"));
            m.setParam (src, "WAVE", 2);
            m.setParam (src, "TUNE", (float) (m.root - 12));
        }
        int l = m.addModule ("LFO", pi, label ("FX", "montee"));
        m.setRange (l, "RATE", 0, 2, (float) r.below (3));
        m.setParam (l, "SHAPE", 2);
        int f = m.addModule ("VCF", pi, label ("FX", "filtre"));
        m.setParam (f, "MODE", kind == "riser" ? 1.0f : 0.0f);
        m.setRange (f, "CUTOFF", 200, 2000, r.range (300, 1200));
        m.setRange (f, "RES", 0.4f, 0.9f, r.range (0.5f, 0.85f));
        m.setRange (f, "CVAMT", 2, 5, r.range (3, 5));
        // la scie du LFO descend : on l'inverse (câble à -1) pour obtenir une montée,
        // le VCA part de 1 et reçoit -UNI*0.9 → volume qui monte de 0.1 à 1
        int vca = m.addModule ("VCA", pi, label ("FX", "VCA"));
        m.setParam (vca, "BIAS", 1.0f); m.setParam (vca, "GAIN", 0.9f);
        m.connect (src, kind == "riser" ? "WHITE" : "MIX", f, "IN");
        m.connect (l, "OUT", f, "CV", -1.0f);
        m.connect (f, "OUT", vca, "IN");
        m.connect (l, "UNI", vca, "CV", -1.0f);
        m.parts[(size_t) pi].noteModule = -1;
        return vca;
    }

    // Change le type d'un module en gardant les réglages de même nom (mêmes prises : VCF → FILTER, VCO → OSC)
    static void retype (Model& m, int k, const char* type)
    {
        auto* od = findModule (m.modules[(size_t) k].type);
        auto* nd = findModule (type);
        if (! od || ! nd) return;
        auto& ms = m.modules[(size_t) k];
        std::vector<float> p;
        std::vector<std::pair<float, float>> rg;
        auto conv = [&] (const std::vector<float>& src, std::vector<float>& dst)
        {
            dst.clear();
            for (auto& pd : nd->params)
            {
                const int o = od->param (pd.name);
                dst.push_back (o >= 0 && o < (int) src.size() ? clampf (src[(size_t) o], pd.min, pd.max) : pd.def);
            }
        };
        conv (ms.p, p);
        for (auto& pd : nd->params)
        {
            const int o = od->param (pd.name);
            if (o >= 0 && o < (int) ms.range.size()) rg.emplace_back (clampf (ms.range[(size_t) o].first, pd.min, pd.max), clampf (ms.range[(size_t) o].second, pd.min, pd.max));
            else rg.emplace_back (pd.def, pd.def);
        }
        // variantes déjà prises (changement à la main)
        if (ms.part >= 0)
        {
            auto& pt = m.parts[(size_t) ms.part];
            for (size_t j = 0; j < pt.modules.size(); ++j)
                if (pt.modules[j] == k)
                    for (auto& sl : pt.slots)
                        if (j < sl.p.size() && ! sl.p[j].empty()) { std::vector<float> np; conv (sl.p[j], np); sl.p[j] = np; }
        }
        ms.type = type;
        ms.p = p;
        ms.range = rg;
    }

    static float noteHz (int midi) { return 440.0f * std::pow (2.0f, (float) (midi - 69) / 12.0f); }

    // MODULAR éclaté : une excitation (bois, métal, choc...) qui frappe un résonateur à deux corps
    static int modularStrike (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& kn,
                              int pitchSrc, const std::string& pitchOut, int trigSrc, const std::string& trigOut, int tuneSemis, bool longTail)
    {
        std::vector<std::string> cats = kn == "bois" ? std::vector<std::string> { "Bois et cordes" }
                                      : kn == "metal" ? std::vector<std::string> { "Metaux" }
                                      : kn == "choc" ? std::vector<std::string> { "Classiques" }
                                                     : std::vector<std::string> { "Metaux", "Classiques", "Bois et cordes" };
        const int exc = bankPick (r, "EXCITER", strings (R, lowerS (role) + ".excitations", cats));
        const bool ind = R.trait ("industrial");
        int ex = m.addModule ("EXCITER", pi, label (role, "excitation " + bankName ("EXCITER", exc)));
        m.setParam (ex, "EXC", (float) exc);
        m.setRange (ex, "DECAY", 0.05f, 0.8f, r.range (0.08f, 0.4f));
        m.setRange (ex, "TONE", 2000, 16000, r.range (4000, 14000));
        m.setRange (ex, "START", 0.0f, 0.3f, r.chance (0.3f) ? r.range (0.0f, 0.2f) : 0.0f);
        m.setRange (ex, "TUNE", -5, 5, (float) r.between (-3, 3));
        m.connect (trigSrc, trigOut, ex, "TRIG");
        if (pitchSrc >= 0) m.connect (pitchSrc, pitchOut, ex, "PITCH");

        int rs = m.addModule ("RESONATOR", pi, label (role, "resonateur " + kn));
        float dlo = 0.3f, dhi = 1.5f;
        if (kn == "bois") { dlo = 0.12f; dhi = 0.7f; }
        else if (kn == "choc") { dlo = 0.06f; dhi = 0.35f; }
        else if (kn == "metal") { dlo = 0.4f; dhi = 2.5f; }
        if (longTail) { dlo *= 2.0f; dhi = std::min (8.0f, dhi * 3.0f); }
        const float dec = r.range (dlo, dhi);
        m.setRange (rs, "DECAY", dlo, dhi, dec);
        m.setRange (rs, "DECAY2", dlo, dhi * 1.3f, dec * r.range (0.8f, 1.4f));
        m.setRange (rs, "BRIGHT", 0.3f, 0.95f, r.range (0.45f, 0.9f));
        m.setRange (rs, "POS", 0.05f, 0.45f, r.range (0.1f, 0.35f));
        // métal et peigne : second corps inharmonique ; bois : octave ou quinte
        const float det = kn == "bois" ? (float) r.pick3 (1200, 700, 1200) : (kn == "choc" ? r.range (-300, 300) : r.range (-900, 900));
        m.setRange (rs, "DETUNE2", det - 150, det + 150, det);
        m.setParam (rs, "BODY2", r.chance (0.75f) ? 1.0f : 0.0f);
        m.setParam (rs, "ODD", (kn == "metal" || kn == "peigne") && r.chance (0.5f) ? 1.0f : 0.0f);
        m.setRange (rs, "BALANCE", 0.25f, 0.75f, r.range (0.35f, 0.65f));
        m.setRange (rs, "TUNE", (float) tuneSemis - 2, (float) tuneSemis + 2, (float) tuneSemis);
        m.setRange (rs, "MIX", 0.7f, 1.0f, r.range (0.8f, 0.95f));
        m.connect (ex, "OUT", rs, "L");
        m.connect (ex, "OUT", rs, "R");
        if (pitchSrc >= 0) m.connect (pitchSrc, pitchOut, rs, "PITCH");
        if (ind && kn == "metal") m.setParam (rs, "BRIGHT", r.range (0.7f, 0.95f));
        m.parts[(size_t) pi].desc += " · MODULAR " + kn + " (" + bankName ("EXCITER", exc) + ")";
        return rs;
    }

    // MODULAR éclaté pour les textures : grains, souffle résonant, gel, table d'onde, peigne
    static int modularTexture (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int hold, int oct)
    {
        const bool drone = role == "DRONE";
        const std::string kind = R.pick (r, lowerS (role) + ".modular", drone
            ? Weights { { "souffle", 3 }, { "table", 3 }, { "peigne", 2 }, { "grain", 2 }, { "gel", 1 } }
            : Weights { { "grain", 3 }, { "gel", 3 }, { "souffle", 2 }, { "table", 1 }, { "peigne", 1 } });
        auto& desc = m.parts[(size_t) pi].desc;
        desc += " · MODULAR " + kind;
        if (kind == "grain")
        {
            int src;
            if (has ("WTABLE") && r.chance (0.5f))
            {
                src = m.addModule ("WTABLE", pi, label (role, "table d'onde"));
                m.setRange (src, "POSITION", 0.0f, 1.0f, r.uni());
                m.setRange (src, "RATE", 0.02f, 0.5f, r.range (0.03f, 0.3f));
                m.setRange (src, "DEPTH", 0.1f, 0.6f, r.range (0.15f, 0.45f));
                m.setParam (src, "LEVEL", -4.0f);
                m.connect (hold, "PITCH", src, "PITCH");
            }
            else
            {
                src = m.addModule (has ("OSC") ? "OSC" : "VCO", pi, label (role, "oscillateur"));
                m.setParam (src, "WAVE", (float) r.pick3 (2, 2, 1));
                if (m.modules[(size_t) src].type == "OSC") { m.setParam (src, "UNISON", (float) r.between (2, 5)); m.setRange (src, "DETUNE", 0.1f, 0.5f, r.range (0.15f, 0.35f)); }
                m.setParam (src, "LEVEL", 0.6f);
                m.setParam (src, "TUNE", (float) (oct * 12));
                m.connect (hold, "PITCH", src, "PITCH");
            }
            int g = m.addModule ("GRANULAR", pi, label (role, "granulaire"));
            m.setRange (g, "SIZE", 0.03f, 0.35f, r.range (0.05f, 0.25f));
            m.setRange (g, "DENSITY", 4, 60, r.range (8, 40));
            m.setRange (g, "POSITION", 0.0f, 1.0f, r.range (0.1f, 0.8f));
            m.setRange (g, "SCATTER", 0.2f, 1.0f, r.range (0.3f, 0.9f));
            m.setRange (g, "PITCH", -12, 12, (float) r.pick3 (0, 12, -12) * (r.chance (0.5f) ? 1.0f : 0.0f));
            m.setRange (g, "WIDTH", 0.5f, 1.0f, r.range (0.6f, 1.0f));
            m.setParam (g, "REVERSE", r.chance (0.3f) ? 1.0f : 0.0f);
            m.setRange (g, "MIX", 0.8f, 1.0f, r.range (0.85f, 1.0f));
            if (m.modules[(size_t) src].type == "WTABLE") { m.connect (src, "L", g, "L"); m.connect (src, "R", g, "R"); }
            else { m.connect (src, "MIX", g, "L"); m.connect (src, "MIX", g, "R"); }
            return g;
        }
        if (kind == "souffle" || kind == "gel")
        {
            int exc;
            if (kind == "souffle")
            {
                exc = m.addModule ("NOISE", pi, label (role, "souffle"));
            }
            else
            {
                // une excitation (texture) relancée toutes les mesures ou toutes les deux mesures
                int e = m.addModule ("EUCLID", pi, label (role, "relances"));
                m.setRange (e, "STEPS", 2, 2, 2);
                m.setRange (e, "HITS", 1, 1, 1);
                m.setParam (e, "DIV", (float) (r.chance (0.5f) ? 6 : 5)); // une relance toutes les 1 ou 2 mesures
                const int ei = bankPick (r, "EXCITER", strings (R, lowerS (role) + ".excitations", { "Textures organiques", "Textures", "Souffles", "Metaux" }));
                exc = m.addModule ("EXCITER", pi, label (role, "excitation " + bankName ("EXCITER", ei)));
                m.setParam (exc, "EXC", (float) ei);
                m.setRange (exc, "DECAY", 0.5f, 3.0f, r.range (0.8f, 2.5f));
                m.setRange (exc, "START", 0.0f, 0.6f, r.range (0.0f, 0.4f));
                m.connect (e, "TRIG", exc, "TRIG");
            }
            int rs = m.addModule ("RESONATOR", pi, label (role, kind == "gel" ? "resonateur long" : "cordes soufflees"));
            m.setRange (rs, "DECAY", 2.0f, 8.0f, r.range (3.0f, 7.0f));
            m.setRange (rs, "DECAY2", 2.0f, 8.0f, r.range (3.0f, 7.0f));
            m.setRange (rs, "BRIGHT", 0.2f, 0.8f, r.range (0.3f, 0.65f));
            m.setRange (rs, "POS", 0.05f, 0.45f, r.range (0.1f, 0.4f));
            m.setRange (rs, "DETUNE2", -20, 20, r.chance (0.5f) ? 1200.0f : r.range (-12, 12));
            m.setParam (rs, "BODY2", 1.0f);
            m.setRange (rs, "MIX", 0.85f, 1.0f, 0.95f);
            m.setParam (rs, "TUNE", (float) (oct * 12));
            if (kind == "souffle") { m.connect (exc, "PINK", rs, "L", 0.35f); m.connect (exc, "PINK", rs, "R", 0.35f); }
            else { m.connect (exc, "OUT", rs, "L"); m.connect (exc, "OUT", rs, "R"); }
            m.connect (hold, "PITCH", rs, "PITCH");
            if (kind == "gel" && has ("FREEZE"))
            {
                int fz = m.addModule ("FREEZE", pi, label (role, "gel spectral"));
                m.setParam (fz, "HOLD", 0.0f); // les variantes le figent
                m.setRange (fz, "ATTACK", 0.1f, 1.0f, r.range (0.2f, 0.6f));
                m.setRange (fz, "RELEASE", 0.5f, 3.0f, r.range (0.8f, 2.0f));
                m.setRange (fz, "COLOR", 3000, 16000, r.range (5000, 12000));
                m.setRange (fz, "MIX", 0.5f, 0.9f, r.range (0.6f, 0.8f));
                m.connect (rs, "L", fz, "L"); m.connect (rs, "R", fz, "R");
                return fz;
            }
            return rs;
        }
        if (kind == "table" && has ("WTABLE") && has ("SEMI"))
        {
            int w = m.addModule ("WTABLE", pi, label (role, "table d'onde"));
            m.setRange (w, "POSITION", 0.0f, 1.0f, r.uni());
            m.setRange (w, "RATE", 0.01f, 0.4f, r.range (0.02f, 0.2f));
            m.setRange (w, "DEPTH", 0.1f, 0.7f, r.range (0.2f, 0.5f));
            m.setRange (w, "COLOR", 1500, 14000, r.range (3000, 10000));
            m.setParam (w, "LEVEL", -4.0f);
            m.setParam (w, "TUNE", (float) (oct * 12));
            m.connect (hold, "PITCH", w, "PITCH");
            int sm = m.addModule ("SEMI", pi, label (role, "voix semi-modulaire"));
            m.setParam (sm, "DRONE", 1.0f);
            m.setRange (sm, "CUTOFF", 200, 6000, r.range (400, 3000));
            m.setRange (sm, "RES", 0.1f, 0.8f, r.range (0.2f, 0.6f));
            m.setRange (sm, "DRIVE", 0.0f, R.trait ("industrial") ? 0.8f : 0.4f, r.range (0.05f, 0.35f));
            m.setRange (sm, "LFO", 0.05f, 2.0f, r.range (0.07f, 0.8f));
            m.setRange (sm, "LFOAMT", -0.5f, 0.5f, r.range (-0.35f, 0.35f));
            m.connect (w, "L", sm, "L"); m.connect (w, "R", sm, "R");
            m.connect (hold, "GATE", sm, "GATE");
            return sm;
        }
        // peigne : bruit dans trois peignes accordés sur la tonique (Combulator de Surge)
        int nz = m.addModule ("NOISE", pi, label (role, "bruit"));
        int cb = m.addModule ("COMBULATOR", pi, label (role, "peignes accordes"));
        const float f = noteHz (36 + m.root + (drone ? 0 : 12));
        m.setRange (cb, "FREQ", f, f, f);
        m.setRange (cb, "OFFSET2", -12, 24, (float) r.pick3 (7, 12, 5));
        m.setRange (cb, "OFFSET3", -12, 24, (float) r.pick3 (12, 19, 24));
        m.setRange (cb, "FEEDBACK", 0.75f, 0.97f, r.range (0.85f, 0.95f));
        m.setRange (cb, "NOISE", 0.0f, 0.3f, r.range (0.0f, 0.15f));
        m.setRange (cb, "SPREAD", 0.4f, 1.0f, r.range (0.5f, 1.0f));
        m.setRange (cb, "MIX", 0.9f, 1.0f, 1.0f);
        m.connect (nz, "PINK", cb, "L", 0.3f);
        m.connect (nz, "PINK", cb, "R", 0.3f);
        if (m.parts[(size_t) pi].desc.find ("peigne") == std::string::npos) desc += " (peigne)";
        return cb;
    }

    // ---------------------------------------------------------------- effets de Surge, de MODULAR et FRAGMENT
    static std::string pickFx (const Recipe& R, Rng& r, const std::string& role, bool ind, bool soft, const std::vector<std::string>& used)
    {
        Weights w;
        const double I = ind ? 1.0 : 0.0, H = soft ? 0.2 : 1.0; // H : les effets durs se font rares dans les styles doux
        auto add = [&] (const char* t, double x)
        {
            if (x > 0 && has (t) && std::find (used.begin(), used.end(), t) == used.end()) w.emplace_back (t, x);
        };
        if (role == "KICK") { add ("COMP", 3); add ("BITCRUSH", 2 * I); add ("SLEWER", 1); add ("TILTEQ", 1); add ("TREEMONSTER", 0.5 * I); }
        else if (role == "SNARE" || role == "CLAP")
        { add ("COMP", 1); add ("BITCRUSH", (1 + 2 * I) * H); add ("RES4", 1.5); add ("FRAGMENT", 2); add ("SHORTDELAY", 1); add ("NOISEAM", 1); add ("RINGMOD", 1.5 * I); add ("MICROGATE", 1); add ("COMBULATOR", 1); }
        else if (role == "HAT" || role == "CYMBAL")
        { add ("BITCRUSH", (1 + I) * H); add ("FREQSHIFT", 1.5); add ("FRAGMENT", 2); add ("SHORTDELAY", 1); add ("SPHASER", 1); add ("RINGMOD", I); add ("WIDENER", 1); add ("MICROGATE", 1); }
        else if (role == "PERC")
        { add ("RES4", 2); add ("STRINGRES", 1.5); add ("COMBULATOR", 2); add ("FRAGMENT", 2); add ("SHORTDELAY", 1.5); add ("BITCRUSH", (1 + I) * H); add ("RINGMOD", (1 + I) * H); add ("TREEMONSTER", 1); add ("MICROGATE", 1); add ("GRANULAR", 1); }
        else if (role == "BASS")
        { add ("COMP", 2); add ("FMFILTER", 2); add ("AUTOWAH", 1.5); add ("SLEWER", 1); add ("BITCRUSH", 2 * I); add ("RINGMOD", I); add ("TILTEQ", 1); add ("TREEMONSTER", 0.5); }
        else if (role == "LEAD")
        { add ("SCHORUS", 2); add ("FLANGER", 2); add ("SPHASER", 2); add ("SDELAY", 2); add ("AUTOWAH", 1); add ("FRAGMENT", 2); add ("FREQSHIFT", 1); add ("RINGMOD", (0.5 + 1.5 * I) * H);
          add ("TREEMONSTER", 1); add ("STRINGRES", 1); add ("BITCRUSH", I); add ("GRANULAR", 1); }
        else if (role == "CHORD" || role == "PAD")
        { add ("SCHORUS", 3); add ("SPHASER", 2); add ("FLANGER", 1); add ("REVERB2", 2); add ("TREMOLO", 1.5); add ("GRANULAR", 2); add ("SHEPARD", 1); add ("MORPHEQ", 1); add ("WIDENER", 1);
          add ("FREEZE", role == "PAD" ? 1.5 : 0.5); add ("COMBULATOR", 0.5 + I); add ("FRAGMENT", role == "CHORD" ? 1.0 : 0.0); }
        else if (role == "ATMOS" || role == "DRONE")
        { add ("GRANULAR", 3); add ("FREEZE", 2); add ("SHEPARD", 2); add ("COMBULATOR", 2); add ("REVERB2", 2); add ("FREQSHIFT", 1.5); add ("RES4", 1.5); add ("SPHASER", 1); add ("NOISEAM", 1);
          add ("STRINGRES", 1); add ("FLANGER", 1); add ("RINGMOD", I); }
        else
        { add ("FRAGMENT", 3); add ("GRANULAR", 2); add ("FREQSHIFT", 2); add ("SHEPARD", 2); add ("FLANGER", 2); add ("RINGMOD", (1 + I) * H); add ("MICROGATE", 2); add ("BITCRUSH", H); add ("PHASEMOD", 1); add ("SDELAY", 1); }
        // dub (1.2.0) : delay à bande et ressort, surtout sur accords, percs, caisses claires
        const double dub = R.num ("dub", R.trait ("dub") ? 2.0f : 0.5f);
        if (role == "CHORD" || role == "LEAD" || role == "PERC" || role == "SNARE" || role == "CLAP") add ("DUBDELAY", dub * (role == "CHORD" ? 2.0 : 1.0));
        if (role == "SNARE" || role == "CLAP" || role == "PERC" || role == "CHORD" || role == "LEAD") add ("SPRING", dub * 0.8);
        // la recette peut donner sa propre liste : "fx": { "pool": { "LEAD": { "FLANGER": 3, ... } } }
        auto& v = R.at ("fx.pool." + role);
        if (v.isObject())
        {
            Weights o;
            for (auto& kv : v.o)
                if (kv.second.num() > 0 && has (kv.first.c_str()) && std::find (used.begin(), used.end(), kv.first) == used.end()) o.emplace_back (kv.first, kv.second.num());
            if (! o.empty()) w = o;
        }
        return pickW (r, w);
    }

    // Réglages de départ d'un effet (aussi pour ceux qu'on ajoute à la main) : plages autour du défaut pour que les variantes bougent
    static void styleFx (Model& m, Rng& r, int fx, const std::string& role, bool ind)
    {
        auto* d = findModule (m.modules[(size_t) fx].type);
        if (! d) return;
        const std::string t = d->type;
        for (auto& pd : d->params)
        {
            if (! modulatable (pd) || std::string (pd.name) == "MIX") continue;
            const float span = (pd.max - pd.min) * 0.12f;
            const float lo = std::max (pd.min, pd.def - span), hi = std::min (pd.max, pd.def + span);
            m.setRange (fx, pd.name, lo, hi, pd.def);
        }
        auto set = [&] (const char* n, float lo, float hi) { m.setRange (fx, n, lo, hi, r.range (lo, hi)); };
        auto fix = [&] (const char* n, float v) { m.setRange (fx, n, v, v, v); };
        const bool drum = roleIndex (role) <= 5;
        if (t == "COMP") { set ("Threshold", -26, -10); set ("Ratio", 2, 6); set ("Attack", 0.001f, 0.02f); set ("Release", 0.05f, 0.3f); set ("Makeup Gain", 0, 4); fix ("MIX", 1); }
        else if (t == "BITCRUSH") { set ("Sample Rate", ind ? 25.0f : 40.0f, 72); set ("Bit Depth", 0.25f, 0.8f); set ("MIX", 0.35f, ind ? 0.9f : 0.6f); }
        else if (t == "SLEWER") { set ("Slew Rate", -10, 40); set ("Pre Gain", 0, 9); set ("MIX", 0.4f, 0.9f); }
        else if (t == "TILTEQ") { set ("Tilt", -6, 6); fix ("MIX", 1); }
        else if (t == "TREEMONSTER") { set ("Threshold", -36, -12); set ("Speed", 0.3f, 0.8f); set ("Pitch", -24, 24); set ("Ring Modulation Amount", 0.3f, 0.8f); set ("MIX", 0.25f, 0.55f); }
        else if (t == "RES4") { set ("Base Freq", -12, 12); set ("Feedback", 0.6f, 0.9f); fix ("Chord", (float) r.below (6)); set ("MIX", 0.3f, 0.6f); }
        else if (t == "STRINGRES") { set ("Decay", 0.6f, 0.93f); fix ("Frequency Offset One", (float) r.pick3 (0, 12, -12)); fix ("Frequency Offset Two", (float) r.pick3 (7, 5, 12)); set ("Stiffness", -0.3f, 0.3f); set ("MIX", 0.3f, 0.55f); }
        else if (t == "SHORTDELAY") { set ("Time", 5, 90); set ("P1", 5, 90); set ("Feedback", 0.2f, 0.7f); set ("MIX", 0.2f, 0.45f); }
        else if (t == "MICROGATE") { set ("Repeats", 2, 16); set ("Threshold", -30, -6); set ("MIX", 0.5f, 0.85f); }
        else if (t == "NOISEAM") { set ("Depth", 0.3f, 0.8f); set ("MIX", 0.3f, 0.6f); }
        else if (t == "RINGMOD") { set ("Frequency Offset", -24, 24); set ("MIX", 0.2f, 0.55f); }
        else if (t == "WIDENER") { set ("Amplitude", 0, 9); set ("Delay", 10, 40); fix ("MIX", 1); }
        else if (t == "FREQSHIFT") { const float c = r.range (5, 80) * (r.chance (0.5f) ? 1.0f : -1.0f); m.setRange (fx, "Coarse", c - 40, c + 40, c); set ("Feedback", 0.0f, 0.6f); set ("MIX", 0.3f, 0.6f); }
        else if (t == "SPHASER") { set ("Rate", -2, 1); set ("Depth", 0.5f, 1); set ("Feedback", 0.2f, 0.7f); set ("MIX", 0.4f, 0.6f); }
        else if (t == "SCHORUS") { set ("Rate", -2, 1); set ("Depth", 0.2f, 0.6f); set ("Base Delay", 4, 15); set ("MIX", 0.3f, 0.55f); }
        else if (t == "FLANGER") { set ("Rate", -5, 0); set ("Depth", 0.3f, 0.8f); set ("Feedback", 0.3f, 0.85f); set ("MIX", 0.3f, 0.6f); }
        else if (t == "SDELAY") { const float l = r.range (-3.0f, -0.6f); m.setRange (fx, "Left", l - 0.3f, l + 0.3f, l); m.setRange (fx, "Right", l - 0.3f, l + 0.3f, l + r.range (-0.25f, 0.25f)); set ("Feedback", 0.2f, 0.6f); set ("MIX", 0.15f, 0.35f); }
        else if (t == "AUTOWAH") { set ("Sensitivity", 0.4f, 0.9f); set ("Depth", 0.3f, 0.8f); set ("Resonance", 0.5f, 0.9f); fix ("MIX", 1); }
        else if (t == "FMFILTER") { set ("Cutoff", -10, 30); set ("FM Depth", 0.1f, 0.6f); set ("Resonance", 0.3f, 0.8f); fix ("Modulator Tuning", (float) r.pick3 (0, 7, 12)); set ("MIX", 0.6f, 1.0f); }
        else if (t == "REVERB2") { set ("Room Size", -0.5f, 0.8f); set ("Decay Time", 0, 3); set ("MIX", 0.2f, 0.45f); }
        else if (t == "TREMOLO") { set ("Rate", -1, 3); set ("Depth", 0.3f, 0.8f); fix ("MIX", 1); }
        else if (t == "SHEPARD") { set ("Rate", -5, -1); set ("Resonance", 0.5f, 1); set ("MIX", 0.3f, 0.6f); }
        else if (t == "MORPHEQ") { set ("Morph", 0, 1); fix ("Preset 1", (float) r.below (13)); fix ("Preset 2", (float) r.below (13)); fix ("MIX", 1); }
        else if (t == "PHASEMOD") { set ("Depth", -24, 24); set ("MIX", 0.4f, 0.7f); }
        else if (t == "GRANULAR") { set ("SIZE", 0.04f, 0.25f); set ("DENSITY", 6, 40); set ("POSITION", 0.1f, 0.8f); set ("SCATTER", 0.2f, 0.8f);
                                    fix ("PITCH", (float) r.pick3 (0, 12, -12) * (r.chance (0.5f) ? 1.0f : 0.0f)); set ("WIDTH", 0.5f, 1); fix ("REVERSE", r.chance (0.3f) ? 1.0f : 0.0f); set ("MIX", 0.3f, 0.6f); }
        else if (t == "DUBDELAY") { fix ("TIME", (float) r.pick3 (3, 4, 2)); set ("FDBK", 0.45f, 0.85f); set ("TONE", 1500, 4000); set ("LOWCUT", 150, 450); set ("WOW", 0.15f, 0.6f);
                                    set ("DRIVE", 0.15f, 0.5f); set ("SPREAD", 0.3f, 0.9f); set ("MIX", 0.2f, 0.4f); }
        else if (t == "SPRING") { set ("DECAY", 1.2f, 3.5f); set ("TONE", 2500, 6000); set ("DRIP", 0.3f, 0.85f); set ("MIX", 0.2f, 0.4f); }
        else if (t == "FREEZE") { fix ("HOLD", 0); set ("ATTACK", 0.1f, 0.5f); set ("RELEASE", 0.5f, 2.5f); set ("HIGHPASS", 80, 400); set ("COLOR", 3000, 14000); set ("MIX", 0.5f, 0.8f); }
        else if (t == "COMBULATOR") { const float f = noteHz (36 + m.root + (drum ? 12 : 0)); m.setRange (fx, "FREQ", f, f, f); fix ("OFFSET2", (float) r.pick3 (7, 12, 5)); fix ("OFFSET3", (float) r.pick3 (12, 19, -12));
                                      set ("FEEDBACK", 0.4f, ind ? 0.92f : 0.8f); set ("NOISE", 0.0f, 0.2f); set ("SPREAD", 0.5f, 1); set ("MIX", 0.3f, 0.6f); }
        else if (t == "FRAGMENT")
        {
            // 0 1 mes., 1 1/2, 2 1/4, 3 1/8, 4 1/16, 5 1/32, 6 1/64
            fix ("STUTTER", (float) (drum ? r.pick3 (3, 4, 5) : r.pick3 (2, 3, 4)));
            fix ("REFRESH", (float) r.pick3 (0, 1, 2));
            fix ("REPEAT", 0.0f); // les variantes l'allument
            const int pm = r.weighted ({ 2.0f, 1.5f, 1.0f });
            fix ("PMODE", (float) pm);
            m.setRange (fx, "STEP", -12, 12, (float) r.pick3 (-12, 7, 12));
            for (const char* k : { "P1", "P2", "P3", "P4" }) m.setRange (fx, k, -12, 12, (float) r.pick3 (0, 12, -5) * (r.chance (0.6f) ? 1.0f : 0.0f));
            fix ("MIX", 1.0f);
        }
    }

    // ---------------------------------------------------------------- modulations tirées (0.6.0)
    // Des sources (LFO en pas, macro lente, LFO, suiveur du kick) modulent 1 à 6 réglages de la partie.
    // Chaque liaison a une profondeur par variante ; une macro peut moduler la profondeur d'une autre liaison.
    static int addModSource (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type)
    {
        const std::string role = m.parts[(size_t) pi].role;
        const bool drum = roleIndex (role) <= 5;
        if (type == "STEPLFO")
        {
            int s = m.addModule ("STEPLFO", pi, label (role, "LFO en pas"));
            // 0 1/32, 1 1/16, 2 1/8, 3 1/4, 4 1/2, 5 1 mes.
            const int rate = std::atoi (R.pick (r, "mod.steplfo.rates", drum ? Weights { { "1", 3 }, { "2", 3 }, { "3", 1 } }
                                                                               : Weights { { "1", 1 }, { "2", 2 }, { "3", 2 }, { "4", 1 }, { "5", 1 } }).c_str());
            m.setRange (s, "RATE", (float) rate, (float) rate, (float) rate);
            const int steps = std::atoi (R.pick (r, "mod.steplfo.steps", { { "8", 3 }, { "16", 2 }, { "4", 2 }, { "3", 1 }, { "5", 1 }, { "6", 1 }, { "7", 1 } }).c_str());
            m.setRange (s, "STEPS", (float) steps, (float) steps, (float) steps);
            m.setRange (s, "SMOOTH", 0.0f, drum ? 0.3f : 0.8f, r.range (0.0f, drum ? 0.15f : 0.5f));
            std::vector<float> d (16);
            for (auto& v : d) v = std::round (r.range (-1.0f, 1.0f) * 4.0f) / 4.0f;
            m.modules[(size_t) s].data = d;
            return s;
        }
        if (type == "MACRO")
        {
            int s = m.addModule ("MACRO", pi, label (role, "macro lente"));
            m.setParam (s, "BARS", (float) r.weighted ({ 2.0f, 3.0f, 2.0f, 1.0f }));
            m.setParam (s, "SHAPE", (float) r.weighted ({ 2.0f, 1.0f, 2.0f, 2.0f, 2.0f }));
            return s;
        }
        if (type == "FOLLOW")
        {
            // suit le son du kick : pompe, filtre qui respire
            int kickPart = -1;
            for (size_t q = 0; q < m.parts.size(); ++q) if (m.parts[q].role == "KICK" && (int) q != pi) { kickPart = (int) q; break; }
            if (kickPart < 0) return -1;
            const int kout = m.parts[(size_t) kickPart].outModule;
            int src = -1, srcPort = 0;
            for (auto& c : m.cables)
                if (c.dst == kout && m.modules[(size_t) c.src].type != "DELAY" && m.modules[(size_t) c.src].type != "REVERB") { src = c.src; srcPort = c.srcPort; break; }
            if (src < 0) return -1;
            int s = m.addModule ("FOLLOW", pi, label (role, "suiveur du kick"));
            m.setParam (s, "ATTACK", r.range (0.002f, 0.01f));
            m.setRange (s, "RELEASE", 0.06f, 0.4f, r.range (0.08f, 0.3f));
            m.setParam (s, "GAIN", r.range (2.0f, 5.0f));
            auto* fd = findModule ("FOLLOW");
            m.cables.push_back ({ src, srcPort, s, fd->in ("IN"), 1.0f });
            return s;
        }
        int s = m.addModule ("LFO", pi, label (role, "LFO"));
        // 0 16 mes. ... 4 1 mes., 5 1/2, 6 1/4, 7 1/8, 8 1/16
        const bool slow = role == "PAD" || role == "ATMOS" || role == "DRONE" || role == "CHORD";
        m.setRange (s, "RATE", 0, 8, (float) (slow ? r.between (0, 4) : r.between (3, 7)));
        m.setParam (s, "SHAPE", (float) r.weighted ({ 3.0f, 2.0f, 1.0f, 0.5f, 1.5f, 2.0f }));
        return s;
    }

    static void addModulations (Model& m, const Recipe& R, Rng& r, int pi)
    {
        if (! has ("STEPLFO") || ! has ("MACRO") || ! has ("FOLLOW")) return;
        const std::string role = m.parts[(size_t) pi].role;
        const bool drum = roleIndex (role) <= 5;
        for (int mi : m.parts[(size_t) pi].modules)
        {
            if (m.modules[(size_t) mi].type != "ACID") continue;
            const auto key = lowerS (role) + ".acid.lfo";
            if (! R.chance (r, key, 0.55f)) return;
            const int lfo = m.addModule ("LFO", pi, label (role, "cycle acid"));
            m.setParam (lfo, "RATE", (float) r.between (4, 8));
            m.setParam (lfo, "SHAPE", r.chance (0.65f) ? 1.0f : 3.0f);
            const auto* acid = findModule ("ACID");
            auto add = [&] (const char* knob, float depth)
            {
                ModRoute route;
                route.src = lfo;
                route.dst = mi;
                route.dstParam = acid->param (knob);
                route.depth.fill (depth);
                m.parts[(size_t) pi].routes.push_back (route);
            };
            add ("CUTOFF", r.range (0.08f, 0.24f));
            if (r.chance (0.35f)) add ("RES", r.range (0.06f, 0.16f));
            return;
        }
        // réglages qu'on peut moduler
        struct Cand { int mod, k; double w; };
        std::vector<Cand> cands;
        static const char* const loved[] = { "CUTOFF", "RES", "WARP", "PW", "DETUNE", "FMAMT", "INDEX", "RATIO", "DECAY", "BRIGHT", "POS", "POSITION", "DENSITY",
                                             "SIZE", "SCATTER", "TONE", "DRIVE", "COLOR", "SYNC", "AMOUNT", "FOLD", "CUT", "ENV", "LFOFILT", "MORPH", "Morph",
                                             "Cutoff", "Center Freq", "Center Frequency", "Feedback", "FEEDBACK", "Depth", "Rate", "Frequency Offset", "Coarse", "Base Freq", "Decay",
                                             "HARMO", "TIMBRE", "MORPH" };
        static const char* const banned[] = { "TUNE", "FINE", "OCT", "LEVEL", "STEP", "P1", "P2", "P3", "P4", "LOWCUT", "DUCK", "GAIN", "BIAS", "Makeup Gain",
                                              "Volume", "Threshold", "Thru Level", "Op2 Level", "Op3 Level", "Amplitude", "HIGHPASS", "SWEEP", "CHANCE", "GATELEN", "SWING", "AUXMIX" };
        for (int mi : m.parts[(size_t) pi].modules)
        {
            auto& ms = m.modules[(size_t) mi];
            auto* d = findModule (ms.type);
            if (! d || d->category == "Sequenceurs" || d->category == "Modulation") continue;
            for (int k = 0; k < (int) d->params.size(); ++k)
            {
                auto& pd = d->params[(size_t) k];
                if (! modulatable (pd)) continue;
                const std::string n = pd.name;
                bool skip = false;
                for (auto* b : banned) skip |= n == b;
                if (ms.type == "OUT") skip = n != "PAN" || role == "KICK" || role == "BASS" || role == "DRONE";
                if (skip) continue;
                double w = n == "MIX" ? 0.6 : 1.0;
                for (auto* l : loved) if (n == l) w = 3.0;
                if (ms.type == "OUT") w = drum ? 1.5 : 1.0;
                cands.push_back ({ mi, k, w });
            }
        }
        if (cands.empty()) return;
        const float amount = R.num ("mod.amount", 1.0f);
        const bool texture = role == "PAD" || role == "ATMOS" || role == "DRONE" || role == "FX";
        const auto cr = R.range (r, "mod.count." + role, 0.0f, texture ? 2.5f : 1.8f);
        int n = std::max (0, std::min (6, (int) std::round (cr.v * amount)));
        n = std::min (n, (int) cands.size());
        if (n == 0) return;
        Weights srcW = drum ? Weights { { "STEPLFO", 3 }, { "LFO", 1 }, { "MACRO", 1 } }
                     : (role == "BASS" || role == "LEAD") ? Weights { { "STEPLFO", 3 }, { "LFO", 2 }, { "MACRO", 2 }, { "FOLLOW", 1.5 } }
                     : (role == "CHORD" || role == "PAD") ? Weights { { "LFO", 3 }, { "MACRO", 3 }, { "STEPLFO", 1.5 }, { "FOLLOW", 2 } }
                     : (role == "ATMOS" || role == "DRONE") ? Weights { { "MACRO", 3 }, { "LFO", 3 }, { "STEPLFO", 1 }, { "FOLLOW", 0.5 } }
                                                            : Weights { { "STEPLFO", 2 }, { "MACRO", 2 }, { "LFO", 2 } };
        if (role == "KICK") srcW = { { "STEPLFO", 2 }, { "MACRO", 2 } };
        std::vector<int> sources;
        const int nsrc = (n >= 3 && r.chance (0.6f)) ? 2 : 1;
        for (int i = 0; i < nsrc; ++i)
        {
            const std::string t = R.pick (r, "mod.sources." + role, srcW);
            int s = addModSource (m, R, r, pi, t);
            if (s < 0) s = addModSource (m, R, r, pi, "LFO");
            if (s >= 0) sources.push_back (s);
        }
        if (sources.empty()) return;
        auto& pt = m.parts[(size_t) pi];
        const auto dr = R.range (r, "mod.depth", 0.06f, 0.2f);
        for (int i = 0; i < n && ! cands.empty(); ++i)
        {
            double tot = 0;
            for (auto& c : cands) tot += c.w;
            double x = r.uni() * tot;
            size_t pick = 0;
            for (size_t q = 0; q < cands.size(); ++q) { x -= cands[q].w; if (x <= 0) { pick = q; break; } }
            const Cand c = cands[pick];
            cands.erase (cands.begin() + (long) pick);
            ModRoute rt;
            rt.src = sources[(size_t) r.below ((int) sources.size())];
            rt.srcPort = 0;
            rt.dst = c.mod;
            rt.dstParam = c.k;
            const bool follow = m.modules[(size_t) rt.src].type == "FOLLOW";
            const float sign = follow ? (r.chance (0.75f) ? -1.0f : 1.0f) : (r.chance (0.5f) ? 1.0f : -1.0f);
            const float d0 = sign * r.range (dr.lo, dr.hi);
            rt.depth.fill (d0);
            pt.routes.push_back (rt);
        }
        // modulation de modulation : une macro lente fait varier la profondeur d'une liaison
        if (pt.routes.size() >= 2 && R.chance (r, "mod.meta", drum ? 0.15f : 0.35f))
        {
            int macro = -1;
            for (int s : sources) if (m.modules[(size_t) s].type == "MACRO") macro = s;
            if (macro < 0) macro = addModSource (m, R, r, pi, "MACRO");
            ModRoute meta;
            meta.src = macro;
            meta.dst = -1;
            meta.dstParam = r.below ((int) m.parts[(size_t) pi].routes.size());
            meta.depth.fill (r.range (0.4f, 0.9f));
            m.parts[(size_t) pi].routes.push_back (meta);
        }
        m.parts[(size_t) pi].desc += " · " + std::to_string (m.parts[(size_t) pi].routes.size()) + " modulations";
    }

    // Profondeurs des variantes B à H à partir de A : certaines liaisons se coupent, d'autres s'ouvrent
    static void slotDepths (Part& pt, Rng& r)
    {
        for (auto& rt : pt.routes)
        {
            const float d0 = rt.depth[0];
            for (int s = 1; s < kNumSlots; ++s)
            {
                float d;
                if (s == kNumSlots - 1) d = d0 * 0.5f;
                else if (r.chance (0.22f)) d = 0.0f;
                else if (std::abs (d0) < 1e-4f) d = r.chance (0.4f) ? r.range (-0.35f, 0.35f) : 0.0f;
                else d = d0 * r.range (0.5f, s >= 4 ? 2.0f : 1.4f);
                rt.depth[(size_t) s] = clampf (d, -1.0f, 1.0f);
            }
        }
    }

    // ================================================================ traitement + sortie
    static void finishChain (Model& m, const Recipe& R, Rng& r, int pi, int dry)
    {
        const std::string role = m.parts[(size_t) pi].role;
        int cur = dry;
        bool stereo = isStereo (m, cur);
        const bool ind = R.trait ("industrial");
        const bool soft = R.trait ("soft");
        const bool drum = roleIndex (role) <= 5;

        // branche la chaîne actuelle sur un effet stéréo (L/R)
        auto into = [&] (int fx)
        {
            if (stereo) { m.connect (cur, "L", fx, "L"); m.connect (cur, "R", fx, "R"); }
            else { m.connect (cur, outName (m, cur), fx, "L"); m.connect (cur, outName (m, cur), fx, "R"); }
            cur = fx;
            stereo = true;
        };

        // traitements de base (mono) : seulement sur les voix classiques
        if (! stereo)
        {
            float pd = R.num ("treat.dist." + role, ind ? 0.35f : (drum ? 0.06f : 0.12f));
            if (! soft && r.chance (pd))
            {
                int d = m.addModule ("DIST", pi, label (role, "distorsion"));
                m.setRange (d, "DRIVE", 3, ind ? 30.0f : 18.0f, r.range (4, ind ? 24.0f : 14.0f));
                m.setRange (d, "CURVE", 0, 3, (float) r.below (4));
                m.setRange (d, "TONE", 2000, 12000, r.range (3000, 10000));
                m.connect (cur, outName (m, cur), d, "IN");
                cur = d;
            }
            if (r.chance (R.num ("treat.crush." + role, ind ? 0.08f : 0.03f)))
            {
                int c = m.addModule ("CRUSH", pi, label (role, "crusher"));
                m.setRange (c, "BITS", 4, 12, r.range (5, 10));
                m.setRange (c, "RATE", 1, 10, (float) r.between (1, 6));
                m.setRange (c, "MIX", 0.3f, 1, r.range (0.4f, 0.9f));
                m.connect (cur, outName (m, cur), c, "IN");
                cur = c;
            }
        }

        // MS1 : chorus et phaser (donnent de la largeur aux voix d'origine, qui sont mono)
        if (! stereo && has ("CHORUS") && r.chance (R.num ("treat.chorus." + role,
                (role == "LEAD" || role == "CHORD" || role == "PAD") ? 0.55f : (role == "ATMOS" || role == "DRONE" || role == "BASS" ? 0.2f : 0.0f))))
        {
            int ch = m.addModule ("CHORUS", pi, label (role, "chorus"));
            m.setRange (ch, "RATE", 0.1f, 1.5f, r.range (0.15f, 0.9f));
            m.setRange (ch, "DEPTH", 0.2f, 0.9f, r.range (0.3f, 0.7f));
            m.setRange (ch, "DELAY", 6, 20, r.range (8, 16));
            m.setRange (ch, "MIX", 0.25f, 0.7f, role == "BASS" ? 0.3f : r.range (0.35f, 0.6f));
            into (ch);
        }
        if (has ("PHASER") && r.chance (R.num ("treat.phaser." + role,
                (role == "CHORD" || role == "PAD" || role == "ATMOS" || role == "HAT") ? 0.12f : (role == "LEAD" || role == "FX" ? 0.08f : 0.0f))))
        {
            int ph = m.addModule ("PHASER", pi, label (role, "phaser"));
            m.setRange (ph, "RATE", 0.03f, 1.2f, r.range (0.05f, 0.5f));
            m.setRange (ph, "DEPTH", 0.3f, 1.0f, r.range (0.4f, 0.9f));
            m.setRange (ph, "CENTRE", 300, 3000, r.range (500, 1800));
            m.setRange (ph, "FDBK", 0.1f, 0.8f, r.range (0.2f, 0.6f));
            m.setRange (ph, "MIX", 0.3f, 0.7f, r.range (0.4f, 0.6f));
            into (ph);
        }
        // Surge : waveshapers (saturations, fuzz, replis)
        if (has ("SHAPER") && ! soft && r.chance (R.num ("treat.surge." + role, ind ? 0.4f : (drum ? 0.12f : 0.18f))))
        {
            int sh = m.addModule ("SHAPER", pi, label (role, "Surge waveshaper"));
            Weights shapes = ind ? Weights { { "10", 3 }, { "11", 3 }, { "12", 2 }, { "6", 2 }, { "9", 2 }, { "14", 2 }, { "1", 1 } }
                                 : Weights { { "0", 3 }, { "15", 3 }, { "14", 2 }, { "16", 2 }, { "2", 2 }, { "5", 1 }, { "7", 1 } };
            const int shape = std::atoi (R.pick (r, "surge.shapes", shapes).c_str());
            m.setRange (sh, "SHAPE", (float) shape, (float) shape, (float) shape);
            m.setRange (sh, "DRIVE", 2, ind ? 30.0f : 18.0f, R.range (r, "surge.drive." + role, 4.0f, ind ? 24.0f : 12.0f).v);
            m.setRange (sh, "TONE", 3000, 18000, r.range (5000, 14000));
            m.setRange (sh, "MIX", 0.5f, 1.0f, r.range (0.6f, 1.0f));
            into (sh);
        }
        // RMC7 : effets MFX
        if (has ("MFX") && r.chance (R.num ("treat.mfx." + role, drum ? 0.1f : 0.14f)))
        {
            int fx = m.addModule ("MFX", pi, label (role, "effet RMC7"));
            // 1 Super filter, 3 Step filter, 5 Overdrive, 6 Distortion, 7 Fuzz, 8 HMS, 9 Saturator, 11 Bitcrusher, 12 Lofi, 14 Tape echo, 18 Slicer, 19 Ring
            Weights types = drum ? Weights { { "5", 2 }, { "6", 2 }, { "8", ind ? 4.0 : 1.0 }, { "9", 2 }, { "11", 2 }, { "12", 2 } }
                                 : Weights { { "1", 2 }, { "3", 3 }, { "14", 3 }, { "18", 2 }, { "19", ind ? 3.0 : 1.0 }, { "9", 2 } };
            const int t = std::atoi (R.pick (r, "mfx.types." + role, types).c_str());
            m.setRange (fx, "TYPE", (float) t, (float) t, (float) t);
            m.setRange (fx, "P1", 0.2f, 0.9f, r.range (0.3f, 0.8f));
            m.setRange (fx, "P2", 0.2f, 0.9f, r.range (0.3f, 0.8f));
            m.setRange (fx, "MIX", 0.4f, 1.0f, r.range (0.5f, 1.0f));
            into (fx);
        }
        // MS1 : rack d'effets
        if (has ("FXR") && r.chance (R.num ("treat.fxr." + role, 0.0f))) // 0.6.0 : plus tiré par défaut (MS1 retiré)
        {
            int fx = m.addModule ("FXR", pi, label (role, "effet MS1"));
            // 2 Ring, 3 Shifter, 4 Reso, 5 Formant, 7 Stutter, 8 Shimmer, 9 Tape, 10 LoFi, 12 PanTrem, 14 Wah, 17 Glue
            Weights types = drum ? Weights { { "4", 2 }, { "9", 2 }, { "10", 2 }, { "7", 1 }, { "17", 2 } }
                                 : Weights { { "2", ind ? 3.0 : 1.0 }, { "3", 1 }, { "4", 2 }, { "5", 2 }, { "8", 1 }, { "9", 3 }, { "12", 2 }, { "14", 1 } };
            const int t = std::atoi (R.pick (r, "fxr.types." + role, types).c_str());
            m.setRange (fx, "TYPE", (float) t, (float) t, (float) t);
            for (const char* k : { "A", "B", "C", "D" }) m.setRange (fx, k, 0.15f, 0.85f, r.range (0.25f, 0.75f));
            m.setRange (fx, "MIX", 0.25f, 0.8f, r.range (0.3f, 0.6f));
            into (fx);
        }
        // 0.6.0 : effets de Surge, de MODULAR (granulaire, gel, peignes) et FRAGMENT ENGINE
        {
            std::vector<std::string> used;
            static const std::map<std::string, float> defMore { { "KICK", 0.12f }, { "SNARE", 0.35f }, { "CLAP", 0.35f }, { "HAT", 0.3f }, { "CYMBAL", 0.25f }, { "PERC", 0.5f },
                { "BASS", 0.35f }, { "LEAD", 0.6f }, { "CHORD", 0.6f }, { "PAD", 0.6f }, { "ATMOS", 0.65f }, { "DRONE", 0.55f }, { "FX", 0.7f } };
            const float p1 = R.num ("treat.more." + role, R.num ("treat.more", 1.0f) * (defMore.count (role) ? defMore.at (role) : 0.4f));
            for (int i = 0; i < 2; ++i)
            {
                if (! r.chance (i == 0 ? p1 : p1 * R.num ("treat.moreSecond", 0.4f))) break;
                const std::string t = pickFx (R, r, role, ind, soft, used);
                if (t.empty()) break;
                if (isHeavy (t) && heavyCount (m) >= (int) R.num ("budget", 5.0f) + 2) continue;
                used.push_back (t);
                int fx = m.addModule (t, pi, label (role, t));
                styleFx (m, r, fx, role, ind);
                // résonateurs accordés : suivent la note de la partie
                auto* fd = findModule (t);
                const auto& pt = m.parts[(size_t) pi];
                if (fd && fd->in ("PITCH") >= 0 && pt.noteModule >= 0 && pt.notePitchPort >= 0)
                {
                    auto* nd = findModule (m.modules[(size_t) pt.noteModule].type);
                    if (nd && pt.notePitchPort < (int) nd->outs.size()) m.connect (pt.noteModule, nd->outs[(size_t) pt.notePitchPort], fx, "PITCH");
                }
                into (fx);
            }
        }
        // RMC7 : SCATTER (stutter, roll, tape stop…), allumé seulement dans certaines variantes
        if (has ("SCATTER") && r.chance (R.num ("treat.scatter." + role, R.num ("treat.scatter", drum || role == "LEAD" || role == "BASS" ? 0.22f : 0.08f))))
        {
            int sc = m.addModule ("SCATTER", pi, label (role, "SCATTER"));
            m.setRange (sc, "TYPE", 0, 9, (float) r.below (10));
            m.setRange (sc, "DEPTH", 2, 8, (float) r.between (2, 7));
            m.setRange (sc, "ON", 0, 1, 0);
            into (sc);
        }

        int out = m.addModule ("OUT", pi, label (role, "sortie"));
        m.parts[(size_t) pi].outModule = out;
        if (stereo) { m.connect (cur, "L", out, "L"); m.connect (cur, "R", out, "R"); }
        else m.connect (cur, outName (m, cur), out, "IN");

        // niveaux par défaut + mix.db
        // (0.6.0 : réglés à l'écoute des mesures du test des moteurs, kits et MS1 retirés des tirages)
        static const std::map<std::string, float> defDb { { "KICK", 0 }, { "SNARE", -1 }, { "CLAP", -3 }, { "HAT", 3 }, { "CYMBAL", 1 }, { "PERC", -7 },
            { "BASS", -1 }, { "LEAD", -1 }, { "CHORD", 3 }, { "PAD", -9 }, { "ATMOS", -11 }, { "DRONE", -12 }, { "FX", -7 } };
        // 0.8.0 : l'équilibre par rôle va dans la mise à niveau (TRIM) ; LEVEL ne garde que le réglage de la recette
        m.setParam (out, "TRIM", defDb.count (role) ? defDb.at (role) : -10.0f);
        m.setParam (out, "LEVEL", R.num ("mix.db." + role, 0.0f));
        if (! stereo && (role == "HAT" || role == "PERC" || role == "CYMBAL" || role == "ATMOS")) m.setParam (out, "PAN", r.range (-0.45f, 0.45f));
        if (role != "KICK" && role != "BASS" && role != "DRONE" && R.chance (r, "mix.highpass", 0.5f)) m.setParam (out, "LOWCUT", r.range (120, 220));
        if (role == "BASS" || role == "PAD" || role == "CHORD" || role == "DRONE" || role == "ATMOS")
            if (R.chance (r, "mix.sidechain", 0.5f)) m.setParam (out, "DUCK", R.range (r, "mix.sidechainDepth", 0.3f, 0.8f).v);

        // envois : delay et réverbe
        static const std::map<std::string, float> defDelay { { "SNARE", 0.15f }, { "CLAP", 0.2f }, { "HAT", 0.1f }, { "PERC", 0.35f }, { "LEAD", 0.6f }, { "CHORD", 0.55f }, { "FX", 0.4f }, { "ATMOS", 0.3f } };
        static const std::map<std::string, float> defVerb { { "SNARE", 0.4f }, { "CLAP", 0.55f }, { "HAT", 0.2f }, { "CYMBAL", 0.4f }, { "PERC", 0.45f }, { "LEAD", 0.5f }, { "CHORD", 0.6f },
            { "PAD", 0.9f }, { "ATMOS", 0.8f }, { "DRONE", 0.6f }, { "FX", 0.7f } };
        const float space = R.num ("space", 1.0f);
        auto send = [&] (int fx, float amt)
        {
            if (stereo) { m.connect (cur, "L", fx, "IN", amt * 0.6f); m.connect (cur, "R", fx, "IN", amt * 0.6f); }
            else m.connect (cur, outName (m, cur), fx, "IN", amt);
        };
        // 0.8.0 : envois vers les bus partagés A (réverbe) et B (delay) de la table de mixage ;
        // "send": { "perPart": 1 } garde l'ancien delay / réverbe propre à chaque partie
        if (R.num ("send.perPart", 0.0f) < 0.5f)
        {
            if (r.chance (R.num ("send.delay." + role, defDelay.count (role) ? defDelay.at (role) : 0.0f) * space))
                m.setParam (out, "SENDB", R.range (r, "send.delayAmount", 0.15f, 0.45f).v);
            if (r.chance (R.num ("send.reverb." + role, defVerb.count (role) ? defVerb.at (role) : 0.0f) * space))
                m.setParam (out, "SENDA", R.range (r, "send.reverbAmount", 0.2f, 0.6f).v * (role == "PAD" || role == "ATMOS" ? 1.5f : 1.0f));
            return;
        }
        if (r.chance (R.num ("send.delay." + role, defDelay.count (role) ? defDelay.at (role) : 0.0f) * space))
        {
            int dl = m.addModule ("DELAY", pi, label (role, "delay"));
            m.setRange (dl, "TIME", 0, 7, (float) R.pickInt (r, "delay.times", { 2, 2, 3, 4, 6 }));
            m.setRange (dl, "FDBK", 0.2f, 0.8f, R.range (r, "delay.feedback", 0.25f, 0.6f).v);
            m.setRange (dl, "TONE", 1000, 8000, r.range (1500, 6000));
            m.setParam (dl, "PINGPONG", r.chance (0.6f) ? 1.0f : 0.0f);
            send (dl, R.range (r, "send.delayAmount", 0.15f, 0.45f).v);
            m.connect (dl, "L", out, "L");
            m.connect (dl, "R", out, "R");
        }
        if (r.chance (R.num ("send.reverb." + role, defVerb.count (role) ? defVerb.at (role) : 0.0f) * space))
        {
            int rv = m.addModule ("REVERB", pi, label (role, "reverbe"));
            m.setRange (rv, "SIZE", 0.3f, 0.95f, R.range (r, "reverb.size", 0.45f, 0.85f).v);
            m.setRange (rv, "DAMP", 0.2f, 0.8f, r.range (0.3f, 0.7f));
            m.setParam (rv, "WIDTH", r.range (0.6f, 1.0f));
            send (rv, R.range (r, "send.reverbAmount", 0.2f, 0.6f).v * (role == "PAD" || role == "ATMOS" ? 1.5f : 1.0f));
            m.connect (rv, "L", out, "L");
            m.connect (rv, "R", out, "R");
        }
    }

    static std::string outName (const Model& m, int mod)
    {
        auto* d = findModule (m.modules[(size_t) mod].type);
        if (! d || d->outs.empty()) return "OUT";
        if (d->type == "VCO") return "MIX";
        return d->outs[0];
    }

    static void finishPart (Model& m, const Recipe& R, int pi, bool notesOnly = false)
    {
        Rng r (m.parts[(size_t) pi].seed ^ 0x6A7Bu);
        if (! m.parts[(size_t) pi].straightKick)
        {
            drumGrammar (m, R, r, pi);
            setAlive (m, R, r, pi);
            applyPlayCard (m, R, pi, notesOnly);
        }
        makeSlots (m, R, pi, m.parts[(size_t) pi].seed ^ 0xA5A5u);
    }

    // ================================================================ motifs vivants (1.1.0)
    // Chaque séquenceur reçoit un peu de « vivant » selon son rôle (et le style : clé alive.ROLE = [min, max])
    static void setAlive (Model& m, const Recipe& R, Rng& r, int pi)
    {
        const std::string role = m.parts[(size_t) pi].role;
        static const std::map<std::string, std::pair<float, float>> def {
            { "KICK", { 0.08f, 0.22f } }, { "SNARE", { 0.2f, 0.4f } }, { "CLAP", { 0.2f, 0.4f } }, { "HAT", { 0.3f, 0.55f } },
            { "CYMBAL", { 0.2f, 0.4f } }, { "PERC", { 0.35f, 0.65f } }, { "BASS", { 0.2f, 0.4f } }, { "LEAD", { 0.3f, 0.55f } },
            { "CHORD", { 0.1f, 0.25f } }, { "PAD", { 0.05f, 0.15f } }, { "ATMOS", { 0.05f, 0.2f } }, { "DRONE", { 0.0f, 0.1f } }, { "FX", { 0.25f, 0.45f } } };
        auto it = def.find (role);
        const auto lh = it == def.end() ? std::pair<float, float> { 0.1f, 0.3f } : it->second;
        for (int mi : m.parts[(size_t) pi].modules)
        {
            const auto& t = m.modules[(size_t) mi].type;
            if (t != "TRIGSEQ" && t != "STEPSEQ" && t != "EUCLID") continue;
            auto g = R.range (r, "alive." + role, lh.first, lh.second);
            m.setRange (mi, "ALIVE", g.lo, std::min (1.0f, g.hi + 0.15f), g.v);
        }
    }

    // ================================================================ grammaires de batterie (1.1.0)
    // Un motif d'une mesure devient une phrase de 2 mesures : la 2e répond à la 1re (relance, trou, roulement, réponse).
    // Les percussions se posent dans les trous du kick et de la caisse claire, par cellules (3-3-2, clave, galop...).
    static std::array<float, 16> drumMask (const Model& m, const char* role)
    {
        std::array<float, 16> mask {};
        for (auto& pt : m.parts)
        {
            if (pt.role != role || pt.noteModule < 0 || pt.noteModule >= (int) m.modules.size()) continue;
            const auto& ms = m.modules[(size_t) pt.noteModule];
            if (ms.type != "TRIGSEQ" || ms.data.empty()) continue;
            const int len = std::max (1, (int) ms.data[0]);
            for (int i = 0; i < 16; ++i)
            {
                const double division = divFactor ((int) m.getParam (pt.noteModule, "DIV"));
                const int first = (int) std::ceil (i / division);
                const int end = (int) std::ceil ((i + 1) / division);
                for (int step = first; step < end; ++step)
                {
                    const size_t k = (size_t) (step % len) + 1;
                    if (k < ms.data.size()) mask[(size_t) i] = std::max (mask[(size_t) i], ms.data[k]);
                }
            }
        }
        return mask;
    }

    static std::array<float, 16> percCells (const Model& m, const Recipe& R, Rng& r, std::string& name)
    {
        static const std::vector<std::pair<const char*, std::vector<int>>> cells {
            { "3-3-2", { 0, 3, 6, 8, 11, 14 } }, { "clave", { 0, 3, 6, 10, 12 } }, { "rumba", { 0, 3, 7, 10, 12 } },
            { "galop", { 0, 2, 3, 8, 10, 11 } }, { "contretemps", { 1, 5, 9, 13 } }, { "3-3-3-3-4", { 0, 3, 6, 9, 12 } },
            { "5-5-6", { 0, 5, 10 } }, { "doubles", { 2, 3, 10, 11 } } };
        Weights w;
        for (auto& c : cells) w.push_back ({ c.first, 1.0 });
        name = R.pick (r, "grammar.percCells", w);
        std::vector<int> hits = cells.front().second;
        for (auto& c : cells) if (name == c.first) hits = c.second;
        const int rot = r.chance (0.5f) ? 0 : r.between (1, 3);
        const auto kick = drumMask (m, "KICK"), snare = drumMask (m, "SNARE"), clap = drumMask (m, "CLAP");
        std::array<float, 16> a {};
        bool first = true;
        for (int h : hits)
        {
            int i = (h + rot) % 16;
            const auto busy = [&] (int k) { return kick[(size_t) k] > 0.5f || snare[(size_t) k] > 0.5f || clap[(size_t) k] > 0.5f; };
            if (busy (i)) { if (! busy ((i + 1) % 16) && r.chance (0.6f)) i = (i + 1) % 16; else continue; }
            a[(size_t) i] = first ? 1.0f : r.range (0.55f, 0.85f);
            first = false;
        }
        // quelques notes fantômes dans les trous
        for (int i = 0; i < 16; ++i)
            if (a[(size_t) i] <= 0.0f && kick[(size_t) i] <= 0.0f && r.chance (0.12f)) a[(size_t) i] = r.range (0.25f, 0.4f);
        int count = 0;
        for (float v : a) count += v > 0.0f ? 1 : 0;
        if (count == 0) a[3] = 0.9f;
        return a;
    }

    static void drumGrammar (Model& m, const Recipe& R, Rng& r, int pi)
    {
        auto& pt = m.parts[(size_t) pi];
        const std::string role = pt.role;
        if (roleIndex (role) < 0 || roleIndex (role) > 5) return;
        if (pt.noteModule < 0 || pt.noteModule >= (int) m.modules.size()) return;
        auto& ms = m.modules[(size_t) pt.noteModule];
        if (ms.type != "TRIGSEQ" || ms.data.empty()) return;
        if ((int) ms.data[0] != 16)
        {
            // beat complet de 2 mesures : déjà une phrase, seulement des conditions par pas ; les boucles impaires gardent leur longueur
            if ((int) ms.data[0] == 32 && ms.data.size() >= 193 && R.chance (r, "grammar.conditions", 0.6f)) addConditions (ms.data, role, r);
            return;
        }
        if (! R.chance (r, "grammar.on", 0.85f)) return;
        auto& d = ms.data;
        d.resize (65, 0.0f);
        std::array<float, 16> a {};
        for (int i = 0; i < 16; ++i) a[(size_t) i] = d[(size_t) i + 1];
        std::string cellName;
        if (role == "PERC" && R.chance (r, "grammar.cells", 0.6f))
        {
            a = percCells (m, R, r, cellName);
            pt.desc += " · cellule " + cellName;
        }
        // la 2e mesure répond à la 1re
        const std::string k = "grammar." + lowerS (role) + ".turn";
        Weights w;
        if (role == "KICK") w = { { "same", 4 }, { "pickup", 2 }, { "gap", 1 } };
        else if (role == "SNARE" || role == "CLAP") w = { { "same", 2 }, { "roll", 2 }, { "pickup", 2 }, { "gap", 1 } };
        else if (role == "HAT") w = { { "same", 2 }, { "double", 2 }, { "gap", 1 }, { "answer", 1 } };
        else if (role == "CYMBAL") w = { { "same", 3 }, { "gap", 1 } };
        else w = { { "answer", 3 }, { "pickup", 1 }, { "roll", 1 }, { "same", 1 } };
        const std::string turn = R.pick (r, k, w);
        std::array<float, 16> b = a;
        if (turn == "pickup")
        {
            // relance : un ou deux coups juste avant le premier temps
            const int at = role == "KICK" ? (r.chance (0.6f) ? 15 : 14) : (r.chance (0.5f) ? 15 : 13);
            b[(size_t) at] = std::max (b[(size_t) at], role == "KICK" ? 0.75f : 0.7f);
            if (role != "KICK" && r.chance (0.4f)) b[(size_t) at - 1] = std::max (b[(size_t) at - 1], 0.45f);
        }
        else if (turn == "gap")
        {
            // trou : le dernier temps respire
            const int from = role == "KICK" ? 12 : (r.chance (0.5f) ? 12 : 14);
            for (int i = from; i < 16; ++i) b[(size_t) i] = 0.0f;
        }
        else if (turn == "roll")
        {
            // roulement qui monte
            for (int i = 12; i < 16; ++i) b[(size_t) i] = 0.4f + 0.15f * (float) (i - 12);
        }
        else if (turn == "double")
        {
            // charleston : le dernier temps en doubles croches
            for (int i = 12; i < 16; ++i) b[(size_t) i] = std::max (b[(size_t) i], i % 2 == 0 ? 0.55f : 0.75f);
        }
        else if (turn == "answer")
        {
            // réponse : la 2e moitié de la mesure décalée d'un ou deux pas
            const int sh = r.chance (0.5f) ? 1 : 2;
            std::array<float, 16> c = b;
            for (int i = 8; i < 16; ++i) c[(size_t) i] = b[(size_t) (8 + ((i - 8 - sh + 8) % 8))];
            b = c;
            if (b[0] <= 0.0f && a[0] > 0.0f) b[0] = a[0];
        }
        d[0] = turn == "same" ? 16.0f : 32.0f;
        for (int i = 0; i < 16; ++i) { d[(size_t) i + 1] = a[(size_t) i]; d[(size_t) i + 17] = turn == "same" ? 0.0f : b[(size_t) i]; }
        // conditions par pas (1.2.0) : des coups qui ne jouent qu'un tour sur deux, sur quatre, ou seulement dans les roulements
        if (R.chance (r, "grammar.conditions", 0.6f)) addConditions (d, role, r);
        static const std::map<std::string, const char*> names { { "pickup", "relance" }, { "gap", "trou" }, { "roll", "roulement" }, { "double", "doubles" }, { "answer", "reponse" } };
        auto nm = names.find (turn);
        if (nm != names.end()) pt.desc += std::string (" · phrase ") + nm->second;
    }

    static void addConditions (std::vector<float>& d, const std::string& role, Rng& r)
    {
        {
            d.resize (193, 0.0f);
            const int L = (int) d[0];
            auto setC = [&] (int i, float v, int cond)
            {
                if (i < 0 || i >= L || d[(size_t) i + 1] > 0.0f) return;   // jamais sur un coup du motif
                d[(size_t) i + 1] = v;
                d[(size_t) (65 + i)] = (float) cond;
            };
            auto ratchet = [&] (int i, int n) { if (i >= 0 && i < L && d[(size_t) i + 1] > 0.0f) d[(size_t) (129 + i)] = (float) n; };
            if (role == "HAT")
            {
                for (int k = 0; k < 2; ++k) setC (r.below (L), r.range (0.35f, 0.6f), r.chance (0.5f) ? 1 : 2);
                if (r.chance (0.45f)) ratchet (r.chance (0.5f) ? L - 1 : L / 2 - 1, 2);
            }
            else if (role == "SNARE" || role == "CLAP")
            {
                setC (L - 2, 0.45f, 4);
                if (r.chance (0.4f)) for (int i = L - 4; i < L; ++i) setC (i, 0.35f + 0.12f * (float) (i - (L - 4)), 5);
            }
            else if (role == "PERC")
            {
                for (int k = 0; k < 2; ++k) setC (r.below (L), r.range (0.4f, 0.8f), r.chance (0.5f) ? 7 : 3);
                if (r.chance (0.35f)) ratchet (r.below (L), r.chance (0.6f) ? 2 : 3);
            }
            else if (role == "KICK" && r.chance (0.35f)) setC (L - 1, 0.7f, 4);
            else if (role == "CYMBAL" && d[1] > 0.0f) d[65] = 3.0f;
        }
    }

    // ================================================================ variations
    static void redrawKnobs (Model& m, int mi, Rng& r, float amount)
    {
        auto& ms = m.modules[(size_t) mi];
        auto* d = findModule (ms.type);
        if (! d) return;
        for (size_t k = 0; k < ms.p.size(); ++k)
        {
            auto& pd = d->params[k];
            if (! pd.varies) continue;
            auto rg = ms.range[k];
            if (rg.second - rg.first <= 1e-6f) continue;
            float nv = r.range (rg.first, rg.second);
            if (pd.steps > 0) nv = std::round (nv);
            ms.p[k] = amount >= 1.0f ? nv : lerpf (ms.p[k], nv, amount);
            if (pd.steps > 0) ms.p[k] = std::round (ms.p[k]);
        }
    }

    static int nearestDegree (const Scale& sc, int semi)
    {
        int best = 0, bestDist = 1000;
        for (int dg = -14; dg <= 21; ++dg)
        {
            int dist = std::abs (sc.degreeToSemi (dg) - semi);
            if (dist < bestDist) { bestDist = dist; best = dg; }
        }
        return best;
    }

    static void mutatePart (Model& m, const Recipe& R, int pi, float a, Rng& r, bool forSlots)
    {
        (void) forSlots;
        const float rhythm = R.num ("variation.rhythm", 1.0f), knobs = R.num ("variation.knobs", 1.0f);
        const Scale sc = Scale::byIndex (m.scale);
        const bool kick = m.parts[(size_t) pi].role == "KICK";
        const int fixedSeq = m.parts[(size_t) pi].notesFixed ? m.parts[(size_t) pi].noteModule : -1;
        for (int mi : m.parts[(size_t) pi].modules)
        {
            auto& ms = m.modules[(size_t) mi];
            auto* d = findModule (ms.type);
            if (! d || mi == fixedSeq) continue;   // notes figées : le séquenceur ne bouge plus
            if (ms.type == "TRIGSEQ" && ! ms.data.empty())
            {
                int len = (int) ms.data[0];
                for (int i = 0; i < len && i < 64; ++i)
                {
                    float& v = ms.data[(size_t) i + 1];
                    const bool protect = (kick && i % 4 == 0) || i == 0;
                    if (v > 0 && ! protect && r.chance (a * 0.25f * rhythm)) v = 0;
                    else if (v == 0 && r.chance (a * 0.1f * rhythm)) v = r.range (0.35f, kick ? 0.7f : 1.0f);
                    else if (v > 0) v = clampf (v + (r.uni() - 0.5f) * a * 0.4f, 0.2f, 1.0f);
                }
            }
            else if (ms.type == "STEPSEQ" && ms.data.size() > 4)
            {
                int len = (int) ms.data[0];
                std::vector<int> used;
                for (int i = 0; i < len && i < 64; ++i) if (ms.data[(size_t) (1 + i * 4)] > 0.5f) used.push_back ((int) ms.data[(size_t) (2 + i * 4)]);
                for (int i = 0; i < len && i < 64; ++i)
                {
                    size_t k = 1 + (size_t) i * 4;
                    float& gate = ms.data[k];
                    float& note = ms.data[k + 1];
                    if (gate > 0.5f)
                    {
                        if (r.chance (a * 0.3f * rhythm))
                        {
                            int dg = nearestDegree (sc, (int) note) + r.between (-2, 2);
                            note = (float) sc.degreeToSemi (dg);
                        }
                        if (i != 0 && r.chance (a * 0.15f * rhythm)) gate = 0.0f;
                    }
                    else if (r.chance (a * 0.15f * rhythm) && ! used.empty())
                    {
                        gate = 1.0f;
                        note = (float) used[(size_t) r.below ((int) used.size())];
                    }
                    if (r.chance (a * 0.2f)) ms.data[k + 2] = ms.data[k + 2] > 0.5f ? 0.0f : 1.0f;
                    if (r.chance (a * 0.15f)) ms.data[k + 3] = ms.data[k + 3] > 0.5f ? 0.0f : 1.0f;
                }
            }
            else if (ms.type == "STEPLFO" && ms.data.size() >= 16)
            {
                for (int i = 0; i < 16; ++i)
                    if (r.chance (a * 0.35f)) ms.data[(size_t) i] = std::round (r.range (-1.0f, 1.0f) * 4.0f) / 4.0f;
            }
            else if (ms.type == "RANDOM" && ms.data.size() >= 33)
            {
                for (int i = 0; i < 16; ++i)
                    if (r.chance (a * 0.4f))
                    {
                        ms.data[(size_t) (1 + i * 2)] = (float) r.below (8);
                        ms.data[(size_t) (2 + i * 2)] = r.chance (0.6f) ? 1.0f : 0.0f;
                    }
            }
            // Sur les batteries techno les variantes peuvent modifier le rythme,
            // et conservent le timbre de la source et les réglages de sortie.
            if (m.parts[(size_t) pi].stableDrumSound && d->category != "Sequenceurs") continue;
            // réglages
            for (size_t k = 0; k < ms.p.size(); ++k)
            {
                auto& pd = d->params[k];
                if (! pd.varies) continue;
                auto rg = ms.range[k];
                if (rg.second - rg.first <= 1e-6f) continue;
                if (pd.steps > 0)
                {
                    if (r.chance (a * 0.25f * knobs)) ms.p[k] = std::round (r.range (rg.first, rg.second));
                }
                else if (r.chance (a * 0.6f * knobs))
                    ms.p[k] = lerpf (ms.p[k], r.range (rg.first, rg.second), a);
            }
        }
    }

    // Variante H : version allégée (moins de coups, moins de notes)
    static void thinPart (Model& m, int pi, Rng& r)
    {
        for (int mi : m.parts[(size_t) pi].modules)
        {
            auto& ms = m.modules[(size_t) mi];
            if (ms.type == "TRIGSEQ" && ! ms.data.empty())
            {
                int len = (int) ms.data[0];
                for (int i = 1; i < len && i < 64; ++i) if (r.chance (0.6f)) ms.data[(size_t) i + 1] = 0.0f;
            }
            else if (ms.type == "STEPSEQ" && ! ms.data.empty())
            {
                int len = (int) ms.data[0];
                for (int i = 1; i < len && i < 64; ++i) if (r.chance (0.5f)) ms.data[(size_t) (1 + i * 4)] = 0.0f;
            }
            else if (ms.type == "EUCLID")
            {
                auto* d = findModule (ms.type);
                int k = d->param ("HITS");
                ms.p[(size_t) k] = std::max (1.0f, std::round (ms.p[(size_t) k] * 0.5f));
            }
            else if (ms.type == "VCF" || ms.type == "FILTER")
            {
                auto* d = findModule (ms.type);
                int k = d->param ("CUTOFF");
                ms.p[(size_t) k] = std::max (ms.range[(size_t) k].first, ms.p[(size_t) k] * 0.6f);
            }
        }
    }
};
} // namespace rr
