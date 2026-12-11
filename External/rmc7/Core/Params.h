#pragma once

#include <array>
#include <atomic>
#include <juce_core/juce_core.h>

// Definitions des parametres, a la maniere Roland : valeurs entieres,
// memes noms et memes plages que sur la machine quand c'est possible.

namespace mcr7
{
    enum class Fmt
    {
        Number,     // valeur brute
        Signed,     // +12 / -12
        Pan,        // L64 .. 0 .. 63R
        Choice,     // liste de noms
        Percent,    // 0-100 %
        Note        // nom de note (C4 = 60)
    };

    struct ParamDef
    {
        const char* id;       // identifiant de sauvegarde
        const char* name;     // nom affiche a l'ecran
        const char* page;     // onglet du menu
        int min, max, def;
        Fmt fmt;
        const char* const* choices = nullptr;
    };

    juce::String formatParam (const ParamDef& d, int value);

    constexpr int kNumPartials   = 4;
    constexpr int kNumLayers     = 3;  // couches (WMT) par instrument de batterie
    constexpr int kMatrixSlots   = 4;
    constexpr int kStepLfoSteps  = 16;
    constexpr int kMfxParams     = 10;
    constexpr int kMotionLanes   = 8;

    // --------------------------------------------------------------- TONE : reglages communs
    namespace ToneP
    {
        enum : int
        {
            // SOUND
            Level, Pan, MonoPoly, Octave, Coarse, Fine, PortaSw, PortaTime, BendRange, AnalogFeel,
            // STRUCTURE (paires de partials 1-2 et 3-4)
            Struct12, Struct34, Ring12, Ring34, Xmod12, Xmod34,
            // UNISON
            UnisonSw, UnisonSize, UnisonDetune, UnisonSpread,
            // OFFSETS (ce que pilotent les boutons C1-C4, comme sur la machine)
            CutoffOfs, ResoOfs, AttackOfs, DecayOfs, ReleaseOfs, FenvDepthOfs,
            LfoRateOfs, LfoPitchOfs, LfoFilterOfs, LfoAmpOfs,
            // MATRIX CONTROL
            Mx1Src, Mx1Dst, Mx1Sens, Mx2Src, Mx2Dst, Mx2Sens,
            Mx3Src, Mx3Dst, Mx3Sens, Mx4Src, Mx4Dst, Mx4Sens,
            Count
        };
    }

    // --------------------------------------------------------------- TONE : un partial
    namespace PartialP
    {
        enum : int
        {
            // OSC
            Switch, OscType, VaWave, PulseWidth, PwmDepth, SsawDetune, OscGain, PcmRoot, PcmLoop, PcmStart,
            // PITCH + PITCH ENV
            Coarse, Fine, PenvDepth, PenvVelSens, PenvT1, PenvT2, PenvT3, PenvT4, PenvL0, PenvL1, PenvL2, PenvL3, PenvL4,
            // RANGE
            KeyLo, KeyHi, VelLo, VelHi,
            // FILTER
            FltModel, TvfType, VcfType, FltSlope, Cutoff, Reso, Keyfollow, HpfCutoff,
            // FILTER ENV
            FenvDepth, FenvVelSens, FenvT1, FenvT2, FenvT3, FenvT4, FenvL0, FenvL1, FenvL2, FenvL3, FenvL4,
            // AMP + AMP ENV
            AmpLevel, AmpVelSens, AmpPan, AenvT1, AenvT2, AenvT3, AenvT4, AenvL1, AenvL2, AenvL3,
            // LFO1
            L1Wave, L1Sync, L1Rate, L1Note, L1Delay, L1Pitch, L1Filter, L1Amp, L1Pan,
            // LFO2
            L2Wave, L2Sync, L2Rate, L2Note, L2Delay, L2Pitch, L2Filter, L2Amp, L2Pan,
            // STEP LFO1
            S1Len, S1Note, S1Curve, S1Pitch, S1Filter, S1Amp, S1Pan,
            S1V0, S1V15 = S1V0 + 15,
            // STEP LFO2
            S2Len, S2Note, S2Curve, S2Pitch, S2Filter, S2Amp, S2Pan,
            S2V0, S2V15 = S2V0 + 15,
            // EQ
            EqLow, EqMid, EqHigh,
            Count
        };

        // decalage entre LFO1 et LFO2, STEP1 et STEP2
        constexpr int kLfoStride  = L2Wave - L1Wave;
        constexpr int kStepStride = S2Len - S1Len;
    }

