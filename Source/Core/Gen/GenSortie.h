// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Sortie ».
// Traitement et sortie : chaîne d'effets, niveau, envois
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ================================================================ traitement + sortie

inline void Generator::finishChain (Model& m, const Recipe& R, Rng& r, int pi, int dry)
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

inline std::string Generator::outName (const Model& m, int mod)
{
    auto* d = findModule (m.modules[(size_t) mod].type);
    if (! d || d->outs.empty()) return "OUT";
    if (d->type == "VCO") return "MIX";
    return d->outs[0];
}

inline void Generator::finishPart (Model& m, const Recipe& R, int pi, bool notesOnly)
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

} // namespace rr
