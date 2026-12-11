// RANDOMIZER - ANKS Labs
// Adaptateurs : chaque moteur ANKS devient un module du rack, avec des entrées
// (hauteur, gate, déclenchement, audio), des sorties stéréo L/R et des réglages
// que les recettes tirent au hasard et que Variation fait bouger.
#include "Engines.h"

#include "../Core/Modules.h"

// ---- MS1
#include "../../External/ms1/FactoryBank.h"
#include "../../External/ms1/FxRack.h"
#include "../../External/ms1/PluginProcessor.h"
// ---- RMC7
#include "../../External/rmc7/Core/Presets.h"
#include "../../External/rmc7/Core/Project.h"
#include "../../External/rmc7/Engine/DrumEngine.h"
#include "../../External/rmc7/Engine/Mfx.h"
#include "../../External/rmc7/Engine/Scatter.h"
#include "../../External/rmc7/Engine/ToneEngine.h"
// ---- MODULAR (+ Surge)
#include "../../External/modular/src/Engine.h"
#include "../../External/modular/src/FactorySources.h"
#include "../../External/modular/src/SampleIO.h"
#include "sst/basic-blocks/simd/setup.h"
#include "sst/waveshapers.h"

#include <mutex>

namespace rr::engines
{
namespace
{
// ====================================================================== outils
// Tête de lecture transmise aux moteurs qui suivent le tempo (LFO synchronisés…)
struct Head : juce::AudioPlayHead
{
    PositionInfo info;
    void update (const Ctx& c)
    {
        info.setBpm (c.bpm);
        info.setPpqPosition (c.pos16 / 4.0);
        info.setIsPlaying (c.playing);
        info.setTimeInSeconds (c.pos16 / 4.0 * 60.0 / std::max (20.0, c.bpm));
    }
    juce::Optional<PositionInfo> getPosition() const override { return info; }
};

// Transforme hauteur + gate (+ notes d'accord) en notes : on / off / legato
struct NoteTracker
{
    int held[4] { -1, -1, -1, -1 };
    float lastGate = 0.0f;

    template <typename On, typename Off>
    void step (const Module& m, int i, int pitchPort, int gatePort, int firstExtra, int numExtra, int transpose, float vel, On&& on, Off&& off)
    {
        const float g = m.in[gatePort][i];
        auto noteOf = [&] (int port)
        {
            int n = (int) std::lround (m.in[port][i] * 12.0f) + transpose;
            return n < 0 ? 0 : (n > 127 ? 127 : n);
        };
        if (g > 0.5f && lastGate <= 0.5f)
        {
            for (auto& h : held) if (h >= 0) { off (h); h = -1; }
            held[0] = m.connected[pitchPort] ? noteOf (pitchPort) : 60 + transpose;
            on (held[0], vel);
            for (int e = 0; e < numExtra; ++e)
                if (m.connected[firstExtra + e])
                {
                    int n = noteOf (firstExtra + e);
                    if (n != held[0]) { held[e + 1] = n; on (n, vel * 0.85f); }
                }
        }
        else if (g <= 0.5f && lastGate > 0.5f)
        {
            for (auto& h : held) if (h >= 0) { off (h); h = -1; }
        }
        else if (g > 0.5f && m.connected[pitchPort] && held[0] >= 0 && numExtra == 0)
        {
            // slide : la note change sans relâcher la gate
            const int n = noteOf (pitchPort);
            if (n != held[0]) { on (n, vel); off (held[0]); held[0] = n; }
        }
        lastGate = g;
    }
};

std::vector<const char*> namesOf (const juce::StringArray& a)
{
    static std::vector<std::unique_ptr<std::string>> keep; // les catalogues gardent des const char*
    std::vector<const char*> v;
    for (auto& s : a) { keep.push_back (std::make_unique<std::string> (s.toStdString())); v.push_back (keep.back()->c_str()); }
    return v;
}

// ====================================================================== MS1
struct Ms1Module : Module
{
    enum { PRESET, MUTATE, SEED, MACRO1, MACRO2, MACRO3, MACRO4, OCT, LEVEL, UNIMAX,
           FILTRE, RESO, ENVF, TABLE, DISTO, ATTAQUE, DECLIN, RELACHE };
    static constexpr int kNumSound = 8;
    // les vrais réglages de MS1 que l'on décale (valeur du preset + décalage)
    static constexpr const char* kIds[kNumSound] { "cutoff", "resonance", "fltEnvAmount", "position", "distAmt", "attack", "decay", "release" };
    static constexpr float kScale[kNumSound] { 0.35f, 0.45f, 0.5f, 0.5f, 0.8f, 0.3f, 0.3f, 0.3f };
    float base[kNumSound] {};
    float sentSound[kNumSound] { -9, -9, -9, -9, -9, -9, -9, -9 };
    std::unique_ptr<MonSyntheProcessor> proc;
    Head head;
    juce::AudioBuffer<float> buf { 2, kBlock };
    juce::MidiBuffer midi;
    NoteTracker notes;
    float sentMacro[4] { -1, -1, -1, -1 };

