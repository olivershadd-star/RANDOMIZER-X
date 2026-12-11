#include "DrumEngine.h"

namespace mcr7
{
    using namespace dsp;

    namespace
    {
        inline float tsec (int v) { return v <= 0 ? 0.0f : timeFrom1023 (v); }
    }

    void DrumEngine::prepare (double sampleRate)
    {
        sr = sampleRate;
        kill();
    }

    void DrumEngine::update (const Track& t)
    {
        track = &t;
    }

    void DrumEngine::kill()
    {
        for (auto& v : voices)
            v.active = false;
    }

    void DrumEngine::trigger (int inst, int velocity)
    {
        if (track == nullptr || ! juce::isPositiveAndBelow (inst, kDrumInsts))
            return;

        velocity = juce::jlimit (1, 127, velocity);
        const auto& in = track->insts[(size_t) inst];
        const auto& pp = in.p;
        const float fsr = (float) sr;

        // Mute group : coupe les autres instruments du meme groupe
        const int grp = pp.get (DrumP::MuteGrp);
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const bool sameGroup = grp > 0 && v.inst != inst && track->insts[(size_t) v.inst].p.get (DrumP::MuteGrp) == grp;
            const bool single = v.inst == inst && pp.get (DrumP::VoiceMode) == Choices::VoiceSingle;
            if (sameGroup || single)
                v.choking = true;
        }

        // Choix d'une voix
        Voice* voice = nullptr;
        for (auto& v : voices)
            if (! v.active) { voice = &v; break; }
        if (voice == nullptr)
        {
            voice = &voices[0];
            for (auto& v : voices)
                if (v.age < voice->age) voice = &v;
        }
        auto& v = *voice;

        // Reglages communs de l'instrument
        const float sens = (float) pp.get (DrumP::VelSens) / 127.0f;
        const float velGain = 1.0f - sens * (1.0f - (float) velocity / 127.0f);
        const float lvl = (float) pp.get (DrumP::Level) / 127.0f;
        const float instGain = lvl * lvl * velGain * 0.5f;
        const double instSemis = pp.get (DrumP::Coarse) + pp.get (DrumP::Fine) / 100.0;

        // Couches (WMT)
        bool any = false;
        for (int l = 0; l < kNumLayers; ++l)
        {
            auto& ly = v.layers[(size_t) l];
            ly.active = false;
            const auto& src = in.layers[(size_t) l];
            const SampleData* s = src.sample.load (std::memory_order_acquire);
            const auto& lp = src.p;
            if (s == nullptr || lp.get (LayerP::Switch) == 0 || s->buffer.getNumSamples() < 4)
                continue;

            // fenetre de velocite avec fondu
            const int lo = lp.get (LayerP::VelLo), hi = lp.get (LayerP::VelHi), fade = lp.get (LayerP::VelFade);
            float xf = 1.0f;
            if (velocity < lo)      xf = fade > 0 ? 1.0f - (float) (lo - velocity) / (float) fade : 0.0f;
            else if (velocity > hi) xf = fade > 0 ? 1.0f - (float) (velocity - hi) / (float) fade : 0.0f;
            if (xf <= 0.0f) continue;

            const int len = s->buffer.getNumSamples();
            double a = juce::jlimit (0.0, 1.0, lp.get (LayerP::Start) / 1000.0) * (len - 2);
            double b = juce::jlimit (0.0, 1.0, lp.get (LayerP::End) / 1000.0) * (len - 2);
            if (b <= a + 2.0) continue;

            ly.active = true;
            ly.sample = s;
            ly.reverse = lp.get (LayerP::Reverse) == 1;
            ly.startPos = a;
            ly.endPos = b;
            ly.pos = ly.reverse ? b : a;
            const double semis = instSemis + lp.get (LayerP::Coarse) + lp.get (LayerP::Fine) / 100.0;
            ly.baseInc = std::pow (2.0, semis / 12.0) * s->sampleRate / sr;

            const float ll = (float) lp.get (LayerP::Level) / 127.0f;
            const float g = instGain * ll * ll * xf * juce::Decibels::decibelsToGain ((float) lp.get (LayerP::Gain));
            const float pan = juce::jlimit (-1.0f, 1.0f, ((float) pp.get (DrumP::Pan) + (float) lp.get (LayerP::Pan)) / 64.0f);
            const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            ly.gainL = g * std::cos (angle) * 1.4142f;
            ly.gainR = g * std::sin (angle) * 1.4142f;
            any = true;
        }

        if (! any)
            return;

        v.active = true;
        v.inst = inst;
        v.age = ++ageCounter;
        v.samples = 0;
        v.fade = 1.0f;
        v.choking = false;
        v.ctrl = 0;

        // Enveloppe d'ampli
        v.sustainMode = pp.get (DrumP::EnvMode) == Choices::EnvSustain;
        const int decay = pp.get (DrumP::AenvD);
        v.endless = ! v.sustainMode && decay >= 1023;   // NO-SUS + Decay 1023 : tout le sample
        const float sus = v.sustainMode ? (float) pp.get (DrumP::AenvS) / 1023.0f : 0.0f;
        v.aenv.set (tsec (pp.get (DrumP::AenvA)), v.endless ? 100000.0f : tsec (decay) * 0.5f, v.endless ? 1.0f : sus,
                    tsec (pp.get (DrumP::AenvR)), fsr);
        v.aenv.noteOn (true);

