// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Batterie ».
// Batteries : beats complets, kick, caisse claire, clap, charlestons, percussions
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ---------------------------------------------------------------- KICK

// ================================================================ beats complets (1.3.0)

// Le beat du rack : tiré une fois par style (clé "beat" : familles ou beats précis, "free" = motifs séparés),
// partagé par le kick, la caisse claire et le premier charleston
inline const BeatDef* Generator::beatOf (Model& m, const Recipe& R, Rng& r)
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
inline void Generator::varyBeat (std::vector<float>& d, const std::string& role, Rng& r, float amount)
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

inline int Generator::buildKick (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

inline int Generator::buildSnareClap (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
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

inline int Generator::buildHat (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role)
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

inline int Generator::buildPerc (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed)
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

} // namespace rr
