// RANDOMIZER - ANKS Labs
// MODULAR éclaté : chaque module de MODULAR devient un module RANDOMIZER câblable
// (un seul emplacement de rack, environ 1 Mo, au lieu du moteur complet à voix).
//   EXCITER    : les 36 sons d'attaque de MODULAR, joués sur un déclenchement
//   RESONATOR  : deux corps résonants accordés sur la note
//   GRANULAR   : nuage de grains (GranularV2)
//   FREEZE     : gel spectral
//   SEMI       : voix semi-modulaire (filtre + enveloppe + LFO) sur le son entrant
//   WTABLE     : table d'onde de MODULAR
//   COMBULATOR : Combulator de Surge (3 peignes accordés)
// + FRAGMENT : le moteur de FRAGMENT ENGINE (stutter calé sur le tempo, motif de hauteur)
#include "Engines.h"

#include "../Core/Modules.h"

#include "../../External/modular/src/Engine.h"
#include "../../External/modular/src/FactorySources.h"
#include "../../External/modular/src/SampleIO.h"
#include "../../External/fragment/FragmentEngine.h"

#include <mutex>

namespace rr::engines
{
namespace
{
// ====================================================================== EXCITER
struct ExcBank
{
    std::vector<std::unique_ptr<anks::Sample>> samples;
    static ExcBank& get() { static ExcBank b; return b; }
    ExcBank()
    {
        for (int i = 0; i < anks::factory::count(); ++i)
        {
            int size = 0;
            const void* data = anks::factory::bytes (i, size);
            std::unique_ptr<anks::Sample> s;
            if (data && size > 0) anks::decodeSample (juce::MemoryBlock (data, (size_t) size), s);
            samples.push_back (std::move (s));
        }
    }
};

struct ExciterModule : Module
{
    enum { EXC, TUNE, START, DECAY, TONE, LEVEL };
    const anks::Sample* smp = nullptr;
    int built = -1;
    double pos = 1e30, inc = 1;
    float env = 0, vel = 1, lp = 0;
    EdgeDetect edge;

    void pick()
    {
        auto& b = ExcBank::get();
        built = std::max (0, std::min ((int) b.samples.size() - 1, I (EXC)));
        smp = b.samples.empty() ? nullptr : b.samples[(size_t) built].get();
    }
    void prepare (double s) override { Module::prepare (s); pick(); }

    void process (const Ctx&, int n) override
    {
        if (I (EXC) != built) pick();
        const float dec = std::exp (-1.0f / (P (DECAY) * (float) sr));
        const float a = 1.0f - std::exp (-6.2831853f * P (TONE) / (float) sr);
        const size_t len = smp ? smp->mono.size() : 0;
        for (int i = 0; i < n; ++i)
        {
            if (edge.rise (in[0][i]) && len > 0)
            {
                const float note = connected[1] ? in[1][i] * 12.0f : (float) anks::factory::root (built);
                const double semis = note + P (TUNE) - anks::factory::root (built);
                inc = smp->rate / sr * std::exp2 (semis / 12.0);
                pos = P (START) * (double) len * 0.5;
                env = 1.0f;
                vel = clampf (in[0][i], 0.2f, 1.0f);
            }
            float y = 0.0f;
            if (pos < (double) len - 1)
            {
                const size_t k = (size_t) pos;
                const float fr = (float) (pos - (double) k);
                y = smp->mono[k] + fr * (smp->mono[k + 1] - smp->mono[k]);
                pos += inc;
                env *= dec;
            }
            lp += a * (y * env - lp);
            out[0][i] = lp * vel * dbToGain (P (LEVEL)) * 2.0f;
        }
    }
};

// ====================================================================== un emplacement de rack MODULAR
struct RackWrap : Module
{
    anks::ModuleType kind = anks::ModuleType::Empty;
    std::unique_ptr<anks::StereoRackModule> rm;
    std::vector<float> last;
    double lastHz = -1;
    bool first = true, gateHeld = false;
    int pitchPort = -1, gatePort = -1;

