// RANDOMIZER - ANKS Labs
// Les modules du rack : séquenceurs, sources, batteries, filtres, modulations,
// effets et sortie de partie. Chaque module a des entrées, des sorties et des
// réglages ; les câbles transportent horloge, notes, gates, modulations et audio.
#pragma once

#include "Dsp.h"
#include "Ms1Dsp.h"

#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace rr
{
// Contexte partagé par tous les modules pendant un sous-bloc
struct Ctx
{
    double sr = 48000.0;
    double bpm = 128.0;
    bool playing = false;
    double pos16 = 0.0;  // position du début du bloc, en double-croches
    double inc16 = 0.0;  // avance par échantillon, en double-croches
    int root = 0;        // tonique (0 = Do)
    Scale scale;
    const float* duck = nullptr; // enveloppe de sidechain du kick, par échantillon
    float liberty = 0.3f;        // bouton LIBERTÉ (1.1.0) : 0 = motifs figés, 0.3 = normal, 1 = très libres
    bool fill = false;           // surprise : roulement sur le dernier temps de la phrase
    float fillProg = 0.0f;       // 0..1 dans ce temps
};

// Motifs vivants (1.1.0) : à chaque tour du motif, quelques retouches tirées au sort
// (un coup en moins, une note fantôme, un roulement, un accent, un saut d'octave...). Le motif d'origine ne change pas.
struct Alive
{
    FastRng rng;
    long long cycle = LLONG_MIN;
    int nAlt = 0, altStep[4] {}, altKind[4] {};
    bool fillJoin = false, wasFill = false;

    static float amount (float alive, const Ctx& c) { return clampf (alive * c.liberty / 0.3f, 0.0f, 1.0f); }

    // nouveau tour : tirage des retouches (kinds : nombre de genres de retouches possibles)
    void newCycle (long long cyc, int len, float a, int kinds)
    {
        if (cyc == cycle) return;
        cycle = cyc;
        nAlt = 0;
        if (a <= 0.0f || len <= 0 || rng.uni() >= a * 0.75f) return;
        const int k = 1 + (int) (rng.uni() * a * 3.0f);
        for (int j = 0; j < k && nAlt < 4; ++j)
        {
            altStep[nAlt] = (int) (rng.uni() * (float) len) % len;
            altKind[nAlt] = (int) (rng.uni() * (float) kinds) % kinds;
            ++nAlt;
        }
    }
    int kindAt (int idx) const
    {
        for (int j = 0; j < nAlt; ++j) if (altStep[j] == idx) return altKind[j];
        return -1;
    }
    // roulement de fin de phrase : chaque séquenceur vivant décide s'il y participe
    bool fillNow (const Ctx& c, float a)
    {
        if (c.fill && ! wasFill) fillJoin = a > 0.0f && rng.uni() < 0.35f + a;
        wasFill = c.fill;
        return c.fill && fillJoin;
    }
};

struct ParamDesc
{
    const char* name;
    float min, max, def;
    int steps = 0;          // 0 = continu, sinon nombre de choix
    bool varies = true;     // modifiable par Variation / Random knobs
    const char* unit = "";
    std::vector<const char*> choices {};
    const char* label = nullptr;  // nom affiché (sinon name)
    bool hidden = false;          // gardé pour les anciens racks, pas affiché
    bool rebuild = false;         // le module doit être reconstruit quand il change (preset, kit...)
};

struct Module;

struct ModuleDesc
{
    std::string type;
    std::string category;
    std::string help;
    std::vector<std::string> ins, outs;
    std::vector<ParamDesc> params;
    std::function<std::unique_ptr<Module>()> make;

    int param (const std::string& n) const { for (size_t i = 0; i < params.size(); ++i) if (n == params[i].name) return (int) i; return -1; }
    int in (const std::string& n) const { for (size_t i = 0; i < ins.size(); ++i) if (n == ins[i]) return (int) i; return -1; }
    int out (const std::string& n) const { for (size_t i = 0; i < outs.size(); ++i) if (n == outs[i]) return (int) i; return -1; }
};

constexpr int kMaxIn = 8;
constexpr int kMaxOut = 8;

struct Module
{
    virtual ~Module() = default;
    const ModuleDesc* desc = nullptr;
    std::vector<float> p;     // réglages
    std::vector<float> data;  // motif (séquenceurs)
    float in[kMaxIn][kBlock] {};
    float out[kMaxOut][kBlock] {};
    bool connected[kMaxIn] {};
    double sr = 48000.0;

    std::vector<float> mo;    // décalages de modulation (0.6.0), mis à jour à chaque sous-bloc

    virtual void prepare (double sampleRate) { sr = sampleRate; }
    virtual void process (const Ctx& c, int n) = 0;
    float P (int i) const { return mo.empty() ? p[(size_t) i] : p[(size_t) i] + mo[(size_t) i]; }
    int I (int i) const { return (int) std::lround (P (i)); }
};

// Un réglage peut-il être modulé ? (pas les listes de choix ni les presets à recharger)
inline bool modulatable (const ParamDesc& pd) { return pd.choices.empty() && ! pd.rebuild && ! pd.hidden && pd.max > pd.min; }
// Réglage en échelle logarithmique (fréquences, temps) : la modulation se compte en octaves
inline bool logScaled (const ParamDesc& pd) { return pd.min > 0.0f && pd.max / pd.min >= 20.0f; }
inline float offsetKnob (const ParamDesc& pd, float base, float offset)
{
    return clampf (logScaled (pd) ? base * std::exp2 (offset) : base + offset, pd.min, pd.max);
}

// ============================================================ outils séquence
inline double divFactor (int idx)
{
    static const double f[] = { 1.0, 2.0, 4.0, 0.5, 2.0 / 3.0, 8.0, 16.0 };
    return f[idx < 0 ? 0 : (idx > 6 ? 6 : idx)];
}
static const std::vector<const char*> kDivChoices { "1/16", "1/8", "1/4", "1/32", "1/16T", "1/2", "1 mes." };

struct StepClock
{
    long long lastEff = LLONG_MIN;

    // Renvoie vrai quand un nouveau pas commence à l'échantillon i
    bool tick (const Ctx& c, int i, double div, float swing, long long& step, float& frac)
    {
        if (! c.playing) { frac = 1.0f; step = lastEff == LLONG_MIN ? 0 : lastEff; return false; }
        double pos = (c.pos16 + i * c.inc16) / div;
        long long s = (long long) std::floor (pos);
        double fr = pos - (double) s;
        long long eff = s;
        if ((s & 1) && fr < swing) eff = s - 1;
        double effStart = (double) eff + ((eff & 1) ? swing : 0.0);
        frac = (float) (pos - effStart);
        step = eff;
        bool isNew = eff != lastEff;
        lastEff = eff;
        return isNew && frac < 0.3f;
    }
};

inline int wrapIdx (long long step, int len)
{
    if (len <= 0) return 0;
    long long m = step % len;
    return (int) (m < 0 ? m + len : m);
}

// ============================================================ SÉQUENCEURS
// Horloge : impulsions calées sur le tempo d'Ableton
struct ClockM : Module
{
    StepClock ck[4];
    void process (const Ctx& c, int n) override
    {
        static const double divs[4] = { 1.0, 2.0, 4.0, 16.0 };
        for (int o = 0; o < 4; ++o)
            for (int i = 0; i < n; ++i)
            {
                long long s; float fr;
                out[o][i] = ck[o].tick (c, i, divs[o], 0.0f, s, fr) ? 1.0f : 0.0f;
            }
    }
};

// Séquenceur de déclenchements (batteries) : data = [longueur, v0..v63]
struct TrigSeq : Module
{
    enum { DIV, SWING, CHANCE, SHIFT, GATELEN, ALIVE };
    StepClock ck;
    FastRng rng;
    Alive alive;
    float curVel = 0, acc = 0;
    bool fired = false;
    int ratchet = 1, ratchetDone = 1;
    void prepare (double s) override { Module::prepare (s); alive.rng.seed ((uint32_t) ((size_t) this * 2654435761u) ^ 0x51ED27u); }
    void process (const Ctx& c, int n) override
    {
        int len = data.empty() ? 16 : (int) clampf (data[0], 1, 64);
        const float a = Alive::amount (P (ALIVE), c);
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float trig = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), P (SWING), s, fr))
            {
                const long long ss = s + I (SHIFT);
                int idx = wrapIdx (ss, len);
                alive.newCycle ((ss - idx) / len, len, a, 4);
                float v = data.size() > (size_t) idx + 1 ? data[(size_t) idx + 1] : 0.0f;
                ratchet = 1;
                switch (alive.kindAt (idx))
                {
                    case 0: if (idx != 0 && v > 0.0f) v = 0.0f; break;                        // un coup en moins
                    case 1: if (v <= 0.0f) v = 0.25f + 0.25f * alive.rng.uni(); break;      // note fantôme
                    case 2: if (v > 0.0f) ratchet = alive.rng.uni() < 0.6f ? 2 : 3; break;  // roulement
                    case 3: if (v > 0.0f) v = v > 0.95f ? 0.6f : 1.0f; break;               // accent déplacé
                    default: break;
                }
                // conditions par pas (1.2.0) : data[65 + pas] = condition, data[129 + pas] = roulement (2 à 4 coups)
                {
                    const long long cyc = (ss - idx) / len;
                    const size_t ci = 65 + (size_t) idx, ri = 129 + (size_t) idx;
                    const int cond = ci < data.size() ? (int) data[ci] : 0;
                    bool pass = true;
                    switch (cond)
                    {
                        case 1: pass = (cyc & 1) == 0; break;            // 1:2
                        case 2: pass = (cyc & 1) == 1; break;            // 2:2
                        case 3: pass = (cyc & 3) == 0; break;            // 1:4
                        case 4: pass = (cyc & 3) == 3; break;            // 4:4 (le dernier tour de 4)
                        case 5: pass = c.fill; break;                    // seulement dans un roulement surprise
                        case 6: pass = ! c.fill; break;
                        case 7: pass = alive.rng.uni() < 0.5f; break;    // une fois sur deux
                        default: break;
                    }
                    if (! pass) v = 0.0f;
                    const int rat = ri < data.size() ? (int) data[ri] : 0;
                    if (rat >= 2 && v > 0.0f) ratchet = std::max (ratchet, std::min (4, rat));
                }
                if (alive.fillNow (c, a))
                {
                    // surprise : roulement qui monte sur le dernier temps de la phrase
                    v = std::max (v, 0.4f + 0.55f * c.fillProg);
                    if (c.fillProg > 0.7f) ratchet = 2;
                }
                if (v > 0.0f && a > 0.0f) v *= 1.0f - a * 0.2f * alive.rng.uni();
                ratchetDone = 1;
                fired = v > 0.01f && rng.uni() <= P (CHANCE);
                if (fired) { trig = v; curVel = v; acc = v > 0.95f ? 1.0f : 0.0f; }
            }
            else if (fired && ratchet > 1 && ratchetDone < ratchet && fr >= (float) ratchetDone / (float) ratchet)
            {
                ++ratchetDone;
                trig = curVel * 0.8f;
            }
            bool gate = fired && fr < P (GATELEN);
            out[0][i] = trig;
            out[1][i] = gate ? 1.0f : 0.0f;
            out[2][i] = gate ? acc : 0.0f;
            out[3][i] = curVel;
        }
    }
};

