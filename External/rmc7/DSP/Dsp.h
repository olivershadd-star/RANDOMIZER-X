#pragma once

#include <cmath>
#include <cstdint>
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>

// Briques DSP du MCR7 : oscillateurs analogiques virtuels, filtre,
// enveloppes, LFO. Ecrit pour rester leger (aucune allocation dans l'audio).

namespace mcr7::dsp
{
    constexpr double kTwoPi = juce::MathConstants<double>::twoPi;

    // Conversions de plages Roland (0-1023) vers des unites physiques
    inline float timeFrom1023 (int v)         // 1 ms .. 10 s (exponentiel)
    {
        return 0.001f * std::pow (10000.0f, (float) v / 1023.0f);
    }

    inline float cutoffHzFrom1023 (float v)   // 20 Hz .. 20 kHz
    {
        return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1023.0f, v) / 1023.0f);
    }

    inline float lfoHzFrom1023 (int v)        // 0.05 Hz .. 40 Hz
    {
        return 0.05f * std::pow (800.0f, (float) v / 1023.0f);
    }

    inline float midiToHz (float note)
    {
        return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f);
    }

    // ------------------------------------------------------------ PolyBLEP
    inline float polyBlep (float t, float dt)
    {
        if (t < dt)        { t /= dt;          return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    // ------------------------------------------------------------ Oscillateur VA
    // Formes : SAW, SQR, TRI, SIN, RAMP, JUNO, TRI2, TRI3, SIN2
    struct VaOsc
    {
        float phase = 0.0f;
        float triState = 0.0f;

        void reset (float p = 0.0f) { phase = p; triState = 0.0f; }

        float process (int wave, float inc, float pw)
        {
            const float t = phase;
            float out = 0.0f;

            auto saw = [&]
            {
                return 2.0f * t - 1.0f - polyBlep (t, inc);
            };
            auto pulse = [&] (float width)
            {
                float v = t < width ? 1.0f : -1.0f;
                v += polyBlep (t, inc);
                float t2 = t - width; if (t2 < 0.0f) t2 += 1.0f;
                v -= polyBlep (t2, inc);
                return v;
            };
            auto tri = [&]
            {
                return 1.0f - 4.0f * std::abs (t - 0.5f);
            };

            switch (wave)
            {
                case 0: out = saw(); break;                                    // SAW
                case 1: out = pulse (pw); break;                               // SQR
                case 2: out = -tri(); break;                                   // TRI
                case 3: out = (float) std::sin (kTwoPi * t); break;            // SIN
                case 4: out = -saw(); break;                                   // RAMP
                case 5: out = 0.6f * saw() + 0.45f * pulse (pw); break;        // JUNO : scie + impulsion
                case 6: out = juce::jlimit (-1.0f, 1.0f, -1.5f * tri()); break; // TRI2 : triangle ecrete
                case 7: { const float x = -tri(); out = x * x * x; break; }    // TRI3 : triangle creuse
                case 8: out = (float) (0.8 * std::sin (kTwoPi * t) + 0.35 * std::sin (2.0 * kTwoPi * t)); break; // SIN2
                default: break;
            }

            phase += inc;
            if (phase >= 1.0f) phase -= 1.0f;
            return out;
        }
    };

    // ------------------------------------------------------------ SuperSAW (7 scies desaccordees)
    struct SuperSaw
    {
        float phases[7] {};

        void reset (juce::Random& rng)
        {
            for (auto& p : phases) p = rng.nextFloat();
        }

        float process (float inc, float detune)
        {
            static const float spread[7] = { 0.0f, -0.11f, 0.11f, -0.063f, 0.063f, -0.019f, 0.019f };
            const float amount = detune * detune * 0.9f;
            float sum = 0.0f;
            for (int i = 0; i < 7; ++i)
            {
                const float dt = inc * (1.0f + spread[i] * amount);
                float& p = phases[i];
                sum += (2.0f * p - 1.0f - polyBlep (p, dt)) * (i == 0 ? 1.0f : 0.75f);
                p += dt;
                if (p >= 1.0f) p -= 1.0f;
            }
            return sum * 0.28f;
        }
    };

    // ------------------------------------------------------------ Filtre SVF (Cytomic / TPT)
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

        void reset() { ic1 = ic2 = 0.0f; }

        void set (float hz, float q, float sampleRate)
        {
            hz = juce::jlimit (16.0f, sampleRate * 0.46f, hz);
            g = std::tan (juce::MathConstants<float>::pi * hz / sampleRate);
            k = 1.0f / q;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        // renvoie lp, bp, hp
        inline void process (float x, float& lp, float& bp, float& hp)
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
    };

    // Filtre de type TVF : OFF, LPF, BPF, HPF, PKG ; -12 ou -24 dB
    struct Tvf
    {
        Svf a, b;

        void reset() { a.reset(); b.reset(); }

        void set (float hz, float q, float sr)
        {
            a.set (hz, q, sr);
            b.set (hz, 0.7071f, sr);
        }

        inline float process (int type, bool steep, float x)
        {
            if (type == 0)
                return x;

            float lp, bp, hp;
            a.process (x, lp, bp, hp);
            float y = 0.0f;
            switch (type)
            {
                case 1: y = lp; break;
                case 2: y = bp; break;
                case 3: y = hp; break;
                case 4: y = x + 2.0f * bp; break;   // PKG : bosse a la frequence de coupure
                default: y = x; break;
            }

            if (steep && type != 4)
            {
                float lp2, bp2, hp2;
                b.process (y, lp2, bp2, hp2);
                y = type == 1 ? lp2 : (type == 2 ? bp2 : hp2);
            }
            return y;
        }
    };

    // ------------------------------------------------------------ Enveloppe ADSR
    struct Adsr
    {
        enum Stage { Idle, Attack, Decay, Sustain, Release };
        Stage stage = Idle;
        float value = 0.0f;
        float attackInc = 0.0f, decayCoef = 0.0f, releaseCoef = 0.0f, sustain = 1.0f;

        void set (float a, float d, float s, float r, float sr)
        {
            attackInc   = 1.0f / juce::jmax (1.0f, a * sr);
            decayCoef   = std::exp (-4.6f / juce::jmax (1.0f, d * sr));   // -40 dB sur la duree
            releaseCoef = std::exp (-4.6f / juce::jmax (1.0f, r * sr));
            sustain     = s;
        }

        void noteOn (bool retrigger)
        {
            if (retrigger) value = 0.0f;
            stage = Attack;
        }

        void noteOff() { if (stage != Idle) stage = Release; }
        void kill()    { stage = Idle; value = 0.0f; }
        bool isActive() const { return stage != Idle; }

        inline float process()
        {
            switch (stage)
            {
                case Attack:
                    value += attackInc;
                    if (value >= 1.0f) { value = 1.0f; stage = Decay; }
                    break;
                case Decay:
                    value = sustain + (value - sustain) * decayCoef;
                    if (std::abs (value - sustain) < 1.0e-4f) { value = sustain; stage = Sustain; }
                    break;
                case Sustain:
                    value = sustain;
                    break;
                case Release:
                    value *= releaseCoef;
                    if (value < 1.0e-4f) { value = 0.0f; stage = Idle; }
                    break;
                case Idle:
                default:
                    break;
            }
            return value;
        }
    };

    // ------------------------------------------------------------ LFO
    // Formes : SIN, TRI, SAW-UP, SAW-DW, SQR, RND (lisse), S&H
    struct Lfo
    {
        float phase = 0.0f;
        float held = 0.0f, from = 0.0f, to = 0.0f;
        juce::Random rng;

        void reset (float p = 0.0f) { phase = p; held = from = to = 0.0f; }

        // avance de "inc" cycles et renvoie une valeur -1..1
        inline float process (int wave, float inc)
        {
            float out = 0.0f;
            const float t = phase;
            switch (wave)
            {
                case 0: out = (float) std::sin (kTwoPi * t); break;
                case 1: out = 1.0f - 4.0f * std::abs (t - 0.5f); out = -out; break;
                case 2: out = 2.0f * t - 1.0f; break;
                case 3: out = 1.0f - 2.0f * t; break;
                case 4: out = t < 0.5f ? 1.0f : -1.0f; break;
                case 5: out = from + (to - from) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t)); break;
                case 6: out = held; break;
                default: break;
            }

            phase += inc;
            if (phase >= 1.0f)
            {
                phase -= std::floor (phase);
                held = rng.nextFloat() * 2.0f - 1.0f;
                from = to;
                to = rng.nextFloat() * 2.0f - 1.0f;
            }
            return out;
        }
    };

    // ------------------------------------------------------------ Enveloppe Roland (T1-T4 / L0-L4)
    // Attaque : L0 -> L1 en T1, L1 -> L2 en T2, L2 -> L3 en T3, maintien sur L3,
    // relachement : vers L4 en T4. Les niveaux sont normalises (-1..1 ou 0..1).
    struct MultiEnv
    {
        float level[5] {};
        float rate[4] {};      // increment par sample de chaque segment (0..1 par segment)
        int seg = -1;          // -1 = inactive, 0..2 = segments, 3 = maintien, 4 = relachement, 5 = fin
        float pos = 0.0f;      // avancement dans le segment
        float from = 0.0f;     // valeur de depart du segment
        float value = 0.0f;

        void set (const float* l, const float* t, float sr)
        {
            for (int i = 0; i < 5; ++i) level[i] = l[i];
            for (int i = 0; i < 4; ++i) rate[i] = t[i] <= 0.0005f ? 1.0f : 1.0f / (t[i] * sr);
        }

        void noteOn()
        {
            seg = 0; pos = 0.0f;
            from = value = level[0];
        }

        void noteOff()
        {
            if (seg >= 0 && seg < 4) { seg = 4; pos = 0.0f; from = value; }
        }

        bool finished() const { return seg == 5 || seg < 0; }
        bool isReleasing() const { return seg >= 4; }

        inline float process()
        {
            if (seg < 0 || seg == 5) return value;
            if (seg == 3) { value = level[3]; return value; }

            const int r = seg == 4 ? 3 : seg;
            const float target = seg == 4 ? level[4] : level[seg + 1];
            pos += rate[r];
            if (pos >= 1.0f)
            {
                value = target;
                if (seg == 4) seg = 5;
                else { ++seg; pos = 0.0f; from = value; }
            }
            else
                value = from + (target - from) * pos;
            return value;
        }
    };

    // ------------------------------------------------------------ Filtre "ladder" 4 poles (Zavalishin)
    // Sorties -12, -18 et -24 dB ; saturation douce en entree.
    struct Ladder
    {
        float s[4] {};
        float G = 0.0f, beta = 1.0f, k = 0.0f, drive = 1.0f;

        void reset() { s[0] = s[1] = s[2] = s[3] = 0.0f; }

        void set (float hz, float reso01, float sr, float resoScale, float drv)
        {
            hz = juce::jlimit (16.0f, sr * 0.45f, hz);
            const float g = std::tan (juce::MathConstants<float>::pi * hz / sr);
            G = g / (1.0f + g);
            beta = 1.0f / (1.0f + g);
            k = 3.95f * resoScale * reso01;
            drive = drv;
        }

        inline float process (float x, int slope)
        {
            const float G2 = G * G, G3 = G2 * G, G4 = G3 * G;
            const float S = G3 * beta * s[0] + G2 * beta * s[1] + G * beta * s[2] + beta * s[3];
            float u = (x * drive - k * S) / (1.0f + k * G4);
            u = std::tanh (u);

            float in = u, y[4];
            for (int i = 0; i < 4; ++i)
            {
                const float v = (in - s[i]) * G;
                y[i] = v + s[i];
                s[i] = y[i] + v;
                in = y[i];
            }
            // compensation du volume quand la resonance monte
            const float comp = 1.0f + 0.5f * k;
            return (slope == 0 ? y[1] : (slope == 1 ? y[2] : y[3])) * comp / drive;
        }
    };

    // ------------------------------------------------------------ Step LFO (jusqu'a 16 pas)
    struct StepLfo
    {
        float phase = 0.0f;    // en pas
        inline float process (const float* values, int len, bool smooth, float stepInc)
        {
            const int i = (int) phase;
            const float frac = phase - (float) i;
            const float a = values[i % len];
            float out = a;
            if (smooth)
            {
                const float b = values[(i + 1) % len];
                out = a + (b - a) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * frac));
            }
            phase += stepInc;
            if (phase >= (float) len) phase -= (float) len * std::floor (phase / (float) len);
            return out;
        }
    };

    // ------------------------------------------------------------ EQ 3 bandes leger (graves / medium / aigus)
    struct Eq3
    {
        float lpLo = 0.0f, lpHi = 0.0f, cLo = 0.0f, cHi = 0.0f;
        float gLo = 0.0f, gMid = 0.0f, gHi = 0.0f;
        bool active = false;

        void set (float lowDb, float midDb, float highDb, float sr)
        {
            cLo = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 250.0f / sr);
            cHi = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 3500.0f / sr);
            gLo = juce::Decibels::decibelsToGain (lowDb) - 1.0f;
            gMid = juce::Decibels::decibelsToGain (midDb) - 1.0f;
            gHi = juce::Decibels::decibelsToGain (highDb) - 1.0f;
            active = lowDb != 0.0f || midDb != 0.0f || highDb != 0.0f;
        }

        inline float process (float x)
        {
            if (! active) return x;
            lpLo += cLo * (x - lpLo);
            lpHi += cHi * (x - lpHi);
            const float low = lpLo, high = x - lpHi, mid = lpHi - lpLo;
            return x + gLo * low + gMid * mid + gHi * high;
        }
    };

    // Lissage simple d'un parametre (evite les craquements)
    struct Smooth
    {
        float current = 0.0f, coef = 0.999f;
        void setTime (float seconds, float sr) { coef = std::exp (-1.0f / juce::jmax (1.0f, seconds * sr)); }
        inline float process (float target) { current = target + (current - target) * coef; return current; }
    };
}