    static void applyPreset (MonSyntheProcessor& p, int index)
    {
        const auto& presets = factoryPresets();
        if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;
        for (auto* prm : p.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (! rp->paramID.startsWith ("seq") && rp->paramID != "master" && rp->paramID != "quality")
                    rp->setValueNotifyingHost (rp->getDefaultValue());
        for (const auto& kv : presets[(size_t) index].values)
            if (auto* rp = p.apvts.getParameter (kv.first))
                rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
    }

    // Même mutation que le bouton de MS1, mais avec une graine : le son se retrouve à l'identique
    static void mutate (MonSyntheProcessor& p, float amount, int seed)
    {
        if (amount <= 0.001f) return;
        struct M { const char* id; float lo, hi; };
        static const M list[] = {
            { "position", 0.0f, 1.0f }, { "oscBPos", 0.0f, 1.0f }, { "warpAmtA", 0.0f, 0.8f }, { "warpAmtB", 0.0f, 0.8f },
            { "detune", 0.0f, 0.8f }, { "cutoff", 0.25f, 1.0f }, { "resonance", 0.0f, 0.65f }, { "drive", 0.0f, 0.6f },
            { "fmAmount", 0.0f, 0.6f }, { "ringAmount", 0.0f, 0.6f }, { "subLevel", 0.0f, 0.8f }, { "noiseLevel", 0.0f, 0.5f },
            { "f2Cutoff", 0.15f, 1.0f }, { "f2Res", 0.0f, 0.65f }, { "f2Vowel", 0.0f, 1.0f }, { "lfoDepth", 0.0f, 0.8f },
            { "modAmount", 0.0f, 0.8f }, { "fltEnvAmount", 0.0f, 1.0f }, { "oscBLevel", 0.0f, 0.9f }, { "distAmt", 0.0f, 0.6f } };
        juce::Random rnd (seed);
        auto gauss = [&rnd] { float s = 0.0f; for (int i = 0; i < 6; ++i) s += rnd.nextFloat(); return (s - 3.0f) * 0.8165f; };
        for (const auto& m : list)
        {
            if (rnd.nextFloat() > 0.35f + amount) continue;
            if (auto* rp = p.apvts.getParameter (m.id))
                rp->setValueNotifyingHost (juce::jlimit (m.lo, m.hi, rp->getValue() + gauss() * amount));
        }
        for (const char* id : { "tableA", "tableB" })
            if (rnd.nextFloat() < amount * 0.8f)
                if (auto* rp = p.apvts.getParameter (id))
                    rp->setValueNotifyingHost (rp->convertTo0to1 ((float) rnd.nextInt (WavetableBank::numTables)));
    }

    void prepare (double s) override
    {
        Module::prepare (s);
        proc = std::make_unique<MonSyntheProcessor>();
        applyPreset (*proc, I (PRESET));
        mutate (*proc, P (MUTATE), I (SEED));
        if (auto* rp = proc->apvts.getParameter ("seqOn")) rp->setValueNotifyingHost (0.0f);
        // dans un rack, plusieurs MS1 tournent ensemble : qualité ECO (sans suréchantillonnage) et unison limité
        if (auto* rp = proc->apvts.getParameter ("quality")) rp->setValueNotifyingHost (rp->convertTo0to1 (0.0f));
        if (auto* rp = proc->apvts.getParameter ("unison"))
            if (rp->convertFrom0to1 (rp->getValue()) > P (UNIMAX)) rp->setValueNotifyingHost (rp->convertTo0to1 (P (UNIMAX)));
        for (int k = 0; k < kNumSound; ++k)
            if (auto* rp = proc->apvts.getParameter (kIds[k])) base[k] = rp->getValue();
        proc->setPlayHead (&head);
        proc->setRateAndBufferSizeDetails (s, kBlock);
        proc->prepareToPlay (s, kBlock);
        midi.ensureSize (512);
    }

    void process (const Ctx& c, int n) override
    {
        if (! proc) return;
        head.update (c);
        static const char* ids[4] = { "macro1", "macro2", "macro3", "macro4" };
        for (int k = 0; k < 4; ++k)
            if (std::abs (P (MACRO1 + k) - sentMacro[k]) > 0.002f)
            {
                sentMacro[k] = P (MACRO1 + k);
                if (auto* rp = proc->apvts.getParameter (ids[k])) rp->setValueNotifyingHost (sentMacro[k]);
            }
        for (int k = 0; k < kNumSound; ++k)
            if (std::abs (P (FILTRE + k) - sentSound[k]) > 0.002f)
            {
                sentSound[k] = P (FILTRE + k);
                if (auto* rp = proc->apvts.getParameter (kIds[k])) rp->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, base[k] + sentSound[k] * kScale[k]));
            }
        midi.clear();
        const int tr = 12 * I (OCT);
        for (int i = 0; i < n; ++i)
            notes.step (*this, i, 0, 1, 2, 3, tr, 0.8f,
                        [&] (int note, float v) { midi.addEvent (juce::MidiMessage::noteOn (1, note, v), i); },
                        [&] (int note) { midi.addEvent (juce::MidiMessage::noteOff (1, note), i); });
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
        proc->processBlock (view, midi);
        const float g = dbToGain (P (LEVEL));
        for (int i = 0; i < n; ++i) { out[0][i] = view.getSample (0, i) * g; out[1][i] = view.getSample (1, i) * g; }
    }
};

// ====================================================================== RMC7 : synthé TONE
struct ToneModule : Module
{
    // Ligne TONE de RMC7 : le son choisi + ses réglages communs (ceux de la machine : C1-C4, LFO, unisson...)
    enum { PRESET, CUT, RES, DEC, ENV, OCT, LEVEL, ATK, REL, LFORATE, LFOPITCH, LFOFILT, LFOAMP, UNI, UNIDET, ANALOG, PORTA };
    struct Map { int param, id; bool absolute; };
    static constexpr Map kMap[] = {
        { CUT, mcr7::ToneP::CutoffOfs, false }, { RES, mcr7::ToneP::ResoOfs, false }, { DEC, mcr7::ToneP::DecayOfs, false },
        { ENV, mcr7::ToneP::FenvDepthOfs, false }, { ATK, mcr7::ToneP::AttackOfs, false }, { REL, mcr7::ToneP::ReleaseOfs, false },
        { LFORATE, mcr7::ToneP::LfoRateOfs, false }, { LFOPITCH, mcr7::ToneP::LfoPitchOfs, false }, { LFOFILT, mcr7::ToneP::LfoFilterOfs, false },
        { LFOAMP, mcr7::ToneP::LfoAmpOfs, false }, { UNIDET, mcr7::ToneP::UnisonDetune, false }, { ANALOG, mcr7::ToneP::AnalogFeel, false },
        { PORTA, mcr7::ToneP::PortaTime, false } };
    static constexpr int kN = (int) (sizeof (kMap) / sizeof (kMap[0]));
    std::unique_ptr<mcr7::Track> track;
    mcr7::ToneEngine eng;
    mcr7::MfxUnit mfx;
    NoteTracker notes;
    int base[kN] {};
    float sent[kN] {};
    float sentUni = -9;
    float L[kBlock] {}, R[kBlock] {};

