#include "Scatter.h"

namespace mcr7
{
    namespace
    {
        // Motifs des 10 types (16 doubles-croches = 1 mesure)
        //   .  normal          a  repete 1/32     b  repete 1/16     c  repete 1/8     d  repete 1/4
        //   r  a l'envers      s  demi-vitesse    g  coupe           t  arret de bande
        // Le niveau (1-9, 0 = 10) dit a partir de quelle profondeur la case s'active.
        struct Pattern { const char* acts; const char* levels; };

        const Pattern patterns[kNumScatterTypes] =
        {
            { "aa..aaaa..bb.aaa", "88..3333..55.111" },   // STUTTER
            { "ccccbbbbdddddddd", "3333111166666666" },   // REPEAT
            { "rrrrrrrr....rrrr", "99995555....1111" },   // REVERSE
            { ".g.g.g.g.g.g.g.g", ".1.5.3.7.2.6.4.8" },   // GATE
            { "....tttt....tttt", "....6666....1111" },   // TAPE STOP
            { "ssss....ssssssss", "6666....11111111" },   // HALF SPEED
            { "ccccccccbbbbaaaa", "8888555533331111" },   // ROLL
            { "ggggssssrrrr..gg", "333388881111..55" },   // BREAK
            { "ab.ra.gbb.arg.tt", "1520361770540283" },   // GLITCH
            { "rrssaaggbbttccaa", "3142516273849506" },   // CHAOS
        };

        int levelOf (char c) { return c == '0' ? 10 : (c >= '1' && c <= '9' ? c - '0' : 99); }

        double lenOf (char c)
        {
            switch (c)
            {
                case 'a': return 0.125;
                case 'b': return 0.25;
                case 'c': return 0.5;
                case 'd': return 1.0;
                default:  return 0.0;
            }
        }
    }

    void Scatter::prepare (double sampleRate)
    {
        sr = sampleRate;
        size = juce::jmax (1024, (int) (sr * 16.0));
        bufL.assign ((size_t) size, 0.0f);
        bufR.assign ((size_t) size, 0.0f);
        reset();
    }

    void Scatter::reset()
    {
        w = 0;
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        cur = prev = Act();
        fade = 0;
        cachedStep = -1;
    }

    Scatter::Act Scatter::actionAt (double ppq, int type, int depth, bool on) const
    {
        Act a;
        if (! on) return a;

        const auto& pat = patterns[juce::jlimit (0, kNumScatterTypes - 1, type)];
        const long long step = (long long) std::floor (ppq * 4.0 + 1.0e-9);
        const int s = (int) (((step % 16) + 16) % 16);
        const long long barStart = step - s;

        auto active = [&] (int i) { return pat.acts[i] != '.' && levelOf (pat.levels[i]) <= depth; };
        if (! active (s)) return a;

        const char c = pat.acts[s];
        int i = s, j = s;
        while (i > 0 && active (i - 1) && pat.acts[i - 1] == c) --i;
        while (j < 15 && active (j + 1) && pat.acts[j + 1] == c) ++j;

        a.anchor = (double) (barStart + i) / 4.0;
        a.runQ = (double) (j - i + 1) / 4.0;
        switch (c)
        {
            case 'a': case 'b': case 'c': case 'd': a.kind = Repeat; a.lenQ = lenOf (c); break;
            case 'r': a.kind = Reverse;  break;
            case 's': a.kind = Slow;     break;
            case 'g': a.kind = Gate;     break;
            case 't': a.kind = TapeStop; break;
            default:  a.kind = Thru;     break;
        }
        return a;
    }

    float Scatter::read (const std::vector<float>& buf, double ds) const
    {
        ds = juce::jlimit (0.0, (double) (size - 4), ds);
        const double pos = (double) w - ds;   // w = index du sample qui vient d'etre ecrit
        double fl = std::floor (pos);
        const float fr = (float) (pos - fl);
        int i0 = (int) fl;
        i0 = ((i0 % size) + size) % size;
        const int i1 = (i0 + 1) % size;
        return buf[(size_t) i0] + fr * (buf[(size_t) i1] - buf[(size_t) i0]);
    }

    void Scatter::render (const Act& a, double ppq, double spq, float& l, float& r) const
    {
        const double e = juce::jmax (0.0, ppq - a.anchor);
        double d = 0.0;
        double g = 1.0;
        const double ramp = 64.0 / spq;   // ~64 samples, en noires

        switch (a.kind)
        {
            case Repeat:
            {
                const double x = std::fmod (e, a.lenQ);
                d = e - x;
                g = juce::jmin (1.0, x / ramp, (a.lenQ - x) / ramp);
                break;
            }
            case Reverse:
                d = 2.0 * e;
                g = juce::jmin (1.0, e / ramp, (a.runQ - e) / ramp);
                break;
            case Slow:
                d = 0.5 * e;
                break;
            case TapeStop:
                d = e * e / (2.0 * a.runQ);
                g = juce::jmin (1.0, (a.runQ - e) / (4.0 * ramp));
                break;
            case Gate:
                l = r = 0.0f;
                return;
            case Thru:
            default:
                l = bufL[(size_t) w];
                r = bufR[(size_t) w];
                return;
        }

        g = juce::jlimit (0.0, 1.0, g);
        const double ds = d * spq;
        l = (float) g * read (bufL, ds);
        r = (float) g * read (bufR, ds);
    }

    void Scatter::process (float* L, float* R, int n, double ppq0, double spq, int type, int depth, bool on)
    {
        if (bufL.empty()) return;

        for (int i = 0; i < n; ++i)
        {
            w = (w + 1) % size;
            bufL[(size_t) w] = L[i];
            bufR[(size_t) w] = R[i];

            const double ppq = ppq0 + (double) i / spq;
            const long long step = (long long) std::floor (ppq * 4.0 + 1.0e-9);
            if (step != cachedStep)
            {
                cachedStep = step;
                const Act a = actionAt (ppq, type, depth, on);
                if (! (a == cur))
                {
                    prev = cur;
                    cur = a;
                    fade = kFade;
                }
            }

            if (cur.kind == Thru && fade == 0)
                continue;   // rien a faire : le signal passe tel quel

            float l, r;
            render (cur, ppq, spq, l, r);
            if (fade > 0)
            {
                float pl, pr;
                render (prev, ppq, spq, pl, pr);
                const float k = (float) fade / (float) kFade;
                l = l * (1.0f - k) + pl * k;
                r = r * (1.0f - k) + pr * k;
                --fade;
            }
            L[i] = l;
            R[i] = r;
        }
    }
}
