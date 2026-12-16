// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Parties ».
// Construction d'une partie : surprise, moteur, caractère
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ================================================================ parties

inline int Generator::newPart (Model& m, const std::string& role, uint32_t seed, const std::string& desc)
{
    Part pt;
    pt.role = role;
    pt.seed = seed;
    pt.desc = desc;
    m.parts.push_back (pt);
    return (int) m.parts.size() - 1;
}

inline std::string Generator::label (const std::string& role, const std::string& what)
{
    int ri = roleIndex (role);
    return std::string (ri >= 0 ? kRoleNames[(size_t) ri] : role.c_str()) + " · " + what;
}

// Règle un module depuis une clé de recette ("kick.params.DECAY" → [a,b])
inline void Generator::knob (Model& m, const Recipe& R, Rng& r, int mod, const std::string& key, const std::string& param, float lo, float hi)
{
    auto rg = R.range (r, key, lo, hi);
    m.setRange (mod, param, rg.lo, rg.hi, rg.v);
}

// Les banques expérimentales ont leur propre tirage. Ajouter une carte ne change pas
// les poids relatifs des fragments historiques, ni la suite aléatoire du générateur.
inline const Json* Generator::extraCard (const Recipe& R, const std::string& role, const char* bankType, uint32_t seed, float defaultChance)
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
inline void Generator::applyPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly)
{
    auto& part = m.parts[(size_t) pi];
    if (part.surprise != "jeu") return;
    if (tryPlayCard (m, R, pi, notesOnly)) return;
    part.surprise.clear();
    const auto at = part.desc.find (" · [Jeu X]");
    if (at != std::string::npos) part.desc.erase (at, std::string (" · [Jeu X]").size());
}

inline bool Generator::tryPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly)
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

inline bool Generator::isStraightKick (const Recipe& R, const std::string& role)
{
    return role == "KICK" && (R.family() == "TECHNO" || R.id() == "INDUS_TECHNO");
}

// La surprise d'une partie (0.2.0) : seulement si le morceau lui en a donné une (surprises comptées).
// Trois sortes : un fragment de recette, une carte son X, une carte de jeu X (appliquée après la construction).
// Les mélanges signalés par « Mauvais tirage » sortent moins souvent.
inline Recipe Generator::withFragment (const Recipe& R, const std::string& role, uint32_t seed, std::string& name, bool surprise, std::string& kind)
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

inline int Generator::buildPart (Model& m, const Recipe& R0, const std::string& role, uint32_t seed, bool surprise)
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
inline void Generator::characterize (Model& m, const Recipe& R, Rng& r, int pi)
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

} // namespace rr