        // Enveloppes de pitch et de filtre (attaque / decroissance)
        v.penvDepth  = (float) pp.get (DrumP::PenvDepth);
        v.penvAttack = 1.0f / juce::jmax (1.0f, tsec (pp.get (DrumP::PenvA)) * fsr);
        v.penvDecay  = 1.0f / juce::jmax (1.0f, tsec (pp.get (DrumP::PenvD)) * fsr);
        v.fenvDepth  = (float) pp.get (DrumP::FenvDepth) / 63.0f * 6.0f;
        v.fenvAttack = 1.0f / juce::jmax (1.0f, tsec (pp.get (DrumP::FenvA)) * fsr);
        v.fenvDecay  = 1.0f / juce::jmax (1.0f, tsec (pp.get (DrumP::FenvD)) * fsr);

        // Filtre
        v.fltType = pp.get (DrumP::FltType);
        v.steep = pp.get (DrumP::FltSlope) == 1;
        v.cutoff = (float) pp.get (DrumP::Cutoff);
        const float r = (float) pp.get (DrumP::Reso) / 1023.0f;
        v.q = 0.6f + 12.0f * r * r;
        if (v.fltType == Choices::FLpf && pp.get (DrumP::Cutoff) >= 1023 && pp.get (DrumP::Reso) == 0 && v.fenvDepth == 0.0f)
            v.fltType = Choices::FOff;   // filtre grand ouvert : on l'evite
        v.filterL.reset();
        v.filterR.reset();
    }

    void DrumEngine::release (int inst)
    {
        for (auto& v : voices)
            if (v.active && v.inst == inst && v.sustainMode)
                v.aenv.noteOff();
    }

    // valeur d'une enveloppe attaque / decroissance a partir du temps ecoule
    static inline float adValue (uint32_t samples, float attackInc, float decayInc)
    {
        const float a = (float) samples * attackInc;
        if (a < 1.0f) return a;
        const float d = 1.0f - ((float) samples - 1.0f / attackInc) * decayInc;
        return juce::jmax (0.0f, d);
    }

    void DrumEngine::controlUpdate (Voice& v)
    {
        if (v.penvDepth != 0.0f)
            v.pitchMul = std::pow (2.0f, v.penvDepth * adValue (v.samples, v.penvAttack, v.penvDecay) / 12.0f);
        else
            v.pitchMul = 1.0f;

        if (v.fltType != Choices::FOff)
        {
            const float oct = v.fenvDepth * adValue (v.samples, v.fenvAttack, v.fenvDecay);
            const float hz = cutoffHzFrom1023 (v.cutoff) * std::pow (2.0f, oct);
            v.filterL.set (hz, v.q, (float) sr);
            v.filterR.set (hz, v.q, (float) sr);
        }
    }

    void DrumEngine::render (float* L, float* R, int start, int n)
    {
        const float chokeCoef = std::exp (-1.0f / (0.004f * (float) sr)); // ~4 ms

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            for (int i = start; i < start + n; ++i)
            {
                if (v.ctrl-- <= 0)
                {
                    controlUpdate (v);
                    v.ctrl = 16;
                }

                float sl = 0.0f, sr2 = 0.0f;
                bool anyLayer = false;
                for (auto& ly : v.layers)
                {
                    if (! ly.active) continue;
                    const auto& buf = ly.sample->buffer;
                    const int idx = (int) ly.pos;
                    if ((! ly.reverse && ly.pos >= ly.endPos) || (ly.reverse && ly.pos <= ly.startPos) || idx < 0 || idx >= buf.getNumSamples() - 1)
                    {
                        ly.active = false;
                        continue;
                    }
                    anyLayer = true;

                    const float frac = (float) (ly.pos - idx);
                    const float* d0 = buf.getReadPointer (0);
                    const float* d1 = buf.getNumChannels() > 1 ? buf.getReadPointer (1) : d0;
                    const float a = d0[idx] + frac * (d0[idx + 1] - d0[idx]);
                    const float b = d1[idx] + frac * (d1[idx + 1] - d1[idx]);
                    sl += a * ly.gainL;
                    sr2 += b * ly.gainR;

                    const double inc = ly.baseInc * v.pitchMul;
                    ly.pos += ly.reverse ? -inc : inc;
                }

                if (! anyLayer)
                {
                    v.active = false;
                    break;
                }

                if (v.fltType != Choices::FOff)
                {
                    sl = v.filterL.process (v.fltType, v.steep, sl);
                    sr2 = v.filterR.process (v.fltType, v.steep, sr2);
                }

                const float e = v.aenv.process();
                if (v.choking) v.fade *= chokeCoef;
                const float a = e * v.fade;

                L[i] += sl * a;
                R[i] += sr2 * a;
                ++v.samples;

                const bool envDone = ! v.aenv.isActive()
                                  || (v.aenv.stage >= dsp::Adsr::Decay && v.aenv.sustain <= 0.0f && e < 1.0e-4f);
                if (envDone || v.fade < 1.0e-4f)
                {
                    v.active = false;
                    break;
                }
            }
        }
    }
}
