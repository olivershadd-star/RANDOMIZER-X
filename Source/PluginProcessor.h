// RANDOMIZER - ANKS Labs
#pragma once

#include "Core/Engine.h"
#include "Core/Generator.h"
#include "Core/Song.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <mutex>

class RandomizerProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    RandomizerProcessor();
    ~RandomizerProcessor() override;

    // ---------------------------------------------------------------- JUCE
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "RANDOMIZER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---------------------------------------------------------------- styles
    const std::vector<rr::Recipe>& getStyles() const { return styles; }
    int getStyleIndex() const { return styleIndex; }
    void setStyleIndex (int i) { styleIndex = juce::jlimit (0, juce::jmax (0, (int) styles.size() - 1), i); }
    void reloadStyles();
    juce::File getUserFolder() const;
    juce::String getStyleErrors() const { return styleErrors; }

    // ---------------------------------------------------------------- actions (fil de l'interface)
    // Les pistes sont numérotées 0 à 15 (= sorties « Piste 1 » à « Piste 16 » dans Ableton)
    void doRandom();
    // Mauvais tirage (0.2.0) : note le mélange du rack (style, variante, surprises) pour qu'il sorte moins souvent
    juce::String reportBadDraw();
    void loadBadDraws();
    juce::File badDrawsFile() const;
    void doVariation (float amount);
    void doRandomKnobs();
    void doRollTrack (int track);                     // Nouveau : refait cette piste
    void doAddTrack (const std::string& role);        // + Piste
    void doRemoveTrack (int track);
    void doClearTracks();                             // vide : RANDOM laisse alors le style choisir
    void doRemakeSlots (int track);
    void setTrackLocked (int track, bool locked);
    void setTrackMuted (int track, bool muted);
    void setTrackSolo (int track, bool solo);
    void setTrackGlide (int track, bool glide);
    void setTrackLevel (int track, float db);
    void setKnob (int module, int param, float value);
    float getModulatedKnob (int module, int param);
    bool undo();
    bool canUndo() const { return ! undoStack.empty(); }

    // RANDOM : true = garde les pistes en place (mêmes rôles, même ordre) ; false = le style choisit les pistes
    bool keepTracks = true;

    // noyaux : listes de rôles enregistrées
    struct Noyau { juce::String name; std::vector<std::string> roles; bool user = false; };
    std::vector<Noyau> getNoyaux() const;
    void loadNoyau (const Noyau& n);
    bool saveNoyau (const juce::String& name);

    // retouches à la main
    bool anySolo() const;
    std::vector<rr::Generator::SoundOption> soundOptions (const std::string& role) const;
    void doChangeSound (int track, int option);
    std::vector<std::pair<std::string, std::string>> effectOptions (int track) const; // type, nom affiché
    void doInsertEffect (int track, const std::string& type);
    bool canRemoveModule (int module) const { return rr::Generator::isRemovable (model, module); }
    void doRemoveModule (int module);
    void flushModuleRebuilds();   // reconstruit tout de suite les modules en attente (tests)
    void doRerollNotes (int track);  // Nouvelles notes, même son
    void doMoveTrack (int track, int delta);

    // vue Rack (0.9.0) : poser, câbler, remplacer, retirer des modules à la main
    int doAddModule (int track, const std::string& type, float x, float y); // renvoie le module, -1 si impossible
    bool canConnect (int src, int srcPort, int dst, int dstPort) const;
    bool doConnect (int src, int srcPort, int dst, int dstPort);
    void doRewire (int cable, int dst, int dstPort);                        // dst < 0 : débranche le câble
    void doDisconnectAll (int module);
    void doReplaceModule (int module, const std::string& type);
    bool canDeleteModule (int module) const;
    void doDeleteModule (int module);
    void setModulePos (int module, float x, float y);                       // sans annulation ni reconstruction
    static bool isRackModulator (const rr::ModuleDesc& d);                  // peut moduler un bouton (LFO, macro, enveloppe, séquenceur)

    // ---------------------------------------------------------------- table de mixage (0.8.0)
    // Le fader de chaque piste est le paramètre « Piste N - volume » (automatisable dans Ableton)
    juce::String volParamId (int track) const { return "vol_" + juce::String (track + 1); }
    float getOutParam (int track, const char* name) const;   // réglage du module SORTIE de la piste (pano, EQ, envois...)
    void setOutParam (int track, const char* name, float value);
    float getBusParam (int bus, const char* name) const;
    void setBusParam (int bus, const char* name, float value);
    float getBusLevel (int bus) const { return bus >= 0 && bus < 2 ? model.busDb[(size_t) bus] : 0.0f; }
    void setBusLevel (int bus, float db);
    void setGlue (float g);
    void setCeiling (float db);
    void setAutoLevel (bool on);
    bool levelJobRunning() const { return levelBusy.load(); }
    void waitForLevelJob();
    static float levelTarget (const std::string& role); // niveau visé par rôle (dB RMS), 99 = pas mesuré          // tests : attend la fin de la mise à niveau et l'applique
    float getTrackMeter (int track, int ch) const { return track >= 0 && track < kMaxParts ? uiMeter[(size_t) (track * 2 + (ch & 1))].load() : 0.0f; }
    float getBusMeter (int bus) const { return bus >= 0 && bus < 2 ? uiBusMeter[(size_t) bus].load() : 0.0f; }
    float getMasterMeter (int ch) const { return uiMaster[(size_t) (ch & 1)].load(); }
    float getGainReduction() const { return uiGr.load(); }
    float getLoudness() const { return uiLufs.load(); }
    double getPlayPos16() const { return uiPos16.load(); }

    // modulations (0.6.0) : liaisons source → réglage, profondeur par variante
    struct ModTarget { int module, param; juce::String name; };
    std::vector<ModTarget> modTargets (int track) const;          // réglages modulables de la piste
    std::vector<int> modSources (int track) const;                // modules sources de la piste (LFO, macro...)
    int doAddModSource (int track, const std::string& type);     // nouvelle source, renvoie son module (-1 si impossible)
    void doAddRoute (int track, int srcModule, int dstModule, int dstParam, int srcPort = 0);
    void doRemoveRoute (int track, int route);
    void doRemoveRoutesOf (int track, int module);                 // toutes les modulations qui partent de ce module ou y arrivent

    // Pistes liées (1.2.0) : pompe, hachée, répond
    const std::vector<rr::TrackLink>& getLinks() const { return model.links; }
    void doAddLink (int from, int to, int kind, float amount);
    void doRemoveLink (int index);
    void doSetLinkAmount (int index, float amount);
    void doAvoid (int target, int source);                         // la cible laisse la place : ses notes sur les coups de la source partent

    // Éditeur de notes (1.3.0) : sortir de l'aléatoire, écrire ses notes
    enum NoteKind { NoNotes = 0, DrumNotes = 1, MelodicNotes = 2, AutoNotes = 3 };   // 3 = séquenceur qui écrit seul (convertible)
    int noteKind (int track) const;
    std::vector<float> getNoteData (int track, int slot) const;    // motif de la variante (vide si rien à éditer)
    bool beginNoteEdit (int track);                                 // met le motif à sa taille pleine (64 pas, conditions)
    void noteGesture (int track);                                   // avant un geste : un « Annuler », et les notes se figent
    void setNoteValue (int track, int slot, int index, float value); // une case, sans reconstruire le rack
    void setNoteData (int track, int slot, const std::vector<float>& data, bool undoPoint = true); // tout le motif d'une variante
    void doCopyNotesToAll (int track, int slot);
    void setNotesFixed (int track, bool fixed);
    bool doConvertToSteps (int track);                               // TURING, ARP, EUCLID, RANDOM -> pas éditables
    void setMidiIn (int track, bool on);                             // jouée par Ableton : canal MIDI = piste + 1

    // Tempo (1.3.0) : celui du style quand Ableton ne le donne pas (application seule)
    bool hostGivesTempo() const { return hostHasTempo.load(); }
    std::pair<double, double> styleTempoRange() const;
    void doSetTempo (double bpm);

    // Arrange (1.0.0) : faire le morceau en blocs de variantes
    const rr::Song& getSong() const { return model.song; }
    int getSongVersion() const { return songVersion; }
    void songUndoPoint();                                   // avant un geste : un seul « Annuler » pour tout le geste
    void setSongOn (bool on);
    void clearArrangement();
    void setSongLength (int bars);
    void setSongLoop (int start, int end);
    void setBlocks (int track, const std::vector<rr::SongBlock>& blocks);   // sans annulation (voir songUndoPoint)
    void setSections (const std::vector<rr::SongSection>& sections);
    void setMovementCurve (const std::vector<std::pair<float, float>>& points);
    void doStructureAuto();
    void doFillTrack (int track);                          // écrit les blocs d'une piste selon les sections
    void doSongSections();                                 // refait les sections (sans toucher aux blocs)
    void doSongMovement();                                 // refait l'automation de MOUVEMENT selon les sections
    int doVaryBlock (int track, int block, float amount);  // renvoie la variante créée, -1 si impossible
    void setPreviewBar (double bar);                       // écoute dans le plugin : la tête de lecture saute ici
    bool songPlaying() const;                              // l'arrange pilote le son en ce moment
    // export du morceau entier (en arrière-plan)
    void startSongExport();
    bool songExportRunning() const { return songExporting.load(); }
    float songExportProgress() const { return songExportProg.load(); }
    bool takeSongExportResult (juce::String& message, juce::File& folder);
    void waitForSongExport();
    void setRouteDepth (int track, int route, float depth);       // variante qui joue (toutes si elle est A ? non : seulement elle)
    float getMovement() const { return movementParam ? movementParam->load() : 1.0f; }

    // ---------------------------------------------------------------- lecture pour l'interface
    const rr::Model& getModel() const { return model; }
    int getModelVersion() const { return modelVersion; }
    int getPlayingSlot (int part) const { return part >= 0 && part < kMaxParts ? uiSlot[(size_t) part].load() : 0; }
    float getPartPeak (int part) const { return part >= 0 && part < kMaxParts ? uiPeak[(size_t) part].load() : 0.0f; }
    // valeur actuelle d'un réglage (variante qui joue)
    float getKnob (int module, int param) const;
    double getHostTempo() const { return hostBpm.load(); }
    bool isHostPlaying() const { return hostPlaying.load(); }

    std::atomic<bool> multiOut { false };
    std::atomic<bool> preview { false };

    // ---------------------------------------------------------------- export
    // Rend N mesures en boucle : un WAV + un MIDI par rôle, et le mix
    juce::File exportLoops (int bars, juce::String& message);

    juce::AudioProcessorValueTreeState apvts;
    static constexpr int kMaxParts = 64;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static BusesProperties makeBuses();

    void pushUndo();
    void rebuildRuntime();
    void scheduleAutoLevel (std::vector<int> tracks);  // vide = toutes les pistes
    void applyLevelResults();
    void shiftTrackParams (int from, int delta);       // garde fader et variante avec leur piste quand on retire / déplace
    void resetTrackParams (int track);
    friend struct LevelJob;
    juce::ThreadPool levelPool { 1 };

    // arrange : le plan lu par le fil audio, remplacé en entier à chaque retouche
    void publishSongPlan();
    struct SongMemo { rr::Song song; std::vector<std::pair<std::string, std::vector<rr::SongBlock>>> parts; };
    SongMemo memoSong() const;
    void restoreSong (const SongMemo& memo);
    std::atomic<rr::SongPlan*> songPlan { nullptr };
    std::unique_ptr<rr::SongPlan> songPlanOwned;
    std::vector<std::pair<uint64_t, std::unique_ptr<rr::SongPlan>>> songPlansRetired;
    std::atomic<uint64_t> audioBlocks { 0 };
    std::atomic<double> previewJump { -1.0 };
    std::atomic<bool> songActive { false };
    int songLastSlot[rr::kMaxTracks] {};
    bool songWasActive = false;
    int songVersion = 0;
    friend struct SongExportJob;
    juce::ThreadPool exportPool { 1 };
    std::atomic<bool> songExporting { false };
    std::atomic<float> songExportProg { 0.0f };
    juce::CriticalSection exportLock;
    juce::String exportMessage;
    juce::File exportFolder;
    bool exportReady = false;
    std::mutex levelMutex;
    struct LevelResult { int track; uint32_t seed; float measuredDb; };
    std::vector<LevelResult> levelResults;
    std::vector<std::pair<int, uint32_t>> levelPending;
    int levelGen = 0, levelDoneGen = -1;
    std::atomic<bool> levelBusy { false };
    void applyMutes();
    void timerCallback() override;
    std::vector<int> moduleRebuilds;   // modules dont le preset / kit a changé
    juce::uint32 lastRebuildRequest = 0;
    int builtId = 0;
    std::vector<int> currentSlots() const;
    bool validTrack (int t) const { return t >= 0 && t < (int) model.parts.size(); }

    // modèle (fil de l'interface)
    rr::Model model;
    int modelVersion = 0;
    std::vector<std::string> undoStack;
    std::vector<rr::Recipe> styles;
    juce::String styleErrors;
    int styleIndex = 0;
    juce::Random random;

    // moteur (fil audio) : échange sans blocage
    std::mutex swapMutex;
    rr::Runtime* active = nullptr;
    rr::Runtime* pending = nullptr;
    bool pendingFresh = false;

    struct Cmd { int type, a, b; float v; rr::Module* ptr = nullptr; int build = 0; };
    enum CmdType { SetParam, OffsetParam, SetMute, SetGlide, SetGlue, ReplaceModule, SetRouteDepth, SetBusParam, SetBusLevel, SetCeiling, SetData };
    juce::AbstractFifo fifo { 1024 };
    std::array<Cmd, 1024> cmds;
    void post (Cmd c);

    double sr = 48000.0;
    int maxBlock = 512;
    std::vector<std::vector<float>> scratch;
    double internalPos16 = 0.0;

    std::array<std::atomic<int>, kMaxParts> uiSlot {};
    std::array<std::atomic<float>, kMaxParts> uiPeak {};
    std::array<std::atomic<float>, kMaxParts * 2> uiMeter {};
    std::array<std::atomic<float>, 2> uiBusMeter {}, uiMaster {};
    std::atomic<float> uiGr { 0.0f }, uiLufs { -70.0f };
    std::atomic<double> uiPos16 { 0.0 };
    std::array<std::atomic<float>*, rr::kMaxTracks> volParams {};
    std::atomic<double> hostBpm { 128.0 }, styleTempo { 128.0 };
    std::atomic<bool> hostPlaying { false }, hostHasTempo { false };
    int noteK (int track) const;                     // place du séquenceur dans la liste des modules de la piste
    void fixNotesRaw (int track, bool fixed);        // notes figées : VIVANT à 0 dans les 8 variantes
    std::vector<float> captureSteps (int track, int slot, int len, double stepLen16) const;   // ce que joue un séquenceur, en pas
    bool canReplace (int module, const std::string& type) const;
    void replaceModuleRaw (int module, const std::string& type);
    std::array<std::atomic<float>*, rr::kMaxTracks> varParams {};
    std::array<std::atomic<bool>, rr::kMaxTracks> trackIsDrum {};
    std::atomic<float>* masterParam = nullptr;
    std::atomic<float>* evolveParam = nullptr;
    std::atomic<float>* movementParam = nullptr;
    std::atomic<float>* libertyParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandomizerProcessor)
};
