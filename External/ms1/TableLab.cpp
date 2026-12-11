#include "TableLab.h"
#include "Engine.h"
#include <cmath>
#include <cstdint>
#include <thread>

namespace tablelab
{
namespace
{
constexpr int M  = 8192;          // resolution de calcul d'un cycle (domaine temporel)
constexpr int NH = 511;           // harmoniques conservees
constexpr float pi = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

const Info kInfo[numTables] =
{
    { "MORPH CLASSIQUE", "BASIQUE" },  { "PWM", "BASIQUE" },            { "RAMPE", "BASIQUE" },
    { "MARCHES", "BASIQUE" },          { "TRIANGLE PLIE", "BASIQUE" },
    { "FILTRE BALAYE", "SPECTRE" },    { "BANDE MOBILE", "SPECTRE" },   { "DEUX PICS", "SPECTRE" },
    { "ENCOCHE", "SPECTRE" },          { "PAIR IMPAIR", "SPECTRE" },    { "PENTE", "SPECTRE" },
    { "TIRETTES A", "ORGUE" },         { "TIRETTES B", "ORGUE" },       { "TUYAU", "ORGUE" },
    { "VOYELLES", "VOCAL" },           { "VOYELLES AIGUES", "VOCAL" },  { "CHOEUR", "VOCAL" },
    { "ROBOT", "VOCAL" },
    { "PEIGNE", "PEIGNE" },            { "FENETRES", "PEIGNE" },        { "ESCALIER", "PEIGNE" },
    { "FM 1:1", "FM" },                { "FM 1:2", "FM" },              { "FM 1:3", "FM" },
    { "FM 1:5", "FM" },                { "FM RETOUR", "FM" },
    { "PLIS SINUS", "PLIS" },          { "PLIS ASYMETRIQUES", "PLIS" }, { "CHEBYSHEV", "PLIS" },
    { "ECRETAGE", "PLIS" },            { "BITS", "PLIS" },
    { "SYNC SCIE", "SYNC" },           { "SYNC SINUS", "SYNC" },        { "SYNC CARRE", "SYNC" },
    { "ETINCELLES", "DIGITAL" },       { "VERRE", "DIGITAL" },          { "GRESIL", "DIGITAL" },
    { "RESONANCE", "RESO" },           { "PING", "RESO" },
    { "REDRESSE", "INDUS" },           { "ANNEAU", "INDUS" }
};

const char* const kCats[] = { "BASIQUE", "SPECTRE", "ORGUE", "VOCAL", "PEIGNE", "FM", "PLIS", "SYNC", "DIGITAL", "RESO", "INDUS" };

inline float gauss (float x, float c, float w) { const float d = (x - c) / w; return std::exp (-0.5f * d * d); }
inline float sawf (float p) { p -= std::floor (p); return 2.0f * p - 1.0f; }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }

inline float hash01 (int a, int b)
{
    std::uint32_t h = (std::uint32_t) a * 374761393u + (std::uint32_t) b * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float) (h & 0xFFFFFFu) / 16777216.0f;
}

struct Vowel { float f1, f2, f3; };
const Vowel kVowels[8] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 },
                           { 325, 700, 2700 },  { 650, 1100, 2600 }, { 450, 1450, 2400 }, { 300, 1650, 2200 } };

float vowelAmp (int h, float u, float shift, float width, float harsh)
{
    const float pos = juce::jlimit (0.0f, 6.9999f, u * 7.0f);
    const int k = (int) pos;
    const float fr = pos - (float) k;
    const float f1 = lerp (kVowels[k].f1, kVowels[k + 1].f1, fr) * shift / 110.0f;
    const float f2 = lerp (kVowels[k].f2, kVowels[k + 1].f2, fr) * shift / 110.0f;
    const float f3 = lerp (kVowels[k].f3, kVowels[k + 1].f3, fr) * shift / 110.0f;
    const float fh = (float) h;
    return (1.0f / std::sqrt (fh)) * (harsh * gauss (fh, f1, width) + 0.7f * gauss (fh, f2, width * 1.6f) + 0.35f * gauss (fh, f3, width * 2.0f) + 0.03f);
}

