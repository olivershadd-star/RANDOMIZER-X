// RANDOMIZER - ANKS Labs
// Briques DSP reprises de MS1 (Source/Character.h, Source/PluginProcessor.h, Source/Engine.h) pour les
// modules d'origine : filtres non linéaires, chorus, phaser, déformation de phase, unison, résonateurs, réverbe.
// Copiées ici (namespace rr::msx) parce que le cœur de RANDOMIZER doit compiler sans JUCE.
// Ajouts RANDOMIZER : Os2 (suréchantillonnage x2), Membrane (modes d'une peau tendue), dérive lente.
#pragma once

#include "Dsp.h"
#include "../../External/ms1/Engine.h"   // ms::ModalBank, ms::FdnReverb (sans JUCE)

#include <cstring>
#include <vector>

namespace rr::msx
{
constexpr double pi = 3.14159265358979323846;
constexpr double twoPi = 6.28318530717958647692;

// tanh rationnel (MS1)
inline float fastTanh (float x) noexcept
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

//==============================================================================
// Filtres à caractère de MS1, à 2x en interne.
//   0 ECHELLE, 1 DIODE, 2 SALE LP, 3 SALE BP, 4 SALE HP, 5 CASCADE
struct NlFilter
{
    enum Type { Ladder = 0, Diode = 1, SvfLp = 2, SvfBp = 3, SvfHp = 4, Cascade = 5 };

    float s[2][4] {};
    float hp[2] {};
    float xPrev[2] {};
    int type = 0;
    float g1 = 0.1f, gT = 0.1f, k = 0.0f, drv = 1.6f, hpA = 0.01f, outGain = 1.0f;

    void reset() noexcept { std::memset (s, 0, sizeof (s)); std::memset (hp, 0, sizeof (hp)); std::memset (xPrev, 0, sizeof (xPrev)); }

    // fc en Hz, q de 0,5 à 10, drive de 0 à 1
    void set (int t, double sr, float fc, float q, float drive) noexcept
    {
        type = t;
        const double fs2 = sr * 2.0;
        fc = std::max (20.0f, std::min (fc, (float) (0.46 * sr)));
        g1 = (float) (1.0 - std::exp (-twoPi * (double) fc / fs2));
        gT = (float) std::tan (pi * (double) fc / fs2);
        drv = 1.6f + 3.0f * drive;
        const float r = std::min (1.0f, std::max (0.0f, (q - 0.5f) / 9.5f));
        hpA = (float) (1.0 - std::exp (-twoPi * 140.0 / fs2));
        switch (t)
        {
            case Ladder: k = 4.0f * r * (1.0f - 0.55f * g1); outGain = (1.0f + 0.4f * k) / drv; break;
            case Diode:  k = 4.6f * r * (1.0f - 0.55f * g1); outGain = (1.0f + 0.3f * k) / drv * 1.6f; break;
            default:     k = 1.0f / std::max (0.5f, q); outGain = 1.0f; break;
        }
    }

    inline float ladderStep (int ch, float x, bool diode) noexcept
    {
        float* st = s[ch];
        const float fbSrc = diode ? (st[3] - hp[ch]) : st[3];
        if (diode) hp[ch] += hpA * (st[3] - hp[ch]);
        const float u = fastTanh (drv * x - k * fbSrc);
        st[0] += g1 * (u - fastTanh (st[0]));
        st[1] += g1 * (fastTanh (st[0]) - fastTanh (st[1]));
        st[2] += g1 * (fastTanh (st[1]) - fastTanh (st[2]));
        st[3] += g1 * (fastTanh (st[2]) - fastTanh (st[3]));
        return diode ? st[2] : st[3];
    }

    inline void svfStep (float* ic, float x, float kk, float satD, float gg, float& lp, float& bp, float& hpOut) noexcept
    {
        const float a1 = 1.0f / (1.0f + gg * (gg + kk));
        const float a2 = gg * a1;
        const float a3 = gg * a2;
        const float v3 = x - ic[1];
        float v1 = a1 * ic[0] + a2 * v3;
        const float v2 = ic[1] + a2 * ic[0] + a3 * v3;
        v1 = fastTanh (v1 * satD) / satD;
        ic[0] = 2.0f * v1 - ic[0];
        ic[1] = 2.0f * v2 - ic[1];
        ic[0] = std::max (-8.0f, std::min (8.0f, ic[0]));
        ic[1] = std::max (-8.0f, std::min (8.0f, ic[1]));
        lp = v2; bp = v1; hpOut = x - kk * v1 - v2;
    }

