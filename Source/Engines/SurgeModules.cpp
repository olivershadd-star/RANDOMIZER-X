// RANDOMIZER - ANKS Labs
// Modules tirés de Surge XT (bibliothèques sst, GPL-3) :
//   FILTER : les filtres de Surge (sst-filters, API filters++)
//   OSC    : oscillateurs anti-repliement de Surge (EllipticBlep), synchro, unisson, dérive
//   effets : les « voice effects » de Surge (sst-effects), un module par effet,
//            réglages et plages repris de leurs métadonnées
#include "Engines.h"

#include "../Core/Modules.h"

#include "sst/basic-blocks/simd/setup.h"
#include "sst/filters++.h"
#include "sst/basic-blocks/dsp/EllipticBlepOscillators.h"
#include "sst/basic-blocks/dsp/RNG.h"
#include "sst/basic-blocks/tables/SincTableProvider.h"
#include "sst/basic-blocks/tables/SimpleSineProvider.h"
#include "sst/basic-blocks/tables/TwoToTheXProvider.h"
#include "sst/basic-blocks/tables/SixSinesWaveProvider.h"

#include "sst/voice-effects/delay/Microgate.h"
#include "sst/voice-effects/delay/ShortDelay.h"
#include "sst/voice-effects/delay/Widener.h"
#include "sst/voice-effects/distortion/BitCrusher.h"
#include "sst/voice-effects/distortion/Slewer.h"
#include "sst/voice-effects/distortion/TreeMonster.h"
#include "sst/voice-effects/dynamics/AutoWah.h"
#include "sst/voice-effects/dynamics/Compressor.h"
#include "sst/voice-effects/eq/MorphEQ.h"
#include "sst/voice-effects/eq/TiltEQ.h"
#include "sst/voice-effects/generator/3opPhaseMod.h"
#include "sst/voice-effects/generator/FourVoiceResonator.h"
#include "sst/voice-effects/generator/StringResonator.h"
#include "sst/voice-effects/lifted_bus_effects/LiftedDelay.h"
#include "sst/voice-effects/lifted_bus_effects/LiftedReverb1.h"
#include "sst/voice-effects/lifted_bus_effects/LiftedReverb2.h"
#include "sst/voice-effects/modulation/Chorus.h"
#include "sst/voice-effects/modulation/FMFilter.h"
#include "sst/voice-effects/modulation/Flanger.h"
#include "sst/voice-effects/modulation/FreqShiftMod.h"
#include "sst/voice-effects/modulation/NoiseAM.h"
#include "sst/voice-effects/modulation/PhaseMod.h"
#include "sst/voice-effects/modulation/Phaser.h"
#include "sst/voice-effects/modulation/RingMod.h"
#include "sst/voice-effects/modulation/ShepardPhaser.h"
#include "sst/voice-effects/modulation/Tremolo.h"

#include <deque>
#include <mutex>

namespace rr::engines
{
namespace
{
namespace sfpp = sst::filtersplusplus;
namespace vfx = sst::voice_effects;
namespace bbt = sst::basic_blocks::tables;

// les noms des réglages doivent vivre aussi longtemps que le catalogue
const char* keep (const std::string& s)
{
    static std::deque<std::string> pool;
    pool.push_back (s);
    return pool.back().c_str();
}

// ====================================================================== FILTER
struct FilterModel { const char* name; sfpp::FilterModel model; };
const FilterModel kModels[] = {
    { "Classique Surge", sfpp::FilterModel::VemberClassic }, { "Ladder Surge", sfpp::FilterModel::VemberLadder },
    { "OB-Xd 24 dB", sfpp::FilterModel::OBXD_4Pole }, { "OB-Xd 12 dB", sfpp::FilterModel::OBXD_2Pole },
    { "OB-Xd Xpander", sfpp::FilterModel::OBXD_Xpander }, { "K35", sfpp::FilterModel::K35 },
    { "Diode", sfpp::FilterModel::DiodeLadder }, { "Vintage Ladder", sfpp::FilterModel::VintageLadder },
    { "Cutoff Warp", sfpp::FilterModel::CutoffWarp }, { "Resonance Warp", sfpp::FilterModel::ResonanceWarp },
    { "Tri-pole", sfpp::FilterModel::TriPole }, { "SVF Cytomic", sfpp::FilterModel::CytomicSVF },
    { "Cascade SVF", sfpp::FilterModel::CytomicCascade }, { "Comb", sfpp::FilterModel::Comb },
    { "Echant.-bloqueur", sfpp::FilterModel::SampleAndHold } };
constexpr int kNumModels = (int) (sizeof (kModels) / sizeof (kModels[0]));

struct FilterModule : Module
{
    enum { CUTOFF, RES, MODE, CVAMT, DRIVE, MODEL };
    sfpp::Filter f;
    int builtModel = -1, builtMode = -1;
    bool ok = false;
    std::vector<float> delayMem;
    float lp = 0;

