// RANDOMIZER - ANKS Labs
// Générateur, tiroir « Vivant ».
// Motifs vivants, grammaires de batterie, variations A-H
// Inclus à la fin de Generator.h : la classe Generator y est déclarée en entier.
#pragma once

#include "../Generator.h"

namespace rr
{

// ================================================================ motifs vivants (1.1.0)

// Chaque séquenceur reçoit un peu de « vivant » selon son rôle (et le style : clé alive.ROLE = [min, max])
inline void Generator::setAlive (Model& m, const Recipe& R, Rng& r, int pi)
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
inline std::array<float, 16> Generator::drumMask (const Model& m, const char* role)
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

inline std::array<float, 16> Generator::percCells (const Model& m, const Recipe& R, Rng& r, std::string& name)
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

inline void Generator::drumGrammar (Model& m, const Recipe& R, Rng& r, int pi)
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

inline void Generator::addConditions (std::vector<float>& d, const std::string& role, Rng& r)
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

inline void Generator::redrawKnobs (Model& m, int mi, Rng& r, float amount)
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

inline int Generator::nearestDegree (const Scale& sc, int semi)
{
    int best = 0, bestDist = 1000;
    for (int dg = -14; dg <= 21; ++dg)
    {
        int dist = std::abs (sc.degreeToSemi (dg) - semi);
        if (dist < bestDist) { bestDist = dist; best = dg; }
    }
    return best;
}

inline void Generator::mutatePart (Model& m, const Recipe& R, int pi, float a, Rng& r, bool forSlots)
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
inline void Generator::thinPart (Model& m, int pi, Rng& r)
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

} // namespace rr
