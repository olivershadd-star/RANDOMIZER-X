#pragma once
// MS0 : interface sur UNE page, organisee comme Massive X.
//   en haut   : entete (preset, volume)
//   rangee 1  : OSC A | OSC B | MIXEUR (bruit, sub, FM, ring)
//   rangee 2  : FILTRES | UNISON | INSERT
//   rangee 3  : MODULATEURS (sources a glisser) | EFFETS
// Les sources de modulation se glissent-deposent sur les potards (anneau colore = quantite).
#include "PluginProcessor.h"
#include "PluginEditor.h"

class MS0Editor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MS0Editor (MonSyntheProcessor&);
    ~MS0Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;      // depose un .wav sur A ou B : charge dans FICHIER 1 / 2
    void showTabForSnapshot (int modTab, int fxTab);
    void snapshotSetup (bool keyboard, int seqLane);      // outil de capture : clavier, voie affichee, taille pleine

    static constexpr int W = 1200, H = 780;

    // --- composants internes (publics pour les aides de construction)
    struct Content;
    struct KnobComp;

private:
    void timerCallback() override;

    int contentH() const { return kbShown ? H + 72 : H; }
    bool kbShown = false;

    MonSyntheProcessor& proc;
    CyberLookAndFeel laf;
    std::unique_ptr<Content> content;
};
