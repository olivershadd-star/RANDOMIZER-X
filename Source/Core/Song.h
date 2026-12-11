// RANDOMIZER - Arrange (1.0.0)
// SongPlan : l'arrange mis à plat mesure par mesure, lu par le fil audio (jamais modifié une fois publié).
// SongGen : « Structure auto », intro · montée · break · drop · sortie, avec des blocs écrits selon le rôle de chaque piste.
#pragma once

#include "RackModel.h"
#include "Generator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace rr
{

struct SongPlan
{
    bool on = false;
    int length = 64;
    int loopStart = 0, loopEnd = 0;
    std::array<std::vector<int8_t>, kMaxTracks> slot;    // par mesure : variante qui joue, -1 = la piste se tait
    std::array<std::vector<uint8_t>, kMaxTracks> glide;  // par mesure : transition qui commence ici (sa longueur en mesures)
    std::vector<std::pair<float, float>> movement;

    static SongPlan build (const Model& m)
    {
        SongPlan p;
        p.on = m.song.on;
        p.length = std::max (1, m.song.length);
        p.loopStart = m.song.loopStart;
        p.loopEnd = m.song.loopEnd;
        for (int t = 0; t < kMaxTracks; ++t)
        {
            p.slot[(size_t) t].assign ((size_t) p.length, (int8_t) -1);
            p.glide[(size_t) t].assign ((size_t) p.length, (uint8_t) 0);
            if (t >= (int) m.parts.size()) continue;
            for (auto& b : m.parts[(size_t) t].blocks)
            {
                for (int bar = std::max (0, b.start); bar < std::min (p.length, b.start + b.len); ++bar)
                    p.slot[(size_t) t][(size_t) bar] = (int8_t) std::max (0, std::min (kNumSlots - 1, b.slot));
                if (b.transition && b.start >= 0 && b.start < p.length)
                    p.glide[(size_t) t][(size_t) b.start] = (uint8_t) std::max (1, std::min (255, b.len));
            }
        }
        p.movement = m.song.movement;
        std::sort (p.movement.begin(), p.movement.end());
        return p;
    }

    float movementAt (double bar, float fallback) const
    {
        if (movement.empty()) return fallback;
        if (bar <= movement.front().first) return movement.front().second;
        for (size_t i = 1; i < movement.size(); ++i)
            if (bar < movement[i].first)
            {
                const auto& a = movement[i - 1];
                const auto& b = movement[i];
                const double t = (bar - a.first) / std::max (1e-6, (double) (b.first - a.first));
                return (float) (a.second + (b.second - a.second) * t);
            }
        return movement.back().second;
    }

    // Réglages d'un morceau de tampon qui finit à pos16End : la variante voulue, le silence, la transition.
    // On regarde la fin du tampon : le premier temps d'une mesure joue déjà la bonne variante.
    void controls (double pos16Start, double pos16End, int numTracks, int* desired, float* gains, float* glideBars,
                   float& movementOut, float movementKnob, int* lastSlot) const
    {
        const long long bar = (long long) std::floor (pos16End / 16.0 - 1e-9);
        for (int t = 0; t < kMaxTracks; ++t)
        {
            glideBars[t] = 0.0f;
            if (t >= numTracks || bar < 0 || bar >= length) { gains[t] = 0.0f; desired[t] = lastSlot[t]; continue; }
            const int s = slot[(size_t) t][(size_t) bar];
            if (s < 0) { gains[t] = 0.0f; desired[t] = lastSlot[t]; continue; }
            gains[t] = 1.0f;
            desired[t] = s;
            if (s != lastSlot[t]) glideBars[t] = (float) glide[(size_t) t][(size_t) bar];
            lastSlot[t] = s;
        }
        movementOut = movementAt (pos16Start / 16.0, movementKnob);
    }

    // l'écoute dans le plugin boucle sur la boucle choisie (ou tout le morceau)
    double wrapPreview (double pos16) const
    {
        const bool loop = loopEnd > loopStart && loopStart >= 0;
        const double a = loop ? loopStart * 16.0 : 0.0, b = loop ? std::min (loopEnd, length) * 16.0 : length * 16.0;
        if (b <= a) return pos16;
        if (pos16 >= b || pos16 < a) return a + std::fmod (std::max (0.0, pos16 - a), b - a);
        return pos16;
    }
};

struct SongGen
{
    enum Kind { Intro, Build, Break, Drop, Outro };

    static Kind kindOf (const std::string& name)
    {
        if (name == "INTRO") return Intro;
        if (name.rfind ("MONT", 0) == 0) return Build;
        if (name == "BREAK" || name == "PONT") return Break;
        if (name == "SORTIE" || name == "OUTRO") return Outro;
        return Drop;
    }

    static std::string noteFor (int slot, bool transition)
    {
        if (transition) return "transition";
        if (slot == 7) return "all\xc3\xa9g\xc3\xa9" "e";
        if (slot == 5 || slot == 6) return "vari\xc3\xa9" "e forte";
        if (slot == 3 || slot == 4) return "vari\xc3\xa9" "e";
        return {};
    }

    // les sections d'un morceau de « length » mesures
    static std::vector<SongSection> sections (int length)
    {
        static const float f[6] = { 0.0f, 0.25f, 0.375f, 0.5f, 0.875f, 1.0f };
        static const char* const names[5] = { "INTRO", "MONT\xc3\x89" "E", "BREAK", "DROP", "SORTIE" };
        const int g = length >= 32 ? 4 : (length >= 16 ? 2 : 1);
        int b[6];
        for (int i = 0; i < 6; ++i) b[i] = (int) std::lround (f[i] * (float) length / (float) g) * g;
        b[5] = length;
        for (int i = 1; i < 6; ++i) b[i] = std::max (b[i], b[i - 1] + 1);
        for (int i = 4; i >= 0; --i) b[i] = std::min (b[i], b[i + 1] - 1);
        std::vector<SongSection> v;
        for (int i = 0; i < 5; ++i) if (b[i + 1] > b[i]) v.push_back ({ std::max (0, b[i]), b[i + 1] - std::max (0, b[i]), names[i] });
        return v;
    }

    // Recettes par rôle : pour chaque genre de section, des choix pondérés.
    // Un choix = des coups de pinceau « endroit:variante » (all, h1, h2, q1..q4, first1, last1, last2), ~ = transition.
    struct Choice { const char* paint; float w; };
    struct Rule { const char* role; std::vector<Choice> k[5]; };

    static const std::vector<Rule>& rules()
    {
        static const std::vector<Rule> r {
            { "KICK",   { { { "all:A", 2 }, { "h2:A", 2 }, { "q4:A", 1 } },
                          { { "all:A;last1:H", 2 }, { "all:B", 2 } },
                          { { "", 4 }, { "last1:H", 1 } },
                          { { "h1:C;h2:D~", 2 }, { "all:C", 2 }, { "h1:A;h2:E", 1 } },
                          { { "h1:A", 2 }, { "q1:A;q2:A;q3:H", 1 }, { "all:B;last2:H", 1 } } } },
            { "SNARE",  { { { "", 3 }, { "q4:H", 1 } },
                          { { "all:A", 2 }, { "h2:A", 2 }, { "h2:A;last1:F", 1 } },
                          { { "", 3 }, { "q4:H", 1 } },
                          { { "h1:A;h2:C", 2 }, { "all:C;q4:F", 2 }, { "all:B", 1 } },
                          { { "", 2 }, { "q1:A", 2 } } } },
            { "CLAP",   { { { "", 3 }, { "q4:H", 1 } },
                          { { "all:A", 2 }, { "h2:A", 2 }, { "h2:A;last1:F", 1 } },
                          { { "", 3 }, { "q4:H", 1 } },
                          { { "h1:A;h2:C", 2 }, { "all:C;q4:F", 2 }, { "all:B", 1 } },
                          { { "", 2 }, { "q1:A", 2 } } } },
            { "HAT",    { { { "h2:A", 3 }, { "q4:H", 1 }, { "all:H", 1 } },
                          { { "all:A", 2 }, { "all:B", 2 } },
                          { { "", 3 }, { "all:H", 1 } },
                          { { "all:B", 2 }, { "h1:A;h2:D", 2 }, { "h1:B;h2:F~", 1 } },
                          { { "h1:A", 2 }, { "q1:B", 1 } } } },
            { "CYMBAL", { { { "", 1 } },
                          { { "q4:A", 1 }, { "", 1 } },
                          { { "", 1 } },
                          { { "first1:A;h2:B", 1 }, { "all:A", 1 } },
                          { { "", 1 } } } },
            { "PERC",   { { { "all:H", 2 }, { "h2:H", 2 }, { "", 1 } },
                          { { "all:C", 2 }, { "all:B", 1 } },
                          { { "all:F", 2 }, { "", 1 }, { "h2:E", 1 } },
                          { { "all:D", 2 }, { "h1:D;h2:E", 2 }, { "q1:C;q2:D;q3:E;q4:F", 1 } },
                          { { "h1:H", 2 }, { "all:H", 1 } } } },
            { "BASS",   { { { "", 3 }, { "q4:H", 1 } },
                          { { "all:H", 2 }, { "h2:A", 2 } },
                          { { "", 3 }, { "q4:H~", 1 } },
                          { { "h1:D;h2:G~", 2 }, { "all:A;q4:E", 2 }, { "h1:A;h2:C", 2 } },
                          { { "", 2 }, { "q1:A", 1 } } } },
            { "LEAD",   { { { "", 1 } },
                          { { "", 2 }, { "q4:A", 1 } },
                          { { "all:A", 1 }, { "", 2 } },
                          { { "h2:A", 2 }, { "q2:A;h2:B", 1 }, { "", 1 } },
                          { { "", 1 } } } },
            { "CHORD",  { { { "", 2 }, { "h2:H", 1 } },
                          { { "all:A", 1 }, { "", 1 } },
                          { { "all:A", 2 }, { "all:F~", 1 } },
                          { { "h2:B", 2 }, { "all:A", 1 } },
                          { { "q1:A", 1 }, { "", 1 } } } },
            { "PAD",    { { { "all:A", 2 }, { "h2:A", 1 } },
                          { { "", 1 }, { "all:B", 1 } },
                          { { "all:F~", 2 }, { "all:A", 1 } },
                          { { "", 2 }, { "h2:B", 1 } },
                          { { "all:B", 2 }, { "h1:A", 1 } } } },
            { "ATMOS",  { { { "all:A", 3 } },
                          { { "all:A", 2 }, { "all:C~", 1 } },
                          { { "all:A", 2 }, { "all:E~", 1 } },
                          { { "", 2 }, { "q4:C", 1 } },
                          { { "all:C", 2 }, { "all:A", 1 } } } },
            { "DRONE",  { { { "all:H", 2 }, { "all:A", 1 } },
                          { { "all:H", 1 }, { "", 1 } },
                          { { "all:E~", 2 }, { "all:A", 1 } },
                          { { "", 2 }, { "all:H", 1 } },
                          { { "all:A", 2 } } } },
            { "FX",     { { { "last2:A", 2 } },
                          { { "last2:B", 2 }, { "last1:A", 1 } },
                          { { "last2:A", 2 } },
                          { { "last1:A", 1 }, { "", 1 }, { "q4:B", 1 } },
                          { { "", 1 } } } },
        };
        return r;
    }

    // les blocs d'une piste pour les sections du morceau ; « inst » : 2e perc, 2e hats… (entrent plus tard)
    static std::vector<SongBlock> blocksFor (const std::string& role, int inst, const Song& song, Rng& r)
    {
        const Rule* rule = nullptr;
        for (auto& x : rules()) if (role == x.role) rule = &x;
        std::vector<int> slotAt ((size_t) std::max (1, song.length), -1);
        std::vector<char> trAt ((size_t) std::max (1, song.length), 0);
        if (! rule) return {};
        bool skipped = false;
        for (auto& sec : song.sections)
        {
            const int kind = kindOf (sec.name);
            const auto& choices = rule->k[kind];
            if (choices.empty()) continue;
            float total = 0;
            for (auto& c : choices) total += c.w;
            float x = r.uni() * total;
            const Choice* pick = &choices.back();
            for (auto& c : choices) { x -= c.w; if (x <= 0) { pick = &c; break; } }
            // une 2e piste du même rôle saute souvent sa première entrée
            if (inst > 0 && ! skipped && pick->paint[0] != 0 && r.chance (0.6f)) { skipped = true; continue; }
            paint (pick->paint, sec.start, sec.len, slotAt, trAt, inst > 0 ? r.below (3) : 0);
        }
        // mesures → blocs (les mesures voisines de même variante se rejoignent)
        std::vector<SongBlock> out;
        for (int bar = 0; bar < song.length; ++bar)
        {
            const int s = slotAt[(size_t) bar];
            if (s < 0) continue;
            if (! out.empty() && out.back().start + out.back().len == bar && out.back().slot == s && ! trAt[(size_t) bar]) { ++out.back().len; continue; }
            SongBlock b;
            b.start = bar;
            b.len = 1;
            b.slot = s;
            b.transition = trAt[(size_t) bar] != 0;
            out.push_back (b);
        }
        for (auto& b : out) b.note = noteFor (b.slot, b.transition);
        return out;
    }

    static void paint (const char* spec, int a, int len, std::vector<int>& slotAt, std::vector<char>& trAt, int shift)
    {
        std::string s (spec);
        size_t pos = 0;
        while (pos < s.size())
        {
            size_t end = s.find (';', pos);
            if (end == std::string::npos) end = s.size();
            const std::string tok = s.substr (pos, end - pos);
            pos = end + 1;
            const size_t colon = tok.find (':');
            if (colon == std::string::npos || colon + 1 >= tok.size()) continue;
            const std::string where = tok.substr (0, colon);
            int slot = tok[colon + 1] - 'A';
            if (slot < 0 || slot >= kNumSlots) continue;
            const bool tr = tok.find ('~') != std::string::npos;
            // une 2e piste du même rôle joue une autre variante proche
            if (shift > 0 && slot != 7) slot = std::min (6, slot + shift);
            const int h = len / 2, q = std::max (1, len / 4);
            int x0 = a, x1 = a + len;
            if (where == "h1") x1 = a + h;
            else if (where == "h2") x0 = a + h;
            else if (where == "q1") x1 = a + q;
            else if (where == "q2") { x0 = a + q; x1 = a + 2 * q; }
            else if (where == "q3") { x0 = a + 2 * q; x1 = a + 3 * q; }
            else if (where == "q4") x0 = a + 3 * q;
            else if (where == "first1") x1 = a + 1;
            else if (where == "last1") x0 = a + len - 1;
            else if (where == "last2") x0 = a + len - std::min (2, len);
            x0 = std::max (x0, a);
            x1 = std::min (x1, a + len);
            for (int bar = x0; bar < x1 && bar < (int) slotAt.size(); ++bar)
            {
                if (bar < 0) continue;
                slotAt[(size_t) bar] = slot;
                trAt[(size_t) bar] = (char) (tr && bar == x0 ? 1 : 0);
            }
        }
    }

    // l'automation de MOUVEMENT : calme en intro, monte dans la montée, retombe au break, ouverte dans le drop
    static std::vector<std::pair<float, float>> movement (const Song& song, Rng& r)
    {
        std::vector<std::pair<float, float>> v;
        auto jit = [&r] (float x) { return std::max (0.0f, std::min (2.0f, x + r.range (-0.08f, 0.08f))); };
        for (auto& sec : song.sections)
        {
            const float a = (float) sec.start, b = (float) (sec.start + sec.len);
            switch (kindOf (sec.name))
            {
                case Intro: v.push_back ({ a, jit (0.35f) }); v.push_back ({ b - 0.5f, jit (0.45f) }); break;
                case Build: v.push_back ({ a, jit (0.45f) }); v.push_back ({ b - 0.25f, jit (1.25f) }); break;
                case Break: v.push_back ({ a, jit (0.25f) }); v.push_back ({ b - 0.25f, jit (0.7f) }); break;
                case Drop:  v.push_back ({ a, jit (1.15f) }); v.push_back ({ a + (b - a) * 0.6f, jit (0.9f) }); v.push_back ({ b - 0.25f, jit (1.25f) }); break;
                case Outro: v.push_back ({ a, jit (0.9f) }); v.push_back ({ b, jit (0.3f) }); break;
            }
        }
        return v;
    }

    static std::vector<SongSection> alternateSections (int length, const std::string& family, uint32_t seed)
    {
        if (length < 16 || (family != "TECHNO" && family != "INDUS" && family != "ELECTRO"))
            return sections (length);

        Rng draw (seed ^ 0xc13fa9a9u);
        if (! draw.chance (0.32f)) return sections (length);

        struct Phase { const char* name; int weight; };
        using Form = std::vector<Phase>;
        static const std::vector<Form> club {
            { { "INTRO", 6 }, { "MONTEE", 12 }, { "A", 32 }, { "PONT", 6 }, { "A2", 24 },
              { "BREAK", 12 }, { "MONTEE B", 12 }, { "B", 32 }, { "FINAL", 20 }, { "SORTIE", 24 } },
            { { "INTRO", 24 }, { "MONTEE", 12 }, { "EXPOSITION", 24 }, { "MONTEE B", 16 }, { "A", 24 },
              { "PONT", 16 }, { "MONTEE C", 12 }, { "B", 24 }, { "DECOMPRESSION", 12 }, { "SORTIE", 24 } }
        };
        static const std::vector<Form> mechanical {
            { { "INTRO", 8 }, { "MONTEE", 16 }, { "MUTATION", 16 }, { "BREAK", 8 }, { "RETOUR", 16 }, { "SORTIE", 8 } },
            { { "INTRO", 16 }, { "MONTEE", 8 }, { "PULSATION", 16 }, { "PONT", 8 }, { "SOMMET", 16 }, { "SORTIE", 16 } },
            { { "INTRO", 8 }, { "MONTEE", 16 }, { "DENSE", 8 }, { "INSTRUMENTAL", 8 }, { "PONT", 8 }, { "RETOUR", 16 } },
            { { "INTRO", 16 }, { "MONTEE", 16 }, { "SPECTRE", 16 }, { "PONT", 8 }, { "RETOUR", 16 } },
            { { "INTRO", 8 }, { "MANTRA", 24 }, { "ECHO", 16 }, { "PONT", 8 }, { "RETOUR", 16 } }
        };
        const auto& forms = family == "TECHNO" ? club : mechanical;
        const auto& form = forms[(size_t) draw.below ((int) forms.size())];
        int total = 0;
        for (const auto& phase : form) total += phase.weight;

        std::vector<SongSection> result;
        int start = 0, accumulated = 0;
        for (size_t i = 0; i < form.size(); ++i)
        {
            accumulated += form[i].weight;
            const int remaining = (int) (form.size() - i - 1);
            const int boundary = remaining == 0 ? length : std::clamp (
                (int) std::lround ((double) accumulated * length / total), start + 1, length - remaining);
            result.push_back ({ start, boundary - start, form[i].name });
            start = boundary;
        }
        return result;
    }

    // Structure auto : sections, blocs de toutes les pistes, automation de MOUVEMENT
    static void structureAuto (Model& m, uint32_t seed, const std::string& family = {})
    {
        Rng r (seed);
        auto& song = m.song;
        if (song.length < 4) song.length = 64;
        song.sections = alternateSections (song.length, family, seed);
        std::vector<int> count ((size_t) kNumRoles, 0);
        for (auto& pt : m.parts)
        {
            const int ri = std::max (0, roleIndex (pt.role));
            pt.blocks = blocksFor (pt.role, count[(size_t) ri]++, song, r);
        }
        song.movement = movement (song, r);
        song.on = true;
    }

    // une piste qui arrive dans un morceau déjà écrit : ses blocs suivent les sections
    static void fillTrack (Model& m, int pi, uint32_t seed)
    {
        if (pi < 0 || pi >= (int) m.parts.size() || m.song.sections.empty()) return;
        Rng r (seed);
        int inst = 0;
        for (int i = 0; i < pi; ++i) inst += m.parts[(size_t) i].role == m.parts[(size_t) pi].role ? 1 : 0;
        m.parts[(size_t) pi].blocks = blocksFor (m.parts[(size_t) pi].role, inst, m.song, r);
    }
};

} // namespace rr
