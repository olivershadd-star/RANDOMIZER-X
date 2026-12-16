// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Melodie ».
// Mélodies : phrases, basse, lead, accords et nappes
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ---------------------------------------------------------------- phrases mélodiques

inline std::vector<float> Generator::phrase (const Model& m, Rng& r, const std::string& name, int& len)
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
inline int Generator::subtractiveVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& key, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, bool super, float cutLo, float cutHi)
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

inline int Generator::buildBass (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

inline int Generator::buildLead (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

inline int Generator::ensureHarmony (Model& m, Rng& r)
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

inline int Generator::buildChordPad (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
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

} // namespace rr