// Cles aleatoires deterministes interpolees (pour les tables "organiques" ou numeriques)
float keyInterp (int seed, int h, float u, int keys, float power)
{
    const float pos = juce::jlimit (0.0f, (float) keys - 1.0001f, u * (float) (keys - 1));
    const int k = (int) pos;
    const float fr = pos - (float) k;
    const float a = std::pow (hash01 (seed + k, h), power), b = std::pow (hash01 (seed + k + 1, h), power);
    const float s = fr * fr * (3.0f - 2.0f * fr);
    return lerp (a, b, s);
}

// Renvoie true si la forme d'onde est donnee directement par ses harmoniques (re, im) ; sinon elle est dans x (M echantillons).
bool genFrame (int t, float u, float* x, float* re, float* im)
{
    auto spectral = [&] (auto amp)
    {
        for (int h = 1; h <= NH; ++h) { re[h] = 0.0f; im[h] = amp (h, (float) h); }
        return true;
    };
    auto timeDomain = [&] (auto fn)
    {
        for (int i = 0; i < M; ++i) { const float ph = (float) i / (float) M; x[i] = fn (ph, twoPi * ph, i); }
        return false;
    };

    switch (t)
    {
        // ------------------------------------------------------------ BASIQUE
        case 0:     // sinus -> triangle -> carre -> scie -> impulsion 25 % -> impulsion 8 %
            return timeDomain ([&] (float ph, float th, int)
            {
                auto w = [&] (int k)
                {
                    switch (k)
                    {
                        case 0:  return std::sin (th);
                        case 1:  return 1.0f - 4.0f * std::abs (std::fmod (ph + 0.25f, 1.0f) - 0.5f);
                        case 2:  return ph < 0.5f ? 1.0f : -1.0f;
                        case 3:  return sawf (ph);
                        case 4:  return ph < 0.25f ? 1.0f : -1.0f;
                        default: return ph < 0.08f ? 1.0f : -1.0f;
                    }
                };
                const float s = juce::jlimit (0.0f, 4.9999f, u * 5.0f);
                const int k = (int) s;
                return lerp (w (k), w (k + 1), s - (float) k);
            });
        case 1:     // largeur d'impulsion 50 % -> 4 %
            return timeDomain ([&] (float ph, float, int) { return ph < (0.5f - 0.46f * u) ? 1.0f : -1.0f; });
        case 2:     // scie montante -> triangle -> scie descendante
            return timeDomain ([&] (float ph, float, int)
            {
                const float p = 0.985f - 0.97f * u;
                return ph < p ? -1.0f + 2.0f * ph / p : 1.0f - 2.0f * (ph - p) / (1.0f - p);
            });
        case 3:     // marches : scie quantifiee de 64 a 2,5 niveaux
            return timeDomain ([&] (float ph, float, int)
            {
                const float L = 64.0f * std::pow (0.04f, u);
                return std::floor (sawf (ph) * L * 0.5f + 0.5f) / (L * 0.5f) ;
            });
        case 4:     // triangle replie
            return timeDomain ([&] (float ph, float, int)
            {
                const float tri = 1.0f - 4.0f * std::abs (std::fmod (ph + 0.75f, 1.0f) - 0.5f);
                return std::sin (0.5f * pi * (1.0f + u * 7.0f) * tri);
            });

        // ------------------------------------------------------------ SPECTRE
        case 5:     // scie passee dans un filtre passe-bas resonant dont la coupure monte
            return spectral ([&] (int h, float fh)
            {
                const float fc = 1.2f * std::pow (50.0f, u);
                const float lp = 1.0f / std::sqrt (1.0f + std::pow (fh / fc, 4.0f));
                return (1.0f / fh) * (lp + 1.6f * gauss (fh, fc, 0.35f * fc + 0.4f));
            });
        case 6:     // bande mobile
            return spectral ([&] (int h, float fh)
            {
                const float c = 1.0f + 47.0f * u;
                return std::pow (fh, -0.7f) * (0.06f + gauss (fh, c, 0.8f + 0.05f * c));
            });
        case 7:     // deux pics qui se croisent
            return spectral ([&] (int h, float fh)
            {
                const float c1 = 1.0f + 40.0f * u, c2 = 48.0f - 44.0f * u;
                return std::pow (fh, -0.6f) * (0.05f + gauss (fh, c1, 1.0f + 0.04f * c1) + 0.8f * gauss (fh, c2, 1.0f + 0.04f * c2));
            });
        case 8:     // scie avec une encoche qui monte
            return spectral ([&] (int h, float fh)
            {
                const float c = 2.0f + 45.0f * u;
                return (1.0f / fh) * (1.0f - 0.97f * gauss (fh, c, 1.2f + 0.04f * c));
            });
        case 9:     // impair seul -> tout -> pair seul
            return spectral ([&] (int h, float fh)
            {
                const float ow = u < 0.5f ? 1.0f : 2.0f * (1.0f - u), ew = u < 0.5f ? 2.0f * u : 1.0f;
                return (1.0f / fh) * ((h & 1) ? ow : ew);
            });
        case 10:    // pente spectrale : sombre -> buzz brillant
            return spectral ([&] (int h, float fh) { return std::pow (fh, -(3.2f - 2.9f * u)); });

        // ------------------------------------------------------------ ORGUE
        case 11: case 12:
        {
            static const int drawbar[10] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16 };
            const int seed = t == 11 ? 101 : 211;
            return spectral ([&] (int h, float)
            {
                for (int d = 0; d < 10; ++d)
                    if (drawbar[d] == h)
                        return 0.25f + 0.75f * keyInterp (seed, d, u, 6, t == 11 ? 1.0f : 0.6f);
                return 0.0f;
            });
        }
        case 13:    // tuyau : impairs dominants, bosse qui monte et fuite des pairs
            return spectral ([&] (int h, float fh)
            {
                const float base = std::pow (fh, -0.6f);
                const float odd = (h & 1) ? 1.0f : 0.15f + 0.6f * u;
                return base * odd * (1.0f + 1.8f * u * gauss (fh, 9.0f, 2.0f));
            });

        // ------------------------------------------------------------ VOCAL
        case 14: return spectral ([&] (int h, float) { return vowelAmp (h, u, 1.0f, 1.3f, 1.0f); });
        case 15: return spectral ([&] (int h, float) { return vowelAmp (h, u, 1.28f, 1.8f, 1.0f); });
        case 16: return spectral ([&] (int h, float) { return vowelAmp (h, u, 0.9f, 3.0f, 1.0f) * (0.8f + 0.4f * hash01 (5, h)); });
        case 17: return spectral ([&] (int h, float) { return vowelAmp (h, u, 1.1f, 0.55f, 1.8f); });

        // ------------------------------------------------------------ PEIGNE
        case 18:    // espacement du peigne : 1 -> 8
            return spectral ([&] (int h, float fh)
            {
                const float n = 1.0f + 7.0f * u;
                const float c = 0.5f + 0.5f * std::cos (twoPi * fh / n);
                return (c * c * c + 0.03f) / std::sqrt (fh);
            });
        case 19:    // fenetre de harmoniques qui glisse
            return spectral ([&] (int h, float fh)
            {
                const float m = 1.0f + 60.0f * u;
                const float d = (fh - m) / 7.0f;
                return (std::abs (d) < 1.0f ? 0.5f + 0.5f * std::cos (pi * d) : 0.0f) / std::pow (fh, 0.4f) + 0.4f / (fh * fh);
            });
        case 20:    // escalier : une harmonique sur k
            return spectral ([&] (int h, float fh)
            {
                const int k = 1 + (int) (u * 6.99f);
                return ((h % k) == 0 ? 1.0f : 0.02f) / std::sqrt (fh);
            });

        // ------------------------------------------------------------ FM
        case 21: case 22: case 23: case 24:
        {
            static const float ratio[4] = { 1.0f, 2.0f, 3.0f, 5.0f };
            const float m = ratio[t - 21];
            return timeDomain ([&] (float, float th, int) { return std::sin (th + (0.2f + 9.0f * u) * std::sin (m * th)); });
        }
        case 25:    // FM avec retour
        {
            const float beta = 0.1f + 2.8f * u;
            float y = 0.0f;
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < M; ++i)
                {
                    y = std::sin (twoPi * (float) i / (float) M + beta * y);
                    if (pass == 1) x[i] = y;
                }
            return false;
        }

        // ------------------------------------------------------------ PLIS
        case 26: return timeDomain ([&] (float, float th, int) { return std::sin ((0.5f + 9.5f * u) * std::sin (th)); });
        case 27: return timeDomain ([&] (float, float th, int) { return std::sin ((0.6f + 7.0f * u) * (std::sin (th) + 0.35f)); });
        case 28:    // Chebyshev : une harmonique pure qui monte
            return spectral ([&] (int h, float fh) { return h <= 40 ? gauss (fh, 1.0f + 11.0f * u, 1.0f) + 0.03f / fh : 0.0f; });
        case 29: return timeDomain ([&] (float, float th, int) { return juce::jlimit (-1.0f, 1.0f, (1.0f + 14.0f * u) * std::sin (th)); });
        case 30:
            return timeDomain ([&] (float, float th, int)
            {
                const float L = 3.0f + 61.0f * (1.0f - u) * (1.0f - u);
                return std::round (std::sin (th) * L) / L;
            });

        // ------------------------------------------------------------ SYNC
        case 31: return timeDomain ([&] (float ph, float, int) { return sawf ((1.0f + 8.0f * u) * ph); });
        case 32: return timeDomain ([&] (float ph, float, int) { return std::sin (twoPi * (1.0f + 8.0f * u) * ph); });
        case 33: return timeDomain ([&] (float ph, float, int) { return std::sin (twoPi * (1.0f + 8.0f * u) * ph) >= 0.0f ? 1.0f : -1.0f; });

        // ------------------------------------------------------------ DIGITAL
        case 34: return spectral ([&] (int h, float fh) { return keyInterp (31, h, u, 6, 2.0f) * std::pow (fh, -0.8f); });
        case 35:    // verre : harmoniques hautes eparses
            return spectral ([&] (int h, float fh)
            {
                float a = h <= 3 ? 1.0f / fh : 0.0f;
                if (h >= 12 && h <= 180 && hash01 (7, h) > 0.95f - 0.5f * u) a += (0.15f + 0.7f * u) * (0.6f + 0.4f * hash01 (9, h));
                return a;
            });
        case 36:    // scie + grain numerique
            return timeDomain ([&] (float ph, float, int i)
            {
                const float n = hash01 (3, i / 8) * 2.0f - 1.0f;
                return 0.6f * sawf (ph) + (0.2f + 1.3f * u) * n;
            });

        // ------------------------------------------------------------ RESO
        case 37:    // oscillation amortie : la frequence de resonance monte
            return timeDomain ([&] (float ph, float, int) { return std::exp (-5.0f * ph) * std::sin (twoPi * (1.5f + 38.0f * u) * ph); });
        case 38:    // ping court
            return timeDomain ([&] (float ph, float, int) { return std::exp (-14.0f * ph) * std::sin (twoPi * (1.0f + 25.0f * u) * ph); });

        // ------------------------------------------------------------ INDUS
        case 39:    // sinus -> redresse
            return timeDomain ([&] (float, float th, int) { return lerp (std::sin (th), std::abs (std::sin (th)) * 2.0f - 1.0f, u); });
        case 40:    // anneau : scie x sinus
            return timeDomain ([&] (float ph, float, int) { return sawf (ph) * std::sin (twoPi * (1.0f + 15.0f * u) * ph); });
        default:
            return timeDomain ([&] (float, float th, int) { return std::sin (th); });
    }
}

