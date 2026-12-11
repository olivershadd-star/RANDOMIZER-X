#include "Params.h"
#include <memory>
#include <vector>
#include <cstring>

namespace mcr7
{
    namespace
    {
        const char* const monoPoly[]  = { "MONO", "POLY" };
        const char* const offOn[]     = { "OFF", "ON" };
        const char* const oscTypes[]  = { "VA", "SuperSAW", "NOISE" };
        const char* const vaWaves[]   = { "SAW", "SQR", "TRI", "SIN", "RAMP", "JUNO", "TRI2", "TRI3", "SIN2" };
        const char* const fltTypes[]  = { "OFF", "LPF", "BPF", "HPF", "PKG" };
        const char* const slopes[]    = { "-12dB", "-24dB" };
        const char* const lfoWaves[]  = { "SIN", "TRI", "SAW-UP", "SAW-DW", "SQR", "RND", "S&H" };
        const char* const scales[]    = { "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T" };
        const char* const modes[]     = { "FWD", "REV", "FWD+REV", "INV", "RND" };
        const char* const muteGrps[]  = { "OFF", "1", "2", "3", "4", "5", "6", "7", "8" };
    }

    const char* const noteValueNames[] =
        { "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2" };

    double noteValueToQuarters (int i)
    {
        static const double q[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0 };
        return q[juce::jlimit (0, kNumNoteValues - 1, i)];
    }

    double scaleToQuarters (int s)
    {
        static const double q[] = { 0.5, 0.25, 0.125, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };
        return q[juce::jlimit (0, 5, s)];
    }

    namespace
    {
        const char* const structs[]   = { "OFF", "SYNC", "RING", "XMOD", "XMOD2" };
        const char* const oscTypes2[] = { "VA", "PCM", "SuperSAW", "NOISE" };
        const char* const models[]    = { "TVF", "VCF" };
        const char* const vcfTypes[]  = { "TYPE-JP", "TYPE-M", "TYPE-P" };
        const char* const slopes3[]   = { "-12dB", "-18dB", "-24dB" };
        const char* const curves[]    = { "STEP", "SMOOTH" };
        const char* const mxSrc[]     = { "OFF", "VELOCITY", "MODWHEEL", "AFTERTOUCH", "CC74", "KEY", "BEND" };
        const char* const mxDst[]     = { "OFF", "PITCH", "CUTOFF", "RESO", "LEVEL", "PAN", "PW",
                                          "LFO1 RATE", "LFO1 PITCH", "LFO1 FILTER", "FENV DEPTH", "XMOD", "STEP1 DEPTH" };
        const char* const voiceModes[]= { "MULTI", "SINGLE" };
        const char* const envModes[]  = { "NO-SUS", "SUSTAIN" };
    }