    inline float sub (int ch, float x) noexcept
    {
        switch (type)
        {
            case Ladder: return ladderStep (ch, x, false) * outGain;
            case Diode:  return ladderStep (ch, x, true) * outGain;
            case SvfLp: case SvfBp: case SvfHp:
            {
                float lp, bp, h;
                svfStep (s[ch], x, k, drv * 1.2f, gT, lp, bp, h);
                return type == SvfLp ? lp : (type == SvfBp ? bp * 2.0f : h);
            }
            default:
            {
                float lp, bp, h;
                svfStep (s[ch], x, k, drv * 0.9f, gT, lp, bp, h);
                float lp2, bp2, h2;
                svfStep (s[ch] + 2, lp, 0.9f, drv * 1.6f, gT * 1.6f, lp2, bp2, h2);
                return lp2;
            }
        }
    }

    inline float process (int ch, float x) noexcept
    {
        const float xm = 0.5f * (x + xPrev[ch]);
        xPrev[ch] = x;
        const float y = 0.5f * (sub (ch, xm) + sub (ch, x));
        if (! std::isfinite (y)) { reset(); return 0.0f; }
        return y;
    }
};

//==============================================================================
// Chorus stéréo de MS1 (2 prises par canal, lecture cubique)
struct ModChorus
{
    std::vector<float> buf[2];
    int size = 4096, mask = 4095, wp = 0;
    double sr = 44100.0, ph = 0.0;
    float dSm[2][2] { { 300.0f, 300.0f }, { 300.0f, 300.0f } };
    float fbState[2] {};

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = 1; while ((double) size < sr * 0.08 + 8.0) size <<= 1;
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        wp = 0; ph = 0.0;
        fbState[0] = fbState[1] = 0.0f;
    }

    inline float readCubic (const std::vector<float>& b, float delay) const noexcept
    {
        const float rp = (float) wp - delay;
        const int i = (int) std::floor (rp);
        const float fr = rp - (float) i;
        return ms::cubic4 (b[(size_t) ((i - 1) & mask)], b[(size_t) (i & mask)], b[(size_t) ((i + 1) & mask)], b[(size_t) ((i + 2) & mask)], fr);
    }

    void process (float* l, float* r, int n, float rate, float depth, float centreMs, float feedback, float mix) noexcept
    {
        float* io[2] = { l, r };
        const double inc = (double) rate / sr;
        const float cSamp = centreMs * 0.001f * (float) sr;
        const float smooth = 0.002f;
        const double rc = std::cos (twoPi * inc), rs = std::sin (twoPi * inc);
        double sn = std::sin (twoPi * (ph + inc)), cs = std::cos (twoPi * (ph + inc));
        for (int i = 0; i < n; ++i)
        {
            ph += inc; if (ph >= 1.0) ph -= 1.0;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float m1 = (float) (ch == 0 ? sn : cs), m2 = -m1;
                const float want1 = std::max (4.0f, cSamp * (1.0f + 0.9f * depth * m1));
                const float want2 = std::max (4.0f, cSamp * (1.0f + 0.9f * depth * m2));
                dSm[ch][0] += smooth * (want1 - dSm[ch][0]);
                dSm[ch][1] += smooth * (want2 - dSm[ch][1]);
                const float in = io[ch][i];
                const float wet = 0.5f * (readCubic (buf[ch], dSm[ch][0]) + readCubic (buf[ch], dSm[ch][1]));
                buf[ch][(size_t) wp] = in + feedback * fbState[ch];
                fbState[ch] = wet;
                io[ch][i] = in * (1.0f - 0.5f * mix) + wet * (0.5f * mix);
            }
            wp = (wp + 1) & mask;
            const double sn2 = sn * rc + cs * rs;
            cs = cs * rc - sn * rs;
            sn = sn2;
        }
    }
};

//==============================================================================
// Phaser 6 étages de MS1
struct Phaser6
{
    float z[2][6] {};
    float fb[2] {};
    double ph = 0.0, sr = 44100.0;
    float aSm[2] { 0.0f, 0.0f };

    void prepare (double sampleRate) { sr = sampleRate; std::memset (z, 0, sizeof (z)); fb[0] = fb[1] = 0.0f; ph = 0.0; }