    void prepare (double s) override
    {
        Module::prepare (s);
        track = std::make_unique<mcr7::Track>();
        track->reset();
        mcr7::applyTonePreset (track->tone, I (PRESET));
        for (int k = 0; k < kN; ++k) { base[k] = track->tone.common.get (kMap[k].id); sent[k] = -9.0f; }
        sentUni = -9;
        eng.prepare (s);
        mfx.prepare (s);
    }

    void process (const Ctx& c, int n) override
    {
        if (! track) return;
        for (int k = 0; k < kN; ++k)
        {
            const float v = (int) p.size() > kMap[k].param ? P (kMap[k].param) : 0.0f;
            if (std::abs (v - sent[k]) > 0.002f)
            {
                sent[k] = v;
                const auto& d = mcr7::toneDefs[kMap[k].id];
                track->tone.set (kMap[k].id, juce::jlimit (d.min, d.max, base[k] + (int) std::lround (v * (float) (d.max - d.min) * 0.45f)));
            }
        }
        if ((int) p.size() > UNI && std::abs (P (UNI) - sentUni) > 0.5f)
        {
            sentUni = (float) I (UNI);
            track->tone.set (mcr7::ToneP::UnisonSw, I (UNI) >= 2 ? 1 : 0);
            if (I (UNI) >= 2) track->tone.set (mcr7::ToneP::UnisonSize, I (UNI));
        }
        eng.update (*track, c.bpm);
        std::fill (L, L + n, 0.0f);
        std::fill (R, R + n, 0.0f);
        int done = 0;
        const int tr = 12 * I (OCT);
        for (int i = 0; i < n; ++i)
        {
            bool event = false;
            notes.step (*this, i, 0, 1, 2, 3, tr, 0.8f,
                        [&] (int note, float v) { if (! event) { eng.render (L, R, done, i - done); done = i; event = true; } eng.noteOn (note, (int) (v * 127)); },
                        [&] (int note) { if (! event) { eng.render (L, R, done, i - done); done = i; event = true; } eng.noteOff (note); });
        }
        eng.render (L, R, done, n - done);
        const double spq = sr * 60.0 / std::max (20.0, c.bpm);
        mfx.process (L, R, n, track->tone.mfx, c.bpm, c.pos16 / 4.0, spq);
        const float g = dbToGain (P (LEVEL));
        for (int i = 0; i < n; ++i) { out[0][i] = L[i] * g; out[1][i] = R[i] * g; }
    }
};

// ====================================================================== RMC7 : kits de batterie
struct KitLibrary
{
    struct Pad
    {
        int p[mcr7::DrumP::Count] {};
        int lp[mcr7::kNumLayers][mcr7::LayerP::Count] {};
        mcr7::SampleData* s[mcr7::kNumLayers] {};
    };
    struct Kit { std::string name; std::array<Pad, mcr7::kDrumInsts> pads; int mfxType = 0; int mfx[mcr7::kMfxParams] {}; };
    std::vector<Kit> kits;
    std::unique_ptr<mcr7::Project> project; // garde les échantillons en vie

    static KitLibrary& get()
    {
        static KitLibrary lib;
        return lib;
    }

    KitLibrary()
    {
        project = std::make_unique<mcr7::Project>();
        for (int k = 0; k < mcr7::numKitPresets(); ++k)
        {
            mcr7::applyKitPreset (*project, 0, k);
            const auto& tr = project->tracks[0];
            Kit kit;
            kit.name = mcr7::kitPresetName (k);
            for (int p = 0; p < mcr7::kDrumInsts; ++p)
            {
                auto& pd = kit.pads[(size_t) p];
                const auto& in = tr.insts[(size_t) p];
                for (int i = 0; i < mcr7::DrumP::Count; ++i) pd.p[i] = in.p.get (i);
                for (int l = 0; l < mcr7::kNumLayers; ++l)
                {
                    for (int i = 0; i < mcr7::LayerP::Count; ++i) pd.lp[l][i] = in.layers[(size_t) l].p.get (i);
                    pd.s[l] = in.layers[(size_t) l].sample.load();
                }
            }
            kit.mfxType = tr.kitMfx.type.load();
            for (int i = 0; i < mcr7::kMfxParams; ++i) kit.mfx[i] = tr.kitMfx.get (i);
            kits.push_back (std::move (kit));
        }
    }
};

struct KitModule : Module
{
    enum { KIT, PAD, TUNE, DECAY, CUT, FX, LEVEL };
    std::unique_ptr<mcr7::Track> track;
    mcr7::DrumEngine eng;
    mcr7::MfxUnit mfx;
    EdgeDetect edge;
    int baseCoarse = 0, baseDecay = 0, baseCut = 0;
    float sent[3] { -99, -99, -99 };
    float L[kBlock] {}, R[kBlock] {};