    // L'ordre doit suivre exactement l'enum ToneP.
    const ParamDef toneDefs[ToneP::Count] =
    {
        // SOUND
        { "level",      "Tone Level",   "SOUND",   0,   127,  100, Fmt::Number },
        { "pan",        "Tone Pan",     "SOUND", -64,    63,    0, Fmt::Pan },
        { "monoPoly",   "Mono/Poly",    "SOUND",   0,     1,    1, Fmt::Choice, monoPoly },
        { "octave",     "Octave Shift", "SOUND",  -3,     3,    0, Fmt::Signed },
        { "coarse",     "Coarse Tune",  "SOUND", -48,    48,    0, Fmt::Signed },
        { "fine",       "Fine Tune",    "SOUND", -50,    50,    0, Fmt::Signed },
        { "portaSw",    "Portamento",   "SOUND",   0,     1,    0, Fmt::Choice, offOn },
        { "portaTime",  "Porta Time",   "SOUND",   0,  1023,  300, Fmt::Number },
        { "bendRange",  "Bend Range",   "SOUND",   0,    48,    2, Fmt::Number },
        { "analogFeel", "Analog Feel",  "SOUND",   0,   127,    0, Fmt::Number },
        // STRUCTURE
        { "struct12",   "Structure 1-2","STRUCT",  0,     4,    0, Fmt::Choice, structs },
        { "struct34",   "Structure 3-4","STRUCT",  0,     4,    0, Fmt::Choice, structs },
        { "ring12",     "Ring Lvl 1-2", "STRUCT",  0,   127,  127, Fmt::Number },
        { "ring34",     "Ring Lvl 3-4", "STRUCT",  0,   127,  127, Fmt::Number },
        { "xmod12",     "XMod Dpt 1-2", "STRUCT",  0,   127,   40, Fmt::Number },
        { "xmod34",     "XMod Dpt 3-4", "STRUCT",  0,   127,   40, Fmt::Number },
        // UNISON
        { "uniSw",      "Unison",       "UNISON",  0,     1,    0, Fmt::Choice, offOn },
        { "uniSize",    "Unison Size",  "UNISON",  2,     8,    4, Fmt::Number },
        { "uniDetune",  "Detune",       "UNISON",  0,   100,   20, Fmt::Number },
        { "uniSpread",  "Stereo Spread","UNISON",  0,   127,   80, Fmt::Number },
        // OFFSETS
        { "cutOfs",     "Cutoff",       "OFFSET", -63,   63,    0, Fmt::Signed },
        { "resOfs",     "Resonance",    "OFFSET", -63,   63,    0, Fmt::Signed },
        { "attOfs",     "Attack",       "OFFSET", -63,   63,    0, Fmt::Signed },
        { "decOfs",     "Decay",        "OFFSET", -63,   63,    0, Fmt::Signed },
        { "relOfs",     "Release",      "OFFSET", -63,   63,    0, Fmt::Signed },
        { "fenvOfs",    "FEnv Depth",   "OFFSET", -63,   63,    0, Fmt::Signed },
        { "lfoRateOfs", "LFO Rate",     "OFFSET", -63,   63,    0, Fmt::Signed },
        { "lfoPchOfs",  "LFO Pitch",    "OFFSET", -63,   63,    0, Fmt::Signed },
        { "lfoFltOfs",  "LFO Filter",   "OFFSET", -63,   63,    0, Fmt::Signed },
        { "lfoAmpOfs",  "LFO Amp",      "OFFSET", -63,   63,    0, Fmt::Signed },
        // MATRIX
        { "mx1src", "Ctrl1 Source", "MATRIX", 0, 6, 0, Fmt::Choice, mxSrc },
        { "mx1dst", "Ctrl1 Dest",   "MATRIX", 0, 12, 0, Fmt::Choice, mxDst },
        { "mx1sns", "Ctrl1 Sens",   "MATRIX", -63, 63, 0, Fmt::Signed },
        { "mx2src", "Ctrl2 Source", "MATRIX", 0, 6, 0, Fmt::Choice, mxSrc },
        { "mx2dst", "Ctrl2 Dest",   "MATRIX", 0, 12, 0, Fmt::Choice, mxDst },
        { "mx2sns", "Ctrl2 Sens",   "MATRIX", -63, 63, 0, Fmt::Signed },
        { "mx3src", "Ctrl3 Source", "MATRIX", 0, 6, 0, Fmt::Choice, mxSrc },
        { "mx3dst", "Ctrl3 Dest",   "MATRIX", 0, 12, 0, Fmt::Choice, mxDst },
        { "mx3sns", "Ctrl3 Sens",   "MATRIX", -63, 63, 0, Fmt::Signed },
        { "mx4src", "Ctrl4 Source", "MATRIX", 0, 6, 0, Fmt::Choice, mxSrc },
        { "mx4dst", "Ctrl4 Dest",   "MATRIX", 0, 12, 0, Fmt::Choice, mxDst },
        { "mx4sns", "Ctrl4 Sens",   "MATRIX", -63, 63, 0, Fmt::Signed },
    };

    // ------------------------------------------------------------------ partials
    namespace
    {
        // stockage des noms generes (valeurs du Step LFO)
        std::vector<std::unique_ptr<char[]>>& nameStore()
        {
            static std::vector<std::unique_ptr<char[]>> s;
            return s;
        }

        const char* keep (const juce::String& txt)
        {
            const auto utf8 = txt.toStdString();
            auto buf = std::make_unique<char[]> (utf8.size() + 1);
            std::memcpy (buf.get(), utf8.c_str(), utf8.size() + 1);
            const char* raw = buf.get();
            nameStore().push_back (std::move (buf));
            return raw;
        }

