#include "Mfx.h"

namespace mcr7
{
    namespace
    {
        const char* const offOn[]     = { "OFF", "ON" };
        const char* const sfTypes[]   = { "LPF", "BPF", "HPF", "NOTCH" };
        const char* const sfSlopes[]  = { "-12dB", "-24dB", "-36dB" };
        const char* const lfoWaves[]  = { "TRI", "SQR", "SIN", "SAW-UP", "SAW-DW" };
        const char* const mmTypes[]   = { "LPF", "HPF", "BPF", "LADDER" };
        const char* const stTypes[]   = { "LPF", "BPF", "HPF" };
        const char* const satTypes[]  = { "SOFT", "TAPE", "TUBE" };
        const char* const loopLens[]  = { "1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR" };
        const double loopLenQ[]       = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0 };

        constexpr Fmt N = Fmt::Number, S = Fmt::Signed, C = Fmt::Choice;

        ParamDef P (const char* name, int mn, int mx, int df, Fmt f = N, const char* const* ch = nullptr)
        {
            return { "", name, "MFX", mn, mx, df, f, ch };
        }

        ParamDef level() { return P ("Level", 0, 127, 100); }

        // Motifs du STEP FILTER (16 pas, 0..1) et du SLICER (16 pas, 0/1)
        const float stepPatterns[8][16] = {
            { 1, .2f, .6f, .2f, 1, .2f, .6f, .2f, 1, .2f, .6f, .2f, 1, .2f, .6f, .2f },
            { 0, .13f, .26f, .4f, .53f, .66f, .8f, .93f, 1, .86f, .73f, .6f, .46f, .33f, .2f, .06f },
            { 1, 0, 1, 0, .5f, 0, .5f, 0, 1, 0, 1, 0, .5f, 0, .75f, .25f },
            { 1, 1, 0, 0, .7f, .7f, 0, 0, 1, 0, .7f, 0, .4f, .4f, 0, .2f },
            { .2f, .4f, .6f, .8f, 1, .8f, .6f, .4f, .2f, .4f, .6f, .8f, 1, .6f, .3f, 0 },
            { 1, .1f, .1f, 1, .1f, .1f, 1, .1f, 1, .1f, .1f, 1, .1f, .1f, 1, .5f },
            { .9f, .3f, .7f, .1f, .5f, .2f, 1, .4f, .8f, .1f, .6f, .3f, .9f, .2f, .5f, 0 },
            { 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1 },
        };
        const uint16_t slicerPatterns[16] = {
            0xAAAA, 0xEEEE, 0xDDDD, 0xB6B6, 0x9249, 0xF0F0, 0xCCCC, 0xA5A5,
            0x8888, 0xFAFA, 0xB5AD, 0xEDB7, 0x9696, 0xFE7F, 0xC3C3, 0xAB55 };

