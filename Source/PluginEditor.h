// RANDOMIZER - ANKS Labs
// Interface dessinée sur une toile de 1280 x 760 points, mise à l'échelle de la
// fenêtre : elle tient sur tous les écrans et se redimensionne au coin.
// 0.8.0 : nouveau look, vue Pistes (motif qui avance, variantes, panneau de la piste) et vue Mixeur.
// 0.9.0 : vue Rack, le patch d'une piste en modules à câbler à la main.
// 1.0.0 : vue Arrange, le morceau en blocs de variantes.
#pragma once

#include "PluginProcessor.h"

class RRLook : public juce::LookAndFeel_V4
{
public:
    RRLook();
    ~RRLook() override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Typeface::Ptr regular, semi, title;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

// Bouton à icône (dé, verrou, glissé, annuler, lecture...) ou à une lettre (S, M)
class IconButton : public juce::Button
{
public:
    enum Icon { Dice, Lock, Glide, Knobs, Undo, Play, Letter, More };
    IconButton (Icon i, juce::String letter = {});
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Colour onColour { 0xfff0a030 };
    bool round = false;

private:
    Icon icon;
    juce::String text;
};

// Sélecteur à segments (Léger / Moyen / Fort, onglets...)
class SegmentBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentBar (juce::StringArray labels);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void setSelected (int i) { selected = i; repaint(); }
    int getSelected() const { return selected; }
    void setSegmentEnabled (int i, bool e) { if (i >= 0 && i < (int) enabled.size()) enabled[(size_t) i] = e; repaint(); }
    std::function<void (int)> onChange;
    std::function<void (int)> onDisabledClick;

private:
    juce::StringArray labels;
    std::vector<bool> enabled;
    int selected = 0;
};

// Une ligne par piste (16 pistes = 16 sorties « Piste N » dans Ableton)
class TrackRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    TrackRow (RandomizerProcessor& p, int track, std::function<void (int)> onSelect);
    void refresh();          // après changement du modèle
    void tick();             // 15 fois par seconde : vumètre, pas qui joue, variante
    void setSelected (bool s) { selected = s; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<void (int)> onEditNotes;   // ouvrir l'éditeur de notes (1.3.0)

private:
    void chooseSlot (int s);
    void showMenu();
    juce::Rectangle<int> slotCell (int s) const { return { 388 + s * 22, (getHeight() - 22) / 2, 20, 22 }; }
    RandomizerProcessor& proc;
    int track;
    int role = 0;
    std::function<void (int)> onSelect;
    bool selected = false, present = false;
    int playing = 0, chosen = -1, playStep = -1;
    float meter = 0;
    juce::String name, desc, linkText;   // linkText : les pistes qui agissent sur celle-ci (1.2.0)
    std::vector<float> steps;
    int stepLen = 0;
    double stepLen16 = 1.0;
    IconButton roll { IconButton::Dice }, lock { IconButton::Lock }, solo { IconButton::Letter, "S" }, mute { IconButton::Letter, "M" }, glide { IconButton::Glide };
};

// Carte d'un module : ses réglages (et ses câbles si on les affiche)
class ModuleCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModuleCard (RandomizerProcessor& p, int module, bool showCables, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void syncValues();
    void updateModulation();
    int preferredHeight() const;

private:
    RandomizerProcessor& proc;
    int module;
    juce::Colour colour;
    bool showCables;
    juce::StringArray cableLines;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> names;
    std::vector<int> pidx;              // réglage affiché -> index du réglage (les réglages cachés sont sautés)
    juce::TextButton removeBtn;
};

// Modulations d'une piste : liaisons source → réglage, profondeur de la variante qui joue
class ModPanel : public juce::Component
{
public:
    ModPanel (RandomizerProcessor& p, int track, juce::Colour colour);
    void paint (juce::Graphics&) override;
    void resized() override;
    void syncValues();
    int preferredHeight() const;

private:
    void showAddMenu();
    RandomizerProcessor& proc;
    int track;
    juce::Colour colour;
    juce::TextButton addBtn;
    juce::OwnedArray<juce::Label> names;
    juce::OwnedArray<juce::Slider> depths;
    juce::OwnedArray<juce::TextButton> dels;
};

