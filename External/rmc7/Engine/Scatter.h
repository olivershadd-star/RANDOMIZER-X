#pragma once

#include <vector>
#include <cmath>
#include <juce_core/juce_core.h>
#include "Core/Params.h"

// SCATTER : effets de lecture rythmiques cales sur le tempo (repetitions, inversions,
// coupures, ralentissements). Chaque type est un motif de 16 doubles-croches ;
// la profondeur (DEPTH 1-10) decide quelles cases du motif sont actives.

namespace mcr7
{
    class Scatter
    {
    public:
        void prepare (double sampleRate);
        void reset();

        // ppq0 : position (en noires) du premier sample ; spq : samples par noire
        void process (float* L, float* R, int n, double ppq0, double spq, int type, int depth, bool on);

    private:
        enum Kind : int { Thru, Repeat, Reverse, Slow, Gate, TapeStop };

        struct Act
        {
            int kind = Thru;
            double lenQ = 0.0;     // longueur d'une repetition (noires)
            double anchor = 0.0;   // debut de la serie (noires)
            double runQ = 0.25;    // duree de la serie (noires)
            bool operator== (const Act& o) const { return kind == o.kind && lenQ == o.lenQ && anchor == o.anchor; }
        };

        Act actionAt (double ppq, int type, int depth, bool on) const;
        float read (const std::vector<float>& buf, double delaySamples) const;
        void render (const Act& a, double ppq, double spq, float& l, float& r) const;

        std::vector<float> bufL, bufR;
        int size = 1, w = 0;
        double sr = 48000.0;

        Act cur, prev;
        int fade = 0;
        static constexpr int kFade = 128;
        long long cachedStep = -1;
    };
}