    void prepare (double s) override
    {
        Module::prepare (s);
        auto& lib = KitLibrary::get();
        track = std::make_unique<mcr7::Track>();
        track->reset();
        if (! lib.kits.empty())
        {
            const auto& kit = lib.kits[(size_t) juce::jlimit (0, (int) lib.kits.size() - 1, I (KIT))];
            for (int p = 0; p < mcr7::kDrumInsts; ++p)
            {
                auto& in = track->insts[(size_t) p];
                const auto& pd = kit.pads[(size_t) p];
                for (int i = 0; i < mcr7::DrumP::Count; ++i) in.p.set (mcr7::drumDefs, i, pd.p[i]);
                for (int l = 0; l < mcr7::kNumLayers; ++l)
                {
                    for (int i = 0; i < mcr7::LayerP::Count; ++i) in.layers[(size_t) l].p.set (mcr7::layerDefs, i, pd.lp[l][i]);
                    in.layers[(size_t) l].sample.store (pd.s[l]);
                }
            }
            mcr7::Mfx::setType (track->kitMfx, kit.mfxType);
            for (int i = 0; i < mcr7::kMfxParams; ++i) mcr7::Mfx::setParam (track->kitMfx, i, kit.mfx[i]);
        }
        const auto& in = track->insts[(size_t) juce::jlimit (0, 15, I (PAD))];
        baseCoarse = in.p.get (mcr7::DrumP::Coarse);
        baseDecay = in.p.get (mcr7::DrumP::AenvD);
        baseCut = in.p.get (mcr7::DrumP::Cutoff);
        eng.prepare (s);
        eng.update (*track);
        mfx.prepare (s);
    }

    void process (const Ctx& c, int n) override
    {
        if (! track) return;
        const int pad = juce::jlimit (0, 15, I (PAD));
        auto& inst = track->insts[(size_t) pad];
        if (P (TUNE) != sent[0]) { sent[0] = P (TUNE); inst.p.set (mcr7::drumDefs, mcr7::DrumP::Coarse, baseCoarse + (int) std::lround (sent[0])); }
        if (P (DECAY) != sent[1]) { sent[1] = P (DECAY); inst.p.set (mcr7::drumDefs, mcr7::DrumP::AenvD, (int) std::lround (baseDecay * sent[1])); }
        if (P (CUT) != sent[2]) { sent[2] = P (CUT); inst.p.set (mcr7::drumDefs, mcr7::DrumP::Cutoff, (int) std::lround (baseCut * sent[2])); }
        std::fill (L, L + n, 0.0f);
        std::fill (R, R + n, 0.0f);
        int done = 0;
        for (int i = 0; i < n; ++i)
            if (edge.rise (in[0][i]))
            {
                eng.render (L, R, done, i - done);
                done = i;
                // les couches des kits répondent à la vélocité : on garde les coups doux audibles
                eng.trigger (pad, juce::jlimit (1, 127, 70 + (int) (clampf (in[0][i], 0.0f, 1.0f) * 57.0f)));
            }
        eng.render (L, R, done, n - done);
        if (P (FX) > 0.5f) mfx.process (L, R, n, track->kitMfx, c.bpm, c.pos16 / 4.0, sr * 60.0 / std::max (20.0, c.bpm));
        const float g = dbToGain (P (LEVEL));
        for (int i = 0; i < n; ++i) { out[0][i] = L[i] * g; out[1][i] = R[i] * g; }
    }
};

// ====================================================================== RMC7 : effets MFX
struct MfxModule : Module
{
    enum { TYPE, P1, P2, MIX };
    mcr7::MfxSlot slot;
    mcr7::MfxUnit unit;
    int curType = -1;
    float L[kBlock] {}, R[kBlock] {};

    void prepare (double s) override { Module::prepare (s); unit.prepare (s); }