// Séquenceur de notes : data = [longueur, (gate, note, accent, slide) x 64]
struct StepSeq : Module
{
    enum { DIV, SWING, GATELEN, OCT, CHANCE, ALIVE };
    StepClock ck;
    FastRng rng;
    Alive alive;
    float pitch = 4.0f, accent = 0;
    bool on = false, slideNext = false, holdNext = false;
    float trans = 0;
    void prepare (double s) override { Module::prepare (s); alive.rng.seed ((uint32_t) ((size_t) this * 2246822519u) ^ 0xA11Eu); }
    void process (const Ctx& c, int n) override
    {
        int len = data.empty() ? 16 : (int) clampf (data[0], 1, 64);
        auto at = [&] (int idx, int f) { size_t k = 1 + (size_t) idx * 4 + (size_t) f; return k < data.size() ? data[k] : 0.0f; };
        const float a = Alive::amount (P (ALIVE), c);
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float trig = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), P (SWING), s, fr))
            {
                int idx = wrapIdx (s, len);
                alive.newCycle ((s - idx) / len, len, a, 5);
                trans = connected[0] ? in[0][i] : 0.0f;
                // note tenue (1.3.0) : porte = 2 → le pas prolonge la note d'avant, sans la relancer
                if (at (idx, 0) > 1.5f && on)
                {
                    const int nx = wrapIdx (s + 1, len);
                    holdNext = at (nx, 0) > 1.5f;
                    slideNext = at (nx, 0) > 0.5f && at (nx, 0) <= 1.5f && at (nx, 3) > 0.5f;
                    bool gate = fr < P (GATELEN) || slideNext || holdNext;
                    out[0][i] = pitch; out[1][i] = gate ? 1.0f : 0.0f; out[2][i] = 0.0f; out[3][i] = gate ? accent : 0.0f; out[4][i] = slideNext ? 1.0f : 0.0f;
                    continue;
                }
                bool gateOn = at (idx, 0) > 0.5f && at (idx, 0) <= 1.5f;
                float note = at (idx, 1), acc = at (idx, 2);
                switch (alive.kindAt (idx))
                {
                    case 0: if (gateOn) note += alive.rng.uni() < 0.5f ? 12.0f : -12.0f; break;   // saut d'octave
                    case 1:                                                                       // note voisine dans la gamme
                        if (gateOn)
                        {
                            const int dg = c.scale.semiToDegree ((int) std::lround (note));
                            if (dg > -1000) note = (float) c.scale.degreeToSemi (dg + (alive.rng.uni() < 0.5f ? 1 : -1) * (alive.rng.uni() < 0.7f ? 1 : 2));
                        }
                        break;
                    case 2: if (! gateOn) { gateOn = true; note = at (wrapIdx (idx - 1, len), 1); } break;   // note en plus (reprend la précédente)
                    case 3: if (idx != 0 && gateOn) gateOn = false; break;                                  // note en moins
                    case 4: if (gateOn) acc = acc > 0.5f ? 0.0f : 1.0f; break;                               // accent
                    default: break;
                }
                on = gateOn && rng.uni() <= P (CHANCE);
                if (on)
                {
                    float midi = 48.0f + (float) c.root + note + 12.0f * (float) I (OCT);
                    pitch = midi / 12.0f + trans;
                    accent = acc;
                    trig = 1.0f;
                }
                int nx = wrapIdx (s + 1, len);
                holdNext = on && at (nx, 0) > 1.5f;
                slideNext = on && at (nx, 0) > 0.5f && at (nx, 0) <= 1.5f && at (nx, 3) > 0.5f;
            }
            bool gate = on && (fr < P (GATELEN) || slideNext || holdNext);
            out[0][i] = pitch;
            out[1][i] = gate ? 1.0f : 0.0f;
            out[2][i] = trig;
            out[3][i] = gate ? accent : 0.0f;
            out[4][i] = slideNext ? 1.0f : 0.0f;
        }
    }
};

// Rythme euclidien
struct EuclidM : Module
{
    enum { STEPS, HITS, ROT, DIV, ALIVE };
    StepClock ck;
    Alive alive;
    bool hitNow = false;
    int rotOff = 0, hitOff = 0;
    void prepare (double s) override { Module::prepare (s); alive.rng.seed ((uint32_t) ((size_t) this * 3266489917u) ^ 0xE0C1u); }
    static bool isHit (int idx, int steps, int hits, int rot)
    {
        if (steps <= 0 || hits <= 0) return false;
        int k = ((idx + rot) % steps + steps) % steps;
        return ((k * hits) % steps) < hits;
    }
    void process (const Ctx& c, int n) override
    {
        int steps = (int) clampf (P (STEPS), 2, 32), hits = (int) clampf (P (HITS), 0, (float) steps);
        const float a = Alive::amount (P (ALIVE), c);
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float t = 0, inv = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), 0.0f, s, fr))
            {
                const int idx = wrapIdx (s, steps);
                if (idx == 0)
                {
                    // vivant : de temps en temps, un tour décalé d'un pas ou avec un coup de plus / de moins
                    rotOff = a > 0.0f && alive.rng.uni() < a * 0.35f ? (alive.rng.uni() < 0.5f ? 1 : -1) : 0;
                    hitOff = a > 0.0f && alive.rng.uni() < a * 0.3f ? (alive.rng.uni() < 0.5f ? 1 : -1) : 0;
                }
                hitNow = isHit (idx, steps, (int) clampf ((float) (hits + hitOff), 0, (float) steps), I (ROT) + rotOff);
                if (alive.fillNow (c, a)) hitNow = true;
                if (hitNow) t = 1.0f; else inv = 1.0f;
            }
            out[0][i] = t;
            out[1][i] = inv;
            out[2][i] = (hitNow && fr < 0.5f) ? 1.0f : 0.0f;
        }
    }
};

// Harmonie : progression d'accords qui garde tout le monde dans la tonalité
// data = [nbAccords, mesuresParAccord, degré0..degré7]
struct ChordSeq : Module
{
    enum { TYPE, OCT, SPREAD };
    int lastChord = -1;
    float notes[4] = { 4, 4, 4, 4 }, root = 3, transV = 0;
    void process (const Ctx& c, int n) override
    {
        int count = data.size() > 0 ? (int) clampf (data[0], 1, 8) : 1;
        int bars = data.size() > 1 ? (int) clampf (data[1], 1, 8) : 2;
        static const int types[6][4] = { { 0, 2, 4, 7 }, { 0, 2, 4, 6 }, { 0, 1, 4, 7 }, { 0, 3, 4, 7 }, { 0, 4, 7, 11 }, { 0, 2, 4, 8 } };
        for (int i = 0; i < n; ++i)
        {
            double pos = c.pos16 + (c.playing ? i * c.inc16 : 0.0);
            int chordIdx = wrapIdx ((long long) std::floor (pos / (16.0 * bars)), count);
            float change = 0;
            if (chordIdx != lastChord)
            {
                lastChord = chordIdx;
                int deg = data.size() > (size_t) (2 + chordIdx) ? (int) data[(size_t) (2 + chordIdx)] : 0;
                int t = (int) clampf (P (TYPE), 0, 5);
                float base = 48.0f + (float) c.root + 12.0f * (float) I (OCT);
                for (int v = 0; v < 4; ++v)
                {
                    int dd = types[t][v];
                    // type « quinte » : fondamentale, quinte, octave
                    float semi = (t == 4) ? (float) (v == 0 ? 0 : v == 1 ? 7 : v == 2 ? 12 : 19) + (float) c.scale.degreeToSemi (deg)
                                          : (float) c.scale.degreeToSemi (deg + dd);
                    if (v >= 2 && P (SPREAD) > 0.5f) semi += 12.0f;
                    notes[v] = (base + semi) / 12.0f;
                }
                root = (base - 24.0f + (float) c.scale.degreeToSemi (deg)) / 12.0f;
                transV = (float) c.scale.degreeToSemi (deg) / 12.0f;
                change = 1.0f;
            }
            for (int v = 0; v < 4; ++v) out[v][i] = notes[v];
            out[4][i] = root;
            out[5][i] = transV;
            out[6][i] = change;
        }
    }
};

// Notes aléatoires en boucle (mémoire de 16 pas qui mute selon CHANGE)
// data = [longueur, (degré, gate) x 16]
struct RandSeq : Module
{
    enum { DIV, CHANGE, DENS, RANGE, OCT };
    StepClock ck;
    FastRng rng;
    float pitch = 4, smooth = 0, target = 0;
    bool on = false;
    void process (const Ctx& c, int n) override
    {
        int len = data.empty() ? 16 : (int) clampf (data[0], 1, 16);
        float slew = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float trig = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), 0.0f, s, fr))
            {
                int idx = wrapIdx (s, len);
                size_t kd = 1 + (size_t) idx * 2, kg = kd + 1;
                if (kg < data.size() && rng.uni() < P (CHANGE) * 0.5f)
                {
                    data[kd] = (float) (int) (rng.uni() * (float) c.scale.n * P (RANGE));
                    data[kg] = rng.uni() < P (DENS) ? 1.0f : 0.0f;
                }
                if (kg < data.size())
                {
                    on = data[kg] > 0.5f;
                    float midi = 48.0f + (float) c.root + (float) c.scale.degreeToSemi ((int) data[kd]) + 12.0f * (float) I (OCT);
                    if (on) { pitch = midi / 12.0f; trig = 1.0f; }
                    target = data[kd] / std::max (1.0f, (float) c.scale.n * P (RANGE));
                }
            }
            smooth += slew * (target - smooth);
            out[0][i] = pitch;
            out[1][i] = (on && fr < 0.5f) ? 1.0f : 0.0f;
            out[2][i] = trig;
            out[3][i] = smooth * 2.0f - 1.0f;
        }
    }
};

// ============================================================ SOURCES
// Oscillateur. Depuis 0.3.0 : déformation de phase de MS1 (WARP / WMODE, calculée à 2x), dérive lente (DRIFT).
struct Vco : Module
{
    enum { TUNE, FINE, WAVE, PW, FMAMT, LEVEL, WARP, WMODE, DRIFT };
    float ph = 0, tri = 0;
    double wph = 0;
    msx::Wander wander;
    msx::Down2 dec;
    void prepare (double s) override { Module::prepare (s); wander.rng.seed ((uint32_t) (size_t) this); }
    static inline float shape (float w, float sine, float tri, float saw, float sqr)
    {
        return w < 1 ? lerpf (sine, tri, w) : (w < 2 ? lerpf (tri, saw, w - 1) : lerpf (saw, sqr, w - 2));
    }
    void process (const Ctx&, int n) override
    {
        const int wmode = I (WMODE);
        const float wamt = P (WARP);
        const bool warp = wmode > 0 && wamt > 0.01f;
        for (int i = 0; i < n; ++i)
        {
            float v = connected[0] ? in[0][i] : 4.0f;
            float dr = wander.next (P (DRIFT) * 0.12f, sr);   // jusqu'à ~12 centièmes de demi-ton
            float hz = pitchToHz (v + (P (TUNE) + P (FINE) + dr) / 12.0f + in[1][i] * P (FMAMT));
            float dt = clampf (hz / (float) sr, 0.0f, 0.45f);
            float pw = clampf (P (PW) + in[2][i] * 0.4f, 0.05f, 0.95f);
            float saw = 2.0f * ph - 1.0f - polyBlep (ph, dt);
            float t2 = ph + (1.0f - pw); if (t2 >= 1.0f) t2 -= 1.0f;
            float sqr = (ph < pw ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (t2, dt);
            tri = 0.999f * tri + 4.0f * dt * sqr;
            float sine = std::sin (kTwoPi * ph);
            ph += dt; if (ph >= 1.0f) ph -= 1.0f;
            float lv = P (LEVEL);
            out[0][i] = saw * lv;
            out[1][i] = sqr * lv;
            out[2][i] = clampf (tri, -1.0f, 1.0f) * lv;
            out[3][i] = sine * lv;
            if (! warp) { out[4][i] = shape (P (WAVE), sine, clampf (tri, -1.0f, 1.0f), saw, sqr) * lv; continue; }
            // forme déformée, calculée à 2x puis redescendue (moins de repliement)
            float y[2];
            for (int s = 0; s < 2; ++s)
            {
                const double p = msx::warpPhase (wmode, wamt, wph);
                const float fp = (float) p;
                const float wsaw = 2.0f * fp - 1.0f;
                const float wsqr = fp < pw ? 1.0f : -1.0f;
                const float wtri = fp < 0.5f ? 4.0f * fp - 1.0f : 3.0f - 4.0f * fp;
                const float wsin = std::sin (kTwoPi * fp);
                y[s] = shape (P (WAVE), wsin, wtri, wsaw, wsqr);
                wph += dt * 0.5; if (wph >= 1.0) wph -= 1.0;
            }
            out[4][i] = dec.run (y[0], y[1]) * lv;
        }
    }
};

// Sept dents de scie désaccordées. Depuis 0.3.0 : répartition de l'unison de MS1 (UMODE), dérive par voix.
struct Super : Module
{
    enum { TUNE, DETUNE, MIX, LEVEL, UMODE, DRIFT };
    float ph[7] {};
    msx::Wander wd[7];
    void prepare (double s) override
    {
        Module::prepare (s);
        FastRng r; r.seed (77);
        for (auto& x : ph) x = r.uni();
        for (int k = 0; k < 7; ++k) wd[k].rng.seed (101u + (uint32_t) k * 7919u);
    }
    void process (const Ctx&, int n) override
    {
        float off[7], semi[7], mul[7];
        // voix 0 au centre, puis les autres de part et d'autre
        static const int order[7] = { 3, 0, 6, 1, 5, 2, 4 };
        for (int k = 0; k < 7; ++k)
        {
            msx::unisonPattern (I (UMODE), order[k], 7, off[k], semi[k]);
            mul[k] = std::pow (2.0f, semi[k] / 12.0f);
        }
        for (int i = 0; i < n; ++i)
        {
            float base = pitchToHz ((connected[0] ? in[0][i] : 4.0f) + P (TUNE) / 12.0f);
            float sum = 0;
            for (int k = 0; k < 7; ++k)
            {
                float dr = wd[k].next (P (DRIFT) * 0.004f, sr);
                float hz = base * mul[k] * (1.0f + off[k] * 0.11f * P (DETUNE) * (1.0f + in[1][i]) + dr);
                float dt = clampf (hz / (float) sr, 0.0f, 0.45f);
                float saw = 2.0f * ph[k] - 1.0f - polyBlep (ph[k], dt);
                ph[k] += dt; if (ph[k] >= 1.0f) ph[k] -= 1.0f;
                sum += saw * (k == 0 ? (1.0f - P (MIX) * 0.6f) : P (MIX) * 0.55f);
            }
            out[0][i] = sum * 0.45f * P (LEVEL);
        }
    }
};

// Voix acid. Depuis 0.3.0 : filtre diode (ou échelle) de MS1, accents qui s'accumulent comme sur une 303.
struct Acid : Module
{
    enum { WAVE, CUTOFF, RES, ENVMOD, DECAY, ACCENT, DRIVE, TUNE, FTYPE };
    float ph = 0, curPitch = 3, env = 0, accEnv = 0, amp = 0;
    EdgeDetect gateEdge;
    msx::NlFilter flt;
    OnePole dc;
    void prepare (double s) override { Module::prepare (s); dc.set (20.0f, (float) s); flt.reset(); }
    void process (const Ctx&, int n) override
    {
        float decay = std::exp (-1.0f / (P (DECAY) * (float) sr));
        float accDecay = std::exp (-1.0f / (0.25f * (float) sr));
        const int ftype = I (FTYPE) == 1 ? msx::NlFilter::Ladder : msx::NlFilter::Diode;
        for (int i = 0; i < n; ++i)
        {
            float target = connected[0] ? in[0][i] : 3.0f;
            bool slide = in[3][i] > 0.5f;
            float glide = slide ? 1.0f - std::exp (-1.0f / (0.06f * (float) sr)) : 1.0f;
            bool gate = in[1][i] > 0.5f;
            bool accent = in[2][i] > 0.5f;
            if (gateEdge.rise (in[1][i]))
            {
                if (! slide || amp < 0.01f) env = 1.0f;
                if (accent) accEnv = std::min (1.8f, accEnv + 1.0f); // les accents rapprochés montent de plus en plus
            }
            curPitch += glide * (target - curPitch);
            env *= decay; accEnv *= accDecay;
            float acc = accent ? P (ACCENT) : 0.0f;
            float ampTarget = gate ? (0.75f + 0.35f * acc) : 0.0f;
            amp += (ampTarget - amp) * (gate ? 0.02f : 0.004f);
            float hz = pitchToHz (curPitch + P (TUNE) / 12.0f);
            float dt = clampf (hz / (float) sr, 0.0f, 0.45f);
            float osc = P (WAVE) < 0.5f ? (2.0f * ph - 1.0f - polyBlep (ph, dt))
                                        : ((ph < 0.5f ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + 0.5f, 1.0f), dt));
            ph += dt; if (ph >= 1.0f) ph -= 1.0f;
            if ((i & 3) == 0)
            {
                float cut = P (CUTOFF) * std::pow (2.0f, (P (ENVMOD) * env + P (ACCENT) * accEnv * 0.6f) * 5.0f + in[4][i] * 3.0f);
                float res = clampf (P (RES) * (0.9f + 0.1f * acc), 0.0f, 1.0f);
                flt.set (ftype, sr, cut, 0.5f + res * 9.0f, P (DRIVE) * 0.6f);
            }
            float y = flt.process (0, osc * 0.7f);
            y = msx::fastTanh (y * (1.0f + P (DRIVE) * 5.0f)) / (1.0f + P (DRIVE) * 1.2f);
            out[0][i] = dc.hp (y * amp) * 1.1f;
        }
    }
};