        const ParamDef* buildPartialDefs()
        {
            static ParamDef d[PartialP::Count];
            using namespace PartialP;
            auto set = [] (int i, const char* id, const char* name, const char* page, int mn, int mx, int df,
                           Fmt f = Fmt::Number, const char* const* ch = nullptr)
            {
                d[i] = { id, name, page, mn, mx, df, f, ch };
            };

            set (Switch,     "sw",       "Partial Switch", "OSC", 0, 1, 0, Fmt::Choice, offOn);
            set (OscType,    "oscType",  "OSC Type",       "OSC", 0, 3, 0, Fmt::Choice, oscTypes2);
            set (VaWave,     "vaWave",   "VA Waveform",    "OSC", 0, 8, 0, Fmt::Choice, vaWaves);
            set (PulseWidth, "pw",       "Pulse Width",    "OSC", 0, 127, 0);
            set (PwmDepth,   "pwm",      "PWM (LFO1)",     "OSC", 0, 127, 0);
            set (SsawDetune, "ssawDet",  "SSAW Detune",    "OSC", 0, 127, 50);
            set (OscGain,    "oscGain",  "OSC Gain",       "OSC", -18, 12, 0, Fmt::Signed);
            set (PcmRoot,    "pcmRoot",  "PCM Org Key",    "OSC", 0, 127, 60, Fmt::Note);
            set (PcmLoop,    "pcmLoop",  "PCM Loop",       "OSC", 0, 1, 0, Fmt::Choice, offOn);
            set (PcmStart,   "pcmStart", "PCM Start",      "OSC", 0, 1000, 0);

            set (Coarse,     "coarse",   "Coarse Tune",    "PITCH", -48, 48, 0, Fmt::Signed);
            set (Fine,       "fine",     "Fine Tune",      "PITCH", -50, 50, 0, Fmt::Signed);
            set (PenvDepth,  "penvDpt",  "PEnv Depth",     "PITCH", -12, 12, 0, Fmt::Signed);
            set (PenvVelSens,"penvVel",  "PEnv Velo Sens", "PITCH", -63, 63, 0, Fmt::Signed);
            set (PenvT1, "penvT1", "PEnv T1", "PITCH", 0, 1023, 0);
            set (PenvT2, "penvT2", "PEnv T2", "PITCH", 0, 1023, 300);
            set (PenvT3, "penvT3", "PEnv T3", "PITCH", 0, 1023, 0);
            set (PenvT4, "penvT4", "PEnv T4", "PITCH", 0, 1023, 300);
            set (PenvL0, "penvL0", "PEnv L0", "PITCH", -511, 511, 0, Fmt::Signed);
            set (PenvL1, "penvL1", "PEnv L1", "PITCH", -511, 511, 511, Fmt::Signed);
            set (PenvL2, "penvL2", "PEnv L2", "PITCH", -511, 511, 0, Fmt::Signed);
            set (PenvL3, "penvL3", "PEnv L3", "PITCH", -511, 511, 0, Fmt::Signed);
            set (PenvL4, "penvL4", "PEnv L4", "PITCH", -511, 511, 0, Fmt::Signed);

            set (KeyLo, "keyLo", "Key Range Lo", "RANGE", 0, 127, 0, Fmt::Note);
            set (KeyHi, "keyHi", "Key Range Hi", "RANGE", 0, 127, 127, Fmt::Note);
            set (VelLo, "velLo", "Velo Range Lo","RANGE", 1, 127, 1);
            set (VelHi, "velHi", "Velo Range Hi","RANGE", 1, 127, 127);

            set (FltModel,  "fltModel", "Filter Model",  "FILTER", 0, 1, 0, Fmt::Choice, models);
            set (TvfType,   "tvfType",  "TVF Type",      "FILTER", 0, 4, 1, Fmt::Choice, fltTypes);
            set (VcfType,   "vcfType",  "VCF Type",      "FILTER", 0, 2, 0, Fmt::Choice, vcfTypes);
            set (FltSlope,  "slope",    "Filter Slope",  "FILTER", 0, 2, 0, Fmt::Choice, slopes3);
            set (Cutoff,    "cutoff",   "Cutoff",        "FILTER", 0, 1023, 800);
            set (Reso,      "reso",     "Resonance",     "FILTER", 0, 1023, 100);
            set (Keyfollow, "keyfol",   "Keyfollow",     "FILTER", -200, 200, 0, Fmt::Signed);
            set (HpfCutoff, "hpf",      "HPF Cutoff",    "FILTER", 0, 1023, 0);

            set (FenvDepth,  "fenvDpt", "FEnv Depth",     "FENV", -63, 63, 0, Fmt::Signed);
            set (FenvVelSens,"fenvVel", "FEnv Velo Sens", "FENV", -63, 63, 0, Fmt::Signed);
            set (FenvT1, "fenvT1", "FEnv T1", "FENV", 0, 1023, 0);
            set (FenvT2, "fenvT2", "FEnv T2", "FENV", 0, 1023, 450);
            set (FenvT3, "fenvT3", "FEnv T3", "FENV", 0, 1023, 0);
            set (FenvT4, "fenvT4", "FEnv T4", "FENV", 0, 1023, 350);
            set (FenvL0, "fenvL0", "FEnv L0", "FENV", 0, 1023, 0);
            set (FenvL1, "fenvL1", "FEnv L1", "FENV", 0, 1023, 1023);
            set (FenvL2, "fenvL2", "FEnv L2", "FENV", 0, 1023, 0);
            set (FenvL3, "fenvL3", "FEnv L3 (Sus)", "FENV", 0, 1023, 0);
            set (FenvL4, "fenvL4", "FEnv L4", "FENV", 0, 1023, 0);

            set (AmpLevel,   "ampLvl",  "Partial Level", "AMP", 0, 127, 100);
            set (AmpVelSens, "ampVel",  "Velocity Sens", "AMP", -63, 63, 32, Fmt::Signed);
            set (AmpPan,     "ampPan",  "Partial Pan",   "AMP", -64, 63, 0, Fmt::Pan);
            set (AenvT1, "aenvT1", "AEnv T1 (Attack)", "AENV", 0, 1023, 0);
            set (AenvT2, "aenvT2", "AEnv T2",          "AENV", 0, 1023, 500);
            set (AenvT3, "aenvT3", "AEnv T3",          "AENV", 0, 1023, 0);
            set (AenvT4, "aenvT4", "AEnv T4 (Rel)",    "AENV", 0, 1023, 350);
            set (AenvL1, "aenvL1", "AEnv L1",          "AENV", 0, 1023, 1023);
            set (AenvL2, "aenvL2", "AEnv L2",          "AENV", 0, 1023, 1023);
            set (AenvL3, "aenvL3", "AEnv L3 (Sus)",    "AENV", 0, 1023, 1023);

            for (int l = 0; l < 2; ++l)
            {
                const int b = L1Wave + l * kLfoStride;
                const juce::String p = "l" + juce::String (l + 1);
                const char* page = l == 0 ? "LFO1" : "LFO2";
                set (b + 0, keep (p + "wave"),  "Waveform",     page, 0, 6, 0, Fmt::Choice, lfoWaves);
                set (b + 1, keep (p + "sync"),  "Tempo Sync",   page, 0, 1, 0, Fmt::Choice, offOn);
                set (b + 2, keep (p + "rate"),  "Rate",         page, 0, 1023, 500);
                set (b + 3, keep (p + "note"),  "Rate Note",    page, 0, kNumNoteValues - 1, 8, Fmt::Choice, noteValueNames);
                set (b + 4, keep (p + "delay"), "Delay Time",   page, 0, 1023, 0);
                set (b + 5, keep (p + "pitch"), "Pitch Depth",  page, -63, 63, 0, Fmt::Signed);
                set (b + 6, keep (p + "flt"),   "Filter Depth", page, -63, 63, 0, Fmt::Signed);
                set (b + 7, keep (p + "amp"),   "Amp Depth",    page, -63, 63, 0, Fmt::Signed);
                set (b + 8, keep (p + "pan"),   "Pan Depth",    page, -63, 63, 0, Fmt::Signed);
            }

            for (int s = 0; s < 2; ++s)
            {
                const int b = S1Len + s * kStepStride;
                const juce::String p = "s" + juce::String (s + 1);
                const char* page = s == 0 ? "STEP1" : "STEP2";
                set (b + 0, keep (p + "len"),   "Step Length",  page, 1, 16, 16);
                set (b + 1, keep (p + "note"),  "Rate Note",    page, 0, kNumNoteValues - 1, 2, Fmt::Choice, noteValueNames);
                set (b + 2, keep (p + "curve"), "Curve",        page, 0, 1, 0, Fmt::Choice, curves);
                set (b + 3, keep (p + "pitch"), "Pitch Depth",  page, -63, 63, 0, Fmt::Signed);
                set (b + 4, keep (p + "flt"),   "Filter Depth", page, -63, 63, 0, Fmt::Signed);
                set (b + 5, keep (p + "amp"),   "Amp Depth",    page, -63, 63, 0, Fmt::Signed);
                set (b + 6, keep (p + "pan"),   "Pan Depth",    page, -63, 63, 0, Fmt::Signed);
                for (int k = 0; k < kStepLfoSteps; ++k)
                    set (b + 7 + k, keep (p + "v" + juce::String (k)), keep ("Step " + juce::String (k + 1)),
                         page, -72, 72, 0, Fmt::Signed);
            }

            set (EqLow,  "eqLow",  "EQ Low Gain",  "EQ", -15, 15, 0, Fmt::Signed);
            set (EqMid,  "eqMid",  "EQ Mid Gain",  "EQ", -15, 15, 0, Fmt::Signed);
            set (EqHigh, "eqHigh", "EQ High Gain", "EQ", -15, 15, 0, Fmt::Signed);
            return d;
        }
    }