    virtual void fill (anks::RackParameters& q) = 0;

    void prepare (double s) override
    {
        Module::prepare (s);
        rm = std::make_unique<anks::StereoRackModule>();
        rm->prepare (s);
        pitchPort = desc ? desc->in ("PITCH") : -1;
        gatePort = desc ? desc->in ("GATE") : -1;
        first = true;
        last.clear();
    }

    void process (const Ctx& c, int n) override
    {
        if (! rm) return;
        const double hz = pitchPort >= 0 && connected[pitchPort] ? pitchToHz (in[pitchPort][0]) : 110.0;
        bool changed = first || last.size() != p.size() || std::abs (hz - lastHz) > 0.01;
        if (! changed) for (size_t k = 0; k < p.size(); ++k) if (std::abs (P ((int) k) - last[k]) > 1e-5f) { changed = true; break; }
        if (changed)
        {
            last.resize (p.size());
            for (size_t k = 0; k < p.size(); ++k) last[k] = P ((int) k);
            lastHz = hz;
            anks::RackParameters q;
            q.type = (int) kind;
            q.on = true;
            fill (q);
            rm->configure (q, hz, c.bpm, c.pos16 / 4.0, first, c.playing);
            first = false;
        }
        rm->setSourceEnvelope (1.0);
        for (int i = 0; i < n; ++i)
        {
            if (gatePort >= 0)
            {
                const bool g = in[gatePort][i] > 0.5f;
                if (g != gateHeld) { gateHeld = g; rm->setGate (g); }
            }
            anks::Stereo x { in[0][i], connected[1] ? in[1][i] : in[0][i] };
            auto y = rm->next (x);
            float l = (float) y.left, r = (float) y.right;
            if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; rm->reset(); first = true; }
            out[0][i] = l;
            out[1][i] = r;
        }
    }
};

struct ResonatorModule : RackWrap
{
    enum { DECAY, BRIGHT, POS, DECAY2, DETUNE2, BODY2, ODD, BALANCE, TUNE, MIX };
    ResonatorModule() { kind = anks::ModuleType::Resonator; }
    void fill (anks::RackParameters& q) override
    {
        q.body[0].decay = P (DECAY); q.body[0].brightness = P (BRIGHT); q.body[0].position = P (POS);
        q.body[0].detune = P (TUNE) * 100.0; q.body[0].odd = I (ODD) == 1;
        q.body[1].decay = P (DECAY2); q.body[1].brightness = P (BRIGHT) * 0.85; q.body[1].position = P (POS) * 1.3;
        q.body[1].detune = P (TUNE) * 100.0 + P (DETUNE2); q.body[1].on = I (BODY2) == 1; q.body[1].odd = I (ODD) == 1;
        q.balance = P (BALANCE);
        q.mix = P (MIX);
    }
};

struct GranularModule : RackWrap
{
    enum { SIZE, DENSITY, POSITION, SCATTER, PITCH, WIDTH, REVERSE, MIX };
    GranularModule() { kind = anks::ModuleType::Granular; }
    void fill (anks::RackParameters& q) override
    {
        q.grainMode = 2;
        q.grainSize = P (SIZE); q.density = P (DENSITY); q.position = P (POSITION); q.scatter = P (SCATTER);
        q.pitch = P (PITCH); q.grainWidth = P (WIDTH); q.grainReverse = I (REVERSE) == 1;
        q.mix = P (MIX);
    }
};

struct FreezeModule : RackWrap
{
    enum { HOLD, ATTACK, RELEASE, HIGHPASS, COLOR, MIX };
    FreezeModule() { kind = anks::ModuleType::SpectralFreeze; }
    void fill (anks::RackParameters& q) override
    {
        q.freezeHold = P (HOLD) > 0.5f || gateHeld;
        q.freezeAttack = P (ATTACK); q.freezeRelease = P (RELEASE); q.freezeHighpass = P (HIGHPASS);
        q.color = P (COLOR); q.mix = P (MIX);
    }
    void process (const Ctx& c, int n) override
    {
        // le gel suit aussi la gate : on force une reconfiguration quand elle change
        if (gatePort >= 0 && connected[gatePort])
        {
            const bool g = in[gatePort][0] > 0.5f;
            if (g != gateHeld) { gateHeld = g; last.clear(); }
        }
        RackWrap::process (c, n);
    }
};

struct SemiModule : RackWrap
{
    enum { CUTOFF, RES, DRIVE, ATTACK, DECAY, SUSTAIN, RELEASE, LFO, LFOAMT, ENVAMT, HIGHPASS, DRONE };
    SemiModule() { kind = anks::ModuleType::SemiModular; }
    void fill (anks::RackParameters& q) override
    {
        q.smCutoff = P (CUTOFF); q.smResonance = P (RES); q.smDrive = P (DRIVE);
        q.smAttack = P (ATTACK); q.smDecay = P (DECAY); q.smSustain = P (SUSTAIN); q.smRelease = P (RELEASE);
        q.smLfoRate = P (LFO); q.smHighpass = I (HIGHPASS) == 1; q.smDrone = I (DRONE) == 1;
        q.smSource = { { 2, 1 } }; q.smDestination = { { 0, 0 } };
        q.smAmount = { { (double) P (ENVAMT), (double) P (LFOAMT) } };
        q.mix = 1.0;
    }
};

struct WtableModule : RackWrap
{
    enum { TUNE, POSITION, RATE, DEPTH, COLOR, LEVEL };
    WtableModule() { kind = anks::ModuleType::Wavetable; }
    void fill (anks::RackParameters& q) override
    {
        q.genTune = P (TUNE); q.wtPosition = P (POSITION); q.wtRate = P (RATE); q.wtDepth = P (DEPTH); q.wtColor = P (COLOR);
        q.level = P (LEVEL); q.mix = 1.0; q.inputConnected = false;
    }
};

struct CombulatorModule : RackWrap
{
    enum { FREQ, OFFSET2, OFFSET3, FEEDBACK, NOISE, SPREAD, MIX };
    CombulatorModule() { kind = anks::ModuleType::SurgeCombulator; }
    void fill (anks::RackParameters& q) override
    {
        q.sgFrequency = P (FREQ); q.sgOffset2 = P (OFFSET2); q.sgOffset3 = P (OFFSET3);
        q.sgFeedback = P (FEEDBACK); q.sgNoise = P (NOISE); q.sgSpread = P (SPREAD); q.mix = P (MIX);
    }
};

// ====================================================================== FRAGMENT
struct FragmentModule : Module
{
    enum { STUTTER, REFRESH, REPEAT, PMODE, STEP, P1, P2, P3, P4, MIX };
    anks_fragment::Engine eng;
    void prepare (double s) override { Module::prepare (s); eng.prepare (s); }
    void process (const Ctx& c, int n) override
    {
        static const double div[] = { 4., 2., 1., .5, .25, .125, .0625 };
        const double stutter = div[std::max (0, std::min (6, I (STUTTER)))];
        const double refresh = div[std::max (0, std::min (6, I (REFRESH)))];
        anks_fragment::Pitch pitch;
        pitch.mode = (anks_fragment::PitchSequence) std::max (0, std::min (2, I (PMODE)));
        pitch.step = I (STEP);
        pitch.pattern = { I (P1), I (P2), I (P3), I (P4) };
        const int rep = desc->in ("REPEAT");
        for (int i = 0; i < n; ++i)
        {
            const bool repeat = (rep >= 0 && connected[rep]) ? in[rep][i] > 0.5f : P (REPEAT) > 0.5f;
            const double beat = (c.pos16 + i * c.inc16) / 4.0;
            anks_fragment::Stereo x { in[0][i], connected[1] ? in[1][i] : in[0][i] };
            auto y = eng.process (x, beat, c.bpm, c.playing, stutter, refresh, 1.0, 1.0, P (MIX), true, false, repeat, pitch);
            out[0][i] = y[0];
            out[1][i] = y[1];
        }
    }
};
} // namespace