// Voix FM 2 opérateurs. Depuis 0.3.0 : même méthode que la FM de MODULAR (calcul à 2x, filtre de descente,
// rétroaction sur l'échantillon précédent).
struct FmVoice : Module
{
    enum { RATIO, INDEX, DECAY, IDECAY, FEEDBACK, SUSTAIN, TUNE, SWEEP };
    double pc = 0, pm = 0;
    float lastMod = 0, env = 0, ienv = 0, penv = 0;
    EdgeDetect edge;
    msx::Down2 dec;
    void process (const Ctx&, int n) override
    {
        const double fs2 = sr * 2.0;
        float d = std::exp (-1.0f / (P (DECAY) * (float) fs2));
        float id = std::exp (-1.0f / (P (IDECAY) * (float) fs2));
        float pd = std::exp (-1.0f / (0.04f * (float) fs2));
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[1][i])) { env = 1.0f; ienv = 1.0f; penv = 1.0f; }
            bool held = in[1][i] > 0.5f;
            float sus = P (SUSTAIN);
            float v = (connected[0] ? in[0][i] : 3.0f) + P (TUNE) / 12.0f;
            float y[2];
            const double hz = pitchToHz (v + penv * P (SWEEP));
            for (int s = 0; s < 2; ++s)
            {
                env = held && env < sus ? sus : env * d;
                ienv *= id; penv *= pd;
                float mod = (float) std::sin (pm + P (FEEDBACK) * msx::pi * lastMod);
                lastMod = mod;
                float car = (float) std::sin (pc + mod * P (INDEX) * (0.2f + ienv) * 4.0f + in[2][i]);
                pm += msx::twoPi * std::min (hz * P (RATIO), fs2 * 0.45) / fs2; if (pm > msx::twoPi) pm -= msx::twoPi;
                pc += msx::twoPi * hz / fs2; if (pc > msx::twoPi) pc -= msx::twoPi;
                y[s] = car * env * 0.8f;
            }
            out[0][i] = dec.run (y[0], y[1]);
        }
    }
};

struct NoiseM : Module
{
    enum { LEVEL };
    FastRng rng;
    Pink pink;
    float red = 0, sh = 0;
    EdgeDetect edge;
    void process (const Ctx&, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float w = rng.bi();
            red = 0.98f * red + 0.02f * w;
            if (edge.rise (in[0][i])) sh = rng.bi();
            out[0][i] = w * P (LEVEL);
            out[1][i] = pink.process (w) * P (LEVEL) * 1.5f;
            out[2][i] = red * 6.0f * P (LEVEL);
            out[3][i] = sh;
        }
    }
};

// Nappe analogique 4 voix qui dérive. Depuis 0.3.0 : filtre à caractère de MS1 (FTYPE).
struct Drift : Module
{
    enum { DETUNE, BRIGHT, DRIFT, LEVEL, FTYPE };
    float ph[8] {}, wander[8] {};
    FastRng rng;
    msx::NlFilter f;
    void prepare (double s) override { Module::prepare (s); rng.seed (1234); for (auto& x : ph) x = rng.uni(); f.reset(); }
    void process (const Ctx&, int n) override
    {
        static const int types[4] = { msx::NlFilter::Ladder, msx::NlFilter::Diode, msx::NlFilter::SvfLp, msx::NlFilter::Cascade };
        f.set (types[std::clamp (I (FTYPE), 0, 3)], sr, 300.0f * std::pow (2.0f, P (BRIGHT) * 5.5f + in[4][0] * 2.0f), 1.2f, 0.15f);
        for (int i = 0; i < n; ++i)
        {
            float sum = 0;
            for (int v = 0; v < 4; ++v)
            {
                float pv = connected[v] ? in[v][i] : (connected[0] ? in[0][i] + (float) v * 0.25f : 4.0f);
                for (int k = 0; k < 2; ++k)
                {
                    int idx = v * 2 + k;
                    wander[idx] += (rng.bi() * 0.0005f - wander[idx] * 0.0001f) * P (DRIFT);
                    float hz = pitchToHz (pv) * (1.0f + (k ? 1.0f : -1.0f) * P (DETUNE) * 0.008f + wander[idx] * 0.02f);
                    float dt = clampf (hz / (float) sr, 0.0f, 0.45f);
                    sum += 2.0f * ph[idx] - 1.0f - polyBlep (ph[idx], dt);
                    ph[idx] += dt; if (ph[idx] >= 1.0f) ph[idx] -= 1.0f;
                }
            }
            out[0][i] = f.process (0, sum * 0.12f) * P (LEVEL) * 1.3f;
        }
    }
};

// ============================================================ BATTERIES
// Kick. Depuis 0.3.0 : balayage de hauteur en octaves (plus naturel), saturation calculée à 2x, clic filtré.
struct Kick : Module
{
    enum { PITCH, SWEEP, PTIME, DECAY, CLICK, DRIVE, TONE, LEVEL };
    double ph = 0;
    float env = 0, penv = 0, cenv = 0, vel = 1;
    EdgeDetect edge;
    FastRng rng;
    OnePole tone, dc;
    Svf clickF;
    msx::Os2 os;
    void prepare (double s) override { Module::prepare (s); dc.set (25.0f, (float) s); clickF.set (3500.0f, 0.8f, (float) s); }
    void process (const Ctx&, int n) override
    {
        float d = std::exp (-1.0f / (P (DECAY) * (float) sr));
        float pd = std::exp (-1.0f / (P (PTIME) * 0.001f * (float) sr));
        float cd = std::exp (-1.0f / (0.003f * (float) sr));
        tone.set (P (TONE), (float) sr);
        const float drive = 1.0f + P (DRIVE) * 8.0f, norm = 1.0f / (1.0f + P (DRIVE) * 1.2f);
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i])) { env = 1.0f; penv = 1.0f; cenv = 1.0f; vel = clampf (in[0][i], 0.3f, 1.0f); ph = 0.25; }
            // jusqu'à ~2,8 octaves au-dessus de la note au début du coup
            float hz = P (PITCH) * std::exp2 (P (SWEEP) * 2.8f * penv + in[1][i]);
            ph += hz / sr; ph -= std::floor (ph);
            float body = (float) std::sin (msx::twoPi * ph) * env;
            float lp, bp, hp;
            clickF.process (rng.bi(), lp, bp, hp);
            float click = (bp * 1.6f + (float) std::sin (msx::twoPi * ph * 3.0) * 0.4f) * cenv * P (CLICK);
            float x = body + click;
            // 0,92 : le filtre de descente dépasse un peu le plafond de la saturation (crête du mix)
            float y = P (DRIVE) > 0.02f ? os.run (x, [&] (float s) { return msx::fastTanh (s * drive); }) * norm * 0.92f
                                        : os.delayDry (x);
            y = tone.lp (y);
            env *= d; penv *= pd; cenv *= cd;
            out[0][i] = dc.hp (y) * vel * P (LEVEL);
        }
    }
};

// Caisse claire. Depuis 0.3.0 : corps = modes d'une peau tendue (résonateurs façon MS1) + timbre filtré.
struct Snare : Module
{
    enum { TUNE, TONE, DECAY, SNAPPY, LEVEL };
    float nenv = 0, xenv = 0, vel = 1, lastTune = -1;
    EdgeDetect edge;
    FastRng rng;
    Svf f;
    msx::Membrane body;
    void process (const Ctx&, int n) override
    {
        float nd = std::exp (-1.0f / (P (DECAY) * (float) sr));
        float xd = std::exp (-1.0f / (0.0015f * (float) sr));
        f.set (P (TONE), 0.7f, (float) sr);
        if (P (TUNE) != lastTune) { lastTune = P (TUNE); body.setup (sr, P (TUNE), 0.35f, 0.6f); }
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i])) { nenv = 1; xenv = 1; vel = clampf (in[0][i], 0.2f, 1.0f); }
            float exc = (rng.bi() * 0.6f + 0.4f) * xenv;
            float b = body.process (exc) * 0.55f * (1.0f - P (SNAPPY) * 0.55f);
            float lp, bp, hp;
            f.process (rng.bi(), lp, bp, hp);
            float noise = (hp * 0.7f + bp * 0.5f) * nenv * P (SNAPPY) * 1.4f;
            nenv *= nd; xenv *= xd;
            out[0][i] = msx::fastTanh ((b + noise) * 0.9f) * 0.5f * vel * P (LEVEL);
        }
    }
};