    const ParamDef* const partialDefs = buildPartialDefs();

    const ParamDef drumDefs[DrumP::Count] =
    {
        { "level",   "Inst Level",  "INST",    0,  127,  100, Fmt::Number },
        { "pan",     "Inst Pan",    "INST",  -64,   63,    0, Fmt::Pan },
        { "coarse",  "Coarse Tune", "INST",  -48,   48,    0, Fmt::Signed },
        { "fine",    "Fine Tune",   "INST",  -50,   50,    0, Fmt::Signed },
        { "velSens", "Velo Sens",   "INST",    0,  127,  100, Fmt::Number },
        { "muteGrp", "Mute Grp",    "INST",    0,    8,    0, Fmt::Choice, muteGrps },
        { "voice",   "Voice",       "INST",    0,    1,    0, Fmt::Choice, voiceModes },
        { "envMode", "Env Mode",    "INST",    0,    1,    0, Fmt::Choice, envModes },
        { "penvDpt", "PEnv Depth",  "PENV",  -24,   24,    0, Fmt::Signed },
        { "penvA",   "PEnv Attack", "PENV",    0, 1023,    0, Fmt::Number },
        { "penvD",   "PEnv Decay",  "PENV",    0, 1023,  250, Fmt::Number },
        { "fltType", "Filter Type", "FILTER",  0,    4,    1, Fmt::Choice, fltTypes },
        { "slope",   "Filter Slope","FILTER",  0,    1,    0, Fmt::Choice, slopes },
        { "cutoff",  "Cutoff",      "FILTER",  0, 1023, 1023, Fmt::Number },
        { "reso",    "Resonance",   "FILTER",  0, 1023,    0, Fmt::Number },
        { "fenvDpt", "FEnv Depth",  "FENV",  -63,   63,    0, Fmt::Signed },
        { "fenvA",   "FEnv Attack", "FENV",    0, 1023,    0, Fmt::Number },
        { "fenvD",   "FEnv Decay",  "FENV",    0, 1023,  300, Fmt::Number },
        { "aenvA",   "AEnv Attack", "AENV",    0, 1023,    0, Fmt::Number },
        { "aenvD",   "AEnv Decay",  "AENV",    0, 1023, 1023, Fmt::Number },
        { "aenvS",   "AEnv Sustain","AENV",    0, 1023, 1023, Fmt::Number },
        { "aenvR",   "AEnv Release","AENV",    0, 1023,  200, Fmt::Number },
    };