// ---------------------------------------------------------------- table de mixage
// Petit curseur horizontal avec son nom à gauche (EQ, envois, pano...)
struct MiniSlider
{
    juce::String label;
    juce::Slider s { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
};

class MixerStrip : public juce::Component
{
public:
    MixerStrip (RandomizerProcessor& p, int track);
    ~MixerStrip() override;
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    MiniSlider& mini (const juce::String& label, const char* param, float lo, float hi, bool bipolar, const juce::String& tip);
    RandomizerProcessor& proc;
    int track;
    bool present = false;
    int role = 0;
    float ml = 0, mr = 0;
    juce::OwnedArray<MiniSlider> minis;
    std::vector<const char*> params;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    juce::TextButton muteBtn { "M" }, soloBtn { "S" };
};

class BusStrip : public juce::Component
{
public:
    BusStrip (RandomizerProcessor& p, int bus);
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    RandomizerProcessor& proc;
    int bus;
    float meter = 0;
    juce::String kind;
    juce::OwnedArray<MiniSlider> minis;
    std::vector<juce::String> params;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
};

class MasterStrip : public juce::Component
{
public:
    explicit MasterStrip (RandomizerProcessor& p);
    ~MasterStrip() override;
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    RandomizerProcessor& proc;
    float ml = 0, mr = 0, gr = 0, lufs = -70;
    MiniSlider glue, ceiling;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
};

// Mode d'emploi affiché par-dessus la fenêtre
class HelpPanel : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};

// ---------------------------------------------------------------- vue Rack (0.9.0)
class RackView;

// Un module dans le rack : ses réglages, son écran ou son motif, ses prises
class RackModule : public juce::Component, public juce::SettableTooltipClient
{
public:
    RackModule (RackView& rack, RandomizerProcessor& p, int track, int module);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void syncValues (int slot);
    void tick (double pos16, int slot);
    juce::Point<float> jackCentre (bool input, int port) const;
    int jackAt (juce::Point<float> p, bool& input) const;   // -1 : pas de prise ici
    int knobAt (juce::Point<float> p) const;                 // réglage sous le point, -1 sinon
    juce::Point<float> knobCentre (int param) const;         // x < 0 : réglage pas affiché
    juce::String knobLabel (int param) const;
    void setSelected (bool s) { selected = s; repaint(); }

    const int module, track;
    const rr::ModuleDesc* desc = nullptr;
    juce::Colour colour;
    bool modulator = false;

private:
    juce::Rectangle<int> knobCell (int i) const;
    juce::Rectangle<int> ledArea() const;
    int knobIndexOf (const juce::Component* c) const;
    RackView& rack;
    RandomizerProcessor& proc;
    bool selected = false;
    juce::OwnedArray<juce::Slider> knobs;
    std::vector<int> pidx;
    int cols = 1, screenParam = -1, ledKind = 0;   // ledKind : 0 rien, 1 motif d'un séquenceur, 2 LFO en pas
    std::vector<float> leds;
    int ledStep = -1, topKnobs = 0, nIn = 0, nOut = 0;
    juce::String name, origin;
    int dragMode = 0;                               // 1 câble, 2 déplacement
    juce::Point<int> dragFrom;
};

class RackView : public juce::Component
{
public:
    explicit RackView (RandomizerProcessor& p);
    ~RackView() override;
    std::function<void (int)> onSelectTrack;
    std::function<void (const juce::String&)> onStatus;