void buildRange (GenData& out, int t0, int t1)
{
    InverseFfts inv;
    juce::dsp::FFT fftM (13);
    std::vector<float> x ((size_t) M), buf ((size_t) 2 * M), tmp ((size_t) tableSize);
    std::vector<float> re ((size_t) NH + 2, 0.0f), im ((size_t) NH + 2, 0.0f);

    for (int t = t0; t < t1; ++t)
        for (int f = 0; f < numFrames; ++f)
        {
            const float u = (float) f / (float) (numFrames - 1);
            std::fill (re.begin(), re.end(), 0.0f);
            std::fill (im.begin(), im.end(), 0.0f);
            const bool spectral = genFrame (t, u, x.data(), re.data(), im.data());

            if (! spectral)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                std::copy (x.begin(), x.end(), buf.begin());
                fftM.performRealOnlyForwardTransform (buf.data());
                for (int k = 1; k <= NH; ++k) { re[(size_t) k] = buf[(size_t) (2 * k)]; im[(size_t) k] = buf[(size_t) (2 * k + 1)]; }
            }

            float g = 1.0f;
            for (int level = 0; level < numLevels; ++level)
            {
                const int n = levelSize (level);
                inv.run (level, re.data(), im.data(), juce::jmin (NH, ms::maxHarmonicsForLevel (level)), tmp.data());

                if (level == 0)
                {
                    double ss = 0.0; float peak = 0.0f;
                    for (int i = 0; i < n; ++i) { ss += (double) tmp[(size_t) i] * tmp[(size_t) i]; peak = juce::jmax (peak, std::abs (tmp[(size_t) i])); }
                    const float rms = (float) std::sqrt (ss / n);
                    // meme loudness pour toutes les formes d'onde, sans depasser la marge de l'entier 16 bits
                    g = (rms > 1.0e-9f) ? juce::jmin (0.45f / rms, 1.0f / juce::jmax (1.0e-9f, peak)) : 1.0f;
                }
                juce::int16* dst = out.data.data() + out.offsetOf (t, f, level);
                for (int i = 0; i < n; ++i)
                    dst[i] = (juce::int16) juce::roundToInt (juce::jlimit (-1.99f, 1.99f, tmp[(size_t) i] * g) / scale);
            }
        }
}