    const ParamDef layerDefs[LayerP::Count] =
    {
        { "sw",      "Wave Switch",  "WAVE",    0,    1,    1, Fmt::Choice, offOn },
        { "level",   "Wave Level",   "WAVE",    0,  127,  100, Fmt::Number },
        { "pan",     "Wave Pan",     "WAVE",  -64,   63,    0, Fmt::Pan },
        { "coarse",  "Wave Coarse",  "WAVE",  -48,   48,    0, Fmt::Signed },
        { "fine",    "Wave Fine",    "WAVE",  -50,   50,    0, Fmt::Signed },
        { "velLo",   "Velo Lo",      "WAVE",    1,  127,    1, Fmt::Number },
        { "velHi",   "Velo Hi",      "WAVE",    1,  127,  127, Fmt::Number },
        { "velFade", "Velo Fade",    "WAVE",    0,  127,    0, Fmt::Number },
        { "start",   "Start",        "WAVE",    0, 1000,    0, Fmt::Number },
        { "end",     "End",          "WAVE",    0, 1000, 1000, Fmt::Number },
        { "reverse", "Reverse",      "WAVE",    0,    1,    0, Fmt::Choice, offOn },
        { "gain",    "Gain",         "WAVE",  -12,   12,    0, Fmt::Signed },
    };