// Clap. Depuis 0.3.0 : 4 claquements à intervalles irréguliers, filtre saturé de MS1, queue de salle.
struct Clap : Module
{
    enum { DECAY, TONE, SPREAD, LEVEL };
    float t = 10, vel = 1;
    float gaps[4] { 0.008f, 0.009f, 0.011f, 0.0f };
    EdgeDetect edge;
    FastRng rng, jit;
    msx::NlFilter f;
    Svf room;
    void prepare (double s) override { Module::prepare (s); jit.seed (4242); f.reset(); }
    void process (const Ctx&, int n) override
    {
        f.set (msx::NlFilter::SvfBp, sr, P (TONE), 1.8f, 0.25f);
        room.set (P (TONE) * 0.6f, 0.9f, (float) sr);
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i]))
            {
                t = 0; vel = clampf (in[0][i], 0.2f, 1.0f);
                float base = 0.006f + P (SPREAD) * 0.01f;
                for (int k = 0; k < 3; ++k) gaps[k] = base * (0.7f + 0.6f * jit.uni());
            }
            const float burstEnd = gaps[0] + gaps[1] + gaps[2];
            float e = 0, tail = 0;
            if (t < burstEnd)
            {
                float acc = 0, local = t;
                for (int k = 0; k < 3; ++k) { if (local < gaps[k]) break; local -= gaps[k]; acc += 1; }
                e = std::exp (-local / 0.0022f) * (0.75f + 0.08f * acc);
            }
            else
            {
                const float tt = t - burstEnd;
                e = std::exp (-tt / 0.0025f) + 0.0f;
                tail = std::exp (-tt / std::max (0.02f, P (DECAY)));
            }
            t += 1.0f / (float) sr;
            float w = rng.bi();
            float y = f.process (0, w) * (e + tail * 0.75f);
            float lp, bp, hp;
            room.process (w, lp, bp, hp);
            y += bp * tail * 0.25f;
            out[0][i] = y * 2.4f * vel * P (LEVEL);
        }
    }
};

// Charleston / cymbale. Depuis 0.3.0 : 6 carrés façon 808 sans repliement + plaque résonante (ModalBank de MS1).
struct Hats : Module
{
    enum { DECAY, TONE, METAL, LEVEL };
    float ph[6] {}, env = 0, xenv = 0, vel = 1, lastTone = -1, lastDecay = -1;
    EdgeDetect edge;
    FastRng rng;
    Svf bpf;
    OnePole hpf, hpf2;
    ms::ModalBank plate;
    void process (const Ctx&, int n) override
    {
        static const float ratios[6] = { 1.0f, 1.4827f, 1.8002f, 2.5452f, 2.6312f, 3.8964f };
        float d = std::exp (-1.0f / (P (DECAY) * (float) sr));
        float xd = std::exp (-1.0f / (0.002f * (float) sr));
        bpf.set (P (TONE), 0.9f, (float) sr);
        hpf.set (P (TONE) * 0.6f, (float) sr);
        hpf2.set (P (TONE) * 0.5f, (float) sr);
        if (P (TONE) != lastTone || P (DECAY) != lastDecay)
        {
            lastTone = P (TONE); lastDecay = P (DECAY);
            plate.setup (sr, P (TONE) * 0.32f, 5, 0.6f, std::clamp (P (DECAY) * 1.3f, 0.05f, 1.2f), 0.4f, 0.27f);
        }
        float base = 205.3f * (P (TONE) / 8000.0f);
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i])) { env = 1; xenv = 1; vel = clampf (in[0][i], 0.15f, 1.0f); }
            float m = 0;
            for (int k = 0; k < 6; ++k)
            {
                const float dt = base * ratios[k] / (float) sr;
                float sq = (ph[k] < 0.5f ? 1.0f : -1.0f) + polyBlep (ph[k], dt);
                float t2 = ph[k] + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                sq -= polyBlep (t2, dt);
                m += sq;
                ph[k] += dt; if (ph[k] >= 1.0f) ph[k] -= 1.0f;
            }
            float nz = rng.bi();
            float src = lerpf (nz, m * 0.3f, P (METAL));
            float lp, bp, hp;
            bpf.process (src, lp, bp, hp);
            float y = hpf.hp (bp + hp * 0.5f) * env;
            float ring = hpf2.hp (plate.process (nz * xenv, 0.0f)) * P (METAL) * 0.14f;
            env *= d; xenv *= xd;
            out[0][i] = (y + ring) * vel * P (LEVEL) * 1.7f;
        }
    }
};

// Percussion FM. Depuis 0.3.0 : calcul à 2x façon MODULAR.
struct FmPerc : Module
{
    enum { PITCH, RATIO, INDEX, DECAY, SWEEP, NOISE, LEVEL };
    double pc = 0, pm = 0;
    float env = 0, penv = 0, vel = 1;
    EdgeDetect edge;
    FastRng rng;
    msx::Down2 dec;
    void process (const Ctx&, int n) override
    {
        const double fs2 = sr * 2.0;
        float d = std::exp (-1.0f / (P (DECAY) * (float) fs2));
        float pd = std::exp (-1.0f / (0.03f * (float) fs2));
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i])) { env = 1; penv = 1; vel = clampf (in[0][i], 0.2f, 1.0f); }
            float y[2];
            const double hz = P (PITCH) * (1.0f + P (SWEEP) * penv * 3.0f) * std::exp2 (in[1][i]);
            for (int s = 0; s < 2; ++s)
            {
                float mod = (float) std::sin (pm) * P (INDEX) * env * 3.0f;
                y[s] = (float) std::sin (pc + mod) * env + rng.bi() * P (NOISE) * env * 0.7f;
                pm += msx::twoPi * std::min (hz * P (RATIO), fs2 * 0.45) / fs2; if (pm > msx::twoPi) pm -= msx::twoPi;
                pc += msx::twoPi * hz / fs2; if (pc > msx::twoPi) pc -= msx::twoPi;
                env *= d; penv *= pd;
            }
            out[0][i] = dec.run (y[0], y[1]) * vel * P (LEVEL) * 0.8f;
        }
    }
};

// ============================================================ FILTRES
// Filtre. Depuis 0.3.0 : les filtres à caractère de MS1 (TYPE). « Propre » = l'ancien filtre.
struct Vcf : Module
{
    enum { CUTOFF, RES, MODE, CVAMT, DRIVE, TYPE };
    Svf f;
    msx::NlFilter nl;
    void prepare (double s) override { Module::prepare (s); nl.reset(); }
    void process (const Ctx&, int n) override
    {
        int mode = I (MODE);
        int type = I (TYPE);
        int nlType = 0;
        if (type == 1) nlType = mode == 0 ? msx::NlFilter::Ladder : (mode == 1 ? msx::NlFilter::SvfBp : msx::NlFilter::SvfHp);
        else if (type == 2) nlType = mode == 0 ? msx::NlFilter::Diode : (mode == 1 ? msx::NlFilter::SvfBp : msx::NlFilter::SvfHp);
        else if (type == 3) nlType = msx::NlFilter::SvfLp + clampi (mode, 0, 2);
        else if (type == 4) nlType = mode == 0 ? msx::NlFilter::Cascade : (mode == 1 ? msx::NlFilter::SvfBp : msx::NlFilter::SvfHp);
        // niveau d'entrée réduit : le filtre reste lisible (la résonance chante) ; DRIVE pousse vers la saturation
        const float inGain = 0.3f * (1.0f + P (DRIVE) * 3.0f), outMk = kMake[clampi (nlType, 0, 5)] / (0.3f * (1.0f + P (DRIVE) * 1.5f));
        for (int i = 0; i < n; ++i)
        {
            if ((i & 7) == 0)
            {
                float cv = in[1][i] * P (CVAMT) + in[2][i];
                float fc = P (CUTOFF) * std::pow (2.0f, clampf (cv, -8.0f, 8.0f));
                if (type == 0) f.set (fc, 0.5f + P (RES) * 12.0f, (float) sr);
                else nl.set (nlType, sr, fc, 0.5f + P (RES) * 9.0f, P (DRIVE));
            }
            float x = in[0][i];
            if (type != 0) { out[0][i] = nl.process (0, x * inGain) * outMk; continue; }
            if (P (DRIVE) > 0.01f) x = softClip (x * (1.0f + P (DRIVE) * 4.0f)) / (1.0f + P (DRIVE));
            float lp, bp, hp;
            f.process (x, lp, bp, hp);
            out[0][i] = mode == 0 ? lp : (mode == 1 ? bp : hp);
        }
    }
    static int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    static constexpr float kMake[6] { 1.6f, 1.05f, 1.15f, 1.1f, 1.45f, 1.1f }; // par filtre MS1 : même niveau que l'ancien
};

// Porte passe-bas façon vactrol (sons de percussions boisées)
struct Lpg : Module
{
    enum { DECAY, COLOR };
    float env = 0;
    EdgeDetect edge;
    Svf f;
    void process (const Ctx&, int n) override
    {
        float d = std::exp (-1.0f / (P (DECAY) * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            float cv = in[1][i];
            if (edge.rise (cv)) env = std::max (env, clampf (cv, 0.3f, 1.0f));
            else env *= d;
            if ((i & 7) == 0) f.set (60.0f + 16000.0f * env * env * P (COLOR) + 200.0f * (1.0f - P (COLOR)), 0.6f, (float) sr);
            float lp, bp, hp;
            f.process (in[0][i], lp, bp, hp);
            out[0][i] = lp * env;
        }
    }
};

// Replieur d'onde. Depuis 0.3.0 : calculé à 2x (moins de repliement parasite).
struct Fold : Module
{
    enum { AMOUNT, SYM, MIX };
    msx::Os2 os;
    void process (const Ctx&, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float g = 1.0f + (P (AMOUNT) + in[1][i] * 0.5f) * 6.0f;
            const float sym = P (SYM);
            float y = os.run (in[0][i], [g, sym] (float s)
            {
                float t = (s * g + sym + 1.0f) * 0.25f;
                t -= std::floor (t);
                return 1.0f - 4.0f * std::fabs (t - 0.5f);
            });
            out[0][i] = lerpf (os.delayDry (in[0][i]), y * 0.8f, P (MIX));
        }
    }
};

// ============================================================ MODULATIONS
struct Adsr : Module
{
    enum { ATTACK, DECAY, SUSTAIN, RELEASE, MODE };
    float env = 0;
    int stage = 0; // 0 repos, 1 attaque, 2 décroissance, 3 maintien, 4 relâche
    EdgeDetect edge;
    void process (const Ctx&, int n) override
    {
        float a = 1.0f / std::max (1.0f, P (ATTACK) * (float) sr);
        float dc = std::exp (-1.0f / std::max (1.0f, P (DECAY) * (float) sr * 0.3f));
        float rc = std::exp (-1.0f / std::max (1.0f, P (RELEASE) * (float) sr * 0.3f));
        bool ad = I (MODE) == 1;
        for (int i = 0; i < n; ++i)
        {
            float g = in[0][i];
            if (edge.rise (g)) stage = 1;
            bool held = g > 0.5f;
            switch (stage)
            {
                case 1: env += a; if (env >= 1.0f) { env = 1.0f; stage = 2; } break;
                case 2:
                {
                    float sus = ad ? 0.0f : P (SUSTAIN);
                    env = sus + (env - sus) * dc;
                    if (! ad && ! held) stage = 4;
                    else if (! ad && env - sus < 0.001f) stage = 3;
                    else if (ad && env < 0.0005f) { env = 0; stage = 0; }
                    break;
                }
                case 3: env = P (SUSTAIN); if (! held) stage = 4; break;
                case 4: env *= rc; if (env < 0.0005f) { env = 0; stage = 0; } break;
                default: break;
            }
            out[0][i] = env;
        }
    }
};

// LFO calé sur le morceau (reste en phase avec Ableton)
struct Lfo : Module
{
    enum { RATE, SHAPE, DEPTH };
    FastRng rng;
    float free = 0, sh = 0, shPrev = 0, lastCycle = -1;
    void process (const Ctx& c, int n) override
    {
        static const double bars[] = { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125, 0.0625 };
        double len16 = 16.0 * bars[(int) clampf (P (RATE), 0, 8)];
        int shape = I (SHAPE);
        for (int i = 0; i < n; ++i)
        {
            double phase;
            if (c.playing) phase = (c.pos16 + i * c.inc16) / len16;
            else { free += (float) (c.bpm / 60.0 * 4.0 / len16 / sr); phase = free; }
            double cyc = std::floor (phase);
            float ph = (float) (phase - cyc);
            if (cyc != lastCycle) { lastCycle = (float) cyc; shPrev = sh; sh = rng.bi(); }
            float v;
            switch (shape)
            {
                case 1: v = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f; break;
                case 2: v = 1.0f - 2.0f * ph; break;
                case 3: v = ph < 0.5f ? 1.0f : -1.0f; break;
                case 4: v = sh; break;
                case 5: v = lerpf (shPrev, sh, ph * ph * (3.0f - 2.0f * ph)); break;
                default: v = std::sin (kTwoPi * ph);
            }
            v *= P (DEPTH);
            out[0][i] = v;
            out[1][i] = v * 0.5f + 0.5f;
        }
    }
};

