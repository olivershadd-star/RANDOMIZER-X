#pragma once

#include "Core/Project.h"
#include "DSP/Dsp.h"

// Moteur de la piste TONE, organise comme ZEN-Core :
//   un Tone = jusqu'a 4 partials ; chaque partial a son oscillateur, son pitch,
//   son filtre (TVF ou VCF), son ampli, 2 LFO, 2 Step LFO et un EQ.
//   Les paires 1-2 et 3-4 peuvent etre reliees (SYNC, RING, XMOD, XMOD2).

namespace mcr7
{
    class ToneEngine
    {
    public:
        void prepare (double sampleRate);
        void update (const Track& track, double bpm);   // debut de bloc

        void noteOn (int note, int velocity);
        void noteOff (int note);
        void pitchBend (float normalised) { bend = normalised; }
        void modWheel (float v01)   { ctrlModWheel = v01; }
        void aftertouch (float v01) { ctrlAftertouch = v01; }
        void cc74 (float v01)       { ctrlCC74 = v01; }
        void allNotesOff();
        void kill();

        // ajoute le son de la piste dans L/R (start..start+n)
        void render (float* L, float* R, int start, int n);

        bool isSilent() const;

    private:
        struct PartialState
        {
            bool on = false;
            dsp::VaOsc osc;
            dsp::SuperSaw ssaw;
            double pcmPos = 0.0, pcmInc = 0.0;
            bool pcmDone = false;
            dsp::Tvf tvf;
            dsp::Ladder ladder;
            dsp::Svf hpf;
            dsp::MultiEnv aenv, fenv, penv;
            dsp::Lfo lfo1, lfo2;
            dsp::StepLfo st1, st2;
            dsp::Eq3 eq;
            float inc = 0.0f, pw = 0.5f, gainL = 0.0f, gainR = 0.0f;
            float lfo1Inc = 0.0f, lfo2Inc = 0.0f;
            float v1 = 0.0f, v2 = 0.0f, s1 = 0.0f, s2 = 0.0f;   // valeurs des LFO et Step LFO
            float amp1 = 0.0f, ampStep = 0.0f;                  // profondeurs d'ampli (LFO1+2, Step)
            float raw = 0.0f, prevRaw = 0.0f;                    // sortie de l'oscillateur
            float xmod = 0.0f;
            bool hpfOn = false;
        };

        struct Voice
        {
            bool active = false;
            int note = 60, vel = 100;
            uint32_t age = 0, samples = 0;
            float pitch = 60.0f, target = 60.0f;
            float detune = 0.0f, pan = 0.0f, uniGain = 1.0f;
            float drift = 0.0f, driftTarget = 0.0f;
            int ctrl = 0;
            std::array<PartialState, kNumPartials> p;
        };

        // reglages derives, calcules une fois par bloc
        struct PartialSnap
        {
            int v[PartialP::Count] {};
            const SampleData* pcm = nullptr;
            float aL[5] {}, aT[4] {}, fL[5] {}, fT[4] {}, pL[5] {}, pT[4] {};
            float steps1[kStepLfoSteps] {}, steps2[kStepLfoSteps] {};
            float stepInc1 = 0.0f, stepInc2 = 0.0f;
            float lfoHz1 = 1.0f, lfoHz2 = 1.0f;
            float delay1 = 0.0f, delay2 = 0.0f;   // en samples
        };

        void startVoice (Voice& v, int note, int velocity, float detune, float pan, float gain, bool retrigger);
        void controlUpdate (Voice& v);
        Voice* freeVoice();
        int  unisonCount() const;

        std::array<Voice, kToneVoices> voices;
        int common[ToneP::Count] {};
        std::array<PartialSnap, kNumPartials> ps;

        double sr = 48000.0, tempo = 120.0;
        uint32_t ageCounter = 0;
        float bend = 0.0f, ctrlModWheel = 0.0f, ctrlAftertouch = 0.0f, ctrlCC74 = 0.0f;
        juce::Random rng;

        std::array<int, 16> held {};
        int numHeld = 0;

        float levelGain = 1.0f, glideCoef = 0.0f;
        bool mono = false;
    };
}
