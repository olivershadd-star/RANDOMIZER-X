#pragma once

#include "Core/Project.h"
#include "DSP/Dsp.h"

// Moteur de la piste DRUM : 16 instruments, jusqu'a 3 couches de samples (WMT)
// par instrument, avec fondu selon la velocite, enveloppes de pitch, de filtre
// et d'ampli, Voice MULTI/SINGLE et Env Mode NO-SUS/SUSTAIN.

namespace mcr7
{
    class DrumEngine
    {
    public:
        void prepare (double sampleRate);
        void update (const Track& track);
        void trigger (int inst, int velocity);
        void release (int inst);   // fin de note (Env Mode SUSTAIN)
        void kill();
        void render (float* L, float* R, int start, int n);

    private:
        struct Layer
        {
            bool active = false;
            const SampleData* sample = nullptr;
            double pos = 0.0, startPos = 0.0, endPos = 0.0;
            double baseInc = 1.0;     // sans enveloppe de pitch
            bool reverse = false;
            float gainL = 0.0f, gainR = 0.0f;
        };

        struct Voice
        {
            bool active = false;
            int inst = 0;
            uint32_t age = 0, samples = 0;
            std::array<Layer, kNumLayers> layers;
            dsp::Adsr aenv;
            bool sustainMode = false, endless = false;
            float penvDepth = 0.0f, penvAttack = 1.0f, penvDecay = 1.0f;   // en sample^-1
            float fenvDepth = 0.0f, fenvAttack = 1.0f, fenvDecay = 1.0f;
            int fltType = 0;
            bool steep = false;
            float cutoff = 1023.0f, q = 0.7f;
            dsp::Tvf filterL, filterR;
            float fade = 1.0f;
            bool choking = false;
            float pitchMul = 1.0f;
            int ctrl = 0;
        };

        void controlUpdate (Voice& v);

        std::array<Voice, kDrumVoices> voices;
        const Track* track = nullptr;
        double sr = 48000.0;
        uint32_t ageCounter = 0;
    };
}