// ---------------------------------------------------------------- sources de modulation (0.6.0)
// LFO à pas : 16 valeurs (dans data), une par pas, lissage réglable
struct StepLfo : Module
{
    enum { RATE, STEPS, SMOOTH, DEPTH };
    float cur = 0, free = 0;
    void process (const Ctx& c, int n) override
    {
        static const double len[] = { 0.5, 1, 2, 4, 8, 16 };          // un pas = 1/32 ... 1 mesure (en double-croches)
        const double stepLen = len[(int) clampf (P (RATE), 0, 5)];
        const int steps = std::max (1, std::min (16, I (STEPS)));
        const float sm = 1.0f - std::exp (-1.0f / (0.002f + P (SMOOTH) * 0.25f) / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            double pos;
            if (c.playing) pos = (c.pos16 + i * c.inc16) / stepLen;
            else { free += (float) (c.bpm / 60.0 * 4.0 / stepLen / sr); pos = free; }
            const int st = ((int) std::floor (pos)) % steps;
            const float target = st < (int) data.size() ? data[(size_t) st] : 0.0f;
            cur += sm * (target - cur);
            out[0][i] = cur * P (DEPTH);
        }
    }
};

// Macro lente : une courbe sur 4 à 32 mesures (montée, descente, aller-retour, vague, marche aléatoire)
struct MacroLfo : Module
{
    enum { BARS, SHAPE, DEPTH };
    FastRng rng;
    float walk = 0, walkTarget = 0, free = 0;
    double lastCycle = -1;
    void prepare (double s) override { Module::prepare (s); rng.seed ((uint32_t) (size_t) this); }
    void process (const Ctx& c, int n) override
    {
        static const double bars[] = { 4, 8, 16, 32 };
        const double len16 = 16.0 * bars[(int) clampf (P (BARS), 0, 3)];
        for (int i = 0; i < n; ++i)
        {
            double phase;
            if (c.playing) phase = (c.pos16 + i * c.inc16) / len16;
            else { free += (float) (c.bpm / 60.0 * 4.0 / len16 / sr); phase = free; }
            const double cyc = std::floor (phase);
            const float ph = (float) (phase - cyc);
            float v;
            switch (I (SHAPE))
            {
                case 1: v = 1.0f - 2.0f * ph; break;                                    // descente
                case 2: v = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f; break;     // aller-retour
                case 3: v = std::sin (kTwoPi * ph); break;                               // vague
                case 4:                                                                   // marche aléatoire
                    if (cyc * 4 + std::floor (ph * 4) != lastCycle) { lastCycle = cyc * 4 + std::floor (ph * 4); walkTarget = clampf (walkTarget + rng.bi() * 0.8f, -1.0f, 1.0f); }
                    walk += (walkTarget - walk) * (float) (1.0 / (sr * 2.0));
                    v = walk; break;
                default: v = 2.0f * ph - 1.0f;                                            // montée
            }
            out[0][i] = v * P (DEPTH);
        }
    }
};

// Suiveur : le niveau d'un autre son (ex. le kick) devient une modulation
struct Follow : Module
{
    enum { ATTACK, RELEASE, GAIN };
    float env = 0;
    void process (const Ctx&, int n) override
    {
        const float a = 1.0f - std::exp (-1.0f / (P (ATTACK) * (float) sr));
        const float r = 1.0f - std::exp (-1.0f / (P (RELEASE) * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            const float x = std::fabs (in[0][i]) * P (GAIN);
            env += (x > env ? a : r) * (x - env);
            out[0][i] = clampf (env, 0.0f, 1.0f);
        }
    }
};

struct Vca : Module
{
    enum { GAIN, BIAS };
    void process (const Ctx&, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float g = connected[1] ? clampf (P (BIAS) + in[1][i] * P (GAIN), 0.0f, 2.0f) : P (BIAS) + P (GAIN);
            out[0][i] = in[0][i] * g;
        }
    }
};

// ============================================================ EFFETS
// Distorsion. Depuis 0.3.0 : courbes calculées à 2x (saturation de MS1), sans aigus parasites.
struct Dist : Module
{
    enum { DRIVE, CURVE, TONE, MIX };
    OnePole lp;
    msx::Os2 os;
    void process (const Ctx&, int n) override
    {
        lp.set (P (TONE), (float) sr);
        int curve = I (CURVE);
        for (int i = 0; i < n; ++i)
        {
            float g = dbToGain (P (DRIVE) + in[1][i] * 12.0f);
            float y = os.run (in[0][i], [g, curve] (float s)
            {
                float x = s * g;
                switch (curve)
                {
                    case 1: return clampf (x, -1.0f, 1.0f);
                    case 2: return std::sin (clampf (x, -12.0f, 12.0f));
                    case 3: return x > 0 ? msx::fastTanh (x) : msx::fastTanh (x * 0.4f) * 1.6f;
                    default: return msx::fastTanh (x);
                }
            });
            y = lp.lp (y) / std::sqrt (std::max (1.0f, g * 0.5f));
            out[0][i] = lerpf (os.delayDry (in[0][i]), y, P (MIX));
        }
    }
};

struct Crush : Module
{
    enum { BITS, RATE, MIX };
    float hold = 0;
    int count = 0;
    void process (const Ctx&, int n) override
    {
        float levels = std::pow (2.0f, P (BITS) - 1.0f);
        int rate = std::max (1, I (RATE));
        for (int i = 0; i < n; ++i)
        {
            if (++count >= rate) { count = 0; hold = std::round (in[0][i] * levels) / levels; }
            out[0][i] = lerpf (in[0][i], hold, P (MIX));
        }
    }
};

// Delay. Depuis 0.3.0 : les répétitions perdent leurs graves et saturent doucement, comme une bande.
struct Delay : Module
{
    enum { TIME, FDBK, TONE, PINGPONG, WOW };
    DelayLine l, r;
    OnePole tl, tr, hl, hr;
    float wph = 0;
    void prepare (double s) override
    {
        Module::prepare (s);
        l.resize ((int) (s * 4.0)); r.resize ((int) (s * 4.0));
        hl.set (110.0f, (float) s); hr.set (110.0f, (float) s);
    }
    void process (const Ctx& c, int n) override
    {
        static const float divs[] = { 1, 2, 3, 4, 6, 8, 4.0f / 3.0f, 8.0f / 3.0f };
        float d16 = divs[(int) clampf (P (TIME), 0, 7)];
        float samples = (float) (d16 * 15.0 / std::max (40.0, c.bpm) * sr);
        tl.set (P (TONE), (float) sr); tr.set (P (TONE), (float) sr);
        float fb = P (FDBK);
        bool pp = P (PINGPONG) > 0.5f;
        auto loop = [] (float y, float fb, OnePole& h) { return msx::fastTanh (h.hp (y) * fb * 1.1f) / 1.1f; };
        for (int i = 0; i < n; ++i)
        {
            wph += 0.6f / (float) sr; if (wph > 1) wph -= 1;
            float mod = std::sin (kTwoPi * wph) * P (WOW) * 0.004f * (float) sr;
            float yl = l.read (samples + mod), yr = r.read (samples * (pp ? 1.0f : 1.01f) + mod);
            float x = in[0][i];
            if (pp) { l.push (tl.lp (x + loop (yr, fb, hr))); r.push (tr.lp (loop (yl, fb, hl))); }
            else { l.push (tl.lp (x + loop (yl, fb, hl))); r.push (tr.lp (x + loop (yr, fb, hr))); }
            out[0][i] = yl;
            out[1][i] = yr;
        }
    }
};

// Réverbe. Depuis 0.3.0 : la réverbe de MS1 (8 lignes modulées, matrice de Householder), mono vers stéréo.
struct Reverb : Module
{
    enum { SIZE, DAMP, WIDTH };
    ms::FdnReverb fdn;
    float lastSize = -1, lastDamp = -1;
    float bl[kBlock] {}, br[kBlock] {};
    void prepare (double s) override { Module::prepare (s); fdn.prepare (s); lastSize = lastDamp = -1; }
    void process (const Ctx&, int n) override
    {
        if (P (SIZE) != lastSize || P (DAMP) != lastDamp)
        {
            lastSize = P (SIZE); lastDamp = P (DAMP);
            fdn.setParams (0.08f + P (SIZE) * 0.8f, 0.2f + P (DAMP) * 0.7f);
        }
        for (int i = 0; i < n; ++i) bl[i] = br[i] = in[0][i] * 0.6f;
        fdn.process (bl, br, n);
        const float w = P (WIDTH);
        for (int i = 0; i < n; ++i)
        {
            const float mid = 0.5f * (bl[i] + br[i]), side = 0.5f * (bl[i] - br[i]) * (0.3f + w);
            out[0][i] = mid + side;
            out[1][i] = mid - side;
        }
    }
};

// Chorus stéréo de MS1 (nouveau en 0.3.0)
struct ChorusM : Module
{
    enum { RATE, DEPTH, DELAY, FDBK, MIX };
    msx::ModChorus ch;
    void prepare (double s) override { Module::prepare (s); ch.prepare (s); }
    void process (const Ctx&, int n) override
    {
        for (int i = 0; i < n; ++i) { out[0][i] = in[0][i]; out[1][i] = connected[1] ? in[1][i] : in[0][i]; }
        ch.process (out[0], out[1], n, P (RATE), P (DEPTH), P (DELAY), P (FDBK), P (MIX) * 2.0f);
    }
};

// Phaser 6 étages de MS1 (nouveau en 0.3.0)
struct PhaserM : Module
{
    enum { RATE, DEPTH, CENTRE, FDBK, MIX };
    msx::Phaser6 ph;
    void prepare (double s) override { Module::prepare (s); ph.prepare (s); }
    void process (const Ctx&, int n) override
    {
        for (int i = 0; i < n; ++i) { out[0][i] = in[0][i]; out[1][i] = connected[1] ? in[1][i] : in[0][i]; }
        ph.process (out[0], out[1], n, P (RATE), P (DEPTH), P (CENTRE), P (FDBK), P (MIX) * 2.0f);
    }
};

// ============================================================ 1.2.0 : séquenceurs plus riches, voix sombres, dub

// Machine de Turing : registre à décalage. VERROU à 1 = la boucle se répète, plus bas = elle mute un peu à chaque tour.
struct Turing : Module
{
    enum { DIV, LENGTH, LOCK, RANGE, DENS, GATELEN, OCT };
    StepClock ck;
    FastRng rng;
    uint32_t reg = 0, gates = 0;
    int curLen = 0;
    float pitch = 4.0f, acc = 0.0f;
    bool on = false;
    void prepare (double s) override
    {
        Module::prepare (s);
        rng.seed ((uint32_t) ((size_t) this * 2654435761u) ^ 0x77u);
        reg = rng.next();
        gates = rng.next();
    }
    void process (const Ctx& c, int n) override
    {
        const int len = (int) clampf (P (LENGTH), 2, 16);
        const uint32_t mask = (1u << len) - 1u;
        if (len != curLen) { reg &= mask; gates &= mask; curLen = len; if (reg == 0) reg = 0x5u & mask; if (gates == 0) gates = mask; }
        const float mutate = clampf ((1.0f - P (LOCK)) * c.liberty / 0.3f, 0.0f, 1.0f) * 0.5f;
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float trig = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), 0.0f, s, fr))
            {
                // le bit qui sort revient en tête, inversé de temps en temps
                uint32_t bit = reg & 1u;
                if (rng.uni() < mutate) bit ^= 1u;
                reg = ((reg >> 1) | (bit << (len - 1))) & mask;
                uint32_t g = gates & 1u;
                if (rng.uni() < mutate * 0.5f) g ^= 1u;
                gates = ((gates >> 1) | (g << (len - 1))) & mask;
                const float v = (float) reg / (float) mask;
                const int deg = (int) std::floor (v * clampf (P (RANGE), 1, 14) + 1e-4f);
                const float gv = (float) (gates & 7u) / 7.0f;
                on = gv < P (DENS) + 1e-3f;
                if (on)
                {
                    const float trans = connected[0] ? in[0][i] : 0.0f;
                    pitch = (48.0f + (float) c.root + (float) c.scale.degreeToSemi (deg) + 12.0f * (float) I (OCT)) / 12.0f + trans;
                    acc = ((reg >> (len / 2)) & 1u) ? 1.0f : 0.0f;
                    trig = 1.0f;
                }
            }
            const bool gate = on && fr < P (GATELEN);
            out[0][i] = pitch;
            out[1][i] = gate ? 1.0f : 0.0f;
            out[2][i] = trig;
            out[3][i] = gate ? acc : 0.0f;
        }
    }
};