    void process (const Ctx& c, int n) override
    {
        const int t = juce::jlimit (1, (int) mcr7::Mfx::NumTypes - 1, I (TYPE));
        if (t != curType) { curType = t; mcr7::Mfx::setType (slot, t); }
        const auto& info = mcr7::Mfx::info (t);
        auto setNorm = [&] (int idx, float v)
        {
            if (idx < 0 || idx >= info.numParams) return;
            const auto& d = info.params[idx];
            mcr7::Mfx::setParam (slot, idx, d.min + (int) std::lround (v * (float) (d.max - d.min)));
        };
        setNorm (info.prm, P (P1));
        setNorm (info.depth, P (P2));
        for (int i = 0; i < n; ++i) { L[i] = in[0][i]; R[i] = connected[1] ? in[1][i] : in[0][i]; }
        unit.process (L, R, n, slot, c.bpm, c.pos16 / 4.0, sr * 60.0 / std::max (20.0, c.bpm));
        const float m = P (MIX);
        for (int i = 0; i < n; ++i)
        {
            const float dl = in[0][i], dr = connected[1] ? in[1][i] : in[0][i];
            out[0][i] = lerpf (dl, L[i], m);
            out[1][i] = lerpf (dr, R[i], m);
        }
    }
};

// ====================================================================== RMC7 : SCATTER
struct ScatterModule : Module
{
    enum { TYPE, DEPTH, ON };
    mcr7::Scatter sc;
    void prepare (double s) override { Module::prepare (s); sc.prepare (s); }
    void process (const Ctx& c, int n) override
    {
        for (int i = 0; i < n; ++i) { out[0][i] = in[0][i]; out[1][i] = connected[1] ? in[1][i] : in[0][i]; }
        if (! c.playing) return;
        sc.process (out[0], out[1], n, c.pos16 / 4.0, sr * 60.0 / std::max (20.0, c.bpm), I (TYPE), juce::jlimit (1, 10, I (DEPTH)), P (ON) > 0.5f);
    }
};

// ====================================================================== MS1 : rack d'effets
struct FxrModule : Module
{
    enum { TYPE, A, B, C, D, MIX };
    FxRack fx;
    std::array<FxSlotParams, FxRack::numSlots> params {};
    float L[kBlock] {}, R[kBlock] {};
    void prepare (double s) override
    {
        Module::prepare (s);
        fx.prepare (s, kBlock);
        for (auto& p : params) { p.type = 0; p.on = false; }
    }
    void process (const Ctx& c, int n) override
    {
        auto& p = params[0];
        p.type = juce::jlimit (1, (int) FxRack::NumTypes - 1, I (TYPE));
        p.on = true;
        p.mix = P (MIX);
        p.a = P (A); p.b = P (B); p.c = P (C); p.d = P (D);
        for (int i = 0; i < n; ++i) { L[i] = in[0][i]; R[i] = connected[1] ? in[1][i] : in[0][i]; }
        float* ch[2] = { L, R };
        juce::AudioBuffer<float> view (ch, 2, n);
        fx.process (view, params, c.bpm, c.playing ? c.pos16 / 4.0 : -1.0, 110.0f);
        for (int i = 0; i < n; ++i) { out[0][i] = L[i]; out[1][i] = R[i]; }
    }
};

// ====================================================================== Surge : waveshaper
static const sst::waveshapers::WaveshaperType kShapes[] = {
    sst::waveshapers::WaveshaperType::wst_soft, sst::waveshapers::WaveshaperType::wst_hard, sst::waveshapers::WaveshaperType::wst_asym,
    sst::waveshapers::WaveshaperType::wst_sine, sst::waveshapers::WaveshaperType::wst_digital, sst::waveshapers::WaveshaperType::wst_cheby3,
    sst::waveshapers::WaveshaperType::wst_fwrectify, sst::waveshapers::WaveshaperType::wst_singlefold, sst::waveshapers::WaveshaperType::wst_dualfold,
    sst::waveshapers::WaveshaperType::wst_westfold, sst::waveshapers::WaveshaperType::wst_fuzz, sst::waveshapers::WaveshaperType::wst_fuzzheavy,
    sst::waveshapers::WaveshaperType::wst_fuzzsoftedge, sst::waveshapers::WaveshaperType::wst_sin7xpb, sst::waveshapers::WaveshaperType::wst_zamsat,
    sst::waveshapers::WaveshaperType::wst_ojd, sst::waveshapers::WaveshaperType::wst_softfold, sst::waveshapers::WaveshaperType::wst_add12345 };
static const std::vector<const char*> kShapeNames { "Doux", "Dur", "Asym", "Sinus", "Numerique", "Cheby3", "Redresse", "Repli 1", "Repli 2",
                                                    "Repli West", "Fuzz", "Fuzz lourd", "Fuzz bord", "Sin 7x", "Zamsat", "OJD", "Repli doux", "Harmoniques" };
constexpr int kNumShapes = (int) (sizeof (kShapes) / sizeof (kShapes[0]));

struct ShaperModule : Module
{
    enum { SHAPE, DRIVE, BIAS, TONE, MIX };
    sst::waveshapers::QuadWaveshaperState st {};
    sst::waveshapers::QuadWaveshaperPtr fn = nullptr;
    int cur = -1;
    OnePole lpL, lpR, dcL, dcR;

    void reset (int shape)
    {
        cur = shape;
        std::memset (&st, 0, sizeof (st));
        st.init = SIMD_MM (castsi128_ps) (SIMD_MM (set1_epi32) (-1));
        fn = sst::waveshapers::GetQuadWaveshaper (kShapes[shape]);
    }
    void prepare (double s) override { Module::prepare (s); dcL.set (18.0f, (float) s); dcR.set (18.0f, (float) s); reset (0); }
    void process (const Ctx&, int n) override
    {
        const int shape = juce::jlimit (0, kNumShapes - 1, I (SHAPE));
        if (shape != cur) reset (shape);
        lpL.set (P (TONE), (float) sr); lpR.set (P (TONE), (float) sr);
        const float g = dbToGain (P (DRIVE));
        const float comp = 1.0f / std::sqrt (std::max (1.0f, g * 0.6f));
        const auto drive = SIMD_MM (set1_ps) (1.0f);
        alignas (16) float io[4];
        for (int i = 0; i < n; ++i)
        {
            const float l = in[0][i], r = connected[1] ? in[1][i] : in[0][i];
            float yl = l, yr = r;
            if (fn)
            {
                auto x = SIMD_MM (set_ps) (0.0f, 0.0f, r * g + P (BIAS), l * g + P (BIAS));
                SIMD_MM (store_ps) (io, fn (&st, x, drive));
                yl = io[0]; yr = io[1];
            }
            yl = dcL.hp (lpL.lp (yl)) * comp;
            yr = dcR.hp (lpR.lp (yr)) * comp;
            if (! std::isfinite (yl) || ! std::isfinite (yr)) { yl = yr = 0.0f; reset (shape); }
            out[0][i] = lerpf (l, yl, P (MIX));
            out[1][i] = lerpf (r, yr, P (MIX));
        }
    }
};

// ====================================================================== MODULAR : résonateurs, granulaire, Surge
struct Excitations
{
    std::vector<std::unique_ptr<anks::Sample>> samples;
    static Excitations& get()
    {
        static Excitations e;
        return e;
    }
    Excitations()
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

struct ResoModule : Module
{
    // KIND : 0 Metal, 1 Bois, 2 Grain, 3 Gel, 4 Peigne (Surge Combulator), 5 Choc
    enum { KIND, EXC, DECAY, BRIGHT, TONE, DRIVE, TUNE, SIZE, LEVEL };
    std::unique_ptr<anks::Engine> eng;
    float built[9] {};
    NoteTracker notes;

