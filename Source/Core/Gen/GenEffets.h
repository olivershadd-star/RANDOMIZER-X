// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Effets ».
// Effets de Surge, de MODULAR et de FRAGMENT, modulations tirées
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ---------------------------------------------------------------- effets de Surge, de MODULAR et FRAGMENT

inline std::string Generator::pickFx (const Recipe& R, Rng& r, const std::string& role, bool ind, bool soft, const std::vector<std::string>& used)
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
inline void Generator::styleFx (Model& m, Rng& r, int fx, const std::string& role, bool ind)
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
inline int Generator::addModSource (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type)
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

inline void Generator::addModulations (Model& m, const Recipe& R, Rng& r, int pi)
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
inline void Generator::slotDepths (Part& pt, Rng& r)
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

} // namespace rr