    void process (float* l, float* r, int n, float rate, float depth, float centre, float feedback, float mix) noexcept
    {
        float* io[2] = { l, r };
        const double inc = (double) rate / sr;
        for (int i = 0; i < n; ++i)
        {
            ph += inc; if (ph >= 1.0) ph -= 1.0;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float lfo = (float) std::sin (twoPi * (ph + 0.125 * ch));
                const float fc = std::min ((float) (0.45 * sr), std::max (20.0f, centre * std::exp2 (depth * 2.0f * lfo)));
                const float t = std::tan ((float) pi * fc / (float) sr);
                const float a = (t - 1.0f) / (t + 1.0f);
                aSm[ch] += 0.02f * (a - aSm[ch]);
                const float in = io[ch][i];
                float y = in + feedback * fb[ch];
                for (int s = 0; s < 6; ++s)
                {
                    const float o = aSm[ch] * y + z[ch][s];
                    z[ch][s] = y - aSm[ch] * o;
                    y = o;
                }
                fb[ch] = fastTanh (y);
                io[ch][i] = in * (1.0f - 0.5f * mix) + y * (0.5f * mix);
            }
        }
    }
};

//==============================================================================
// Déformation de phase (« warp ») de MS1 :
// 0 OFF, 1 BEND+, 2 BEND-, 3 SYNC, 4 MIRROR, 5 ASYM, 6 FLIP, 7 QUANT, 8 PWM, 9 WOBBLE
inline double warpPhase (int mode, float amount, double p) noexcept
{
    if (mode <= 0 || amount <= 0.0001f) return p;
    const double w = (double) amount;
    switch (mode)
    {
        case 1: return std::pow (p, 1.0 + 4.0 * w);
        case 2: return 1.0 - std::pow (1.0 - p, 1.0 + 4.0 * w);
        case 3: { const double t = p * (1.0 + 7.0 * w); return t - std::floor (t); }
        case 4: { const double t = p * (1.0 + 3.0 * w); const double f = t - std::floor (t); return 1.0 - std::abs (2.0 * f - 1.0); }
        case 5: { const double b = 0.5 + 0.45 * w; return p < 0.5 ? p * 2.0 * b : b + (p - 0.5) * 2.0 * (1.0 - b); }
        case 6: { const double t = 1.0 - 0.5 * w; return p < t ? p : 2.0 * t - p; }
        case 7: { const double n = 2.0 + 126.0 * (1.0 - w) * (1.0 - w); return std::floor (p * n) / n; }
        case 8: { const double d = 0.5 - 0.45 * w; return p < d ? p * 0.5 / d : 0.5 + (p - d) * 0.5 / (1.0 - d); }
        case 9: { const double t = p + 0.08 * w * std::sin (p * 4.0 * pi); return t - std::floor (t); }
        default: return p;
    }
}

// Répartition de l'unison de MS1 : 0 LINEAIRE 1 EXPO 2 SUPER 3 OCTAVES 4 QUINTES 5 MINEUR 6 MAJEUR 7 CLUSTER
inline void unisonPattern (int mode, int u, int n, float& spreadOffset, float& semis) noexcept
{
    const float o = n > 1 ? -1.0f + 2.0f * (float) u / (float) (n - 1) : 0.0f;
    const float a = std::fabs (o);
    const float sgn = o < 0.0f ? -1.0f : 1.0f;
    semis = 0.0f;
    switch (mode)
    {
        case 1: spreadOffset = sgn * a * a; break;
        case 2: spreadOffset = sgn * std::pow (a, 0.55f); break;
        case 3: { static const float t[7] = { 0, 12, -12, 24, -24, 12, -12 }; semis = t[u % 7]; spreadOffset = o * 0.25f; break; }
        case 4: { static const float t[7] = { 0, 7, -5, 12, -12, 19, -17 };   semis = t[u % 7]; spreadOffset = o * 0.25f; break; }
        case 5: { static const float t[7] = { 0, 3, 7, 12, -12, 15, -9 };     semis = t[u % 7]; spreadOffset = o * 0.25f; break; }
        case 6: { static const float t[7] = { 0, 4, 7, 12, -12, 16, -8 };     semis = t[u % 7]; spreadOffset = o * 0.25f; break; }
        case 7: { static const float t[7] = { 0, 1, -1, 2, -2, 3, -3 };       semis = t[u % 7] * 0.5f; spreadOffset = o * 0.25f; break; }
        default: spreadOffset = o; break;
    }
}

//==============================================================================
// Suréchantillonnage x2 : filtre demi-bande (sinus cardinal fenêtré, 31 points dont 17 non nuls) à la montée et à la descente.
// Le traitement non linéaire tourne à 2x ; ses harmoniques au-dessus de 20 kHz sont retirées avant de redescendre.
// Retard total : 15 échantillons (delayDry aligne le signal sec pour les mélanges).
struct Os2
{
    static constexpr int T = 31;
    static constexpr int kLatency = 15;
    static constexpr int NZ = 17;     // demi-bande : un coefficient sur deux est nul (sauf le centre)
    float h[T] {};
    int nzIdx[NZ] {};
    float nzH[NZ] {};
    float up[2 * T] {}, dn[2 * T] {};
    int pu = 0, pd = 0;
    float dry[32] {};
    int pdry = 0;

