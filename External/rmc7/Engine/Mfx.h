#pragma once

#include <vector>
#include "Core/Project.h"
#include "DSP/Dsp.h"

// MULTI FX (MFX) du MCR7 : premiere serie d'effets "qui sculptent le son".
// Chaque Tone, chaque Kit et le MULTI FX global ont un emplacement MFX :
// un type + 10 parametres dont le sens depend du type (comme sur la machine).

namespace mcr7
{
    namespace Mfx
    {
        enum Type
        {
            Thru, SuperFilter, MultiModeFilter, StepFilter, Isolator,
            Overdrive, Distortion, Fuzz, HmsDistortion, Saturator, WarmSaturator,
            BitCrusher, LofiCompress,
            Delay, TapeEcho, ReverseDelay,
            DjfxLooper, BpmLooper, Slicer, RingMod,
            NumTypes
        };

        struct TypeInfo
        {
            const char* name;
            int numParams;
            ParamDef params[kMfxParams];
            int prm, depth;   // parametres pilotes par FX PRM et FX DEPTH
        };

        const TypeInfo& info (int type);
        const char* const* typeNames();

        // remet les parametres par defaut du type
        void setType (MfxSlot& slot, int type);
        void setParam (MfxSlot& slot, int index, int value);
    }

    class MfxUnit
    {
    public:
        void prepare (double sampleRate);
        void reset();

        // ppq = position au debut du bloc, spq = samples par noire
        void process (float* L, float* R, int n, const MfxSlot& slot, double bpm, double ppq, double spq);

    private:
        void processSample (float& l, float& r);

        int type = -1;
        int p[kMfxParams] {};
        double sr = 48000.0, bpmNow = 120.0, ppqNow = 0.0, spqNow = 24000.0;

        // etats des differents effets
        dsp::Svf svf[2][3];
        dsp::Ladder ladder[2];
        float lp1[2] {}, lp2[2] {}, lp3[2] {}, hp1[2] {}, held[2] {};
        float smoothCut = 0.0f, env = 0.0f;
        int holdCount = 0;
        double lfoPhase = 0.0, ringPhase = 0.0, wowPhase = 0.0;
        int ctrl = 0;

        std::vector<float> bufL, bufR;   // delays et loopers (4 s)
        int bufSize = 1, writePos = 0;
        float delaySmooth = 0.0f;

        // loopers
        bool looping = false;
        int loopLen = 1, loopFill = 0, loopStart = 0;
        double loopPos = 0.0;
        float loopFade = 0.0f;

        // reverse delay
        int revCount = 0;

        juce::Random rng;
    };
}
