#pragma once
// MS0 : banque de tables d'onde generees par familles (balayages longs).
// Chaque table a 32 formes d'onde ; la position balaie une evolution complete (spectre, voyelles, FM, plis, synchro...).
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

namespace tablelab
{
constexpr int numTables = 41;
constexpr int numFrames = 32;
constexpr int numLevels = 20;
constexpr int tableSize = 2048;
constexpr float scale = 1.0f / 16384.0f;        // int16 -> flottant (meme convention que les tables AKWF)

// Taille de chaque version limitee en bande : au moins 10 echantillons par harmonique (l interpolation reste quasi parfaite) sauf aux niveaux graves (identiques a avant)
// -> les versions aigues sont toutes petites : moins de memoire, lecture plus rapide (elles tiennent dans le cache du processeur).
constexpr int levelLog2[numLevels] = { 11, 11, 11, 11, 11, 11, 10, 10, 9, 9, 8, 8, 7, 7, 6, 6, 6, 6, 6, 6 };
constexpr int levelSize (int level) { return 1 << levelLog2[level]; }
struct LevelOffsets
{
    int v[numLevels + 1];
    constexpr LevelOffsets() : v() { int o = 0; for (int i = 0; i < numLevels; ++i) { v[i] = o; o += 1 << levelLog2[i]; } v[numLevels] = o; }
};
constexpr LevelOffsets levelOffsets {};
constexpr size_t levelOffset (int level) { return (size_t) levelOffsets.v[level]; }
constexpr size_t frameStride = (size_t) levelOffsets.v[numLevels];          // echantillons d'une forme d'onde, tous niveaux confondus

// FFT inverses des tailles 2^6 .. 2^11, calibrees pour que 1 harmonique donne la meme amplitude quelle que soit la taille
struct InverseFfts
{
    InverseFfts();
    // ecrit levelSize(level) echantillons dans out ; harmoniques 1..maxH (limitees a taille/4)
    void run (int level, const float* re, const float* im, int maxH, float* out);
private:
    std::vector<std::unique_ptr<juce::dsp::FFT>> fft;
    std::vector<float> rel;
    std::vector<float> spec;
};

struct Info { const char* name; const char* category; };
const Info& info (int table);
int numCategories();
const char* categoryName (int index);

struct GenData
{
    std::vector<juce::int16> data;               // [table][frame][niveau][echantillon]
    size_t offsetOf (int t, int f, int level) const noexcept
    {
        return (size_t) (t * numFrames + f) * frameStride + levelOffset (level);
    }
};

// Construit une seule fois pour tout le processus (partage entre les instances).
std::shared_ptr<const GenData> get();
}