        std::vector<Mfx::TypeInfo> buildTable()
        {
            using namespace Mfx;
            std::vector<TypeInfo> t ((size_t) NumTypes);
            auto def = [&] (int type, const char* name, std::initializer_list<ParamDef> ps, int prm, int depth)
            {
                auto& ti = t[(size_t) type];
                ti.name = name;
                ti.numParams = (int) ps.size();
                int i = 0;
                for (auto& pd : ps) ti.params[i++] = pd;
                ti.prm = prm; ti.depth = depth;
            };

            def (Thru, "THRU", {}, -1, -1);
            def (SuperFilter, "SUPER FILTER", {
                    P ("Filter Type", 0, 3, 0, C, sfTypes), P ("Slope", 0, 2, 1, C, sfSlopes),
                    P ("Cutoff", 0, 127, 100), P ("Resonance", 0, 127, 30), P ("Gain", 0, 24, 0),
                    P ("Modulation", 0, 1, 0, C, offOn), P ("Mod Wave", 0, 4, 0, C, lfoWaves),
                    P ("Rate (Note)", 0, kNumNoteValues - 1, 8, C, noteValueNames), P ("Mod Depth", 0, 127, 60), level() }, 2, 3);
            def (MultiModeFilter, "MULTI MODE FILTER", {
                    P ("Filter Type", 0, 3, 3, C, mmTypes), P ("Cutoff", 0, 127, 90), P ("Resonance", 0, 127, 50),
                    P ("Drive", 0, 127, 20), level() }, 1, 2);
            def (StepFilter, "STEP FILTER", {
                    P ("Rate (Note)", 0, kNumNoteValues - 1, 2, C, noteValueNames), P ("Pattern", 1, 8, 1),
                    P ("Filter Type", 0, 2, 0, C, stTypes), P ("Cutoff", 0, 127, 40), P ("Depth", 0, 127, 80),
                    P ("Resonance", 0, 127, 60), P ("Attack", 0, 127, 20), level() }, 3, 4);
            def (Isolator, "ISOLATOR", {
                    P ("Low", -60, 4, 0, S), P ("Mid", -60, 4, 0, S), P ("High", -60, 4, 0, S), level() }, 0, 2);
            def (Overdrive, "OVERDRIVE", {
                    P ("Drive", 0, 127, 60), P ("Tone", 0, 127, 64), P ("Level", 0, 127, 90) }, 0, 1);
            def (Distortion, "DISTORTION", {
                    P ("Drive", 0, 127, 80), P ("Tone", 0, 127, 64), P ("Level", 0, 127, 70) }, 0, 1);
            def (Fuzz, "FUZZ", {
                    P ("Drive", 0, 127, 90), P ("Tone", 0, 127, 70), P ("Octave", 0, 127, 0), P ("Level", 0, 127, 70) }, 0, 2);
            def (HmsDistortion, "HMS DISTORTION", {
                    P ("Drive", 0, 127, 90), P ("Low Gain", -12, 12, 4, S), P ("High Gain", -12, 12, 2, S), P ("Level", 0, 127, 60) }, 0, 2);
            def (Saturator, "SATURATOR", {
                    P ("Drive", 0, 127, 60), P ("Type", 0, 2, 0, C, satTypes), P ("Tone", 0, 127, 90),
                    P ("Mix", 0, 127, 127), level() }, 0, 3);
            def (WarmSaturator, "WARM SATURATOR", {
                    P ("Drive", 0, 127, 60), P ("Warmth", 0, 127, 70), P ("Mix", 0, 127, 127), level() }, 0, 1);
            def (BitCrusher, "BIT CRUSHER", {
                    P ("Sample Rate", 0, 127, 60), P ("Bit Down", 0, 20, 8), P ("Filter", 0, 127, 127), level() }, 0, 1);
            def (LofiCompress, "LOFI COMPRESS", {
                    P ("Pre Filter", 0, 127, 127), P ("LoFi Type", 1, 9, 5), P ("Post Filter", 0, 127, 100),
                    P ("Comp", 0, 127, 80), level() }, 1, 3);
            def (Delay, "DELAY", {
                    P ("Sync", 0, 1, 1, C, offOn), P ("Time (ms)", 1, 1300, 300), P ("Time (Note)", 0, kNumNoteValues - 1, 5, C, noteValueNames),
                    P ("Feedback", 0, 98, 40), P ("HF Damp", 0, 127, 64), P ("Mix", 0, 127, 50), level() }, 3, 5);
            def (TapeEcho, "TAPE ECHO", {
                    P ("Time (Note)", 0, kNumNoteValues - 1, 7, C, noteValueNames), P ("Feedback", 0, 98, 50),
                    P ("Wow/Flutter", 0, 127, 30), P ("Tone", 0, 127, 60), P ("Saturation", 0, 127, 40),
                    P ("Mix", 0, 127, 50), level() }, 1, 5);
            def (ReverseDelay, "REVERSE DELAY", {
                    P ("Time (Note)", 0, kNumNoteValues - 1, 8, C, noteValueNames), P ("Feedback", 0, 98, 30),
                    P ("Mix", 0, 127, 64), level() }, 1, 2);
            def (DjfxLooper, "DJFX LOOPER", {
                    P ("Length", 0, 127, 64), P ("Speed", -100, 100, 100, S), P ("Loop", 0, 1, 0, C, offOn), level() }, 0, 2);
            def (BpmLooper, "BPM LOOPER", {
                    P ("Length", 0, 5, 2, C, loopLens), P ("Loop", 0, 1, 0, C, offOn), P ("Reverse", 0, 1, 0, C, offOn), level() }, 0, 1);
            def (Slicer, "SLICER", {
                    P ("Rate (Note)", 0, kNumNoteValues - 1, 2, C, noteValueNames), P ("Pattern", 1, 16, 1),
                    P ("Attack", 0, 127, 20), P ("Depth", 0, 127, 127), level() }, 1, 3);
            def (RingMod, "RING MODULATOR", {
                    P ("Frequency", 0, 127, 60), P ("Balance", 0, 127, 100), level() }, 0, 1);
            return t;
        }