    void build()
    {
        for (int k = 0; k < 9; ++k) built[k] = p[(size_t) k];
        auto& ex = Excitations::get();
        const int exc = juce::jlimit (0, (int) ex.samples.size() - 1, I (EXC));
        anks::Parameters q;
        const int kind = juce::jlimit (0, 5, I (KIND));
        q.polyphony = (kind == 2 || kind == 3) ? 4 : 3; // chaque voix réserve ~20 Mo dans MODULAR : on n'en prépare que le nécessaire
        q.useSample = ex.samples.size() > 0 && ex.samples[(size_t) exc] != nullptr;
        q.root = anks::factory::root (exc);
        q.loop = kind == 2 || kind == 3;
        q.attack = kind >= 2 && kind <= 3 ? 0.08 : 0.001;
        q.release = kind == 2 || kind == 3 ? 0.9 : juce::jlimit (0.05, 3.0, (double) P (DECAY) * 0.6);
        q.outputDb = (kind == 2 || kind == 3) ? 6.0 : -10.0; // percussif : bien plus fort que les autres moteurs ; granulaire : plus faible
        q.cutoff = P (TONE);
        q.filterOn = true;
        q.driveOn = P (DRIVE) > 0.05f;
        q.driveDb = P (DRIVE) * 30.0;
        q.body[0].decay = P (DECAY);
        q.body[0].brightness = P (BRIGHT);
        q.body[1].decay = P (DECAY) * 1.6;
        q.body[1].brightness = P (BRIGHT) * 0.8;
        q.body[1].detune = kind == 1 ? 1200.0 : 7.0;
        q.body[0].odd = kind == 5;
        q.bodyMix = kind == 1 ? 0.6 : 0.8;
        q.bodiesOn = kind == 0 || kind == 1;
        q.rack.enabled = kind >= 2;
        q.rack.order = 0;
        for (auto& m : q.rack.modules) { m.type = (int) anks::ModuleType::Empty; m.on = false; }
        auto slot = [&] (int i, anks::ModuleType t) -> anks::RackParameters& { auto& m = q.rack.modules[(size_t) i]; m.type = (int) t; m.on = true; return m; };
        if (kind == 2)
        {
            auto& g = slot (0, anks::ModuleType::Granular);
            g.grainMode = 2; g.grainSize = 0.02 + P (SIZE) * 0.2; g.density = 8.0 + P (SIZE) * 30.0; g.scatter = 0.4; g.position = 0.3; g.mix = 1.0; g.grainWidth = 0.8;
            auto& d = slot (1, anks::ModuleType::Delay); d.time = 0.3; d.feedback = 0.45; d.mix = 0.3;
            auto& f = slot (2, anks::ModuleType::Filter); f.cutoff = P (TONE); f.q = 0.9; f.mix = 1.0;
        }
        else if (kind == 3)
        {
            auto& g = slot (0, anks::ModuleType::Granular);
            g.grainMode = 2; g.grainReverse = true; g.grainSize = 0.12 + P (SIZE) * 0.12; g.density = 28; g.scatter = 0.7; g.position = 0.5; g.mix = 1.0; g.grainWidth = 1.0;
            auto& ch = slot (1, anks::ModuleType::Chorus); ch.rate = 0.2; ch.depth = 0.5; ch.mix = 0.5;
            auto& f = slot (2, anks::ModuleType::Filter); f.cutoff = P (TONE); f.q = 0.7; f.mix = 1.0;
        }
        else if (kind == 4)
        {
            auto& r = slot (0, anks::ModuleType::Resonator); r.body[0].decay = P (DECAY); r.body[0].brightness = P (BRIGHT); r.body[1].on = false; r.mix = 0.6;
            auto& cb = slot (1, anks::ModuleType::SurgeCombulator); cb.sgFeedback = 0.3 + P (BRIGHT) * 0.6; cb.sgNoise = 0.1; cb.sgFrequency = 110.0 * std::pow (2.0, P (TUNE) / 12.0); cb.mix = 0.8;
            auto& w = slot (2, anks::ModuleType::SurgeWaveshaper); w.sgShape = (int) (P (SIZE) * 7.99f); w.sgDrive = P (DRIVE) * 24.0; w.mix = 0.7;
            auto& f = slot (3, anks::ModuleType::Filter); f.cutoff = P (TONE); f.mix = 1.0;
        }
        else if (kind == 5)
        {
            auto& r = slot (0, anks::ModuleType::Resonator); r.body[0].decay = P (DECAY); r.body[0].brightness = P (BRIGHT); r.body[0].odd = true; r.body[1].decay = P (DECAY) * 0.5; r.mix = 0.7;
            auto& w = slot (1, anks::ModuleType::SurgeWaveshaper); w.sgShape = (int) (P (SIZE) * 7.99f); w.sgDrive = 6.0 + P (DRIVE) * 24.0; w.mix = 1.0;
            auto& b = slot (2, anks::ModuleType::BitCrusher); b.fxBits = 6 + (1.0 - P (DRIVE)) * 8.0; b.fxHold = 2; b.mix = 0.5;
            auto& f = slot (3, anks::ModuleType::Filter); f.cutoff = P (TONE); f.mix = 1.0;
        }
        eng->parameters = q;
        eng->sample = q.useSample ? ex.samples[(size_t) exc].get() : nullptr;
    }

    void prepare (double s) override
    {
        Module::prepare (s);
        eng = std::make_unique<anks::Engine>();
        build();
        eng->prepare (s);
    }