    void setTrack (int t);
    int getTrack() const { return track; }
    void rebuild();
    void tick();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // appelés par les modules, la liste et la toile
    void selectModule (int mi);
    int getSelected() const { return selectedModule; }
    void beginCable (RackModule&, bool input, int port, const juce::MouseEvent&);
    void dragCable (const juce::MouseEvent&);
    void endCable (const juce::MouseEvent&);
    void moduleMoved (RackModule&, bool done);
    void showModuleMenu (RackModule&);
    void showJackMenu (RackModule&, bool input, int port);
    void showKnobMenu (RackModule&, int param);
    void showRackMenu();
    juce::String jackTip (int module, bool input, int port) const;
    juce::String knobTip (int module, int param) const;
    void ghostMove (const std::string& type, const juce::MouseEvent&);
    void ghostDrop (const juce::MouseEvent&);
    void addModuleAuto (const std::string& type);
    void setZoom (float z);
    float getZoom() const { return zoom; }
    juce::Point<float> toContent (juce::Point<float> screen) const;

    static int cableKind (const rr::Model&, int srcModule, int srcPort);   // 0 audio, 1 note / porte, 2 modulation
    static juce::Colour kindColour (int kind);
    static juce::String originOf (const rr::ModuleDesc&);
    static juce::String portLabel (const rr::ModuleDesc&, bool input, int port);
    static juce::String moduleTitle (const rr::Model&, int module, int fromTrack);

private:
    struct Content;
    struct CableLayer;
    struct Browser;
    struct Picker;
    struct AddSlot;
    friend struct Content;
    friend struct CableLayer;
    void paintCables (juce::Graphics&);
    void arrange (bool force);
    void placeAddSlot();
    int topRowBottom() const;
    void updateContentSize();
    void showAddSourceMenu();
    RackModule* findTarget (juce::Point<float> contentPos, bool& input, int& port, int& knob) const;
    void status (const juce::String& s) { if (onStatus) onStatus (s); }

    RandomizerProcessor& proc;
    int track = 0, selectedModule = -1, cablesMode = 1, lastSlot = -1;
    float zoom = 1.0f;
    std::unique_ptr<Picker> picker;
    SegmentBar cablesBar { { "Aucun", juce::String::fromUTF8 ("S\xc3\xa9lection"), "Tous" } };
    juce::TextButton arrangeBtn, zoomOutBtn, zoomInBtn;
    std::unique_ptr<Browser> browser;
    juce::Viewport vp;
    std::unique_ptr<Content> content;
    std::unique_ptr<CableLayer> cables;
    std::unique_ptr<AddSlot> addSlot;
    std::vector<std::unique_ptr<RackModule>> mods;
    struct CableDrag { bool active = false, input = false; int module = -1, port = -1, cable = -1; juce::Point<float> pos; } cdrag;
    struct Ghost { bool active = false; std::string type; juce::Point<float> pos; } ghost;
};

// ---------------------------------------------------------------- vue Arrange (1.0.0)
class ArrangeView : public juce::Component, public juce::TooltipClient
{
public:
    explicit ArrangeView (RandomizerProcessor& p);
    std::function<void (const juce::String&)> onStatus;
    void refresh();
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;

private:
    float barW() const;
    int laneH() const;
    int lanesTop() const { return 101; }
    int autoTop() const { return getHeight() - 100; }
    int laneY (int t) const { return lanesTop() + t * laneH(); }
    float xOfBar (double bar) const { return 174.0f + (float) bar * barW(); }
    double barAt (float x) const { return juce::jmax (0.0, (double) (x - 174.0f) / (double) barW()); }
    int laneAt (int y) const;                 // piste, -2 = automation, -3 = règle, -4 = sections, -1 = rien
    int blockAt (int t, double bar) const;
    int pointAt (juce::Point<float> p) const;
    float yOfMove (float v) const { return (float) autoTop() + 66.0f - v * 0.5f * 58.0f; }
    float moveAtY (float y) const { return juce::jlimit (0.0f, 2.0f, ((float) autoTop() + 66.0f - y) / 58.0f * 2.0f); }
    juce::String trackName (int t) const;
    void status (const juce::String& s) { if (onStatus) onStatus (s); }
    void showBlockMenu (int t, int b, double bar);
    void showLaneMenu (int t, double bar);
    void showSectionMenu (double bar);
    void showRulerMenu (double bar);
    void showAutoMenu (int point, double bar);
    void layoutHeads();
    void editBlocks (int t, std::function<void (std::vector<rr::SongBlock>&)> fn, bool undo = true);
    static std::vector<rr::SongBlock> overwrite (std::vector<rr::SongBlock> blocks, const rr::SongBlock& nb);