// Arpégiateur : joue les notes de l'harmonie (N1 à N4), dans l'ordre choisi, sur une à trois octaves
struct Arp : Module
{
    enum { DIV, MODE, OCTS, GATELEN, DENS, OCT };
    StepClock ck;
    FastRng rng;
    long long count = 0;
    float pitch = 4.0f;
    bool on = false;
    void prepare (double s) override { Module::prepare (s); rng.seed ((uint32_t) ((size_t) this * 2246822519u) ^ 0xA2Fu); }
    void process (const Ctx& c, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            long long s; float fr;
            float trig = 0;
            if (ck.tick (c, i, divFactor (I (DIV)), 0.0f, s, fr))
            {
                float base[4];
                int nb = 0;
                for (int k = 0; k < 4; ++k) if (connected[k]) base[nb++] = in[k][i];
                if (nb == 0)
                {
                    // pas d'harmonie branchée : accord de la tonique (1, 3, 5 de la gamme)
                    for (int k = 0; k < 3; ++k) base[nb++] = (48.0f + (float) c.root + (float) c.scale.degreeToSemi (k * 2)) / 12.0f;
                }
                float notes[16];
                int nn = 0;
                const int mode = (int) clampf (P (MODE), 0, 5);
                float sorted[4];
                for (int k = 0; k < nb; ++k) sorted[k] = base[k];
                if (mode != 5) std::sort (sorted, sorted + nb);
                const int octs = (int) clampf (P (OCTS), 1, 3);
                for (int o = 0; o < octs; ++o)
                    for (int k = 0; k < nb && nn < 16; ++k) notes[nn++] = sorted[k] + (float) o;
                int idx = 0;
                const long long cnt = count++;
                switch (mode)
                {
                    case 1: idx = nn - 1 - (int) (cnt % nn); break;                                   // bas
                    case 2: { const int per = std::max (1, 2 * nn - 2); const int k = (int) (cnt % per); idx = k < nn ? k : per - k; break; }  // haut-bas
                    case 3: idx = (int) (rng.uni() * (float) nn) % nn; break;                         // hasard
                    case 4: { const int k = (int) (cnt % nn); idx = (k % 2 == 0) ? k / 2 : nn - 1 - k / 2; break; }   // converge
                    default: idx = (int) (cnt % nn); break;                                           // haut, joué
                }
                on = rng.uni() <= P (DENS);
                if (on)
                {
                    pitch = notes[idx] + (float) I (OCT);
                    trig = 1.0f;
                }
            }
            const bool gate = on && fr < P (GATELEN);
            out[0][i] = pitch;
            out[1][i] = gate ? 1.0f : 0.0f;
            out[2][i] = trig;
        }
    }
};

// Voix sombre (formants) : souffle et bourdon filtrés par trois formants de voyelle (U O A E I), en chœur si on veut
struct Formant : Module
{
    enum { TUNE, VOWEL, DARK, BREATH, BUZZ, CHOIR, ATTACK, RELEASE, DRIVE, LEVEL };
    float ph[3] {}, env = 0.0f;
    Svf f[3];
    FastRng nz;
    msx::Wander wd[3];
    void prepare (double s) override
    {
        Module::prepare (s);
        nz.seed (0xF0A7u);
        for (int k = 0; k < 3; ++k) { wd[k].rng.seed (911u + (uint32_t) k * 131u); ph[k] = 0.31f * (float) k; f[k].reset(); }
    }
    void process (const Ctx&, int n) override
    {
        static const float F[5][3] = { { 320, 700, 2400 }, { 450, 800, 2600 }, { 700, 1100, 2550 }, { 420, 1700, 2500 }, { 300, 2100, 2700 } };
        static const float G[5][3] = { { 1.0f, 0.5f, 0.15f }, { 1.0f, 0.6f, 0.2f }, { 1.0f, 0.7f, 0.25f }, { 1.0f, 0.5f, 0.3f }, { 1.0f, 0.4f, 0.3f } };
        static const float Q[3] = { 7.0f, 9.0f, 12.0f };
        const float vw = clampf (P (VOWEL) + (connected[2] ? in[2][0] * 2.0f : 0.0f), 0.0f, 4.0f);
        const int v0 = std::min (3, (int) vw);
        const float t = vw - (float) v0;
        const float scale = 1.0f - 0.32f * P (DARK);
        float gk[3];
        for (int k = 0; k < 3; ++k)
        {
            f[k].set ((F[v0][k] + (F[v0 + 1][k] - F[v0][k]) * t) * scale, Q[k], (float) sr);
            gk[k] = (G[v0][k] + (G[v0 + 1][k] - G[v0][k]) * t) / Q[k];
        }
        const float at = 1.0f / std::max (1.0f, P (ATTACK) * (float) sr);
        const float rc = std::exp (-1.0f / std::max (1.0f, P (RELEASE) * (float) sr * 0.3f));
        const float choir = P (CHOIR), buzz = P (BUZZ), breath = P (BREATH), drive = 1.0f + 5.0f * P (DRIVE);
        const int voices = choir > 0.02f ? 3 : 1;
        for (int i = 0; i < n; ++i)
        {
            const bool g = ! connected[1] || in[1][i] > 0.5f;
            env = g ? std::min (1.0f, env + at) : env * rc;
            const float base = pitchToHz ((connected[0] ? in[0][i] : 3.0f) + P (TUNE) / 12.0f);
            float src = 0.0f;
            for (int k = 0; k < voices; ++k)
            {
                const float det = k == 0 ? 0.0f : (k == 1 ? -1.0f : 1.0f) * choir * 0.012f;
                const float hz = base * (1.0f + det + wd[k].next (0.002f, sr));
                const float dt = clampf (hz / (float) sr, 0.0f, 0.45f);
                const float saw = 2.0f * ph[k] - 1.0f - polyBlep (ph[k], dt);
                const float pulse = ph[k] < 0.12f ? 1.0f : -0.14f;
                src += (saw * (1.0f - buzz) + pulse * buzz) * (k == 0 ? 1.0f : 0.7f);
                ph[k] += dt;
                if (ph[k] >= 1.0f) ph[k] -= 1.0f;
            }
            const float x = src * 0.5f + nz.bi() * breath * 0.8f;
            float y = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                float lp, bp, hp;
                f[k].process (x, lp, bp, hp);
                y += bp * gk[k];
            }
            y = msx::fastTanh (y * 3.0f * drive) / (1.0f + 0.4f * drive);
            out[0][i] = y * env * P (LEVEL);
        }
    }
};

// Basse reese : trois scies désaccordées qui battent lentement, sous-oscillateur, filtre et saturation
struct Reese : Module
{
    enum { TUNE, DETUNE, MOVE, SUB, CUT, RES, DRIVE, RELEASE, LEVEL };
    float ph[3] {}, subPh = 0.0f, lfo = 0.0f, env = 0.0f;
    Svf f;
    void prepare (double s) override { Module::prepare (s); ph[1] = 0.33f; ph[2] = 0.66f; f.reset(); }
    void process (const Ctx&, int n) override
    {
        const float at = 1.0f / std::max (1.0f, 0.004f * (float) sr);
        const float rc = std::exp (-1.0f / std::max (1.0f, P (RELEASE) * (float) sr * 0.3f));
        f.set (P (CUT) * (0.6f + 0.6f * env), 0.6f + P (RES) * 6.0f, (float) sr);
        const float drive = 1.0f + 6.0f * P (DRIVE);
        for (int i = 0; i < n; ++i)
        {
            const bool g = ! connected[1] || in[1][i] > 0.5f;
            env = g ? std::min (1.0f, env + at) : env * rc;
            lfo += (0.08f + P (MOVE) * 1.6f) / (float) sr;
            if (lfo >= 1.0f) lfo -= 1.0f;
            const float base = pitchToHz ((connected[0] ? in[0][i] : 3.0f) + P (TUNE) / 12.0f);
            const float d = P (DETUNE) * 0.018f * (0.55f + 0.45f * std::sin (kTwoPi * lfo));
            const float mul[3] = { 1.0f - d, 1.0f, 1.0f + d * 1.13f };
            float sum = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float dt = clampf (base * mul[k] / (float) sr, 0.0f, 0.45f);
                sum += 2.0f * ph[k] - 1.0f - polyBlep (ph[k], dt);
                ph[k] += dt;
                if (ph[k] >= 1.0f) ph[k] -= 1.0f;
            }
            subPh += base * 0.5f / (float) sr;
            if (subPh >= 1.0f) subPh -= 1.0f;
            float lp, bp, hp;
            f.process (sum * 0.33f, lp, bp, hp);
            float y = msx::fastTanh (lp * drive) / std::sqrt (drive) + std::sin (kTwoPi * subPh) * P (SUB) * 0.7f;
            out[0][i] = y * env * P (LEVEL);
        }
    }
};

// Delay dub : bande qui pleure (wow et flutter), filtres et saturation dans la boucle ; au-delà de 1 il part en auto-oscillation
struct DubDelay : Module
{
    enum { TIME, FDBK, TONE, LOWCUT, WOW, DRIVE, SPREAD, MIX };
    DelayLine l, r;
    OnePole lpl, lpr, hpl, hpr;
    float wph = 0.0f, fph = 0.0f;
    void prepare (double s) override
    {
        Module::prepare (s);
        l.resize ((int) (s * 4.0));
        r.resize ((int) (s * 4.0));
    }
    void process (const Ctx& c, int n) override
    {
        static const float divs[] = { 1, 2, 3, 4, 6, 8, 4.0f / 3.0f, 8.0f / 3.0f };
        const float d16 = divs[(int) clampf (P (TIME), 0, 7)];
        const float samples = (float) (d16 * 15.0 / std::max (40.0, c.bpm) * sr);
        lpl.set (P (TONE), (float) sr); lpr.set (P (TONE), (float) sr);
        hpl.set (P (LOWCUT), (float) sr); hpr.set (P (LOWCUT), (float) sr);
        const float fb = P (FDBK), drv = 1.0f + 3.0f * P (DRIVE), pp = P (SPREAD), mix = P (MIX);
        auto loop = [fb, drv] (float y, OnePole& lp, OnePole& hp) { return msx::fastTanh (hp.hp (lp.lp (y)) * fb * drv) / drv; };
        for (int i = 0; i < n; ++i)
        {
            wph += 0.45f / (float) sr; if (wph > 1.0f) wph -= 1.0f;
            fph += 6.3f / (float) sr; if (fph > 1.0f) fph -= 1.0f;
            const float mod = (std::sin (kTwoPi * wph) * 0.005f + std::sin (kTwoPi * fph) * 0.0006f) * P (WOW) * (float) sr;
            const float yl = l.read (samples + mod), yr = r.read (samples * (1.0f + 0.02f * pp) + mod * 0.8f);
            const float xl = in[0][i], xr = connected[1] ? in[1][i] : in[0][i];
            const float fl = loop (yl, lpl, hpl), fr = loop (yr, lpr, hpr);
            l.push (xl + fl * (1.0f - pp) + fr * pp);
            r.push (xr * (1.0f - pp) + fr * (1.0f - pp) + fl * pp);
            out[0][i] = xl * (1.0f - mix) + yl * mix;
            out[1][i] = xr * (1.0f - mix) + yr * mix;
        }
    }
};

// Réverbe à ressort : dispersion (le « boing »), deux boucles par côté, filtre
struct Spring : Module
{
    enum { DECAY, TONE, DRIP, MIX };
    static constexpr int kAp = 10;
    float apz[2][kAp] {};
    DelayLine dl[2];
    OnePole lp[2], hp[2];
    float fbk[2] {}, mph = 0.0f;
    void prepare (double s) override
    {
        Module::prepare (s);
        for (auto& d : dl) d.resize ((int) (s * 0.2));
        for (int ch = 0; ch < 2; ++ch) hp[ch].set (120.0f, (float) s);
    }
    void process (const Ctx&, int n) override
    {
        const float a = 0.5f + 0.42f * P (DRIP);
        const float mix = P (MIX);
        static const float times[2] = { 0.0371f, 0.0433f };
        float g[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            lp[ch].set (P (TONE), (float) sr);
            g[ch] = std::pow (10.0f, -3.0f * times[ch] / std::max (0.2f, P (DECAY)));
        }
        for (int i = 0; i < n; ++i)
        {
            mph += 0.7f / (float) sr; if (mph > 1.0f) mph -= 1.0f;
            const float wob = std::sin (kTwoPi * mph) * 0.0006f * (float) sr;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = ch == 0 ? in[0][i] : (connected[1] ? in[1][i] : in[0][i]);
                float v = x * 0.6f + fbk[ch];
                for (int k = 0; k < kAp; ++k)
                {
                    const float y = -a * v + apz[ch][k];
                    apz[ch][k] = v + a * y;
                    v = y;
                }
                dl[ch].push (v);
                const float rd = dl[ch].read (times[ch] * (float) sr + (ch == 0 ? wob : -wob));
                fbk[ch] = hp[ch].hp (lp[ch].lp (rd)) * g[ch];
                if (! std::isfinite (fbk[ch])) { fbk[ch] = 0.0f; for (auto& z : apz[ch]) z = 0.0f; }
                out[ch][i] = x * (1.0f - mix) + rd * mix;
            }
        }
    }
};