void registerModular()
{
    static std::once_flag once;
    std::call_once (once, []
    {
        const std::vector<const char*> onoff { "Non", "Oui" };
        // ---- EXCITER : les sons d'attaque de MODULAR
        {
            std::vector<BankEntry> bank;
            for (int i = 0; i < anks::factory::count(); ++i)
                bank.push_back ({ juce::String (anks::factory::name (i)).upToLastOccurrenceOf (".", false, false).replaceCharacter ('_', ' ').toStdString(), anks::factory::category (i) });
            banks()["EXCITER"] = bank;
            static std::vector<const char*> names;
            for (auto& b : banks()["EXCITER"]) names.push_back (b.name.c_str());
            registerModule ({ "EXCITER", "Sources", "Excitation de MODULAR : un son d'attaque (bois, metal, texture...) joue a chaque coup", { "TRIG", "PITCH" }, { "OUT" },
                { { "EXC", 0, (float) std::max (1, (int) bank.size() - 1), 0, (int) bank.size(), false, "", names, "Excitation" },
                  { "TUNE", -24, 24, 0, 0, true, "demi-t." }, { "START", 0, 0.9f, 0, 0, true, "", {}, "Depart" },
                  { "DECAY", 0.01f, 3, 0.4f, 0, true, "s" }, { "TONE", 200, 18000, 9000, 0, true, "Hz" }, { "LEVEL", -24, 12, 0, 0, false, "dB" } },
                [] { return std::make_unique<ExciterModule>(); } });
        }
        registerModule ({ "RESONATOR", "Filtres", "Resonateur de MODULAR : deux corps (cordes, tubes) accordes sur la note", { "L", "R", "PITCH" }, { "L", "R" },
            { { "DECAY", 0.05f, 8, 1.2f, 0, true, "s" }, { "BRIGHT", 0.05f, 1, 0.7f, 0, true, "", {}, "Brillance" }, { "POS", 0.02f, 0.48f, 0.2f, 0, true, "", {}, "Position" },
              { "DECAY2", 0.05f, 8, 1.8f, 0, true, "s", {}, "Decay 2" }, { "DETUNE2", -1200, 1200, 7, 0, true, "cents", {}, "Ecart 2" },
              { "BODY2", 0, 1, 1, 2, false, "", onoff, "Corps 2" }, { "ODD", 0, 1, 0, 2, false, "", onoff, "Impair" },
              { "BALANCE", 0, 1, 0.5f }, { "TUNE", -24, 24, 0, 49, true, "demi-t." }, { "MIX", 0, 1, 0.85f } },
            [] { return std::make_unique<ResonatorModule>(); } });
        registerModule ({ "GRANULAR", "Effets", "Granulaire de MODULAR : nuage de grains pris dans le son", { "L", "R" }, { "L", "R" },
            { { "SIZE", 0.01f, 0.5f, 0.08f, 0, true, "s", {}, "Taille" }, { "DENSITY", 2, 80, 20, 0, true, "/s", {}, "Densite" },
              { "POSITION", 0, 1, 0.3f }, { "SCATTER", 0, 1, 0.3f }, { "PITCH", -24, 24, 0, 0, true, "demi-t." },
              { "WIDTH", 0, 1, 0.7f, 0, true, "", {}, "Largeur" }, { "REVERSE", 0, 1, 0, 2, false, "", onoff, "Inverse" }, { "MIX", 0, 1, 0.7f } },
            [] { return std::make_unique<GranularModule>(); } });
        registerModule ({ "FREEZE", "Effets", "Gel spectral de MODULAR : fige le son (bouton ou gate)", { "L", "R", "GATE" }, { "L", "R" },
            { { "HOLD", 0, 1, 0, 2, true, "", onoff, "Gel" }, { "ATTACK", 0, 2, 0.2f, 0, true, "s" }, { "RELEASE", 0, 4, 0.8f, 0, true, "s" },
              { "HIGHPASS", 20, 2000, 80, 0, true, "Hz" }, { "COLOR", 500, 18000, 12000, 0, true, "Hz" }, { "MIX", 0, 1, 0.8f } },
            [] { return std::make_unique<FreezeModule>(); } });
        registerModule ({ "SEMI", "Filtres", "Voix semi-modulaire de MODULAR : filtre + enveloppe + LFO sur le son entrant", { "L", "R", "GATE" }, { "L", "R" },
            { { "CUTOFF", 40, 16000, 1800, 0, true, "Hz" }, { "RES", 0, 1, 0.3f }, { "DRIVE", 0, 1, 0.2f },
              { "ATTACK", 0.001f, 2, 0.01f, 0, true, "s" }, { "DECAY", 0.01f, 4, 0.3f, 0, true, "s" }, { "SUSTAIN", 0, 1, 0.6f },
              { "RELEASE", 0.01f, 6, 0.4f, 0, true, "s" }, { "LFO", 0.05f, 12, 0.5f, 0, true, "Hz" }, { "LFOAMT", -1, 1, 0.1f },
              { "ENVAMT", -1, 1, 0.4f }, { "HIGHPASS", 0, 1, 0, 2, false, "", onoff, "Passe-haut" }, { "DRONE", 0, 1, 0, 2, false, "", onoff, "Bourdon" } },
            [] { return std::make_unique<SemiModule>(); } });
        registerModule ({ "WTABLE", "Sources", "Table d'onde de MODULAR", { "L", "R", "PITCH" }, { "L", "R" },
            { { "TUNE", -24, 24, 0, 0, true, "demi-t." }, { "POSITION", 0, 1, 0.3f }, { "RATE", 0.01f, 8, 0.3f, 0, true, "Hz" },
              { "DEPTH", 0, 1, 0.2f }, { "COLOR", 200, 18000, 9000, 0, true, "Hz" }, { "LEVEL", -24, 6, -6, 0, false, "dB" } },
            [] { return std::make_unique<WtableModule>(); } });
        registerModule ({ "COMBULATOR", "Effets", "Combulator de Surge : trois peignes accordes", { "L", "R" }, { "L", "R" },
            { { "FREQ", 30, 1000, 110, 0, true, "Hz" }, { "OFFSET2", -24, 24, 7, 0, true, "demi-t." }, { "OFFSET3", -24, 24, 12, 0, true, "demi-t." },
              { "FEEDBACK", 0, 0.98f, 0.5f }, { "NOISE", 0, 1, 0 }, { "SPREAD", 0, 1, 0.7f }, { "MIX", 0, 1, 0.6f } },
            [] { return std::make_unique<CombulatorModule>(); } });

        static const std::vector<const char*> divs { "1 mes.", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
        static const std::vector<const char*> modes { "Aucun", "Pas", "Motif" };
        registerModule ({ "FRAGMENT", "Effets", "FRAGMENT ENGINE : capture un fragment cale sur le tempo et le repete (hauteur en pas ou en motif)", { "L", "R", "REPEAT" }, { "L", "R" },
            { { "STUTTER", 0, 6, 4, 7, false, "", divs, "Fragment" }, { "REFRESH", 0, 6, 2, 7, false, "", divs, "Rafraichir" },
              { "REPEAT", 0, 1, 1, 2, true, "", onoff, "Repete" }, { "PMODE", 0, 2, 0, 3, false, "", modes, "Hauteur" },
              { "STEP", -12, 12, 0, 25, true, "demi-t.", {}, "Pas" }, { "P1", -24, 24, 0, 49, true, "demi-t." }, { "P2", -24, 24, 0, 49, true, "demi-t." },
              { "P3", -24, 24, 0, 49, true, "demi-t." }, { "P4", -24, 24, 0, 49, true, "demi-t." }, { "MIX", 0, 1, 1 } },
            [] { return std::make_unique<FragmentModule>(); } });
    });
}
} // namespace rr::engines
