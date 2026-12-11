#pragma once

#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Core/Project.h"

// Effets globaux (TOTAL EFFECTS) de la v0.1 : REVERB et DELAY en envoi.
// Le Multi FX, le compresseur et l'EQ arrivent dans les versions suivantes.

namespace mcr7
{
    class GlobalFx
    {
    public:
        void prepare (double sampleRate, int maxBlock);
        void update (const Project& project, double bpm);
        void reset();

        // revL/revR et dlyL/dlyR = bus d'envoi ; le resultat est ajoute a outL/outR
        void process (const float* revL, const float* revR, const float* dlyL, const float* dlyR,
                      float* outL, float* outR, int n);

    private:
        juce::Reverb reverb;
        std::vector<float> rvL, rvR;
        std::vector<float> dlBufL, dlBufR;
        int dlWrite = 0, dlSize = 1;
        double sr = 48000.0;
        float dlTimeSamples = 1000.0f, dlTimeSmoothed = 1000.0f;
        float feedback = 0.4f, damp = 0.3f, revLevel = 0.7f, dlyLevel = 0.7f;
        float lpL = 0.0f, lpR = 0.0f;
    };
}