    void prepare (double s) override
    {
        Module::prepare (s);
        // mémoire du comb réservée d'avance (pas d'allocation pendant la lecture)
        delayMem.assign (4 * 65536, 0.0f);
        configure();
    }

    void configure()
    {
        builtModel = std::max (0, std::min (kNumModels - 1, I (MODEL)));
        builtMode = std::max (0, std::min (2, I (MODE)));
        const auto model = kModels[builtModel].model;
        const sfpp::Passband want = builtMode == 0 ? sfpp::Passband::LP : (builtMode == 1 ? sfpp::Passband::BP : sfpp::Passband::HP);
        auto cfgs = sfpp::Filter::availableModelConfigurations (model);
        sfpp::ModelConfig chosen;
        bool found = false;
        for (auto& c : cfgs) if (c.pt == want) { chosen = c; found = true; break; }
        if (! found && ! cfgs.empty()) chosen = cfgs[0];
        f = sfpp::Filter();
        f.setSampleRateAndBlockSize (sr, kBlock);
        f.setFilterModel (model);
        f.setModelConfiguration (chosen);
        const auto need = sfpp::Filter::requiredDelayLinesSizes (model, chosen);
        if (need > 0 && need * 4 <= delayMem.size()) f.provideAllDelayLines (delayMem.data());
        f.setMono();
        ok = (need == 0 || need * 4 <= delayMem.size()) && f.prepareInstance();
        f.init();
    }

    void process (const Ctx&, int n) override
    {
        if (I (MODEL) != builtModel || I (MODE) != builtMode) configure();
        if (! ok) { for (int i = 0; i < n; ++i) out[0][i] = in[0][i]; return; }
        const float cv = clampf (in[1][0] * P (CVAMT) + in[2][0], -8.0f, 8.0f);
        const float fc = clampf (P (CUTOFF) * std::exp2 (cv), 20.0f, (float) sr * 0.45f);
        const float note = 12.0f * std::log2 (fc / 440.0f);
        f.makeCoefficients (0, note, clampf (P (RES), 0.0f, 0.99f));
        f.prepareBlock();
        const float drive = 1.0f + P (DRIVE) * 4.0f, makeup = 1.0f / (1.0f + P (DRIVE) * 1.5f);
        for (int i = 0; i < n; ++i)
        {
            float y = f.processMonoSample (in[0][i] * drive) * makeup;
            if (! std::isfinite (y)) { f.reset(); y = 0.0f; }
            out[0][i] = y;
        }
        f.concludeBlock();
    }
};

// ====================================================================== OSC
using SDLag = sst::basic_blocks::dsp::LagSmoothingStrategy;
struct OscModule : Module
{
    // mêmes entrées et premiers réglages que le VCO d'origine (on peut passer de l'un à l'autre)
    enum { TUNE, FINE, WAVE, PW, FMAMT, LEVEL, SYNC, UNISON, DETUNE, DRIFT };
    static constexpr int kMaxUni = 7;
    sst::basic_blocks::dsp::EBSaw<SDLag> saw[kMaxUni];
    sst::basic_blocks::dsp::EBPulse<SDLag> pulse[kMaxUni];
    sst::basic_blocks::dsp::EBTri<SDLag> tri;
    sst::basic_blocks::dsp::EBApproxSin<SDLag> sine;
    msx::Wander wander[kMaxUni];

