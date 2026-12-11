#pragma once

#include <memory>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>

#include "Config.h"
#include "Params.h"

// Modele de donnees du MCR7, calque sur le MC-101 :
//   Projet -> 4 pistes -> 16 clips par piste -> phrase (pas)
// Toutes les valeurs lues par le thread audio sont atomiques :
// l'interface peut les modifier a tout moment sans bloquer le son.

namespace mcr7
{
    // ---------------------------------------------------------------- Sample
    struct SampleData
    {
        juce::AudioBuffer<float> buffer;  // 1 ou 2 canaux
        double sampleRate = 44100.0;
        juce::String name;
        juce::String path;
    };

    // ---------------------------------------------------------------- Pas TONE
    struct ToneStep
    {
        std::array<std::atomic<int8_t>,  kNotesPerStep> note;  // -1 = vide
        std::array<std::atomic<uint8_t>, kNotesPerStep> vel;   // 1-127
        std::array<std::atomic<uint8_t>, kNotesPerStep> len;   // en quarts de pas (4 = 1 pas)
        std::atomic<int8_t> sta { 0 };                         // decalage -50..+50 % du pas

        void clear() noexcept
        {
            for (int i = 0; i < kNotesPerStep; ++i)
            {
                note[(size_t) i].store (-1, std::memory_order_relaxed);
                vel [(size_t) i].store (100, std::memory_order_relaxed);
                len [(size_t) i].store (4, std::memory_order_relaxed);
            }
            sta.store (0, std::memory_order_relaxed);
        }

        bool isEmpty() const noexcept
        {
            for (auto& n : note)
                if (n.load (std::memory_order_relaxed) >= 0)
                    return false;
            return true;
        }

        int firstNote() const noexcept
        {
            for (auto& n : note)
            {
                const int v = n.load (std::memory_order_relaxed);
                if (v >= 0) return v;
            }
            return -1;
        }
    };

    // ---------------------------------------------------------------- Pas DRUM (un par instrument)
    struct DrumCell
    {
        std::atomic<uint8_t> vel { 0 };   // 0 = pas de note
        std::atomic<uint8_t> mte { 0 };   // probabilite de silence 0-100 %
        std::atomic<uint8_t> sub { 1 };   // 1 = normal, 2 = 1/2, 3 = 1/3
        std::atomic<int8_t>  sta { 0 };   // decalage -50..+50 % du pas

        void clear() noexcept
        {
            vel.store (0, std::memory_order_relaxed);
            mte.store (0, std::memory_order_relaxed);
            sub.store (1, std::memory_order_relaxed);
            sta.store (0, std::memory_order_relaxed);
        }
    };

    // ---------------------------------------------------------------- MFX (un emplacement d'effet)
    struct MfxSlot
    {
        std::atomic<int> type { 0 };
        std::array<std::atomic<int>, kMfxParams> p;

        MfxSlot() { for (auto& x : p) x.store (0); }
        int get (int i) const noexcept { return p[(size_t) i].load (std::memory_order_relaxed); }
        void copyFrom (const MfxSlot& o) noexcept
        {
            type.store (o.type.load());
            for (int i = 0; i < kMfxParams; ++i) p[(size_t) i].store (o.get (i));
        }
    };

    // ---------------------------------------------------------------- MOTION (mouvements de boutons par pas)
    namespace Motion
    {
        // cible d'une ligne de MOTION
        enum Kind { None, ToneCommon, TrackMix, DrumInst, ToneMfx, KitMfx };
        constexpr int16_t kEmpty = -32768;
    }

    struct MotionLane
    {
        std::atomic<int> kind { Motion::None };
        std::atomic<int> param { 0 };
        std::atomic<int> inst { 0 };
        std::array<std::atomic<int16_t>, kMaxSteps> v;

        void clear() noexcept
        {
            kind.store (Motion::None);
            param.store (0);
            inst.store (0);
            for (auto& x : v) x.store (Motion::kEmpty, std::memory_order_relaxed);
        }
    };

    // ---------------------------------------------------------------- Clip
    struct Clip
    {
        ParamBlock<ClipP::Count> settings;
        std::array<MotionLane, kMotionLanes> motion;
        bool hasMotion() const noexcept;
        MotionLane* findOrCreateLane (int kind, int param, int inst) noexcept;
        std::array<ToneStep, kMaxSteps> tone;
        std::array<std::array<DrumCell, kDrumInsts>, kMaxSteps> drum;
        std::atomic<SampleData*> loop { nullptr };   // piste LOOPER : la boucle audio (possedee par sampleStore)

        void clear();
        bool hasContent() const noexcept;
        void copyFrom (const Clip& other) noexcept;
    };

    // ---------------------------------------------------------------- Instrument de batterie
    struct DrumLayer
    {
        ParamBlock<LayerP::Count> p;
        std::atomic<SampleData*> sample { nullptr };   // possede par Project::sampleStore
    };

