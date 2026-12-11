// RANDOMIZER - ANKS Labs
// Briques DSP de base partagées par les modules.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace rr
{
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;
constexpr int kBlock = 32; // taille des sous-blocs internes

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf (float a, float b, float t) { return a + (b - a) * t; }
inline float dbToGain (float db) { return db <= -59.9f ? 0.0f : std::pow (10.0f, db * 0.05f); }

// Saturation douce rapide (approximation de tanh)
inline float softClip (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Hauteur : 1.0 = une octave, 0 = note MIDI 0
inline float pitchToHz (float v) { return 440.0f * std::pow (2.0f, (v * 12.0f - 69.0f) / 12.0f); }

inline float polyBlep (float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// Générateur pseudo-aléatoire rapide pour le temps réel
struct FastRng
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                       // -1..1
};

// Filtre d'état variable TPT (stable à toutes fréquences)
struct Svf
{
    float ic1 = 0, ic2 = 0, g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    void set (float fc, float q, float sr)
    {
        fc = clampf (fc, 10.0f, sr * 0.45f);
        g = std::tan (kPi * fc / sr);
        k = 1.0f / std::max (q, 0.05f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void process (float x, float& lp, float& bp, float& hp)
    {
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
        if (! std::isfinite (ic1) || ! std::isfinite (ic2)) { ic1 = ic2 = 0; lp = bp = hp = 0; }
    }
    void reset() { ic1 = ic2 = 0; }
};

// Passe-bas / passe-haut un pôle
struct OnePole
{
    float z = 0, a = 0;
    void set (float fc, float sr) { a = 1.0f - std::exp (-kTwoPi * clampf (fc, 1.0f, sr * 0.49f) / sr); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
    void reset() { z = 0; }
};

// Biquad (formules RBJ) : EQ de la table de mixage, pondération K du LUFS
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void norm (float c0, float c1, float c2, float d0, float d1, float d2) { b0 = c0 / d0; b1 = c1 / d0; b2 = c2 / d0; a1 = d1 / d0; a2 = d2 / d0; }
    void lowShelf (float fc, float db, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = kTwoPi * clampf (fc, 10.0f, sr * 0.45f) / sr, cs = std::cos (w), sn = std::sin (w);
        const float al = sn / 2.0f * std::sqrt (2.0f), sA = 2.0f * std::sqrt (A) * al;
        norm (A * ((A + 1) - (A - 1) * cs + sA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sA),
              (A + 1) + (A - 1) * cs + sA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sA);
    }
    void highShelf (float fc, float db, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = kTwoPi * clampf (fc, 10.0f, sr * 0.45f) / sr, cs = std::cos (w), sn = std::sin (w);
        const float al = sn / 2.0f * std::sqrt (2.0f), sA = 2.0f * std::sqrt (A) * al;
        norm (A * ((A + 1) + (A - 1) * cs + sA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sA),
              (A + 1) - (A - 1) * cs + sA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sA);
    }
    void peak (float fc, float db, float q, float sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = kTwoPi * clampf (fc, 10.0f, sr * 0.45f) / sr, cs = std::cos (w), al = std::sin (w) / (2.0f * q);
        norm (1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
    }
    void highPass (float fc, float q, float sr)
    {
        const float w = kTwoPi * clampf (fc, 10.0f, sr * 0.45f) / sr, cs = std::cos (w), al = std::sin (w) / (2.0f * q);
        norm ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al);
    }
    float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

// Filtre en échelle 4 pôles (couleur 303 / Moog), saturé
struct Ladder
{
    float s[4] = { 0, 0, 0, 0 }, g = 0, k = 0;
    void set (float fc, float res, float sr)
    {
        fc = clampf (fc, 20.0f, sr * 0.42f);
        float wc = std::tan (kPi * fc / sr);
        g = wc / (1.0f + wc);
        k = clampf (res, 0.0f, 1.0f) * 3.9f;
    }
    float process (float x)
    {
        float in = softClip (x - k * s[3]);
        for (int i = 0; i < 4; ++i)
        {
            float v = g * (in - s[i]);
            float y = v + s[i];
            s[i] = y + v;
            in = y;
        }
        if (! std::isfinite (s[3])) { reset(); return 0.0f; }
        return in * (1.0f + k * 0.35f);
    }
    void reset() { for (auto& v : s) v = 0; }
};

// Bruit rose (Paul Kellet, version économique)
struct Pink
{
    float b0 = 0, b1 = 0, b2 = 0;
    float process (float white)
    {
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        return (b0 + b1 + b2 + white * 0.1848f) * 0.25f;
    }
};

// Ligne de retard circulaire avec lecture interpolée
struct DelayLine
{
    std::vector<float> buf;
    int w = 0;
    void resize (int n) { buf.assign ((size_t) std::max (n, 4), 0.0f); w = 0; }
    void push (float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    float read (float delaySamples) const
    {
        const int n = (int) buf.size();
        delaySamples = clampf (delaySamples, 1.0f, (float) (n - 2));
        float rp = (float) w - delaySamples;
        while (rp < 0) rp += (float) n;
        int i0 = (int) rp;
        float f = rp - (float) i0;
        // un retard fractionnaire juste sous la position d'écriture : -0.00001 + n s'arrondit à n en float ;
        // sans ce garde-fou on lisait une case après la fin du tampon (valeur au hasard, qui pouvait faire exploser une boucle)
        if (i0 >= n) { i0 -= n; if (i0 >= n) { i0 = 0; f = 0.0f; } }
        int i1 = i0 + 1 >= n ? 0 : i0 + 1;
        return buf[(size_t) i0] + f * (buf[(size_t) i1] - buf[(size_t) i0]);
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

// Front montant d'un signal de déclenchement
struct EdgeDetect
{
    float last = 0.0f;
    bool rise (float x, float thr = 0.05f) { bool r = x > thr && last <= thr; last = x; return r; }
};

// Gammes
struct Scale
{
    int n = 7;
    int iv[12] = { 0, 2, 3, 5, 7, 8, 10 };

    static Scale byIndex (int idx)
    {
        Scale s;
        auto setv = [&] (std::initializer_list<int> l) { s.n = 0; for (int v : l) s.iv[s.n++] = v; };
        switch (idx)
        {
            case 1: setv ({ 0, 1, 3, 5, 7, 8, 10 }); break;   // phrygien
            case 2: setv ({ 0, 2, 3, 5, 7, 9, 10 }); break;   // dorien
            case 3: setv ({ 0, 2, 4, 5, 7, 9, 11 }); break;   // majeur
            case 4: setv ({ 0, 2, 3, 5, 7, 8, 11 }); break;   // mineur harmonique
            case 5: setv ({ 0, 3, 5, 7, 10 }); break;         // pentatonique mineure
            case 6: setv ({ 0, 2, 4, 6, 7, 9, 11 }); break;   // lydien
            case 7: setv ({ 0, 1, 5, 7, 8 }); break;          // in-sen (sombre)
            default: setv ({ 0, 2, 3, 5, 7, 8, 10 }); break;  // mineur naturel
        }
        return s;
    }

    static int indexByName (const std::string& name)
    {
        static const char* names[] = { "minor", "phrygian", "dorian", "major", "harmonic", "penta", "lydian", "insen" };
        for (int i = 0; i < 8; ++i) if (name == names[i]) return i;
        return 0;
    }

    // demi-tons -> degré de la gamme (-1000 si la note n'est pas dans la gamme)
    int semiToDegree (int semi) const
    {
        const int oct = semi >= 0 ? semi / 12 : -((-semi + 11) / 12);
        const int pc = semi - oct * 12;
        for (int k = 0; k < n; ++k) if (iv[k] == pc) return k + oct * n;
        return -1000;
    }

    int degreeToSemi (int deg) const
    {
        int oct = deg >= 0 ? deg / n : -((-deg + n - 1) / n);
        int idx = deg - oct * n;
        return iv[idx] + 12 * oct;
    }
};
} // namespace rr