// ============================================================ SORTIE DE PARTIE
// Reçoit le son sec (IN) et les retours stéréo d'effets (L, R) ; applique niveau,
// panoramique, coupe-bas et sidechain. Le moteur lit ses sorties L/R.
// Sortie d'une partie = sa tranche de table de mixage (0.8.0) : niveau, pano, pompe sous le kick, coupe-bas,
// EQ 3 bandes, envois vers les bus A et B (lus par le moteur), mise à niveau automatique (TRIM)
struct PartOut : Module
{
    enum { LEVEL, PAN, DUCK, LOWCUT, EQLOW, EQMID, EQHIGH, SENDA, SENDB, TRIM };
    OnePole hpL, hpR;
    Biquad eq[2][3];
    float lastEq[3] { 99.0f, 99.0f, 99.0f };
    void process (const Ctx& c, int n) override
    {
        const float lv = P (LEVEL);
        float g = lv <= -59.9f ? 0.0f : dbToGain (lv + P (TRIM));
        float pan = P (PAN);
        float gl = std::cos ((pan + 1.0f) * kPi * 0.25f) * 1.41421f, gr = std::sin ((pan + 1.0f) * kPi * 0.25f) * 1.41421f;
        hpL.set (P (LOWCUT), (float) sr); hpR.set (P (LOWCUT), (float) sr);
        bool cut = P (LOWCUT) > 25.0f;
        bool eqOn = false;
        for (int b = 0; b < 3; ++b)
        {
            const float db = p.size() > (size_t) (EQLOW + b) ? P (EQLOW + b) : 0.0f;
            eqOn |= std::fabs (db) > 0.05f;
            if (std::fabs (db - lastEq[b]) > 0.01f)
            {
                lastEq[b] = db;
                for (int ch = 0; ch < 2; ++ch)
                {
                    if (b == 0) eq[ch][0].lowShelf (120.0f, db, (float) sr);
                    else if (b == 1) eq[ch][1].peak (1000.0f, db, 0.7f, (float) sr);
                    else eq[ch][2].highShelf (6000.0f, db, (float) sr);
                }
            }
        }
        for (int i = 0; i < n; ++i)
        {
            float duck = c.duck ? 1.0f - P (DUCK) * c.duck[i] : 1.0f;
            float l = in[0][i] * gl + in[1][i], r = in[0][i] * gr + in[2][i];
            if (cut) { l = hpL.hp (l); r = hpR.hp (r); }
            if (eqOn)
            {
                l = eq[0][2].process (eq[0][1].process (eq[0][0].process (l)));
                r = eq[1][2].process (eq[1][1].process (eq[1][0].process (r)));
            }
            out[0][i] = l * g * duck;
            out[1][i] = r * g * duck;
        }
    }
};

// ============================================================ CATALOGUE
template <typename T>
std::function<std::unique_ptr<Module>()> maker() { return [] { return std::make_unique<T>(); }; }