    // Choix
    namespace Choices
    {
        enum OscTypes { OscVA, OscPCM, OscSuperSaw, OscNoise };
        enum VaWaves  { WSaw, WSqr, WTri, WSin, WRamp, WJuno, WTri2, WTri3, WSin2 };
        enum FltModels { ModelTVF, ModelVCF };
        enum TvfTypes { FOff, FLpf, FBpf, FHpf, FPkg };
        enum VcfTypes { VcfJP, VcfM, VcfP };
        enum Slopes   { Slope12, Slope18, Slope24 };
        enum LfoWaves { LSin, LTri, LSawUp, LSawDw, LSqr, LRnd, LSnH };
        enum Structures { StructOff, StructSync, StructRing, StructXmod, StructXmod2 };
        enum MxSource { SrcOff, SrcVelocity, SrcModWheel, SrcAftertouch, SrcCC74, SrcKey, SrcBend };
        enum MxDest   { DstOff, DstPitch, DstCutoff, DstReso, DstLevel, DstPan, DstPw,
                        DstLfo1Rate, DstLfo1Pitch, DstLfo1Filter, DstFenvDepth, DstXmod, DstStep1 };
        enum Scales   { S8, S16, S32, S4T, S8T, S16T };
        enum Modes    { MFwd, MRev, MFwdRev, MInv, MRnd };
        enum TrackType{ TrackTone, TrackDrum, TrackLooper };
        enum LoopSrc { LoopResample, LoopInput };
        enum LoopRecModes { LoopOverdub, LoopReplace };
        enum LoopPlayModes { LoopTape, LoopStretch };
        enum VoiceModes { VoiceMulti, VoiceSingle };
        enum EnvModes { EnvNoSus, EnvSustain };
        enum ArpStyles { ArpUp, ArpDown, ArpUpDown, ArpRandom, ArpPlayed };
    }

    // --------------------------------------------------------------- DRUM : instrument
    namespace DrumP
    {
        enum : int
        {
            // INST
            Level, Pan, Coarse, Fine, VelSens, MuteGrp, VoiceMode, EnvMode,
            // PITCH ENV
            PenvDepth, PenvA, PenvD,
            // FILTER
            FltType, FltSlope, Cutoff, Reso,
            // FILTER ENV
            FenvDepth, FenvA, FenvD,
            // AMP ENV
            AenvA, AenvD, AenvS, AenvR,
            Count
        };
    }

    // --------------------------------------------------------------- DRUM : couche (WMT)
    namespace LayerP
    {
        enum : int { Switch, Level, Pan, Coarse, Fine, VelLo, VelHi, VelFade, Start, End, Reverse, Gain, Count };
    }

    // --------------------------------------------------------------- PISTE (mixage)
    namespace TrackP
    {
        enum : int
        {
            Level, Pan, RevSend, DlySend,
            ScatterSw,                                        // la piste passe dans le SCATTER
            ArpSw, ArpStyle, ArpRate, ArpOct, ArpGate,        // arpegiateur (pistes de synthe)
            ChordSw, ChordType, ChordInv,                     // accords (pistes de synthe)
            LoopSrc, LoopRecMode,                             // piste LOOPER : source, overdub / remplacement
            Count
        };
    }

    // --------------------------------------------------------------- CLIP (reglages du clip)
    namespace ClipP
    {
        enum : int { StepLen, Scale, Mode, Shuffle, Transpose, Motion, FirstStep, LoopBars, LoopPlay, LoopPitch, Count };
    }

    // --------------------------------------------------------------- GLOBAL (projet + effets)
    namespace GlobalP
    {
        enum : int
        {
            Bpm, ProjLevel,
            RevTime, RevDamp, RevWidth, RevLevel,
            DlyTime, DlyFeedback, DlyHfDamp, DlyLevel,
            InputQtz, PadVelo, NoteOctave, NoteTranspose,
            ScatterType, ScatterDepth,
            ChainSw, ChainStart, ChainEnd,
            Count
        };
    }

    extern const ParamDef toneDefs  [ToneP::Count];
    extern const ParamDef* const partialDefs;   // ParamDef[PartialP::Count]
    extern const ParamDef drumDefs  [DrumP::Count];
    extern const ParamDef layerDefs [LayerP::Count];
    extern const ParamDef trackDefs [TrackP::Count];
    extern const ParamDef clipDefs  [ClipP::Count];
    extern const ParamDef globalDefs[GlobalP::Count];

    // Duree d'un pas en noires pour chaque Scale
    double scaleToQuarters (int scaleIndex);
    // Duree d'une note de delay / LFO en noires
    double noteValueToQuarters (int index);
    extern const char* const noteValueNames[];
    constexpr int kNumChordTypes = 14;
    int chordIntervals (int type, int* out);   // renvoie le nombre de notes (max 4)
    constexpr int kNumScatterTypes = 10;
    constexpr int kNumScenes = 16;
    extern const char* const scatterTypeNames[];
    constexpr int kNumNoteValues = 12;

    // Bloc de parametres a valeurs entieres, lisibles depuis le thread audio
    template <int N>
    struct ParamBlock
    {
        std::array<std::atomic<int>, (size_t) N> v;

        void reset (const ParamDef* defs)
        {
            for (int i = 0; i < N; ++i)
                v[(size_t) i].store (defs[i].def, std::memory_order_relaxed);
        }

        int get (int i) const noexcept { return v[(size_t) i].load (std::memory_order_relaxed); }

        void set (const ParamDef* defs, int i, int value) noexcept
        {
            v[(size_t) i].store (juce::jlimit (defs[i].min, defs[i].max, value), std::memory_order_relaxed);
        }

        void copyFrom (const ParamBlock& o) noexcept
        {
            for (int i = 0; i < N; ++i)
                v[(size_t) i].store (o.get (i), std::memory_order_relaxed);
        }
    };
}
