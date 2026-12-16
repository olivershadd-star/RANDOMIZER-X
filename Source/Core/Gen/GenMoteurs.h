// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Moteurs ».
// Moteurs externes (RMC7, MODULAR, Plaits, kits)
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ================================================================ moteurs externes

inline bool Generator::has (const char* type)
{ return findModule (type) != nullptr; }

inline bool Generator::isStereo (const Model& m, int mod)
{
    auto* d = findModule (m.modules[(size_t) mod].type);
    return d && d->out ("L") >= 0 && d->out ("R") >= 0 && d->type != "DELAY" && d->type != "REVERB";
}

// Modules lourds (moteurs de MODULAR) : au-delà du budget de la recette, on prend plus léger
inline bool Generator::isHeavy (const std::string& t)
{
    return t == "MS1" || t == "RESO" || t == "RESONATOR" || t == "GRANULAR" || t == "FREEZE" || t == "SEMI" || t == "WTABLE" || t == "COMBULATOR";
}

inline int Generator::heavyCount (const Model& m)
{
    int n = 0;
    for (auto& ms : m.modules) n += isHeavy (ms.type) ? 1 : 0;
    return n;
}

inline std::string Generator::pickW (Rng& r, const Weights& w)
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
inline std::string Generator::pickAvail (const Model& m, const Recipe& R, Rng& r, const std::string& key, Weights defaults)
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

inline std::vector<std::string> Generator::strings (const Recipe& R, const std::string& key, std::vector<std::string> defaults)
{
    auto& v = R.at (key);
    std::vector<std::string> out;
    if (v.isArray()) for (size_t i = 0; i < v.size(); ++i) if (v[i].isString()) out.push_back (v[i].str());
    if (v.isString()) out.push_back (v.str());
    return out.empty() ? defaults : out;
}

inline std::string Generator::upper (std::string s)
{ for (auto& c : s) c = (char) std::toupper ((unsigned char) c); return s; }

inline std::string Generator::lowerS (std::string s)
{ for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

// Un son de la banque d'un moteur, dans une des catégories voulues
inline int Generator::bankPick (Rng& r, const std::string& module, const std::vector<std::string>& cats)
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

inline std::string Generator::bankName (const std::string& module, int i)
{
    auto it = banks().find (module);
    if (it == banks().end() || i < 0 || i >= (int) it->second.size()) return module;
    return it->second[(size_t) i].name;
}

// Voix d'un synthé importé (MS1 ou TONE de RMC7) : notes simples ou accords (chordSrc = HARMONY)
inline int Generator::engineVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& engine, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int chordSrc, int octave, std::vector<std::string> catsMs1, std::vector<std::string> catsTone)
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
inline int Generator::plaitsModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, bool pitched)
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
inline int Generator::kitModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int pad)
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

inline int Generator::kitVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int trigSrc, const std::string& trigOut, int pad)
{
    int mod = kitModule (m, R, r, pi, role, pad);
    m.connect (trigSrc, trigOut, mod, "TRIG");
    return mod;
}

// Le moteur de MODULAR : 0 Metal, 1 Bois, 2 Grain, 3 Gel, 4 Peigne, 5 Choc
inline int Generator::resoVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int kind, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int tuneSemis)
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
inline int Generator::holdSource (Model& m, int pi, const std::string& role, int oct)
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

} // namespace rr