    RandomizerProcessor& proc;
    SegmentBar tools { { juce::String::fromUTF8 ("S\xc3\xa9lection"), "Dessin", "Ciseaux" } };
    SegmentBar brush { { "A", "B", "C", "D", "E", "F", "G", "H" } };
    juce::TextButton autoBtn, clearBtn, exportBtn;
    juce::OwnedArray<juce::TextButton> muteBtns, soloBtns;
    int lastSong = -1, lastModel = -1, selTrack = -1, selBlock = -1, numLanes = 0;
    enum Drag { None, Move, ResizeL, ResizeR, Paint, Loop, Curve, Point } drag = None;
    std::vector<rr::SongBlock> dragOrig;
    rr::SongBlock dragBlock;
    std::vector<std::pair<float, float>> curveOrig;
    int dragTrack = -1, dragPoint = -1, loopA0 = 0, loopB0 = 0;
    double dragBar0 = 0.0, lastPlayX = -1.0;
    bool dragMoved = false, dragCopy = false;
    juce::Point<float> mouse;
};

// Éditeur de notes (1.3.0) : la grille de la piste choisie, pour sortir de l'aléatoire et écrire ses notes
// Batteries : une ligne de coups (force, conditions, roulements). Mélodies : un piano roll (hauteur, durée, accent, glissé).
class NotesView : public juce::Component, public juce::TooltipClient
{
public:
    explicit NotesView (RandomizerProcessor& p);
    std::function<void (const juce::String&)> onStatus;
    std::function<void (int)> onTrackChange;
    void setTrack (int t);
    int getTrack() const { return track; }
    void refresh();          // après changement du modèle
    void tick();             // tête de lecture, variante qui joue
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    // tests
    int editKind() const { return kind; }
    int editSlot() const { return slot; }

private:
    juce::Rectangle<int> gridArea() const;
    juce::Rectangle<int> laneArea() const;
    int stepAt (float x) const;
    float xOf (int step) const;
    int rowAt (float y) const;
    float yOfRow (int r) const;
    int rowOfSemi (int semi) const;
    void buildRows();
    void loadData();
    void begin();
    void write (int index, float v);
    bool isStart (int i) const;
    bool isTie (int i) const;
    int noteStartOf (int i) const;
    int noteEnd (int start) const;
    void clearTiesAfter (int i);
    void setNoteSpan (int start, int end);
    void deleteNote (int start);
    void setLength (int newLen);
    void showStepMenu (int step);
    void showNoteMenu (int start);
    void status (const juce::String& s) { if (onStatus) onStatus (s); }

    RandomizerProcessor& proc;
    int track = 0, kind = 0, slot = 0, len = 16, playStep = -1, module = -1, baseMidi = 48;
    double stepLen16 = 1.0;
    std::vector<float> data;
    std::vector<int> rows;          // demi-tons affichés, du haut vers le bas
    bool chroma = false, follow = true, gestured = false, follows = false;
    juce::ComboBox trackBox, lenBox;
    SegmentBar slotBar { { "A", "B", "C", "D", "E", "F", "G", "H" } };
    juce::TextButton followBtn, scaleBtn, copyBtn, clearBtn, fixBtn, midiBtn, convertBtn;
    juce::Label hint;
    enum Drag { None, Add, Candidate, Velocity, Erase, NewNote, Resize, Transpose } drag = None;
    int dragStep = -1, dragRow = -1, dragStart = -1;
    float dragVel = 0.75f;
    juce::Point<float> downPos;
};

class RandomizerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    void showView (int v) { help.setVisible (false); setView (v); }  // tests : changer de vue
    NotesView* notesView() { return notes.get(); }                   // tests
    explicit RandomizerEditor (RandomizerProcessor&);
    ~RandomizerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int designW = 1280, designH = 760;

private:
    struct Canvas : public juce::Component
    {
        RandomizerEditor* ed = nullptr;
        void paint (juce::Graphics& g) override { if (ed) ed->paintCanvas (g); }
        void paintOverChildren (juce::Graphics& g) override { if (ed) ed->paintCanvasOver (g); }
    };
    void paintCanvas (juce::Graphics&);
    void paintCanvasOver (juce::Graphics&);

    void timerCallback() override;
    void rebuild();
    void rebuildDetail();
    void selectTrack (int t);
    void updateStyleInfo();
    void refreshModeButtons();
    void layoutCanvas();
    void setView (int v);
    void showSoundMenu (int track, juce::Component* target);
    void showFxMenu (int track, juce::Component* target);

    RandomizerProcessor& proc;
    RRLook look;
    Canvas canvas;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    int view = 0;   // 0 Pistes, 1 Rack, 2 Mixeur, 3 Arrange, 4 Notes

    // barre du haut
    juce::ComboBox styleBox;
    juce::TextButton randomBtn, variationBtn, helpBtn, playbackModeBtn;
    SegmentBar amountBar { { juce::String::fromUTF8 ("L\xc3\xa9ger"), "Moyen", "Fort" } };
    SegmentBar viewTabs { { "Pistes", "Rack", "Mixeur", "Arrange", "Notes" } };
    IconButton knobsBtn { IconButton::Knobs }, undoBtn { IconButton::Undo }, previewBtn { IconButton::Play };
    juce::Slider movementKnob { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> movementAttach;
    juce::Slider libertyKnob { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> libertyAttach;

    // barre des pistes
    SegmentBar modeBar { { "Mes pistes", "Le style choisit" } };
    juce::TextButton addTrackBtn, noyauBtn, badBtn, multiBtn, evolveBtn, exportBtn;
    IconButton moreBtn { IconButton::More };
    juce::ComboBox barsBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> evolveAttach;
    juce::Label styleInfo, status, tempoLabel;

    // barre du mixeur
    juce::TextButton autoLevelBtn;
    juce::Label mixInfo;

    // vue Pistes
    std::vector<std::unique_ptr<TrackRow>> rows;
    juce::TextButton soundBtn, notesBtn, fxBtn, remakeBtn, cablesBtn;
    juce::OwnedArray<juce::Slider> keyKnobs;
    std::vector<std::pair<int, int>> keyTargets;   // (module, réglage) des boutons clés
    juce::StringArray keyNames, keyModules;
    juce::Viewport detailView;
    juce::Component detailContent;
    std::vector<std::unique_ptr<ModuleCard>> cards;
    std::unique_ptr<ModPanel> modPanel;

    // vue Rack
    std::unique_ptr<RackView> rack;
    // vue Arrange
    std::unique_ptr<ArrangeView> arrange;
    // vue Notes (1.3.0)
    std::unique_ptr<NotesView> notes;
    bool lastSongOn = false;
    int lastSongVersion = -1;

    // vue Mixeur
    std::vector<std::unique_ptr<MixerStrip>> strips;
    std::unique_ptr<BusStrip> busStrips[2];
    std::unique_ptr<MasterStrip> master;

    HelpPanel help;

    // en-tête du panneau de la piste (dessiné par la toile)
    bool panelHas = false;
    juce::String panelTitle, panelFrag;
    juce::Colour panelColour;
    std::vector<std::pair<juce::String, juce::Colour>> panelChain;

    int selectedTrack = 0;
    int lastVersion = -1;
    std::vector<int> lastSlots;
    bool showCables = false, tempoOff = false;
    int tickCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RandomizerEditor)
};