std::shared_ptr<const GenData> build()
{
    auto out = std::make_shared<GenData>();
    out->data.assign ((size_t) numTables * numFrames * frameStride, (juce::int16) 0);

    // calcul reparti sur les coeurs disponibles (chaque fil a ses propres FFT)
    const int nThreads = juce::jlimit (1, 8, (int) std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (int k = 0; k < nThreads; ++k)
    {
        const int t0 = numTables * k / nThreads, t1 = numTables * (k + 1) / nThreads;
        pool.emplace_back ([&out, t0, t1] { buildRange (*out, t0, t1); });
    }
    for (auto& th : pool)
        th.join();
    return out;
}
} // namespace

InverseFfts::InverseFfts()
{
    spec.assign ((size_t) 2 * tableSize, 0.0f);
    for (int order = 6; order <= 11; ++order)
        fft.push_back (std::make_unique<juce::dsp::FFT> (order));
    rel.assign (fft.size(), 1.0f);

    // calibrage : coefficient en cosinus produit par Re = 1 pour chaque taille, ramene a celui de la taille 2048
    std::vector<float> cc (fft.size(), 1.0f);
    for (size_t o = 0; o < fft.size(); ++o)
    {
        const int n = 1 << (6 + (int) o);
        std::fill (spec.begin(), spec.end(), 0.0f);
        spec[2] = 1.0f;
        fft[o]->performRealOnlyInverseTransform (spec.data());
        double s = 0.0;
        for (int i = 0; i < n; ++i)
            s += (double) spec[(size_t) i] * std::cos (6.283185307179586 * (double) i / (double) n);
        cc[o] = (float) (s / (n * 0.5));
    }
    for (size_t o = 0; o < fft.size(); ++o)
        rel[o] = (std::abs (cc[o]) > 1.0e-12f) ? cc.back() / cc[o] : 1.0f;
}

void InverseFfts::run (int level, const float* re, const float* im, int maxH, float* out)
{
    const int lg = levelLog2[level], n = 1 << lg;
    const size_t o = (size_t) (lg - 6);
    std::fill (spec.begin(), spec.begin() + 2 * n, 0.0f);
    const int hMax = juce::jmin (maxH, n / 4);
    for (int k = 1; k <= hMax; ++k)
    {
        spec[(size_t) (2 * k)] = re[k] * rel[o];
        spec[(size_t) (2 * k + 1)] = im[k] * rel[o];
    }
    fft[o]->performRealOnlyInverseTransform (spec.data());
    std::copy (spec.begin(), spec.begin() + n, out);
}

const Info& info (int table) { return kInfo[juce::jlimit (0, numTables - 1, table)]; }
int numCategories() { return (int) (sizeof (kCats) / sizeof (kCats[0])); }
const char* categoryName (int index) { return kCats[juce::jlimit (0, numCategories() - 1, index)]; }

std::shared_ptr<const GenData> get()
{
    static const std::shared_ptr<const GenData> shared = build();
    return shared;
}
}