inline std::vector<ModuleDesc>& catalogMutable()
{
    static std::vector<ModuleDesc> all = []
    {
        std::vector<ModuleDesc> v;
        const std::vector<const char*> onoff { "Non", "Oui" };
        v.push_back ({ "CLOCK", "Sequenceurs", "Horloge calee sur le tempo du morceau", {}, { "1/16", "1/8", "1/4", "BAR" }, {}, maker<ClockM>() });
        v.push_back ({ "TRIGSEQ", "Sequenceurs", "Sequenceur de declenchements pour les batteries", {}, { "TRIG", "GATE", "ACC", "VEL" },
            { { "DIV", 0, 6, 0, 7, false, "", kDivChoices }, { "SWING", 0, 0.4f, 0 }, { "CHANCE", 0, 1, 1 }, { "SHIFT", 0, 15, 0, 16 }, { "GATELEN", 0.05f, 1, 0.5f },
              { "ALIVE", 0, 1, 0, 0, true, "", {}, "Vivant" } }, maker<TrigSeq>() });
        v.push_back ({ "STEPSEQ", "Sequenceurs", "Sequenceur de notes 16 pas avec accents et slides", { "TRANS" }, { "PITCH", "GATE", "TRIG", "ACC", "SLIDE" },
            { { "DIV", 0, 6, 0, 7, false, "", kDivChoices }, { "SWING", 0, 0.4f, 0 }, { "GATELEN", 0.05f, 1, 0.5f }, { "OCT", -3, 2, 0, 6, false }, { "CHANCE", 0, 1, 1 },
              { "ALIVE", 0, 1, 0, 0, true, "", {}, "Vivant" } }, maker<StepSeq>() });
        v.push_back ({ "EUCLID", "Sequenceurs", "Rythme euclidien (pas, coups, rotation)", {}, { "TRIG", "INV", "GATE" },
            { { "STEPS", 2, 32, 16, 31 }, { "HITS", 0, 32, 5, 33 }, { "ROT", 0, 31, 0, 32 }, { "DIV", 0, 6, 0, 7, false, "", kDivChoices },
              { "ALIVE", 0, 1, 0, 0, true, "", {}, "Vivant" } }, maker<EuclidM>() });
        v.push_back ({ "HARMONY", "Sequenceurs", "Progression d'accords qui garde le morceau dans la tonalite", {}, { "N1", "N2", "N3", "N4", "ROOT", "TRANS", "CHANGE" },
            { { "TYPE", 0, 5, 0, 6, true, "", { "Triade", "7e", "Sus2", "Sus4", "Quinte", "Aug" } }, { "OCT", -2, 2, 0, 5, false }, { "SPREAD", 0, 1, 0, 2, true, "", onoff } }, maker<ChordSeq>() });
        v.push_back ({ "RANDOM", "Sequenceurs", "Notes aleatoires en boucle qui mutent lentement", {}, { "PITCH", "GATE", "TRIG", "SMTH" },
            { { "DIV", 0, 6, 0, 7, false, "", kDivChoices }, { "CHANGE", 0, 1, 0.1f }, { "DENS", 0, 1, 0.6f }, { "RANGE", 0.3f, 2, 1 }, { "OCT", -3, 2, 0, 6, false } }, maker<RandSeq>() });

        v.push_back ({ "VCO", "Sources", "Oscillateur (sinus, triangle, scie, carre) avec deformation de phase de MS1", { "PITCH", "FM", "PWM" }, { "SAW", "SQR", "TRI", "SIN", "MIX" },
            { { "TUNE", -24, 24, 0, 49 }, { "FINE", -0.5f, 0.5f, 0 }, { "WAVE", 0, 3, 2 }, { "PW", 0.05f, 0.95f, 0.5f }, { "FMAMT", 0, 2, 0 }, { "LEVEL", 0, 1, 0.8f },
              { "WARP", 0, 1, 0 }, { "WMODE", 0, 9, 0, 10, true, "", { "Off", "Bend+", "Bend-", "Sync", "Miroir", "Asym", "Flip", "Quant", "PWM", "Wobble" } }, { "DRIFT", 0, 1, 0.25f } }, maker<Vco>() });
        v.push_back ({ "SUPER", "Sources", "Sept dents de scie desaccordees", { "PITCH", "DETUNE" }, { "OUT" },
            { { "TUNE", -24, 24, 0, 49 }, { "DETUNE", 0, 1, 0.4f }, { "MIX", 0, 1, 0.6f }, { "LEVEL", 0, 1, 0.8f },
              { "UMODE", 0, 7, 2, 8, true, "", { "Lineaire", "Expo", "Super", "Octaves", "Quintes", "Mineur", "Majeur", "Cluster" } }, { "DRIFT", 0, 1, 0.3f } }, maker<Super>() });
        v.push_back ({ "ACID", "Sources", "Voix acid : filtre diode de MS1, accents, slide", { "PITCH", "GATE", "ACC", "SLIDE", "CUT" }, { "OUT" },
            { { "WAVE", 0, 1, 0, 2, true, "", { "Scie", "Carre" } }, { "CUTOFF", 60, 3000, 300, 0, true, "Hz" }, { "RES", 0, 1, 0.7f }, { "ENVMOD", 0, 1, 0.5f },
              { "DECAY", 0.05f, 1.2f, 0.25f, 0, true, "s" }, { "ACCENT", 0, 1, 0.6f }, { "DRIVE", 0, 1, 0.2f }, { "TUNE", -24, 24, 0, 49 }, { "FTYPE", 0, 1, 0, 2, true, "", { "Diode", "Echelle" } } }, maker<Acid>() });
        v.push_back ({ "FMVOICE", "Sources", "Voix FM 2 operateurs (calcul a 2x facon MODULAR)", { "PITCH", "GATE", "FM" }, { "OUT" },
            { { "RATIO", 0.25f, 8, 1 }, { "INDEX", 0, 3, 1 }, { "DECAY", 0.02f, 3, 0.3f, 0, true, "s" }, { "IDECAY", 0.01f, 2, 0.15f, 0, true, "s" },
              { "FEEDBACK", 0, 1, 0 }, { "SUSTAIN", 0, 1, 0 }, { "TUNE", -24, 24, 0, 49 }, { "SWEEP", 0, 2, 0 } }, maker<FmVoice>() });
        v.push_back ({ "NOISE", "Sources", "Bruit blanc, rose, rouge et echantillonneur-bloqueur", { "TRIG" }, { "WHITE", "PINK", "RED", "S&H" },
            { { "LEVEL", 0, 1, 0.6f } }, maker<NoiseM>() });
        v.push_back ({ "DRIFT", "Sources", "Nappe analogique 4 voix qui derive", { "P1", "P2", "P3", "P4", "BRIGHT" }, { "OUT" },
            { { "DETUNE", 0, 1, 0.5f }, { "BRIGHT", 0, 1, 0.4f }, { "DRIFT", 0, 1, 0.5f }, { "LEVEL", 0, 1, 0.8f }, { "FTYPE", 0, 3, 0, 4, true, "", { "Echelle", "Diode", "Sale", "Cascade" } } }, maker<Drift>() });

        v.push_back ({ "KICK", "Batteries", "Kick techno : balayage de hauteur, clic, saturation", { "TRIG", "PITCH" }, { "OUT" },
            { { "PITCH", 30, 90, 50, 0, true, "Hz" }, { "SWEEP", 0, 1, 0.5f }, { "PTIME", 5, 120, 35, 0, true, "ms" }, { "DECAY", 0.08f, 1.5f, 0.45f, 0, true, "s" },
              { "CLICK", 0, 1, 0.3f }, { "DRIVE", 0, 1, 0.15f }, { "TONE", 200, 12000, 6000, 0, true, "Hz" }, { "LEVEL", 0, 1, 0.9f, 0, false } }, maker<Kick>() });
        v.push_back ({ "SNARE", "Batteries", "Caisse claire : peau resonante + timbre", { "TRIG" }, { "OUT" },
            { { "TUNE", 120, 400, 190, 0, true, "Hz" }, { "TONE", 1000, 9000, 3500, 0, true, "Hz" }, { "DECAY", 0.04f, 0.6f, 0.18f, 0, true, "s" }, { "SNAPPY", 0, 1, 0.6f }, { "LEVEL", 0, 1, 0.8f, 0, false } }, maker<Snare>() });
        v.push_back ({ "CLAP", "Batteries", "Clap : 4 claquements irreguliers + salle", { "TRIG" }, { "OUT" },
            { { "DECAY", 0.05f, 0.8f, 0.2f, 0, true, "s" }, { "TONE", 600, 3000, 1200, 0, true, "Hz" }, { "SPREAD", 0, 1, 0.4f }, { "LEVEL", 0, 1, 0.8f, 0, false } }, maker<Clap>() });
        v.push_back ({ "HATS", "Batteries", "Charleston / cymbale : 6 carres + plaque resonante", { "TRIG" }, { "OUT" },
            { { "DECAY", 0.01f, 1.5f, 0.05f, 0, true, "s" }, { "TONE", 3000, 14000, 8000, 0, true, "Hz" }, { "METAL", 0, 1, 0.5f }, { "LEVEL", 0, 1, 0.6f, 0, false } }, maker<Hats>() });
        v.push_back ({ "FMPERC", "Batteries", "Percussion FM : toms, bois, metal", { "TRIG", "PITCH" }, { "OUT" },
            { { "PITCH", 40, 1200, 180, 0, true, "Hz" }, { "RATIO", 0.5f, 7, 1.4f }, { "INDEX", 0, 2, 0.5f }, { "DECAY", 0.02f, 1, 0.15f, 0, true, "s" },
              { "SWEEP", 0, 1, 0.3f }, { "NOISE", 0, 1, 0.1f }, { "LEVEL", 0, 1, 0.7f, 0, false } }, maker<FmPerc>() });

        v.push_back ({ "VCF", "Filtres", "Filtre resonant LP / BP / HP, 5 caracteres (filtres de MS1)", { "IN", "CV", "CV2" }, { "OUT" },
            { { "CUTOFF", 40, 16000, 1200, 0, true, "Hz" }, { "RES", 0, 1, 0.3f }, { "MODE", 0, 2, 0, 3, false, "", { "LP", "BP", "HP" } }, { "CVAMT", 0, 6, 2 }, { "DRIVE", 0, 1, 0 },
              { "TYPE", 0, 4, 1, 5, true, "", { "Propre", "Echelle", "Diode", "Sale", "Cascade" } } }, maker<Vcf>() });
        v.push_back ({ "LPG", "Filtres", "Porte passe-bas facon vactrol", { "IN", "CV" }, { "OUT" },
            { { "DECAY", 0.03f, 2, 0.25f, 0, true, "s" }, { "COLOR", 0, 1, 0.6f } }, maker<Lpg>() });
        v.push_back ({ "FOLD", "Filtres", "Replieur d'onde", { "IN", "CV" }, { "OUT" },
            { { "AMOUNT", 0, 1, 0.3f }, { "SYM", -1, 1, 0 }, { "MIX", 0, 1, 1 } }, maker<Fold>() });

        v.push_back ({ "ADSR", "Modulation", "Enveloppe 4 etapes (ou AD declenchee)", { "GATE" }, { "ENV" },
            { { "ATTACK", 0.001f, 4, 0.005f, 0, true, "s" }, { "DECAY", 0.01f, 4, 0.3f, 0, true, "s" }, { "SUSTAIN", 0, 1, 0.5f }, { "RELEASE", 0.01f, 6, 0.3f, 0, true, "s" },
              { "MODE", 0, 1, 0, 2, false, "", { "ADSR", "AD" } } }, maker<Adsr>() });
        v.push_back ({ "STEPLFO", "Modulation", "LFO a pas : 16 valeurs qui defilent avec le morceau", {}, { "OUT" },
            { { "RATE", 0, 5, 2, 6, true, "", { "1/32", "1/16", "1/8", "1/4", "1/2", "1 mes." } }, { "STEPS", 2, 16, 8, 15, true },
              { "SMOOTH", 0, 1, 0.2f }, { "DEPTH", 0, 1, 1 } }, maker<StepLfo>() });
        v.push_back ({ "MACRO", "Modulation", "Mouvement lent sur 4 a 32 mesures", {}, { "OUT" },
            { { "BARS", 0, 3, 2, 4, true, "", { "4 mes.", "8 mes.", "16 mes.", "32 mes." } },
              { "SHAPE", 0, 4, 0, 5, true, "", { "Montee", "Descente", "Aller-retour", "Vague", "Marche" } }, { "DEPTH", 0, 1, 1 } }, maker<MacroLfo>() });
        v.push_back ({ "FOLLOW", "Modulation", "Suiveur : le niveau d'un autre son module celui-ci", { "IN" }, { "OUT" },
            { { "ATTACK", 0.001f, 0.2f, 0.005f, 0, true, "s" }, { "RELEASE", 0.02f, 1.0f, 0.15f, 0, true, "s" }, { "GAIN", 0.5f, 8, 2 } }, maker<Follow>() });
        v.push_back ({ "LFO", "Modulation", "LFO cale sur le morceau", {}, { "OUT", "UNI" },
            { { "RATE", 0, 8, 4, 9, true, "", { "16 mes.", "8 mes.", "4 mes.", "2 mes.", "1 mes.", "1/2", "1/4", "1/8", "1/16" } },
              { "SHAPE", 0, 5, 0, 6, true, "", { "Sinus", "Triangle", "Scie", "Carre", "Hasard", "Derive" } }, { "DEPTH", 0, 1, 1 } }, maker<Lfo>() });
        v.push_back ({ "VCA", "Modulation", "Volume commande en tension", { "IN", "CV" }, { "OUT" },
            { { "GAIN", 0, 2, 1 }, { "BIAS", 0, 1, 0 } }, maker<Vca>() });

        v.push_back ({ "DIST", "Effets", "Distorsion a 4 courbes", { "IN", "CV" }, { "OUT" },
            { { "DRIVE", 0, 36, 12, 0, true, "dB" }, { "CURVE", 0, 3, 0, 4, true, "", { "Douce", "Dure", "Repli", "Asym" } }, { "TONE", 500, 16000, 7000, 0, true, "Hz" }, { "MIX", 0, 1, 1 } }, maker<Dist>() });
        v.push_back ({ "CRUSH", "Effets", "Reducteur de bits et de frequence", { "IN" }, { "OUT" },
            { { "BITS", 2, 16, 8 }, { "RATE", 1, 32, 4, 32 }, { "MIX", 0, 1, 1 } }, maker<Crush>() });
        v.push_back ({ "DELAY", "Effets", "Delay synchronise, ping-pong", { "IN" }, { "L", "R" },
            { { "TIME", 0, 7, 3, 8, true, "", { "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1/8T", "1/4T" } }, { "FDBK", 0, 0.92f, 0.45f }, { "TONE", 500, 12000, 4000, 0, true, "Hz" },
              { "PINGPONG", 0, 1, 1, 2, true, "", onoff }, { "WOW", 0, 1, 0.1f } }, maker<Delay>() });
        v.push_back ({ "REVERB", "Effets", "Reverbe stereo de MS1 (8 lignes modulees)", { "IN" }, { "L", "R" },
            { { "SIZE", 0, 1, 0.6f }, { "DAMP", 0, 1, 0.5f }, { "WIDTH", 0, 1, 0.8f } }, maker<Reverb>() });
        // 1.2.0 : séquenceurs plus riches, voix sombres, dub
        v.push_back ({ "TURING", "Sequenceurs", "Machine de Turing : registre a decalage qui boucle (VERROU a 1) ou mute un peu a chaque tour", { "TRANS" }, { "PITCH", "GATE", "TRIG", "ACC" },
            { { "DIV", 0, 6, 0, 7, false, "", kDivChoices }, { "LENGTH", 2, 16, 8, 15, true, "", {}, "Longueur" }, { "LOCK", 0, 1, 0.85f, 0, true, "", {}, "Verrou" },
              { "RANGE", 1, 14, 7, 0, true, "", {}, "Etendue" }, { "DENS", 0, 1, 0.7f, 0, true, "", {}, "Densite" }, { "GATELEN", 0.05f, 1, 0.5f }, { "OCT", -3, 2, 0, 6, false } }, maker<Turing>() });
        v.push_back ({ "ARP", "Sequenceurs", "Arpegiateur : joue les notes de l'harmonie (N1 a N4) sur une a trois octaves", { "N1", "N2", "N3", "N4" }, { "PITCH", "GATE", "TRIG" },
            { { "DIV", 0, 6, 0, 7, false, "", kDivChoices }, { "MODE", 0, 5, 0, 6, true, "", { "Haut", "Bas", "Haut-bas", "Hasard", "Converge", "Joue" } },
              { "OCTS", 1, 3, 2, 3, true, "", {}, "Octaves" }, { "GATELEN", 0.05f, 1, 0.45f }, { "DENS", 0, 1, 0.85f, 0, true, "", {}, "Densite" }, { "OCT", -2, 1, 0, 4, false } }, maker<Arp>() });
        v.push_back ({ "FORMANT", "Sources", "Voix sombre : souffle et bourdon dans trois formants de voyelle (U O A E I), en choeur", { "PITCH", "GATE", "VOWEL" }, { "OUT" },
            { { "TUNE", -24, 24, 0, 49 }, { "VOWEL", 0, 4, 1, 0, true, "", {}, "Voyelle" }, { "DARK", 0, 1, 0.5f, 0, true, "", {}, "Sombre" }, { "BREATH", 0, 1, 0.25f, 0, true, "", {}, "Souffle" },
              { "BUZZ", 0, 1, 0.3f, 0, true, "", {}, "Bourdon" }, { "CHOIR", 0, 1, 0.5f, 0, true, "", {}, "Choeur" }, { "ATTACK", 0.005f, 3, 0.4f, 0, true, "s" },
              { "RELEASE", 0.05f, 6, 1.5f, 0, true, "s" }, { "DRIVE", 0, 1, 0.2f }, { "LEVEL", 0, 1, 0.8f } }, maker<Formant>() });
        v.push_back ({ "REESE", "Sources", "Basse reese : trois scies desaccordees qui battent lentement, sous-oscillateur, filtre, saturation", { "PITCH", "GATE" }, { "OUT" },
            { { "TUNE", -24, 24, 0, 49 }, { "DETUNE", 0, 1, 0.5f }, { "MOVE", 0, 1, 0.3f, 0, true, "", {}, "Battement" }, { "SUB", 0, 1, 0.4f },
              { "CUT", 60, 6000, 900, 0, true, "Hz" }, { "RES", 0, 1, 0.3f }, { "DRIVE", 0, 1, 0.4f }, { "RELEASE", 0.02f, 2, 0.2f, 0, true, "s" }, { "LEVEL", 0, 1, 0.8f } }, maker<Reese>() });
        v.push_back ({ "DUBDELAY", "Effets", "Delay dub : bande qui pleure, filtres et saturation dans la boucle, auto-oscillation au-dela de 1", { "L", "R" }, { "L", "R" },
            { { "TIME", 0, 7, 4, 8, true, "", { "1/16", "1/8", "3/16", "1/4", "3/8", "1/2", "1/8T", "1/4T" } }, { "FDBK", 0, 1.15f, 0.65f }, { "TONE", 400, 8000, 2200, 0, true, "Hz" },
              { "LOWCUT", 40, 900, 250, 0, true, "Hz" }, { "WOW", 0, 1, 0.35f }, { "DRIVE", 0, 1, 0.35f }, { "SPREAD", 0, 1, 0.6f }, { "MIX", 0, 1, 0.35f } }, maker<DubDelay>() });
        v.push_back ({ "SPRING", "Effets", "Reverbe a ressort : dispersion (le boing), deux boucles par cote", { "L", "R" }, { "L", "R" },
            { { "DECAY", 0.3f, 6, 2.2f, 0, true, "s" }, { "TONE", 1200, 9000, 4000, 0, true, "Hz" }, { "DRIP", 0, 1, 0.5f, 0, true, "", {}, "Ressort" }, { "MIX", 0, 1, 0.3f } }, maker<Spring>() });

        v.push_back ({ "CHORUS", "Effets", "Chorus stereo de MS1", { "L", "R" }, { "L", "R" },
            { { "RATE", 0.05f, 3, 0.4f, 0, true, "Hz" }, { "DEPTH", 0, 1, 0.5f }, { "DELAY", 4, 25, 12, 0, true, "ms" }, { "FDBK", 0, 0.7f, 0.1f }, { "MIX", 0, 1, 0.5f } }, maker<ChorusM>() });
        v.push_back ({ "PHASER", "Effets", "Phaser 6 etages de MS1", { "L", "R" }, { "L", "R" },
            { { "RATE", 0.02f, 2, 0.2f, 0, true, "Hz" }, { "DEPTH", 0, 1, 0.6f }, { "CENTRE", 200, 4000, 900, 0, true, "Hz" }, { "FDBK", 0, 0.85f, 0.4f }, { "MIX", 0, 1, 0.5f } }, maker<PhaserM>() });
        v.push_back ({ "OUT", "Sortie", "Sortie de la partie : niveau, pano, sidechain", { "IN", "L", "R" }, { "L", "R" },
            { { "LEVEL", -60, 6, 0, 0, false, "dB", {}, "Gain" }, { "PAN", -1, 1, 0, 0, false, "", {}, "Pano" }, { "DUCK", 0, 1, 0, 0, false, "", {}, "Pompe" },
              { "LOWCUT", 20, 500, 20, 0, false, "Hz", {}, "Coupe-bas" },
              { "EQLOW", -12, 12, 0, 0, false, "dB", {}, "Graves" }, { "EQMID", -12, 12, 0, 0, false, "dB", {}, "Mediums" }, { "EQHIGH", -12, 12, 0, 0, false, "dB", {}, "Aigus" },
              { "SENDA", 0, 1, 0, 0, false, "", {}, "Envoi A" }, { "SENDB", 0, 1, 0, 0, false, "", {}, "Envoi B" },
              { "TRIM", -30, 30, 0, 0, false, "dB", {}, "Mise a niveau", true } }, maker<PartOut>() });
        return v;
    }();
    return all;
}

inline const std::vector<ModuleDesc>& catalog() { return catalogMutable(); }

// Les moteurs externes (MS1, RMC7, MODULAR, Surge) s'inscrivent ici au démarrage du plugin.
// Le cœur (et ses tests) fonctionne sans eux : le générateur se rabat alors sur les modules de base.
inline void registerModule (ModuleDesc d)
{
    auto& all = catalogMutable();
    for (auto& e : all) if (e.type == d.type) { e = std::move (d); return; }
    all.push_back (std::move (d));
}

// Banques de sons des moteurs externes : nom + catégorie, dans l'ordre des index du moteur
struct BankEntry { std::string name, category; };
inline std::map<std::string, std::vector<BankEntry>>& banks()
{
    static std::map<std::string, std::vector<BankEntry>> b;
    return b;
}

inline const ModuleDesc* findModule (const std::string& type)
{
    for (auto& d : catalog()) if (d.type == type) return &d;
    return nullptr;
}
} // namespace rr