    void prepare (double s) override
    {
        Module::prepare (s);
        sst::basic_blocks::dsp::prepareEBOscillators (s);
        FastRng r; r.seed ((uint32_t) (size_t) this);
        for (int k = 0; k < kMaxUni; ++k)
        {
            saw[k].setSampleRate (s); pulse[k].setSampleRate (s);
            saw[k].setInitialPhase (r.uni()); pulse[k].setInitialPhase (r.uni());
            wander[k].rng.seed (1234u + (uint32_t) k * 7919u);
        }
        tri.setSampleRate (s);
        sine.setSampleRate (s);
    }

    void process (const Ctx&, int n) override
    {
        const int uni = std::max (1, std::min (kMaxUni, I (UNISON)));
        const float syncRatio = std::exp2 (P (SYNC) / 12.0f);
        const float w = P (WAVE);
        const float lv = P (LEVEL);
        for (int i = 0; i < n; ++i)
        {
            const float v = connected[0] ? in[0][i] : 4.0f;
            const float baseHz = pitchToHz (v + (P (TUNE) + P (FINE)) / 12.0f + in[1][i] * P (FMAMT));
            const float pw = clampf (P (PW) + in[2][i] * 0.4f, 0.05f, 0.95f);
            float mixSaw = 0, mixSqr = 0;
            for (int k = 0; k < uni; ++k)
            {
                const float off = uni > 1 ? -1.0f + 2.0f * (float) k / (float) (uni - 1) : 0.0f;
                const float dr = wander[k].next (P (DRIFT) * 0.12f, sr);
                const float hz = clampf (baseHz * std::exp2 ((off * P (DETUNE) * 0.35f + dr) / 12.0f), 1.0f, (float) sr * 0.45f);
                saw[k].setFrequency (hz); saw[k].setSyncRatio (syncRatio);
                pulse[k].setFrequency (hz); pulse[k].setSyncRatio (syncRatio); pulse[k].setWidth (pw);
                mixSaw += saw[k].step();
                if (w > 2.0f) mixSqr += pulse[k].step();
            }
            const float norm = 1.0f / std::sqrt ((float) uni);
            mixSaw *= norm; mixSqr *= norm;
            tri.setFrequency (clampf (baseHz, 1.0f, (float) sr * 0.45f));
            sine.setFrequency (clampf (baseHz, 1.0f, (float) sr * 0.45f));
            const float t = tri.step(), sn = sine.step();
            float mix = w < 1 ? lerpf (sn, t, w) : (w < 2 ? lerpf (t, mixSaw, w - 1) : lerpf (mixSaw, mixSqr, w - 2));
            out[0][i] = mixSaw * lv;
            out[1][i] = mixSqr * lv;
            out[2][i] = t * lv;
            out[3][i] = sn * lv;
            out[4][i] = mix * lv;
        }
    }
};

// ====================================================================== effets de Surge (voice effects)
struct VfxConfig
{
    struct BaseClass
    {
        std::array<float, 32> fb {};
        std::array<int, 16> ib {};
        float sr = 48000.0f, sri = 1.0f / 48000.0f;
        double samplerate = 48000.0, samplerate_inv = 1.0 / 48000.0; // lus par les LFO de Surge
        double hostTempo = 120.0;
    };
    static constexpr int blockSize { 16 };
    static void setFloatParam (BaseClass* b, int i, float f) { b->fb[(size_t) i] = f; }
    static float getFloatParam (const BaseClass* b, int i) { return b->fb[(size_t) i]; }
    static void setIntParam (BaseClass* b, int i, int v) { b->ib[(size_t) i] = v; }
    static int getIntParam (const BaseClass* b, int i) { return b->ib[(size_t) i]; }
    static float dbToLinear (const BaseClass*, float f) { return std::pow (10.0f, f / 20.0f); }
    static float equalNoteToPitch (const BaseClass*, float f) { return std::pow (2.0f, f / 12.0f); }
    static float getSampleRate (const BaseClass* b) { return b->sr; }
    static float getSampleRateInv (const BaseClass* b) { return b->sri; }
    static void preReservePool (BaseClass*, size_t) {}
    static void preReserveSingleInstancePool (BaseClass*, size_t) {}
    static uint8_t* checkoutBlock (BaseClass*, size_t s) { return (uint8_t*) std::calloc (s, 1); }
    static void returnBlock (BaseClass*, uint8_t* p, size_t) { std::free (p); }
    static double* getTempoPointer (BaseClass* b) { return &b->hostTempo; }
};

struct Tables
{
    bbt::SurgeSincTableProvider sinc;
    bbt::SimpleSineProvider sine;
    bbt::TwoToTheXProvider twoX;
    bbt::SixSinesWaveProvider sixSines { false };
    Tables() { twoX.init(); }
    static Tables& get() { static Tables t; return t; }
};

struct VfxBase : Module
{
    sst::basic_blocks::dsp::RNG rng;
    int nf = 0, ni = 0;
    alignas (16) float iL[16] {};
    alignas (16) float iR[16] {};
    alignas (16) float oL[16] {};
    alignas (16) float oR[16] {};
};

template <typename FX>
struct VfxModule : VfxBase
{
    std::function<std::unique_ptr<FX> (VfxBase&)> make;
    std::unique_ptr<FX> fx;
    bool keytrack = false;