        const std::vector<Mfx::TypeInfo>& table()
        {
            static const auto t = buildTable();
            return t;
        }
    }

    namespace Mfx
    {
        const TypeInfo& info (int type)
        {
            return table()[(size_t) juce::jlimit (0, (int) NumTypes - 1, type)];
        }

        const char* const* typeNames()
        {
            static const char* names[NumTypes];
            static bool done = false;
            if (! done)
            {
                for (int i = 0; i < NumTypes; ++i) names[i] = table()[(size_t) i].name;
                done = true;
            }
            return names;
        }

        void setType (MfxSlot& slot, int type)
        {
            type = juce::jlimit (0, (int) NumTypes - 1, type);
            const auto& ti = info (type);
            for (int i = 0; i < kMfxParams; ++i)
                slot.p[(size_t) i].store (i < ti.numParams ? ti.params[i].def : 0);
            slot.type.store (type);
        }

        void setParam (MfxSlot& slot, int index, int value)
        {
            const auto& ti = info (slot.type.load());
            if (! juce::isPositiveAndBelow (index, ti.numParams)) return;
            slot.p[(size_t) index].store (juce::jlimit (ti.params[index].min, ti.params[index].max, value));
        }
    }

    // ==================================================================== MfxUnit
    void MfxUnit::prepare (double sampleRate)
    {
        sr = sampleRate;
        bufSize = (int) (sr * 4.0) + 8;
        bufL.assign ((size_t) bufSize, 0.0f);
        bufR.assign ((size_t) bufSize, 0.0f);
        reset();
    }

    void MfxUnit::reset()
    {
        for (auto& ch : svf) for (auto& f : ch) f.reset();
        for (auto& l : ladder) l.reset();
        for (int c = 0; c < 2; ++c) lp1[c] = lp2[c] = lp3[c] = hp1[c] = held[c] = 0.0f;
        env = 0.0f; holdCount = 0;
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        writePos = 0;
        looping = false;
        loopFade = 0.0f;
        revCount = 0;
        delaySmooth = 0.0f;
    }

    namespace
    {
        inline float onePoleCoef (float hz, double sr)
        {
            return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jlimit (5.0f, (float) sr * 0.45f, hz) / (float) sr);
        }
        inline float hz127 (int v, float lo = 20.0f, float ratio = 1000.0f)
        {
            return lo * std::pow (ratio, (float) juce::jlimit (0, 127, v) / 127.0f);
        }
        inline float readBuf (const std::vector<float>& b, int size, float pos)
        {
            while (pos < 0.0f) pos += (float) size;
            while (pos >= (float) size) pos -= (float) size;
            const int i0 = (int) pos;
            const int i1 = (i0 + 1) % size;
            const float fr = pos - (float) i0;
            return b[(size_t) i0] + fr * (b[(size_t) i1] - b[(size_t) i0]);
        }
    }

    void MfxUnit::process (float* L, float* R, int n, const MfxSlot& slot, double bpm, double ppq, double spq)
    {
        const int t = slot.type.load (std::memory_order_relaxed);
        if (t != type)
        {
            type = t;
            reset();
        }
        for (int i = 0; i < kMfxParams; ++i) p[i] = slot.get (i);
        bpmNow = juce::jmax (20.0, bpm);
        spqNow = juce::jmax (1.0, spq);

        if (type == Mfx::Thru)
            return;

        for (int i = 0; i < n; ++i)
        {
            ppqNow = ppq + (double) i / spqNow;
            processSample (L[i], R[i]);
        }
    }

    void MfxUnit::processSample (float& l, float& r)
    {
        using namespace Mfx;
        const float fsr = (float) sr;
        float in[2] = { l, r };
        float out[2] = { l, r };

        auto levelGain = [&] (int idx) { return (float) p[idx] / 100.0f; };
        const bool doCtrl = ctrl-- <= 0;
        if (doCtrl) ctrl = 16;

        switch (type)
        {
            // ------------------------------------------------------------ filtres
            case SuperFilter:
            {
                if (doCtrl)
                {
                    float units = (float) p[2];
                    if (p[5] == 1)
                    {
                        const double ph = std::fmod (ppqNow / noteValueToQuarters (p[7]), 1.0);
                        float w = 0.0f;
                        switch (p[6])
                        {
                            case 0: w = 1.0f - 4.0f * (float) std::abs (ph - 0.5); w = -w; break;
                            case 1: w = ph < 0.5 ? 1.0f : -1.0f; break;
                            case 2: w = (float) std::sin (ph * juce::MathConstants<double>::twoPi); break;
                            case 3: w = (float) (2.0 * ph - 1.0); break;
                            default: w = (float) (1.0 - 2.0 * ph); break;
                        }
                        units += w * (float) p[8] * 0.5f;
                    }
                    smoothCut += 0.5f * (units - smoothCut);
                    const float hz = hz127 ((int) juce::jlimit (0.0f, 127.0f, smoothCut));
                    const float q = 0.5f + (float) p[3] / 127.0f * 14.0f;
                    for (int c = 0; c < 2; ++c)
                        for (int k = 0; k < 3; ++k)
                            svf[c][k].set (hz, k == 0 ? q : 0.7071f, fsr);
                }
                const int stages = p[1] + 1;
                const float makeup = juce::Decibels::decibelsToGain ((float) p[4]);
                for (int c = 0; c < 2; ++c)
                {
                    float x = in[c];
                    for (int k = 0; k < stages; ++k)
                    {
                        float lp, bp, hp;
                        svf[c][k].process (x, lp, bp, hp);
                        x = p[0] == 0 ? lp : p[0] == 1 ? bp : p[0] == 2 ? hp : lp + hp;
                    }
                    out[c] = x * makeup;
                }
                out[0] *= levelGain (9); out[1] *= levelGain (9);
                break;
            }

            case MultiModeFilter:
            {
                if (doCtrl)
                {
                    smoothCut += 0.5f * ((float) p[1] - smoothCut);
                    const float hz = hz127 ((int) smoothCut);
                    const float reso = (float) p[2] / 127.0f;
                    for (int c = 0; c < 2; ++c)
                    {
                        svf[c][0].set (hz, 0.5f + reso * 14.0f, fsr);
                        ladder[c].set (hz, reso, fsr, 1.0f, 1.0f + (float) p[3] / 127.0f * 4.0f);
                    }
                }
                const float drive = 1.0f + (float) p[3] / 127.0f * 4.0f;
                for (int c = 0; c < 2; ++c)
                {
                    if (p[0] == 3) out[c] = ladder[c].process (in[c], 2);
                    else
                    {
                        float lp, bp, hp;
                        svf[c][0].process (std::tanh (in[c] * drive) / drive, lp, bp, hp);
                        out[c] = p[0] == 0 ? lp : p[0] == 1 ? hp : bp;
                    }
                }
                out[0] *= levelGain (4); out[1] *= levelGain (4);
                break;
            }

            case StepFilter:
            {
                if (doCtrl)
                {
                    const double steps = ppqNow / noteValueToQuarters (p[0]);
                    const int idx = ((int) std::floor (steps)) & 15;
                    const float target = (float) p[3] + stepPatterns[juce::jlimit (0, 7, p[1] - 1)][idx] * (float) p[4];
                    const float att = 0.05f + 0.95f * (1.0f - (float) p[6] / 127.0f);
                    smoothCut += att * (target - smoothCut);
                    const float hz = hz127 ((int) juce::jlimit (0.0f, 127.0f, smoothCut));
                    for (int c = 0; c < 2; ++c)
                        svf[c][0].set (hz, 0.5f + (float) p[5] / 127.0f * 14.0f, fsr);
                }
                for (int c = 0; c < 2; ++c)
                {
                    float lp, bp, hp;
                    svf[c][0].process (in[c], lp, bp, hp);
                    out[c] = p[2] == 0 ? lp : p[2] == 1 ? bp : hp;
                }
                out[0] *= levelGain (7); out[1] *= levelGain (7);
                break;
            }

            case Isolator:
            {
                const float cLo = onePoleCoef (220.0f, sr), cHi = onePoleCoef (3200.0f, sr);
                auto g = [] (int db) { return db <= -60 ? 0.0f : juce::Decibels::decibelsToGain ((float) db); };
                for (int c = 0; c < 2; ++c)
                {
                    lp1[c] += cLo * (in[c] - lp1[c]);
                    lp2[c] += cHi * (in[c] - lp2[c]);
                    const float low = lp1[c], high = in[c] - lp2[c], mid = in[c] - low - high;
                    out[c] = (low * g (p[0]) + mid * g (p[1]) + high * g (p[2])) * levelGain (3);
                }
                break;
            }

            // ------------------------------------------------------------ distorsions
            case Overdrive:
            case Distortion:
            case Fuzz:
            {
                const float drive = (float) p[0] / 127.0f;
                const float g = type == Overdrive ? 1.0f + drive * 30.0f : 1.0f + drive * drive * 120.0f;
                const float cTone = onePoleCoef (hz127 (p[1], 400.0f, 40.0f), sr);
                const float octave = type == Fuzz ? (float) p[2] / 127.0f : 0.0f;
                const int lvl = type == Fuzz ? 3 : 2;
                const float cHp = onePoleCoef (20.0f, sr);
                for (int c = 0; c < 2; ++c)
                {
                    float x = in[c] * g;
                    if (type == Overdrive)      x = std::tanh (x) * 0.8f;
                    else if (type == Distortion) x = juce::jlimit (-1.0f, 1.0f, x) * 0.7f;
                    else
                    {
                        const float rect = std::tanh (std::abs (in[c]) * g * 2.0f);
                        x = std::tanh (x * 1.5f) * (1.0f - octave) + rect * octave;
                        hp1[c] += cHp * (x - hp1[c]);   // retire le continu cree par le redressement
                        x = (x - hp1[c]) * 0.7f;
                    }
                    lp1[c] += cTone * (x - lp1[c]);
                    // compense la montee de volume due au gain
                    out[c] = lp1[c] / std::sqrt (g) * 1.2f * (float) p[lvl] / 100.0f;
                }
                break;
            }

            case HmsDistortion:
            {
                const float g = 4.0f + (float) p[0] / 127.0f * 200.0f;
                const float cHp = onePoleCoef (120.0f, sr), cLo = onePoleCoef (250.0f, sr), cHi = onePoleCoef (3000.0f, sr);
                const float lowG = juce::Decibels::decibelsToGain ((float) p[1]) - 1.0f;
                const float highG = juce::Decibels::decibelsToGain ((float) p[2]) - 1.0f;
                for (int c = 0; c < 2; ++c)
                {
                    hp1[c] += cHp * (in[c] - hp1[c]);
                    float x = in[c] - hp1[c];
                    x = std::tanh (x * g + 0.25f) - std::tanh (0.25f);
                    x = std::tanh (x * 2.5f) * 0.5f;
                    lp1[c] += cLo * (x - lp1[c]);
                    lp2[c] += cHi * (x - lp2[c]);
                    x = x + lowG * lp1[c] + highG * (x - lp2[c]);
                    lp3[c] += onePoleCoef (7000.0f, sr) * (x - lp3[c]);
                    out[c] = lp3[c] / std::sqrt (g / 4.0f) * (float) p[3] / 100.0f;
                }
                break;
            }

            case Saturator:
            case WarmSaturator:
            {
                const float g = 1.0f + (float) p[0] / 127.0f * 18.0f;
                const bool warm = type == WarmSaturator;
                const float mix = (float) p[warm ? 2 : 3] / 127.0f;
                const float cTone = warm ? onePoleCoef (hz127 (127 - p[1], 1500.0f, 12.0f), sr)
                                         : onePoleCoef (hz127 (p[2], 800.0f, 25.0f), sr);
                const float cHp = onePoleCoef (15.0f, sr);
                for (int c = 0; c < 2; ++c)
                {
                    const float x = in[c] * g;
                    float y;
                    if (warm)
                    {
                        const float t = std::tanh (x);
                        y = t + (float) p[1] / 127.0f * 0.3f * t * t;   // harmoniques paires
                    }
                    else if (p[1] == 0) y = std::tanh (x);
                    else if (p[1] == 1) y = x / (1.0f + std::abs (x));
                    else                y = x > 0.0f ? 1.0f - std::exp (-x) : -(1.0f - std::exp (x)) * 0.8f;

                    hp1[c] += cHp * (y - hp1[c]);
                    y -= hp1[c];
                    lp1[c] += cTone * (y - lp1[c]);
                    y = lp1[c] * 1.3f / std::pow (g, 0.75f);
                    out[c] = (in[c] * (1.0f - mix) + y * mix) * levelGain (warm ? 3 : 4);
                }
                break;
            }

            // ------------------------------------------------------------ lo-fi
            case BitCrusher:
            case LofiCompress:
            {
                int factor, bits;
                if (type == BitCrusher)
                {
                    factor = 1 + (int) ((float) p[0] / 127.0f * (float) p[0] / 127.0f * 63.0f);
                    bits = 24 - p[1];
                }
                else
                {
                    static const int rates[9] = { 1, 2, 2, 3, 4, 4, 6, 8, 12 };
                    static const int depth[9] = { 16, 12, 10, 10, 8, 7, 6, 6, 5 };
                    factor = rates[p[1] - 1];
                    bits = depth[p[1] - 1];
                }
                const float q = std::pow (2.0f, (float) (bits - 1));
                if (holdCount-- <= 0)
                {
                    holdCount = factor - 1;
                    for (int c = 0; c < 2; ++c)
                    {
                        float x = in[c];
                        if (type == LofiCompress)
                        {
                            lp3[c] += onePoleCoef (hz127 (p[0], 200.0f, 100.0f), sr) * (x - lp3[c]);
                            x = lp3[c];
                        }
                        held[c] = std::round (x * q) / q;
                    }
                }
                const float cPost = onePoleCoef (type == BitCrusher ? hz127 (p[2], 300.0f, 70.0f) : hz127 (p[2], 300.0f, 70.0f), sr);
                for (int c = 0; c < 2; ++c)
                {
                    lp1[c] += cPost * (held[c] - lp1[c]);
                    out[c] = lp1[c];
                }
                if (type == LofiCompress)
                {
                    // compresseur simple sur le resultat
                    const float lvl = std::max (std::abs (out[0]), std::abs (out[1]));
                    env += (lvl > env ? 0.01f : 0.0005f) * (lvl - env);
                    const float amount = (float) p[3] / 127.0f;
                    const float thr = 0.25f;
                    float gain = 1.0f;
                    if (env > thr) gain = std::pow (thr / env, amount * 0.75f);
                    const float makeup = 1.0f + amount * 1.5f;
                    out[0] *= gain * makeup; out[1] *= gain * makeup;
                    out[0] *= levelGain (4); out[1] *= levelGain (4);
                }
                else { out[0] *= levelGain (3); out[1] *= levelGain (3); }
                break;
            }

            // ------------------------------------------------------------ delays
            case Delay:
            case TapeEcho:
            {
                const bool tape = type == TapeEcho;
                float timeSamples;
                if (tape)          timeSamples = (float) (noteValueToQuarters (p[0]) * spqNow);
                else if (p[0] == 1) timeSamples = (float) (noteValueToQuarters (p[2]) * spqNow);
                else                timeSamples = (float) p[1] / 1000.0f * fsr;
                timeSamples = juce::jlimit (8.0f, (float) bufSize - 8.0f, timeSamples);
                if (delaySmooth <= 0.0f) delaySmooth = timeSamples;
                delaySmooth += 0.0003f * (timeSamples - delaySmooth);

                float mod = 0.0f;
                if (tape)
                {
                    wowPhase += 1.0 / sr;
                    const float wf = (float) p[2] / 127.0f;
                    mod = wf * (std::sin ((float) (wowPhase * 0.6 * juce::MathConstants<double>::twoPi)) * 0.004f * fsr * 0.25f
                              + std::sin ((float) (wowPhase * 7.0 * juce::MathConstants<double>::twoPi)) * 0.0004f * fsr * 0.25f);
                }

                const float fb = (float) p[tape ? 1 : 3] / 100.0f;
                const float damp = tape ? onePoleCoef (hz127 (p[3], 700.0f, 12.0f), sr)
                                        : onePoleCoef (hz127 (127 - p[4], 1200.0f, 15.0f), sr);
                const float mix = (float) p[5] / 127.0f;
                const float sat = tape ? 1.0f + (float) p[4] / 127.0f * 4.0f : 1.0f;
                for (int c = 0; c < 2; ++c)
                {
                    auto& b = c == 0 ? bufL : bufR;
                    const float y = readBuf (b, bufSize, (float) writePos - delaySmooth - mod);
                    lp1[c] += damp * (y - lp1[c]);
                    float w = in[c] + lp1[c] * fb;
                    if (tape) w = std::tanh (w * sat) / sat;
                    b[(size_t) writePos] = w;
                    out[c] = (in[c] * (1.0f - mix) + y * mix) * levelGain (6);
                }
                writePos = (writePos + 1) % bufSize;
                break;
            }

            case ReverseDelay:
            {
                const int seg = juce::jlimit (64, bufSize / 2 - 8, (int) (noteValueToQuarters (p[0]) * spqNow));
                const float fb = (float) p[1] / 100.0f;
                const float mix = (float) p[2] / 127.0f;
                // lecture a l'envers du segment precedent, avec fenetre triangulaire
                const float pos01 = (float) revCount / (float) seg;
                const float win = juce::jmin (1.0f, juce::jmin (pos01, 1.0f - pos01) * 8.0f);
                for (int c = 0; c < 2; ++c)
                {
                    auto& b = c == 0 ? bufL : bufR;
                    const float y = readBuf (b, bufSize, (float) (writePos - 2 * revCount - 1)) * win;
                    b[(size_t) writePos] = in[c] + y * fb;
                    out[c] = (in[c] * (1.0f - mix) + y * mix) * levelGain (3);
                }
                writePos = (writePos + 1) % bufSize;
                revCount = (revCount + 1) % seg;
                break;
            }

            // ------------------------------------------------------------ loopers (beat repeat)
            case DjfxLooper:
            case BpmLooper:
            {
                const bool djfx = type == DjfxLooper;
                const bool wantLoop = p[djfx ? 2 : 1] == 1;
                const int len = djfx ? juce::jlimit (64, bufSize / 2, (int) (0.01f * std::pow (200.0f, (float) p[0] / 127.0f) * fsr))
                                     : juce::jlimit (64, bufSize / 2, (int) (loopLenQ[juce::jlimit (0, 5, p[0])] * spqNow));

                // l'entree est toujours enregistree (le looper repete ce qui vient de passer)
                bufL[(size_t) writePos] = in[0];
                bufR[(size_t) writePos] = in[1];

                if (wantLoop && ! looping)
                {
                    looping = true;
                    loopLen = len;
                    loopStart = (writePos - len + bufSize) % bufSize;
                    loopPos = 0.0;
                }
                else if (! wantLoop)
                    looping = false;

                loopFade += ((looping ? 1.0f : 0.0f) - loopFade) * 0.005f;

                if (looping || loopFade > 0.001f)
                {
                    const double speed = djfx ? (double) p[1] / 100.0 : (p[2] == 1 ? -1.0 : 1.0);
                    const float lp = (float) std::fmod (loopPos + (double) loopLen * 8.0, (double) loopLen);
                    const float edge = juce::jmin (1.0f, juce::jmin (lp, (float) loopLen - lp) / 64.0f);
                    const float yl = readBuf (bufL, bufSize, (float) loopStart + lp) * edge;
                    const float yr = readBuf (bufR, bufSize, (float) loopStart + lp) * edge;
                    loopPos += speed;
                    out[0] = in[0] * (1.0f - loopFade) + yl * loopFade;
                    out[1] = in[1] * (1.0f - loopFade) + yr * loopFade;
                }
                writePos = (writePos + 1) % bufSize;
                out[0] *= levelGain (3); out[1] *= levelGain (3);
                break;
            }

            // ------------------------------------------------------------ modulation
            case Slicer:
            {
                const double steps = ppqNow / noteValueToQuarters (p[0]);
                const int idx = ((int) std::floor (steps)) & 15;
                const uint16_t pat = slicerPatterns[juce::jlimit (0, 15, p[1] - 1)];
                const float gateOpen = ((pat >> (15 - idx)) & 1) ? 1.0f : 0.0f;
                const float frac = (float) (steps - std::floor (steps));
                const float gate = frac < 0.85f ? gateOpen : 0.0f;
                const float speed = 0.002f + 0.2f * (1.0f - (float) p[2] / 127.0f);
                env += speed * (gate - env);
                const float depth = (float) p[3] / 127.0f;
                const float g = 1.0f - depth * (1.0f - env);
                out[0] = in[0] * g * levelGain (4);
                out[1] = in[1] * g * levelGain (4);
                break;
            }

            case RingMod:
            {
                const float hz = hz127 (p[0], 20.0f, 100.0f);
                ringPhase += hz / sr;
                if (ringPhase >= 1.0) ringPhase -= 1.0;
                const float carrier = (float) std::sin (ringPhase * juce::MathConstants<double>::twoPi);
                const float bal = (float) p[1] / 127.0f;
                for (int c = 0; c < 2; ++c)
                    out[c] = (in[c] * (1.0f - bal) + in[c] * carrier * bal) * levelGain (2);
                break;
            }

            default:
                break;
        }

        l = out[0];
        r = out[1];
    }
}