    const char* const loopSrcs[]   = { "RESAMPLE", "INPUT" };
    const char* const loopRecModes[]  = { "OVERDUB", "REPLACE" };
    const char* const loopPlayModes[] = { "TAPE", "STRETCH" };
    const char* const arpStyles[]  = { "UP", "DOWN", "UP&DOWN", "RANDOM", "AS PLAYED" };
    const char* const chordNames[] = { "MAJ", "MIN", "7", "m7", "MAJ7", "SUS2", "SUS4", "5TH", "OCT",
                                       "DIM", "AUG", "m9", "ADD9", "6" };

    const ParamDef trackDefs[TrackP::Count] =
    {
        { "level",   "Level",       "MIX",     0,  127,  100, Fmt::Number },
        { "pan",     "Pan",         "MIX",   -64,   63,    0, Fmt::Pan },
        { "rev",     "Reverb Send", "MIX",     0,  127,    0, Fmt::Number },
        { "dly",     "Delay Send",  "MIX",     0,  127,    0, Fmt::Number },
        { "scatter", "Scatter Sw",  "SCATTER", 0,    1,    1, Fmt::Choice, offOn },
        { "arpSw",   "Arpeggio",    "ARP",     0,    1,    0, Fmt::Choice, offOn },
        { "arpStyle","Style",       "ARP",     0,    4,    0, Fmt::Choice, arpStyles },
        { "arpRate", "Rate",        "ARP",     0, kNumNoteValues - 1, 2, Fmt::Choice, noteValueNames },
        { "arpOct",  "Oct Range",   "ARP",     1,    4,    1, Fmt::Number },
        { "arpGate", "Gate",        "ARP",    10,  100,   60, Fmt::Percent },
        { "chordSw", "Chord",       "CHORD",   0,    1,    0, Fmt::Choice, offOn },
        { "chordTyp","Type",        "CHORD",   0, kNumChordTypes - 1, 0, Fmt::Choice, chordNames },
        { "chordInv","Inversion",   "CHORD",   0,    3,    0, Fmt::Number },
        { "loopSrc", "Rec Source",  "LOOPER",  0,    1,    0, Fmt::Choice, loopSrcs },
        { "loopRec", "Rec Mode",    "LOOPER",  0,    1,    0, Fmt::Choice, loopRecModes },
    };

    const ParamDef clipDefs[ClipP::Count] =
    {
        { "stepLen",   "Step Length", "CLIP",   1, 128, 16, Fmt::Number },
        { "scale",     "Scale",       "CLIP",   0,   5,  1, Fmt::Choice, scales },
        { "mode",      "Mode",        "CLIP",   0,   4,  0, Fmt::Choice, modes },
        { "shuffle",   "Shuffle",     "CLIP", -50,  50,  0, Fmt::Signed },
        { "transpose", "Transpose",   "CLIP", -12,  12,  0, Fmt::Signed },
        { "motion",    "Motion",      "CLIP",   0,   1,  1, Fmt::Choice, offOn },
        { "firstStep", "First Step",  "CLIP",   1, 128,  1, Fmt::Number },
        { "loopBars",  "Loop Bars",   "LOOP",   1,  16,  2, Fmt::Number },
        { "loopPlay",  "Play Mode",   "LOOP",   0,   1,  1, Fmt::Choice, loopPlayModes },
        { "loopPitch", "Pitch",       "LOOP", -12,  12,  0, Fmt::Signed },
    };