    void push()
    {
        for (int k = 0; k < nf; ++k) fx->setFloatParam (k, P (k));
        for (int k = 0; k < ni; ++k) fx->setIntParam (k, I (nf + k));
    }

    void prepare (double s) override
    {
        Module::prepare (s);
        fx = make (*this);
        fx->sr = (float) s;
        fx->sri = (float) (1.0 / s);
        fx->samplerate = s;
        fx->samplerate_inv = 1.0 / s;
        fx->initVoiceEffectParams();
        push();
        if constexpr (requires (FX& e) { e.enableKeytrack (true); })
            if (keytrack) fx->enableKeytrack (true);
        if constexpr (requires (FX& e) { e.initVoiceEffect(); })
            fx->initVoiceEffect();
        if constexpr (requires (FX& e) { e.initVoiceEffectPitch (0.0f); })
            fx->initVoiceEffectPitch (0.0f);
    }

    void process (const Ctx& c, int n) override
    {
        if (! fx) return;
        fx->hostTempo = c.bpm;
        push();
        const int pitchPort = desc->in ("PITCH");
        const float pitch = pitchPort >= 0 && connected[pitchPort] ? in[pitchPort][0] * 12.0f - 69.0f : 0.0f;
        const float mix = P (nf + ni);
        for (int off = 0; off < n; off += 16)
        {
            const int m = std::min (16, n - off);
            for (int i = 0; i < 16; ++i)
            {
                iL[i] = i < m ? in[0][off + i] : 0.0f;
                iR[i] = i < m ? (connected[1] ? in[1][off + i] : in[0][off + i]) : 0.0f;
            }
            fx->processStereo (iL, iR, oL, oR, pitch);
            for (int i = 0; i < m; ++i)
            {
                float l = oL[i], r = oR[i];
                if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; }
                out[0][off + i] = iL[i] + mix * (l - iL[i]);
                out[1][off + i] = iR[i] + mix * (r - iR[i]);
            }
        }
    }
};

// Inscrit un effet : les réglages viennent des métadonnées de l'effet lui-même
template <typename FX>
void addVfx (const char* type, const char* category, const char* help, bool pitchIn, float defaultMix,
             std::function<std::unique_ptr<FX> (VfxBase&)> make)
{
    struct Probe : VfxBase { void process (const Ctx&, int) override {} } probe;
    auto fx = make (probe);
    fx->initVoiceEffectParams();
    ModuleDesc d;
    d.type = type;
    d.category = category;
    d.help = help;
    d.ins = pitchIn ? std::vector<std::string> { "L", "R", "PITCH" } : std::vector<std::string> { "L", "R" };
    d.outs = { "L", "R" };
    for (int k = 0; k < FX::numFloatParams; ++k)
    {
        auto md = fx->paramAt (k);
        ParamDesc pd { keep (md.name.empty() ? "P" + std::to_string (k) : md.name), md.minVal, md.maxVal, md.defaultVal };
        pd.unit = keep (md.unit);
        if (! (pd.max > pd.min)) { pd.max = pd.min + 1.0f; pd.varies = false; }
        d.params.push_back (pd);
    }
    int ni = 0;
    if constexpr (FX::numIntParams > 0)
    {
        ni = FX::numIntParams;
        for (int k = 0; k < FX::numIntParams; ++k)
        {
            auto md = fx->intParamAt (k);
            ParamDesc pd { keep (md.name.empty() ? "I" + std::to_string (k) : md.name), md.minVal, std::max (md.minVal + 1.0f, md.maxVal), md.defaultVal };
            pd.steps = (int) std::lround (pd.max - pd.min) + 1;
            pd.varies = false;
            if (md.minVal == 0.0f && ! md.discreteValues.empty())
                for (int v = 0; v < pd.steps; ++v)
                {
                    auto it = md.discreteValues.find (v);
                    pd.choices.push_back (keep (it != md.discreteValues.end() ? it->second : std::to_string (v)));
                }
            d.params.push_back (pd);
        }
    }
    d.params.push_back ({ "MIX", 0, 1, defaultMix });
    const int nf = FX::numFloatParams;
    d.make = [make, nf, ni, pitchIn]
    {
        auto m = std::make_unique<VfxModule<FX>>();
        m->make = make;
        m->nf = nf;
        m->ni = ni;
        m->keytrack = pitchIn;
        return m;
    };
    registerModule (std::move (d));
}
} // namespace