    Os2()
    {
        double sum = 0;
        for (int k = 0; k < T; ++k)
        {
            const double m = k - (T - 1) / 2.0;
            const double s = m == 0 ? 0.5 : std::sin (pi * 0.5 * m) / (pi * m);   // coupure à la moitié de la bande 2x
            const double w = 0.42 - 0.5 * std::cos (twoPi * k / (T - 1)) + 0.08 * std::cos (2.0 * twoPi * k / (T - 1));
            h[k] = (float) (s * w);
            sum += s * w;
        }
        int j = 0;
        for (int k = 0; k < T; ++k)
        {
            h[k] = (float) (h[k] / sum);
            if (std::fabs (h[k]) > 1.0e-9f && j < NZ) { nzIdx[j] = k; nzH[j] = h[k]; ++j; }
        }
    }

    void reset() { std::memset (up, 0, sizeof (up)); std::memset (dn, 0, sizeof (dn)); std::memset (dry, 0, sizeof (dry)); }

    inline float push (float* b, int& p, float x) const
    {
        p = (p == 0 ? T : p) - 1;
        b[p] = b[p + T] = x;
        const float* s = b + p;
        float acc = 0;
        for (int j = 0; j < NZ; ++j) acc += nzH[j] * s[nzIdx[j]];
        return acc;
    }

    template <typename F>
    inline float run (float x, F&& f)
    {
        const float a = push (up, pu, 2.0f * x);
        const float b = push (up, pu, 0.0f);
        const float ya = f (a);
        const float yb = f (b);
        push (dn, pd, ya);
        return push (dn, pd, yb);
    }

    inline float delayDry (float x)
    {
        dry[pdry] = x;
        pdry = (pdry + 1) & 31;
        return dry[(pdry - 1 - kLatency) & 31];
    }
};

// Décimateur seul : pour les sources calculées directement à 2x (FM, oscillateurs déformés)
struct Down2
{
    Os2 os;
    inline float run (float a, float b)
    {
        os.push (os.dn, os.pd, a);
        return os.push (os.dn, os.pd, b);
    }
};

//==============================================================================
// Modes d'une peau tendue (membrane circulaire), même résonateur à deux pôles que le ModalBank de MS1.
struct Membrane
{
    static constexpr int N = 8;
    float c1[N] {}, c2[N] {}, b[N] {}, y1[N] {}, y2[N] {};
    int n = 0;
    void setup (double sr, double f0, float T60, float damp)
    {
        static const float ratio[N] = { 1.0f, 1.593f, 2.135f, 2.295f, 2.653f, 2.917f, 3.155f, 3.500f };
        static const float amp[N]   = { 1.0f, 0.75f, 0.55f, 0.5f, 0.35f, 0.3f, 0.25f, 0.2f };
        n = 0;
        for (int i = 0; i < N; ++i)
        {
            const double f = f0 * ratio[i];
            if (f > 0.45 * sr) break;
            const double w = twoPi * f / sr;
            const double tk = std::max (0.01, (double) T60 * std::pow ((double) ratio[i], -damp * 1.5));
            const double rr = std::exp (-6.907755 / (tk * sr));
            c1[n] = (float) (2.0 * rr * std::cos (w));
            c2[n] = (float) (rr * rr);
            b[n] = amp[i] * (float) std::sin (w);
            ++n;
        }
    }
    void reset() { for (int i = 0; i < N; ++i) y1[i] = y2[i] = 0; }
    inline float process (float x)
    {
        float out = 0;
        for (int i = 0; i < n; ++i)
        {
            const float y = b[i] * x + c1[i] * y1[i] - c2[i] * y2[i];
            y2[i] = y1[i]; y1[i] = y;
            out += y;
        }
        return out;
    }
};

// Dérive lente (tolérances analogiques) : bruit filtré très bas, en demi-tons
struct Wander
{
    FastRng rng;
    float v = 0, t = 0;
    int count = 0;
    inline float next (float amount, double sr)
    {
        if (--count <= 0) { count = (int) (sr * 0.05); t = rng.bi(); }
        v += (t - v) * (float) (1.0 / (sr * 0.4));
        return v * amount;
    }
};
} // namespace rr::msx
