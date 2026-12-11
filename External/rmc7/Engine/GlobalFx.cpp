#include "GlobalFx.h"

namespace mcr7
{
    void GlobalFx::prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        reverb.setSampleRate (sampleRate);
        rvL.assign ((size_t) maxBlock, 0.0f);
        rvR.assign ((size_t) maxBlock, 0.0f);
        dlSize = (int) (sampleRate * 4.0) + 4;   // jusqu'a 4 s
        dlBufL.assign ((size_t) dlSize, 0.0f);
        dlBufR.assign ((size_t) dlSize, 0.0f);
        reset();
    }

    void GlobalFx::reset()
    {
        reverb.reset();
        std::fill (dlBufL.begin(), dlBufL.end(), 0.0f);
        std::fill (dlBufR.begin(), dlBufR.end(), 0.0f);
        dlWrite = 0;
        lpL = lpR = 0.0f;
    }

    void GlobalFx::update (const Project& pr, double bpm)
    {
        const auto& g = pr.global;

        juce::Reverb::Parameters rp;
        rp.roomSize   = 0.3f + 0.69f * (float) g.get (GlobalP::RevTime) / 127.0f;
        rp.damping    = (float) g.get (GlobalP::RevDamp) / 127.0f;
        rp.width      = (float) g.get (GlobalP::RevWidth) / 127.0f;
        rp.wetLevel   = 1.0f;
        rp.dryLevel   = 0.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        const float rl = (float) g.get (GlobalP::RevLevel) / 127.0f;
        revLevel = rl * rl * 0.9f;
        const float dl = (float) g.get (GlobalP::DlyLevel) / 127.0f;
        dlyLevel = dl * dl;

        const double q = noteValueToQuarters (g.get (GlobalP::DlyTime));
        dlTimeSamples = (float) juce::jlimit (1.0, (double) dlSize - 2.0, q * 60.0 / juce::jmax (20.0, bpm) * sr);
        feedback = 0.92f * (float) g.get (GlobalP::DlyFeedback) / 127.0f;
        damp = 0.05f + 0.9f * (1.0f - (float) g.get (GlobalP::DlyHfDamp) / 127.0f);
    }

    void GlobalFx::process (const float* revL, const float* revR, const float* dlyL, const float* dlyR,
                            float* outL, float* outR, int n)
    {
        // ---- Reverb
        if ((int) rvL.size() < n)
        {
            rvL.resize ((size_t) n); rvR.resize ((size_t) n);
        }
        std::copy (revL, revL + n, rvL.begin());
        std::copy (revR, revR + n, rvR.begin());
        reverb.processStereo (rvL.data(), rvR.data(), n);

        // ---- Delay stereo (temps synchronise au tempo)
        for (int i = 0; i < n; ++i)
        {
            dlTimeSmoothed += 0.0005f * (dlTimeSamples - dlTimeSmoothed);
            float readPos = (float) dlWrite - dlTimeSmoothed;
            while (readPos < 0.0f) readPos += (float) dlSize;
            const int i0 = (int) readPos;
            const int i1 = (i0 + 1) % dlSize;
            const float fr = readPos - (float) i0;
            const float yl = dlBufL[(size_t) i0] + fr * (dlBufL[(size_t) i1] - dlBufL[(size_t) i0]);
            const float yr = dlBufR[(size_t) i0] + fr * (dlBufR[(size_t) i1] - dlBufR[(size_t) i0]);

            lpL += damp * (yl - lpL);
            lpR += damp * (yr - lpR);

            dlBufL[(size_t) dlWrite] = dlyL[i] + lpL * feedback;
            dlBufR[(size_t) dlWrite] = dlyR[i] + lpR * feedback;
            dlWrite = (dlWrite + 1) % dlSize;

            outL[i] += rvL[(size_t) i] * revLevel + yl * dlyLevel;
            outR[i] += rvR[(size_t) i] * revLevel + yr * dlyLevel;
        }
    }
}