void registerSurge()
{
    static std::once_flag once;
    std::call_once (once, []
    {
        // ---- FILTER
        {
            static std::vector<const char*> names;
            for (auto& m : kModels) names.push_back (m.name);
            registerModule ({ "FILTER", "Filtres", "Filtres de Surge XT : OB-Xd, K35, Diode, Vintage Ladder, Tri-pole, Warp, Comb...", { "IN", "CV", "CV2" }, { "OUT" },
                { { "CUTOFF", 30, 18000, 1200, 0, true, "Hz" }, { "RES", 0, 1, 0.3f }, { "MODE", 0, 2, 0, 3, false, "", { "LP", "BP", "HP" } },
                  { "CVAMT", 0, 6, 2 }, { "DRIVE", 0, 1, 0 }, { "MODEL", 0, (float) (kNumModels - 1), 0, kNumModels, false, "", names, "Modele" } },
                [] { return std::make_unique<FilterModule>(); } });
        }
        // ---- OSC
        registerModule ({ "OSC", "Sources", "Oscillateur Surge anti-repliement : synchro, unisson, derive", { "PITCH", "FM", "PWM" }, { "SAW", "SQR", "TRI", "SIN", "MIX" },
            { { "TUNE", -24, 24, 0, 49, true, "demi-t." }, { "FINE", -1, 1, 0 }, { "WAVE", 0, 3, 2 }, { "PW", 0.05f, 0.95f, 0.5f }, { "FMAMT", 0, 2, 0 }, { "LEVEL", 0, 1, 0.8f },
              { "SYNC", 0, 36, 0, 0, true, "demi-t.", {}, "Synchro" }, { "UNISON", 1, 7, 1, 7, false, "", {}, "Unisson" }, { "DETUNE", 0, 1, 0.2f, 0, true, "", {}, "Desaccord" },
              { "DRIFT", 0, 1, 0.25f, 0, true, "", {}, "Derive" } },
            [] { return std::make_unique<OscModule>(); } });

        // ---- effets Surge
        auto& T = Tables::get();
        const char* E = "Effets";
        addVfx<vfx::distortion::BitCrusher<VfxConfig>> ("BITCRUSH", E, "Bitcrusher de Surge (bits, frequence, filtre)", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::distortion::BitCrusher<VfxConfig>>(); });
        addVfx<vfx::distortion::Slewer<VfxConfig>> ("SLEWER", E, "Slewer de Surge : distorsion par limitation de pente", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::distortion::Slewer<VfxConfig>>(); });
        addVfx<vfx::distortion::TreeMonster<VfxConfig>> ("TREEMONSTER", E, "TreeMonster de Surge : ring mod qui suit la hauteur du son", false, 0.6f,
            [] (VfxBase&) { return std::make_unique<vfx::distortion::TreeMonster<VfxConfig>>(); });
        addVfx<vfx::dynamics::AutoWah<VfxConfig>> ("AUTOWAH", E, "Auto-wah de Surge", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::dynamics::AutoWah<VfxConfig>>(); });
        addVfx<vfx::dynamics::Compressor<VfxConfig>> ("COMP", E, "Compresseur de Surge", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::dynamics::Compressor<VfxConfig>>(); });
        addVfx<vfx::eq::MorphEQ<VfxConfig>> ("MORPHEQ", E, "Egaliseur morphant de Surge", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::eq::MorphEQ<VfxConfig>>(); });
        addVfx<vfx::eq::TiltEQ<VfxConfig>> ("TILTEQ", E, "Egaliseur tilt de Surge (plus sombre / plus clair)", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::eq::TiltEQ<VfxConfig>>(); });
        addVfx<vfx::generator::StringResonator<VfxConfig>> ("STRINGRES", E, "Resonateur a cordes de Surge : le son fait vibrer deux cordes", true, 0.7f,
            [&T] (VfxBase&) { return std::make_unique<vfx::generator::StringResonator<VfxConfig>> (T.sinc); });
        addVfx<vfx::generator::FourVoiceResonator<VfxConfig>> ("RES4", E, "Resonateur 4 voix de Surge", true, 0.6f,
            [&T] (VfxBase& b) { return std::make_unique<vfx::generator::FourVoiceResonator<VfxConfig>> (T.sine, b.rng); });
        addVfx<vfx::delay::ShortDelay<VfxConfig>> ("SHORTDELAY", E, "Delay court de Surge (doublage, comb, slapback)", false, 0.5f,
            [&T] (VfxBase&) { return std::make_unique<vfx::delay::ShortDelay<VfxConfig>> (T.sinc); });
        addVfx<vfx::delay::MicroGate<VfxConfig>> ("MICROGATE", E, "Microgate de Surge : petits bouts qui bouclent", false, 0.8f,
            [&T] (VfxBase&) { return std::make_unique<vfx::delay::MicroGate<VfxConfig>> (T.sinc); });
        addVfx<vfx::delay::Widener<VfxConfig>> ("WIDENER", E, "Elargisseur stereo de Surge", false, 1.0f,
            [&T] (VfxBase&) { return std::make_unique<vfx::delay::Widener<VfxConfig>> (T.sinc); });
        addVfx<vfx::liftbus::LiftedReverb1<VfxConfig>> ("REVERB1", E, "Reverbe 1 de Surge", false, 0.35f,
            [] (VfxBase&) { return std::make_unique<vfx::liftbus::LiftedReverb1<VfxConfig>>(); });
        addVfx<vfx::liftbus::LiftedReverb2<VfxConfig>> ("REVERB2", E, "Reverbe 2 de Surge", false, 0.35f,
            [] (VfxBase&) { return std::make_unique<vfx::liftbus::LiftedReverb2<VfxConfig>>(); });
        addVfx<vfx::liftbus::LiftedDelay<VfxConfig>> ("SDELAY", E, "Delay de Surge (synchro, ping-pong, filtres)", false, 0.35f,
            [] (VfxBase&) { return std::make_unique<vfx::liftbus::LiftedDelay<VfxConfig>>(); });
        addVfx<vfx::modulation::Chorus<VfxConfig>> ("SCHORUS", E, "Chorus de Surge", false, 0.5f,
            [&T] (VfxBase& b) { return std::make_unique<vfx::modulation::Chorus<VfxConfig>> (T.sinc, b.rng); });
        addVfx<vfx::modulation::VoiceFlanger<VfxConfig>> ("FLANGER", E, "Flanger de Surge", false, 0.6f,
            [&T] (VfxBase& b) { return std::make_unique<vfx::modulation::VoiceFlanger<VfxConfig>> (T.sine, b.rng); });
        addVfx<vfx::modulation::FMFilter<VfxConfig>> ("FMFILTER", E, "Filtre module en FM de Surge", false, 1.0f,
            [] (VfxBase&) { return std::make_unique<vfx::modulation::FMFilter<VfxConfig>>(); });
        addVfx<vfx::modulation::FreqShiftMod<VfxConfig>> ("FREQSHIFT", E, "Decalage de frequence de Surge", false, 0.7f,
            [] (VfxBase&) { return std::make_unique<vfx::modulation::FreqShiftMod<VfxConfig>>(); });
        addVfx<vfx::modulation::NoiseAM<VfxConfig>> ("NOISEAM", E, "Modulation d'amplitude par bruit de Surge", false, 0.7f,
            [] (VfxBase& b) { return std::make_unique<vfx::modulation::NoiseAM<VfxConfig>> (b.rng); });
        addVfx<vfx::modulation::PhaseMod<VfxConfig>> ("PHASEMOD", E, "Modulation de phase de Surge", false, 0.8f,
            [] (VfxBase&) { return std::make_unique<vfx::modulation::PhaseMod<VfxConfig>>(); });
        addVfx<vfx::modulation::Phaser<VfxConfig>> ("SPHASER", E, "Phaser de Surge", false, 0.6f,
            [] (VfxBase& b) { return std::make_unique<vfx::modulation::Phaser<VfxConfig>> (b.rng); });
        addVfx<vfx::modulation::RingMod<VfxConfig>> ("RINGMOD", E, "Modulateur en anneau de Surge", false, 0.6f,
            [] (VfxBase&) { return std::make_unique<vfx::modulation::RingMod<VfxConfig>>(); });
        addVfx<vfx::modulation::ShepardPhaser<VfxConfig>> ("SHEPARD", E, "Phaser Shepard de Surge (monte sans fin)", false, 0.6f,
            [] (VfxBase& b) { return std::make_unique<vfx::modulation::ShepardPhaser<VfxConfig>> (b.rng); });
        addVfx<vfx::modulation::Tremolo<VfxConfig>> ("TREMOLO", E, "Tremolo de Surge", false, 1.0f,
            [] (VfxBase& b) { return std::make_unique<vfx::modulation::Tremolo<VfxConfig>> (b.rng); });
        addVfx<vfx::generator::ThreeOpPhaseMod<VfxConfig>> ("FM3", "Sources", "FM 3 operateurs de Surge", true, 1.0f,
            [&T] (VfxBase&) { return std::make_unique<vfx::generator::ThreeOpPhaseMod<VfxConfig>> (T.twoX, T.sixSines); });
    });
}
} // namespace rr::engines
