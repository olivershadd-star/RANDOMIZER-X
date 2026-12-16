// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Actions ».
// Actions : RANDOM, pistes choisies, boutons de partie, retouches à la main, VARIATION
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ---------------------------------------------------------------- Random

inline Model Generator::random (const Recipe& base, uint32_t seed, const Model* keepLocked)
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
inline Model Generator::fromRoles (const Recipe& base, uint32_t seed, std::vector<std::string> roles, const Model* keep)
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
inline bool Generator::kept (const Part& pt)
{ return pt.locked || pt.notesFixed; }

// Le tempo d'un style : zones pondérées [[min, max, poids], ...]
inline double Generator::pickTempo (const Recipe& R, Rng& r)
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
inline std::pair<double, double> Generator::tempoRange (const Recipe& R)
{
    auto& zones = R.at ("tempo");
    double lo = 1e9, hi = 0;
    for (size_t i = 0; i < zones.size(); ++i) { lo = std::min (lo, zones[i][0].num (lo)); hi = std::max (hi, zones[i][1].num (hi)); }
    if (hi <= 0) return { 124.0, 132.0 };
    return { lo, hi };
}

// RANDOM en gardant des pistes : le tempo suit le style quand on en change, le beat est retiré
// sauf si une batterie gardée en dépend
inline void Generator::keepGlobals (Model& m, const Recipe& R, Rng& r)
{
    if (m.styleId != R.id()) m.tempo = pickTempo (R, r);
    bool drums = false;
    for (auto& pt : m.parts) drums |= roleIndex (pt.role) >= 0 && roleIndex (pt.role) <= 3;
    if (! drums) { m.beat.clear(); m.beatStyle.clear(); }
}

// Pistes aux notes figées : RANDOM change leur son mais garde leur séquenceur et leurs notes (les 8 variantes).
// Le nouveau son est tiré jusqu'à tomber sur le même genre de séquenceur ; sinon la piste reste telle quelle.
inline void Generator::resoundFixed (Model& m, const Recipe& R, Rng& r)
{
    for (int pi = 0; pi < (int) m.parts.size(); ++pi)
        if (m.parts[(size_t) pi].notesFixed && ! m.parts[(size_t) pi].locked) resoundOne (m, R, r, pi);
}

inline bool Generator::resoundOne (Model& m, const Recipe& R, Rng& r, int pi)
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
inline void Generator::rerollTrack (Model& m, const Recipe& base, int pi, uint32_t seed)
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
inline int Generator::addTrack (Model& m, const Recipe& base, const std::string& role, uint32_t seed)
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

inline void Generator::setLevel (Model& m, int pi, float db)
{
    auto& pt = m.parts[(size_t) pi];
    if (pt.outModule < 0) return;
    m.setParam (pt.outModule, "LEVEL", db);
    for (size_t k = 0; k < pt.modules.size(); ++k)
        if (pt.modules[k] == pt.outModule)
            for (auto& sl : pt.slots) if (k < sl.p.size()) sl.p[k] = m.modules[(size_t) pt.outModule].p;
}

// ---------------------------------------------------------------- boutons de partie

inline void Generator::rollPart (Model& m, const Recipe& base, const std::string& role, Mode mode, uint32_t seed)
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

// Les sons possibles pour un rôle : moteur et voix (ce que « Changer le son » propose)
inline std::vector<Generator::SoundOption> Generator::soundOptions (const std::string& role)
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
inline int Generator::changeSound (Model& m, const Recipe& base, int pi, const std::string& mergeJson)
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
inline bool Generator::rerollNotes (Model& m, const Recipe& base0, int pi, uint32_t seed)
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
inline bool Generator::chainIsStereo (const Model& m, int pi)
{
    const int out = m.parts[(size_t) pi].outModule;
    if (out < 0) return true;
    auto* od = findModule ("OUT");
    for (auto& c : m.cables)
        if (c.dst == out && od && c.dstPort == od->in ("IN")) return false;
    return true;
}

inline bool Generator::isRemovable (const Model& m, int mi)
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
inline int Generator::insertEffect (Model& m, int pi, const std::string& type)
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
inline void Generator::variation (Model& m, const Recipe& R0, float amount, uint32_t seed, const std::vector<int>& currentSlots)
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
inline void Generator::varySlot (Model& m, const Recipe& R, int pi, int src, int dst, float amount, uint32_t seed)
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
inline void Generator::avoidTrack (Model& m, int target, int source)
{ avoidSteps (m, target, source); }

inline void Generator::varyBeatPublic (std::vector<float>& d, const std::string& role, Rng& r, float amount)
{ varyBeat (d, role, r, amount); }

// Retire tous les réglages (pas les câbles) de la variante en cours
inline void Generator::randomKnobs (Model& m, uint32_t seed, const std::vector<int>& currentSlots)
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
inline int Generator::addModSourcePublic (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type)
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
inline void Generator::makeSlots (Model& m, const Recipe& R, int pi, uint32_t seed)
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
inline Recipe Generator::recipeFor (const Recipe& base, const Model& m)
{
    Recipe R = base;
    forModel (R, base, m);
    return R;
}

// Le socle d'une recette (0.2.0) : ce qui ne se tire jamais autrement (ta béchamel).
// Par défaut : tempo, gamme, mix ; plus le kick pour la techno.
inline std::vector<std::string> Generator::socleOf (const Recipe& R)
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

inline bool Generator::inSocle (const Recipe& R, const std::string& what)
{
    for (auto& k : socleOf (R)) if (k == what) return true;
    return false;
}

// Les variantes de la recette (0.2.0) : "variantes": [{ "nom": "...", "poids": 1, "merge": {...} }]
inline std::string Generator::varName (const Json& v, size_t i)
{ return v.get ("nom").str ("variante " + std::to_string (i + 1)); }

} // namespace rr