    struct DrumInst
    {
        ParamBlock<DrumP::Count> p;
        std::array<DrumLayer, kNumLayers> layers;

        void reset();
        bool hasSound() const noexcept;
        const SampleData* firstSample() const noexcept;
    };

    // ---------------------------------------------------------------- Son de synthe (Tone)
    struct ToneData
    {
        ParamBlock<ToneP::Count> common;
        std::array<ParamBlock<PartialP::Count>, kNumPartials> partials;
        std::array<std::atomic<SampleData*>, kNumPartials> pcm;   // sample du partial (OSC Type PCM)
        MfxSlot mfx;                                               // MULTI FX du son
        juce::String name { "INIT TONE" };                       // thread de l'interface

        void reset();
        int  getP (int partial, int i) const noexcept { return partials[(size_t) partial].get (i); }
        void setP (int partial, int i, int v) noexcept { partials[(size_t) partial].set (partialDefs, i, v); }
        void set  (int i, int v) noexcept { common.set (toneDefs, i, v); }
    };

    // ---------------------------------------------------------------- Piste
    struct Track
    {
        std::atomic<int> type { Choices::TrackTone };
        ParamBlock<TrackP::Count> mix;
        ToneData tone;
        MfxSlot kitMfx;                                            // MULTI FX du kit
        juce::String kitName { "KIT" };
        std::array<DrumInst, kDrumInsts> insts;
        std::array<Clip, kClipsPerTrack> clips;

        std::atomic<int>  currentClip { 0 };
        std::atomic<int>  queuedClip  { -1 };   // -1 = rien en attente
        std::atomic<bool> running     { true }; // false = piste arretee

        void resetSound();
        void reset();
    };

    // ---------------------------------------------------------------- Scene
    // Une scene retient le clip de chaque piste (-1 = piste arretee), le tempo et sa duree dans l'enchainement.
    struct Scene
    {
        std::array<std::atomic<int8_t>, kNumTracks> clip;
        std::atomic<int16_t> bpm { 120 };
        std::atomic<int8_t>  bars { 4 };
        std::atomic<bool>    used { false };

        Scene() { for (auto& c : clip) c.store (-1); }
        void clear() noexcept { for (auto& c : clip) c.store (-1); bpm.store (120); bars.store (4); used.store (false); }
    };

    // ---------------------------------------------------------------- Projet
    class Project
    {
    public:
        Project();

        std::array<Track, kNumTracks> tracks;
        ParamBlock<GlobalP::Count> global;
        MfxSlot globalMfx;                          // MULTI FX global (bouton MULTI FX)
        std::atomic<bool> globalMfxOn { false };
        std::atomic<bool> scatterOn { false };      // bouton SCATTER (non sauvegarde)
        std::array<Scene, kNumScenes> scenes;
        std::atomic<int> currentScene { -1 };
        juce::String name { "INIT PROJECT" };

        void reset();

        // Thread de l'interface uniquement
        SampleData* loadSample (const juce::File& file, juce::String& error);
        bool loadDrumSample (int track, int inst, const juce::File& file, juce::String& error, int layer = 0);
        void clearDrumSample (int track, int inst, int layer = -1);
        bool loadPcmSample (int track, int partial, const juce::File& file, juce::String& error);
        void loadDefaultKit (int track);
        void setSynthDrum (int track, int inst, int synthIndex);   // un son du generateur ANKS sur un pad

        // Piste LOOPER
        bool loadLoop (int track, int clip, const juce::File& file, juce::String& error);
        SampleData* adoptLoop (std::unique_ptr<SampleData> s) { return storeSample (std::move (s)); }
        void storeScene (int scene);                // retient l'etat actuel des pistes dans la scene

        // Fichiers de son et de kit (.mcr7tone / .mcr7kit)
        juce::ValueTree toneToValueTree (int track) const;
        void toneFromValueTree (int track, const juce::ValueTree& vt);
        juce::ValueTree kitToValueTree (int track) const;
        void kitFromValueTree (int track, const juce::ValueTree& vt);
        bool saveTone (int track, const juce::File& f) const;
        bool loadTone (int track, const juce::File& f);
        bool saveKit (int track, const juce::File& f) const;
        bool loadKit (int track, const juce::File& f);

        juce::ValueTree toValueTree() const;
        void fromValueTree (const juce::ValueTree& tree);

        bool saveToFile (const juce::File& f) const;
        bool loadFromFile (const juce::File& f);

        juce::AudioFormatManager formatManager;

    private:
        SampleData* storeSample (std::unique_ptr<SampleData> s);
        SampleData* sampleFromPath (const juce::String& path);
        std::vector<std::unique_ptr<SampleData>> sampleStore; // jamais libere pendant la lecture
    };

    // Kit de base genere par synthese (pas de sons Roland) pour pouvoir jouer tout de suite.
    std::unique_ptr<SampleData> makeSynthDrum (int index, double sampleRate);
    const char* synthDrumName (int index);
    constexpr int kNumSynthDrums = 16;
}
