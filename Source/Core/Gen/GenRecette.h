// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Recette ».
// Tirage global : recette, socle, variantes, ouverture, surprises, tempo et harmonie, outils de motifs
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ================================================================ global

inline void Generator::keepSocle (Recipe& out, const Recipe& base)
{
    for (auto& k : socleOf (base)) out.j.set (k, base.j.get (k));
}

inline void Generator::applyVariante (Recipe& R, const Recipe& base, const std::string& name)
{
    if (name.empty()) return;
    auto& vs = base.j.get ("variantes");
    for (size_t i = 0; i < vs.size(); ++i)
        if (varName (vs[i], i) == name) { R.j.merge (vs[i].get ("merge")); break; }
    keepSocle (R, base);
}

inline void Generator::setOpenness (Recipe& R, const Recipe& base, const std::string& variante, float f)
{
    Json s = Json::array();
    for (auto& k : socleOf (base)) s.push (Json (k));
    R.j.set ("_socle", s);
    R.j.set ("_ouverture", (double) f);
    R.j.set ("_variante", variante);
}

inline void Generator::forModel (Recipe& R, const Recipe& base, const Model& m)
{
    if (m.styleId != base.id()) { setOpenness (R, base, {}, 0.0f); return; }
    applyVariante (R, base, m.variante);
    setOpenness (R, base, m.variante, m.ouverture);
}

// Tire la recette d'un nouveau morceau : variante (une seule, pour tout le morceau) et ouverture.
// Ces tirages ont leur propre suite (rv) : une recette sans variante ni ouverture tire comme avant.
inline Recipe Generator::drawRecipe (const Recipe& base, Rng& r, Rng& rv, std::string& variante, float& ouverture)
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
inline std::vector<bool> Generator::surpriseMask (const Recipe& R, const std::vector<std::string>& roles, const Model& m, Rng& rv)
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
inline bool Generator::trackSurprise (const Recipe& R, const Model& m, const std::string& role, uint32_t seed)
{
    if (role == "KICK" && inSocle (R, "kick")) return false;
    int used = 0;
    for (auto& pt : m.parts) used += pt.surprise.empty() ? 0 : 1;
    if (used >= (int) R.num ("surprises.max", 2.0f)) return false;
    Rng r (seed ^ 0x3c6ef372u);
    return r.chance (R.num ("surprises.chance", 0.6f) * 0.5f);
}

inline Recipe Generator::withAlternates (const Recipe& base, Rng& r)
{
    Recipe R = base;
    auto& alts = base.j.get ("alternates");
    for (size_t i = 0; i < alts.size(); ++i)
        if (r.chance ((float) alts[i].get ("p").num (0.0))) R.j.merge (alts[i].get ("merge"));
    return R;
}

inline void Generator::setupGlobals (Model& m, const Recipe& R, Rng& r)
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

inline std::vector<std::string> Generator::partList (const Recipe& R, Rng& r)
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

inline std::vector<float> Generator::trigPattern (int len, const std::vector<int>& hits, float vel)
{
    std::vector<float> d (65, 0.0f);
    d[0] = (float) len;
    for (int h : hits) if (h >= 0 && h < len) d[(size_t) h + 1] = vel;
    return d;
}

// Motif de départ d'un module posé à la main dans le Rack (0.9.0) : on l'entend tout de suite
inline std::vector<float> Generator::defaultData (const std::string& type)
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

inline std::vector<float> Generator::emptySteps (int len)
{
    std::vector<float> d (1 + 64 * 4, 0.0f);
    d[0] = (float) len;
    return d;
}

inline void Generator::setStep (std::vector<float>& d, int idx, int semi, bool acc, bool slide)
{
    if (idx < 0 || idx >= 64) return;
    size_t k = 1 + (size_t) idx * 4;
    d[k] = 1.0f; d[k + 1] = (float) semi; d[k + 2] = acc ? 1.0f : 0.0f; d[k + 3] = slide ? 1.0f : 0.0f;
}

inline int Generator::semiOf (const Model& m, int degree)
{ return Scale::byIndex (m.scale).degreeToSemi (degree); }

} // namespace rr