    void process (const Ctx& c, int n) override
    {
        if (! eng) return;
        bool changed = false;
        for (int k = 0; k < 9; ++k) changed |= built[k] != p[(size_t) k];
        if (changed) build();
        eng->parameters.rack.bpm = c.bpm;
        eng->parameters.rack.ppq = c.pos16 / 4.0;
        eng->parameters.rack.clockRunning = c.playing;
        eng->beginBlock();
        const int tr = I (TUNE);
        const float g = dbToGain (P (LEVEL));
        for (int i = 0; i < n; ++i)
        {
            notes.step (*this, i, 0, 1, 2, 0, tr, 0.85f,
                        [&] (int note, float v) { eng->noteOn (note, 1, v); },
                        [&] (int note) { eng->noteOff (note, 1); });
            const auto y = eng->nextStereo();
            out[0][i] = (float) y.left * g;
            out[1][i] = (float) y.right * g;
        }
    }
};
} // namespace

// ====================================================================== inscription
void registerAll()
{
    registerSurge();
    registerModular();
    registerPlaits();
    static std::once_flag once;
    std::call_once (once, []
    {
        const std::vector<const char*> onoff { "Non", "Oui" };

        // ---- MS1 : banque d'usine
        {
            std::vector<BankEntry> bank;
            for (auto& p : factoryPresets()) bank.push_back ({ p.name, p.category });
            banks()["MS1"] = bank;
            std::vector<const char*> names;
            for (auto& b : banks()["MS1"]) names.push_back (b.name.c_str());
            const float last = (float) std::max (1, (int) bank.size() - 1);
            registerModule ({ "MS1", "Sources", "Synthe MS1 complet (tables d'onde, filtres, effets) : un son de sa banque, varie", { "PITCH", "GATE", "P2", "P3", "P4" }, { "L", "R" },
                { { "PRESET", 0, last, 0, (int) bank.size(), false, "", names, "Preset", false, true },
                  { "MUTATE", 0, 1, 0, 0, false, "", {}, "Mutation", false, true }, { "SEED", 0, 9999, 1, 10000, false, "", {}, "Graine", false, true },
                  { "MACRO1", 0, 1, 0, 0, true, "", {}, nullptr, true }, { "MACRO2", 0, 1, 0, 0, true, "", {}, nullptr, true },
                  { "MACRO3", 0, 1, 0, 0, true, "", {}, nullptr, true }, { "MACRO4", 0, 1, 0, 0, true, "", {}, nullptr, true },
                  { "OCT", -3, 2, 0, 6, false, "", {}, "Octave" }, { "LEVEL", -24, 12, 0, 0, false, "dB", {}, "Volume" },
                  { "UNIMAX", 1, 7, 4, 7, false, "", {}, "Voix max", false, true },
                  { "FILTRE", -1, 1, 0, 0, true, "", {}, "Filtre" }, { "RESO", -1, 1, 0, 0, true, "", {}, "Resonance" },
                  { "ENVF", -1, 1, 0, 0, true, "", {}, "Env. filtre" }, { "TABLE", -1, 1, 0, 0, true, "", {}, "Table d'onde" },
                  { "DISTO", 0, 1, 0, 0, true, "", {}, "Distorsion" }, { "ATTAQUE", -1, 1, 0, 0, true, "", {}, "Attaque" },
                  { "DECLIN", -1, 1, 0, 0, true, "", {}, "Declin" }, { "RELACHE", -1, 1, 0, 0, true, "", {}, "Relache" } },
                [] { return std::make_unique<Ms1Module>(); } });
        }

        // ---- RMC7 : sons ANKS
        {
            std::vector<BankEntry> bank;
            for (int i = 0; i < mcr7::numTonePresets(); ++i) bank.push_back ({ mcr7::tonePresetName (i), mcr7::tonePresetCategory (i) });
            banks()["TONE"] = bank;
            std::vector<const char*> names;
            for (auto& b : banks()["TONE"]) names.push_back (b.name.c_str());
            registerModule ({ "TONE", "Sources", "Ligne TONE de RMC7 (4 partials facon ZEN-Core) : un son de la banque, avec ses reglages", { "PITCH", "GATE", "P2", "P3", "P4" }, { "L", "R" },
                { { "PRESET", 0, (float) std::max (1, (int) bank.size() - 1), 0, (int) bank.size(), false, "", names, "Preset", false, true },
                  { "CUT", -1, 1, 0, 0, true, "", {}, "Filtre" }, { "RES", -1, 1, 0, 0, true, "", {}, "Resonance" },
                  { "DEC", -1, 1, 0, 0, true, "", {}, "Declin" }, { "ENV", -1, 1, 0, 0, true, "", {}, "Env. filtre" },
                  { "OCT", -3, 2, 0, 6, false, "", {}, "Octave" }, { "LEVEL", -24, 12, 0, 0, false, "dB", {}, "Volume" },
                  { "ATK", -1, 1, 0, 0, true, "", {}, "Attaque" }, { "REL", -1, 1, 0, 0, true, "", {}, "Relache" },
                  { "LFORATE", -1, 1, 0, 0, true, "", {}, "Vitesse LFO" }, { "LFOPITCH", -1, 1, 0, 0, true, "", {}, "LFO hauteur" },
                  { "LFOFILT", -1, 1, 0, 0, true, "", {}, "LFO filtre" }, { "LFOAMP", -1, 1, 0, 0, true, "", {}, "LFO volume" },
                  { "UNI", 0, 8, 0, 9, false, "", {}, "Unisson" }, { "UNIDET", -1, 1, 0, 0, true, "", {}, "Desaccord" },
                  { "ANALOG", -1, 1, 0, 0, true, "", {}, "Analogique" }, { "PORTA", -1, 1, 0, 0, true, "", {}, "Portamento" } },
                [] { return std::make_unique<ToneModule>(); } });
        }

        // ---- RMC7 : kits
        {
            std::vector<BankEntry> bank;
            for (int i = 0; i < mcr7::numKitPresets(); ++i) bank.push_back ({ mcr7::kitPresetName (i), "KIT" });
            banks()["KIT"] = bank;
            std::vector<const char*> names;
            for (auto& b : banks()["KIT"]) names.push_back (b.name.c_str());
            static const std::vector<const char*> pads { "Kick", "Snare", "Clap", "Hat ferme", "Hat ouvert", "Tom grave", "Tom aigu", "Rim",
                                                         "Cloche", "Zap", "Bruit", "Blip", "Crash", "Shaker", "Conga", "Sub 808" };
            registerModule ({ "KIT", "Batteries", "Kits de batterie de RMC7 (3 couches par instrument)", { "TRIG" }, { "L", "R" },
                { { "KIT", 0, (float) std::max (1, (int) bank.size() - 1), 0, (int) bank.size(), false, "", names, "Kit", false, true },
                  { "PAD", 0, 15, 0, 16, false, "", pads, "Instrument", false, true }, { "TUNE", -12, 12, 0, 25 }, { "DECAY", 0.2f, 1.5f, 1 }, { "CUT", 0.2f, 1, 1 },
                  { "FX", 0, 1, 1, 2, false, "", onoff }, { "LEVEL", -24, 12, 0, 0, false, "dB" } },
                [] { return std::make_unique<KitModule>(); } });
        }

        // ---- RMC7 : effets
        {
            std::vector<const char*> names;
            for (int i = 0; i < mcr7::Mfx::NumTypes; ++i) names.push_back (mcr7::Mfx::typeNames()[i]);
            registerModule ({ "MFX", "Effets", "Effets de RMC7 (filtres, distos, lo-fi, delays, slicer...)", { "L", "R" }, { "L", "R" },
                { { "TYPE", 0, (float) (mcr7::Mfx::NumTypes - 1), 5, mcr7::Mfx::NumTypes, true, "", names },
                  { "P1", 0, 1, 0.5f }, { "P2", 0, 1, 0.5f }, { "MIX", 0, 1, 1 } },
                [] { return std::make_unique<MfxModule>(); } });
            static const std::vector<const char*> sc { "Stutter", "Repeat", "Reverse", "Gate", "Tape stop", "Half speed", "Roll", "Break", "Glitch", "Chaos" };
            registerModule ({ "SCATTER", "Effets", "Effets rythmiques de RMC7 (stutter, roll, tape stop...)", { "L", "R" }, { "L", "R" },
                { { "TYPE", 0, 9, 0, 10, true, "", sc }, { "DEPTH", 1, 10, 4, 10 }, { "ON", 0, 1, 0, 2, true, "", onoff } },
                [] { return std::make_unique<ScatterModule>(); } });
        }

        // ---- MS1 : rack d'effets
        {
            auto tn = FxRack::typeNames();
            registerModule ({ "FXR", "Effets", "Rack d'effets de MS1 (ring, formant, tape, shimmer, glue...)", { "L", "R" }, { "L", "R" },
                { { "TYPE", 1, (float) (FxRack::NumTypes - 1), 1, FxRack::NumTypes - 1, true, "", [&] { auto v = namesOf (tn); v.erase (v.begin()); return v; }() },
                  { "A", 0, 1, 0.5f }, { "B", 0, 1, 0.5f }, { "C", 0, 1, 0.5f }, { "D", 0, 1, 0.5f }, { "MIX", 0, 1, 0.5f } },
                [] { return std::make_unique<FxrModule>(); } });
        }

        // ---- Surge : waveshapers
        registerModule ({ "SHAPER", "Effets", "Waveshapers de Surge XT (saturations, fuzz, replis, redresseurs)", { "L", "R" }, { "L", "R" },
            { { "SHAPE", 0, (float) (kNumShapes - 1), 0, kNumShapes, true, "", kShapeNames }, { "DRIVE", 0, 36, 12, 0, true, "dB" },
              { "BIAS", -0.5f, 0.5f, 0 }, { "TONE", 800, 18000, 9000, 0, true, "Hz" }, { "MIX", 0, 1, 1 } },
            [] { return std::make_unique<ShaperModule>(); } });

        // ---- MODULAR
        {
            std::vector<BankEntry> bank;
            for (int i = 0; i < anks::factory::count(); ++i) bank.push_back ({ juce::String (anks::factory::name (i)).upToLastOccurrenceOf (".", false, false).toStdString(), anks::factory::category (i) });
            banks()["RESO"] = bank;
            std::vector<const char*> names;
            for (auto& b : banks()["RESO"]) names.push_back (b.name.c_str());
            static const std::vector<const char*> kinds { "Metal", "Bois", "Grain", "Gel", "Peigne", "Choc" };
            registerModule ({ "RESO", "Sources", "Moteur de MODULAR : excitation + resonateurs, granulaire, Surge", { "PITCH", "GATE" }, { "L", "R" },
                { { "KIND", 0, 5, 0, 6, false, "", kinds }, { "EXC", 0, (float) std::max (1, (int) bank.size() - 1), 0, (int) bank.size(), false, "", names },
                  { "DECAY", 0.05f, 6, 1, 0, true, "s" }, { "BRIGHT", 0.05f, 1, 0.7f }, { "TONE", 100, 18000, 6000, 0, true, "Hz" },
                  { "DRIVE", 0, 1, 0.2f }, { "TUNE", -24, 24, 0, 49 }, { "SIZE", 0, 1, 0.5f }, { "LEVEL", -24, 12, 0, 0, false, "dB" } },
                [] { return std::make_unique<ResoModule>(); } });
        }
    });
}
} // namespace rr::engines
