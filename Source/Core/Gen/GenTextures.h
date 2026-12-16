// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Textures ».
// Textures : atmosphère, pistes liées, drone, FX
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ---------------------------------------------------------------- ATMOS

// Choeur sombre tenu (1.2.0) : voix de formants sur une note tenue, voyelle qui dérive
inline int Generator::choirTexture (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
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
inline void Generator::avoidSteps (Model& m, int target, int source)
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

inline void Generator::linkTracks (Model& m, const Recipe& R, Rng& r)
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

inline int Generator::buildAtmos (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

inline int Generator::buildDrone (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

inline int Generator::buildFx (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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
inline void Generator::retype (Model& m, int k, const char* type)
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

inline float Generator::noteHz (int midi)
{ return 440.0f * std::pow (2.0f, (float) (midi - 69) / 12.0f); }

// MODULAR éclaté : une excitation (bois, métal, choc...) qui frappe un résonateur à deux corps
inline int Generator::modularStrike (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& kn, int pitchSrc, const std::string& pitchOut, int trigSrc, const std::string& trigOut, int tuneSemis, bool longTail)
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
inline int Generator::modularTexture (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int hold, int oct)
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

} // namespace rr