    const ParamDef globalDefs[GlobalP::Count] =
    {
        { "bpm",        "BPM",          "TEMPO",   20,  300, 120, Fmt::Number },
        { "projLevel",  "Proj Level",   "COMMON",   0,  127, 100, Fmt::Number },
        { "revTime",    "Time",         "REVERB",   0,  127,  80, Fmt::Number },
        { "revDamp",    "HF Damp",      "REVERB",   0,  127,  60, Fmt::Number },
        { "revWidth",   "Width",        "REVERB",   0,  127, 127, Fmt::Number },
        { "revLevel",   "Level",        "REVERB",   0,  127,  90, Fmt::Number },
        { "dlyTime",    "Time (Note)",  "DELAY",    0, kNumNoteValues - 1, 7, Fmt::Choice, noteValueNames },
        { "dlyFb",      "Feedback",     "DELAY",    0,  127,  50, Fmt::Number },
        { "dlyHfDamp",  "HF Damp",      "DELAY",    0,  127,  60, Fmt::Number },
        { "dlyLevel",   "Level",        "DELAY",    0,  127,  90, Fmt::Number },
        { "inputQtz",   "Input Qtz",    "REC",      0,    1,   1, Fmt::Choice, offOn },
        { "padVelo",    "Pad Velo",     "NOTE",     1,  127, 100, Fmt::Number },
        { "noteOct",    "Octave",       "NOTE",    -5,    5,   0, Fmt::Signed },
        { "noteTrans",  "Transpose",    "NOTE",    -6,    6,   0, Fmt::Signed },
        { "sctType",    "Type",         "SCATTER",  0, kNumScatterTypes - 1, 0, Fmt::Choice, scatterTypeNames },
        { "sctDepth",   "Depth",        "SCATTER",  1,   10,   5, Fmt::Number },
        { "chainSw",    "Scene Chain",  "CHAIN",    0,    1,   0, Fmt::Choice, offOn },
        { "chainStart", "Start Scene",  "CHAIN",    1,   16,   1, Fmt::Number },
        { "chainEnd",   "End Scene",    "CHAIN",    1,   16,   4, Fmt::Number },
    };

    const char* const scatterTypeNames[] = { "STUTTER", "REPEAT", "REVERSE", "GATE", "TAPE STOP",
                                             "HALF SPEED", "ROLL", "BREAK", "GLITCH", "CHAOS" };

    int chordIntervals (int type, int* out)
    {
        static const int tbl[kNumChordTypes][5] = {
            { 3, 0, 4, 7, 0 },  { 3, 0, 3, 7, 0 },  { 4, 0, 4, 7, 10 }, { 4, 0, 3, 7, 10 }, { 4, 0, 4, 7, 11 },
            { 3, 0, 2, 7, 0 },  { 3, 0, 5, 7, 0 },  { 3, 0, 7, 12, 0 }, { 2, 0, 12, 0, 0 }, { 3, 0, 3, 6, 0 },
            { 3, 0, 4, 8, 0 },  { 4, 0, 3, 7, 14 }, { 4, 0, 4, 7, 14 }, { 4, 0, 4, 7, 9 } };
        const auto& r = tbl[juce::jlimit (0, kNumChordTypes - 1, type)];
        for (int i = 0; i < r[0]; ++i) out[i] = r[i + 1];
        return r[0];
    }

    juce::String formatParam (const ParamDef& d, int v)
    {
        switch (d.fmt)
        {
            case Fmt::Choice:
                if (d.choices != nullptr)
                    return d.choices[juce::jlimit (d.min, d.max, v) - d.min];
                return juce::String (v);
            case Fmt::Pan:
                if (v == 0) return "0";
                return v < 0 ? "L" + juce::String (-v) : juce::String (v) + "R";
            case Fmt::Signed:
                return v > 0 ? "+" + juce::String (v) : juce::String (v);
            case Fmt::Note:
            {
                static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                return juce::String (names[((v % 12) + 12) % 12]) + juce::String (v / 12 - 1);
            }
            case Fmt::Percent:
                return juce::String (v) + "%";
            case Fmt::Number:
            default:
                return juce::String (v);
        }
    }
}
