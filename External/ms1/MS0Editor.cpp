#include "MS0Editor.h"
#include "FactoryBank.h"

namespace
{
using APVTS = juce::AudioProcessorValueTreeState;

// cible de modulation d'un parametre (memes numeros que la matrice du moteur) ; 0 = non modulable
int targetFor (const juce::String& id)
{
    static const std::pair<const char*, int> map[] = {
        { "position", 1 }, { "oscBPos", 2 }, { "cutoff", 3 }, { "resonance", 4 }, { "f2Cutoff", 21 }, { "f2Vowel", 22 },
        { "detune", 6 }, { "oscBLevel", 7 }, { "drive", 8 }, { "modAmount", 11 }, { "warpAmtA", 14 }, { "warpAmtB", 15 },
        { "fmAmount", 16 }, { "ringAmount", 17 }, { "distAmt", 18 }, { "noiseLevel", 19 }, { "fltEnvAmount", 10 },
        { "lfoRate", 23 }, { "lfo2Rate", 24 }, { "oscALevel", 25 } };
    for (const auto& m : map)
        if (id == m.first)
            return m.second;
    return 0;
}

struct SrcDef { int src; const char* name; };
const SrcDef kSources[] = {
    { 1, "LFO 1" }, { 8, "LFO 2" }, { 14, "LFO 3" }, { 15, "LFO 4" }, { 2, "ENV MOD" }, { 3, "ENV FILTRE" }, { 13, "ENV PITCH" }, { 16, "DESSIN" }, { 7, "ALEA" },
    { 9, "MACRO 1" }, { 10, "MACRO 2" }, { 11, "MACRO 3" }, { 12, "MACRO 4" }, { 4, "VELOCITE" }, { 5, "NOTE" }, { 6, "MOLETTE" }, { 17, "AFTERTOUCH" }, { 18, "SEQ" } };
}

//==============================================================================
struct MS0Editor::KnobComp : public juce::Component, public juce::DragAndDropTarget
{
    KnobComp (APVTS& s, const juce::String& id, const juce::String& text, juce::Colour accent) : paramId (id), target (targetFor (id))
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setInterceptsMouseClicks (false, false);
        label.setColour (juce::Label::textColourId, Pal::dim);
        label.setFont (Pal::mono (10.0f));
        addAndMakeVisible (label);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromBottom (14));
        slider.setBounds (r);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick)
            onRightClick (*this);
    }

    bool isInterestedInDragSource (const SourceDetails& d) override { return target > 0 && d.description.isInt(); }
    void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override  { hover = false; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        hover = false;
        repaint();
        if (onDropSource)
            onDropSource ((int) d.description, target);
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (hover)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f, 2.0f);
        }
    }

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
    juce::String paramId;
    int target = 0;
    bool hover = false;
    std::function<void (int, int)> onDropSource;
    std::function<void (KnobComp&)> onRightClick;
};

//==============================================================================
struct SourcePill : public juce::Component
{
    SourcePill (int s, const juce::String& n, juce::Colour c) : src (s), name (n), colour (c) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (colour.withAlpha (isMouseOver() ? 0.55f : 0.30f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (r, 5.0f, 1.2f);
        g.setColour (Pal::text);
        g.setFont (Pal::mono (10.5f, true));
        g.drawText (name, getLocalBounds(), juce::Justification::centred);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 4)
            return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! c->isDragAndDropActive())
                c->startDragging (src, this);
    }
    int src;
    juce::String name;
    juce::Colour colour;
};

//==============================================================================
struct WaveView : public juce::Component
{
    WaveView (MonSyntheProcessor& p, bool b) : proc (p), forB (b) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 4.0f);
        const int table = (int) proc.apvts.getRawParameterValue (forB ? "tableB" : "tableA")->load();
        const float pos = proc.apvts.getRawParameterValue (forB ? "oscBPos" : "position")->load();
        const auto accent = Pal::role (forB ? 4 : 0);
        const auto& bank = proc.getBank();
        const int N = 180, frames = 14;
        auto inner = r.reduced (8.0f, 6.0f);
        const float shiftY = inner.getHeight() * 0.42f, amp = inner.getHeight() * 0.30f;

        auto drawFrame = [&] (float p, float yOff, float xOff, juce::Colour c, float thick)
        {
            juce::Path path;
            for (int i = 0; i <= N; ++i)
            {
                const float v = bank.getSample (table, p, 0, (double) i / (double) N);
                const float x = inner.getX() + xOff + (inner.getWidth() - 40.0f) * (float) i / (float) N;
                const float y = inner.getY() + inner.getHeight() - 8.0f - yOff - juce::jlimit (-1.2f, 1.2f, v) * amp;
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            g.setColour (c);
            g.strokePath (path, juce::PathStrokeType (thick));
        };
        for (int k = 0; k < frames; ++k)
        {
            const float f = (float) k / (float) (frames - 1);
            drawFrame (f, shiftY * f * 0.9f, 36.0f * f, accent.withAlpha (0.22f), 1.0f);
        }
        drawFrame (pos, shiftY * pos * 0.9f, 36.0f * pos, accent.withAlpha (0.35f), 5.0f);
        drawFrame (pos, shiftY * pos * 0.9f, 36.0f * pos, accent.brighter (0.4f), 1.8f);
    }
    MonSyntheProcessor& proc;
    bool forB;
};

struct EnvView : public juce::Component
{
    EnvView (MonSyntheProcessor& p, juce::String a, juce::String d, juce::String s, juce::String rr, juce::Colour c)
        : proc (p), ids { a, d, s, rr }, colour (c) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 4.0f);
        auto v = [&] (int i) { return proc.apvts.getRawParameterValue (ids[(size_t) i])->load(); };
        const float a = std::sqrt (juce::jmax (0.001f, v (0))), d = std::sqrt (juce::jmax (0.001f, v (1))), rl = std::sqrt (juce::jmax (0.001f, v (3)));
        const float s = juce::jlimit (0.0f, 1.0f, v (2)), sus = 0.5f * (a + d + rl) * 0.4f + 0.12f;
        const float tot = a + d + sus + rl;
        auto in = r.reduced (6.0f);
        auto X = [&] (float t) { return in.getX() + in.getWidth() * t / tot; };
        auto Y = [&] (float l) { return in.getBottom() - in.getHeight() * l; };
        juce::Path p;
        p.startNewSubPath (X (0), Y (0));
        p.lineTo (X (a), Y (1));
        p.lineTo (X (a + d), Y (s));
        p.lineTo (X (a + d + sus), Y (s));
        p.lineTo (X (tot), Y (0));
        g.setColour (colour.withAlpha (0.2f));
        juce::Path fill (p); fill.closeSubPath();
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.8f));
    }
    MonSyntheProcessor& proc;
    std::array<juce::String, 4> ids;
    juce::Colour colour;
};

struct LfoView : public juce::Component
{
    LfoView (MonSyntheProcessor& p, juce::String sh, juce::String sy, juce::String rt, juce::Colour c)
        : proc (p), shapeId (std::move (sh)), syncId (std::move (sy)), rateId (std::move (rt)), colour (c) {}

    // memes formes que le moteur ; pour les deux formes « hasard » on montre des valeurs fixes (apercu)
    static float shapeAt (int shape, float ph, int cycle)
    {
        static const float rnd[8] = { 0.6f, -0.8f, 0.2f, 0.9f, -0.4f, -0.9f, 0.5f, -0.2f };
        switch (shape)
        {
            case 0:  return std::sin (ph * juce::MathConstants<float>::twoPi);
            case 1:  return 1.0f - 4.0f * std::abs (ph - 0.5f);
            case 2:  return 2.0f * ph - 1.0f;
            case 3:  return ph < 0.5f ? 1.0f : -1.0f;
            case 4:  return 1.0f - 2.0f * ph;
            case 5:  return rnd[cycle & 7];
            default: { const float a = rnd[cycle & 7], b = rnd[(cycle + 1) & 7]; return a + (b - a) * (ph * ph * (3.0f - 2.0f * ph)); }
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 4.0f);
        const int shape = juce::jlimit (0, 6, (int) proc.apvts.getRawParameterValue (shapeId)->load());
        const int sync = juce::jlimit (0, 8, (int) proc.apvts.getRawParameterValue (syncId)->load());
        const float rate = proc.apvts.getRawParameterValue (rateId)->load();
        auto in = r.reduced (6.0f, 4.0f);
        in.removeFromTop (11.0f);                       // bande du haut : vitesse ou valeur de synchro
        const int cycles = shape >= 5 ? 4 : 2;
        auto Y = [&] (float v) { return in.getCentreY() - v * in.getHeight() * 0.5f; };

        g.setColour (Pal::dim.withAlpha (0.35f));
        g.drawHorizontalLine ((int) in.getCentreY(), in.getX(), in.getRight());
        for (int k = 1; k < cycles; ++k)
            g.drawVerticalLine ((int) (in.getX() + in.getWidth() * (float) k / (float) cycles), in.getY(), in.getBottom());

        juce::Path p;
        const int n = juce::jmax (16, (int) in.getWidth() * 2);
        for (int i = 0; i <= n; ++i)
        {
            const float u = (float) i / (float) n, t = u * (float) cycles;
            const int k = juce::jmin (cycles - 1, (int) t);
            const float v = shapeAt (shape, t - (float) k, k);
            const float x = in.getX() + in.getWidth() * u;
            if (i == 0) p.startNewSubPath (x, Y (v)); else p.lineTo (x, Y (v));
        }
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.8f));

        // point qui court a la vraie vitesse du reglage (apercu : chaque note, elle, repart de son propre depart)
        static const double beats[] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
        const double bpm = juce::jmax (20.0, proc.getHostBpm());
        const double f = sync == 0 ? (double) rate : (bpm / 60.0) / beats[sync];
        const double secs = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double pos = std::fmod (secs * f / (double) cycles, 1.0);
        const float t = (float) (pos * cycles);
        const int k = juce::jmin (cycles - 1, (int) t);
        const float x = in.getX() + in.getWidth() * (float) pos;
        g.setColour (juce::Colours::white);
        g.fillEllipse (x - 3.5f, Y (shapeAt (shape, t - (float) k, k)) - 3.5f, 7.0f, 7.0f);

        g.setFont (Pal::mono (9.0f));
        g.setColour (Pal::text.withAlpha (0.85f));
        g.drawText (sync == 0 ? juce::String (rate, 2) + " Hz" : MonSyntheProcessor::lfoSyncNames()[sync],
                    r.toNearestInt().reduced (6, 2), juce::Justification::topRight);
    }
    MonSyntheProcessor& proc;
    juce::String shapeId, syncId, rateId;
    juce::Colour colour;
};

struct FilterView : public juce::Component
{
    explicit FilterView (MonSyntheProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 4.0f);
        auto* cp = proc.apvts.getParameter ("cutoff");
        auto* rp = proc.apvts.getParameter ("resonance");
        const float fc = cp->getValue(), q = rp->getValue();
        const int type = (int) proc.apvts.getRawParameterValue ("filterType")->load();   // 0 LP12, 1 LP24, 2 HP, 3 BP
        auto in = r.reduced (6.0f);
        juce::Path p;
        for (int i = 0; i <= 120; ++i)
        {
            const float x = (float) i / 120.0f, d = (x - fc) * 9.0f;
            const float slope = type == 1 ? 2.0f : 1.0f;
            float m;
            if (type == 2)      m = d >= 0 ? 1.0f : std::exp (d * slope * 0.9f);
            else if (type == 3) m = std::exp (-std::abs (d) * 0.8f);
            else                m = d <= 0 ? 1.0f : std::exp (-d * slope * 0.9f);
            m += q * 0.9f * std::exp (-d * d * 3.0f);
            const float y = in.getBottom() - in.getHeight() * juce::jlimit (0.02f, 1.0f, m * 0.62f);
            if (i == 0) p.startNewSubPath (in.getX(), y); else p.lineTo (in.getX() + in.getWidth() * x, y);
        }
        g.setColour (Pal::role (1));
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
    MonSyntheProcessor& proc;
};

//==============================================================================
// Grille du sequenceur : une rangee de declencheurs (on/off) + une voie editable (note, velocite, duree, proba, glisse, mod)
struct SeqGrid : public juce::Component
{
    explicit SeqGrid (MonSyntheProcessor& p) : proc (p) {}

    int lane = StepSequencerData::laneNote;
    int page = 0;

    int bars() const { return juce::jlimit (1, StepSequencerData::maxBars, (int) proc.apvts.getRawParameterValue ("seqBars")->load() + 1); }
    int stepAt (int x) const { return page * 16 + juce::jlimit (0, 15, x * 16 / juce::jmax (1, getWidth())); }
    static constexpr int trigH = 26, gap = 4;

    void valueRange (int& lo, int& hi) const
    {
        StepSequencerData::laneRange (lane, lo, hi);
        if (lane == StepSequencerData::laneNote) { lo = 36; hi = 84; }
    }

    void paint (juce::Graphics& g) override
    {
        auto& sq = proc.sequencer;
        const int w = getWidth(), h = getHeight(), colW = w / 16;
        const int playing = proc.currentStep.load();
        const int length = bars() * 16;
        const auto accent = Pal::role (lane == 0 ? 0 : lane == 1 ? 1 : lane == 2 ? 2 : lane == 3 ? 3 : lane == 4 ? 4 : 5);
        int lo = 0, hi = 1;
        valueRange (lo, hi);

        for (int i = 0; i < 16; ++i)
        {
            const int s = page * 16 + i;
            const bool inLen = s < length, on = sq.on[(size_t) s].load();
            const float dim = inLen ? 1.0f : 0.35f;
            const int x = i * colW;
            auto trig = juce::Rectangle<float> ((float) x + 2.0f, 1.0f, (float) colW - 4.0f, (float) trigH - 2.0f);
            g.setColour (((i / 4) & 1 ? Pal::panel.brighter (0.25f) : Pal::panel.brighter (0.12f)).withAlpha (dim));
            g.fillRoundedRectangle (trig, 4.0f);
            if (on)
            {
                g.setColour (Pal::role (0).withAlpha (0.85f * dim));
                g.fillRoundedRectangle (trig.reduced (3.0f), 3.0f);
            }
            if (s == playing)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (trig, 4.0f, 2.0f);
            }

            auto col = juce::Rectangle<float> ((float) x + 2.0f, (float) trigH + gap, (float) colW - 4.0f, (float) h - trigH - gap - 1.0f);
            g.setColour (Pal::panel.darker (0.4f).withAlpha (dim));
            g.fillRoundedRectangle (col, 3.0f);
            const int v = sq.get (lane, s);
            if (lane == StepSequencerData::laneSlide)
            {
                if (v)
                {
                    g.setColour (accent.withAlpha (0.9f * dim));
                    g.fillEllipse (col.getCentreX() - 7.0f, col.getCentreY() - 7.0f, 14.0f, 14.0f);
                }
            }
            else
            {
                const float f = juce::jlimit (0.0f, 1.0f, (float) (v - lo) / (float) juce::jmax (1, hi - lo));
                auto bar = col.withTrimmedTop (col.getHeight() * (1.0f - f)).reduced (2.0f, 0.0f);
                g.setColour (accent.withAlpha ((on ? 0.9f : 0.35f) * dim));
                g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (Pal::text.withAlpha (dim));
                g.setFont (Pal::mono (9.5f, true));
                const juce::String txt = lane == StepSequencerData::laneNote ? juce::MidiMessage::getMidiNoteName (v, true, true, 3) : juce::String (v);
                g.drawText (txt, col.toNearestInt().withHeight (13), juce::Justification::centred);
            }
        }
    }

    void apply (const juce::MouseEvent& e, bool first)
    {
        auto& sq = proc.sequencer;
        const int s = stepAt (e.x);
        if (first)
        {
            dragTrig = e.y < trigH;
            dragVal = ! sq.on[(size_t) s].load();
            dragSlide = ! sq.slide[(size_t) s].load();
        }
        if (dragTrig)
        {
            sq.on[(size_t) s] = dragVal;
            ++sq.revision;
        }
        else if (lane == StepSequencerData::laneSlide)
            sq.set (lane, s, dragSlide ? 1 : 0);
        else
        {
            int lo = 0, hi = 1;
            valueRange (lo, hi);
            const float f = 1.0f - juce::jlimit (0.0f, 1.0f, (float) (e.y - trigH - gap) / (float) juce::jmax (1, getHeight() - trigH - gap - 1));
            sq.set (lane, s, lo + (int) std::lround (f * (float) (hi - lo)));
            if (lane == StepSequencerData::laneNote && ! sq.on[(size_t) s].load())
                sq.on[(size_t) s] = true;
        }
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override { apply (e, true); }
    void mouseDrag (const juce::MouseEvent& e) override { apply (e, false); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd) override
    {
        auto& sq = proc.sequencer;
        const int s = stepAt (e.x);
        const int dir = wd.deltaY > 0 ? 1 : -1;
        const int unit = lane == StepSequencerData::laneNote ? (e.mods.isShiftDown() ? 12 : 1) : (e.mods.isShiftDown() ? 10 : 2);
        sq.set (lane, s, sq.get (lane, s) + dir * unit);
        repaint();
    }

    MonSyntheProcessor& proc;
    bool dragTrig = false, dragVal = false, dragSlide = false;
};

//==============================================================================
struct MS0Editor::Content : public juce::Component
{
    struct Panel { juce::Rectangle<int> r; juce::String title; int role; };

    Content (MonSyntheProcessor& p) : proc (p), apvts (p.apvts)
    {
        setLookAndFeel (nullptr);
        buildHeader();
        buildOsc (false, 8);
        buildOsc (true, 352);
        buildMixer();
        buildFilters();
        buildVoice();
        buildInsert();
        buildModulators();
        buildSeq();
        buildRoutes();
        buildDraw();
        buildFx();
        buildKeyboard();
        setModTab (0);
        setFxTab (0);
    }

    //------------------------------------------------------------ helpers
    float raw (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

    void setParam (const juce::String& id, float plain)
    {
        if (auto* q = apvts.getParameter (id))
            q->setValueNotifyingHost (q->convertTo0to1 (plain));
    }

    KnobComp* knob (const juce::String& id, const juce::String& text, int x, int y, int role, std::vector<KnobComp*>* group = nullptr)
    {
        auto* k = new KnobComp (apvts, id, text, Pal::role (role));
        knobs.add (k);
        addAndMakeVisible (k);
        k->setBounds (x, y, 60, 76);
        k->onDropSource = [this] (int src, int target) { assignRoute (src, target); };
        k->onRightClick = [this] (KnobComp& kc) { routeMenu (kc); };
        if (group != nullptr) group->push_back (k);
        return k;
    }

    juce::ComboBox* combo (const juce::String& id, int x, int y, int w, std::vector<juce::Component*>* group = nullptr)
    {
        auto* c = new juce::ComboBox();
        combos.add (c);
        if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
            c->addItemList (cp->choices, 1);
        addAndMakeVisible (c);
        c->setBounds (x, y, w, 22);
        comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (apvts, id, *c));
        if (group != nullptr) group->push_back (c);
        return c;
    }

    juce::TextButton* button (const juce::String& text, int x, int y, int w, int h, std::function<void()> fn)
    {
        auto* b = new juce::TextButton (text);
        buttons.add (b);
        addAndMakeVisible (b);
        b->setBounds (x, y, w, h);
        b->onClick = std::move (fn);
        return b;
    }

    //------------------------------------------------------------ routes de modulation
    static constexpr int numSlots = SynthVoice::numMixSlots;
    static constexpr int lfoColW = 140;
    static int lfoColX (int l) { return 16 + l * 146; }

    // message court affiche dans l'en-tete du panneau MODULATEURS (ex. « 12 routes pleines »)
    void flashMessage (const juce::String& text, bool ok = false)
    {
        modMsg = text;
        modMsgOk = ok;
        modMsgUntil = juce::Time::getMillisecondCounter() + 4500;
        repaint();
    }
    int usedRoutes() const
    {
        int n = 0;
        for (int s = 1; s <= numSlots; ++s)
        {
            const juce::String m = "mx" + juce::String (s);
            if ((int) raw (m + "Src") > 0 && (int) raw (m + "Dst") > 0 && std::abs (raw (m + "Amt")) > 0.001f)
                ++n;
        }
        return n;
    }

    void assignRoute (int src, int target)
    {
        int free = -1;
        for (int s = 1; s <= numSlots; ++s)
        {
            const juce::String n = "mx" + juce::String (s);
            const int ss = (int) raw (n + "Src"), dd = (int) raw (n + "Dst");
            if (ss == src && dd == target && std::abs (raw (n + "Amt")) > 0.001f) { setParam (n + "Amt", 0.5f); repaint(); return; }
            if (free < 0 && (ss == 0 || std::abs (raw (n + "Amt")) < 0.001f)) free = s;
        }
        if (free > 0)
        {
            const juce::String n = "mx" + juce::String (free);
            setParam (n + "Src", (float) src);
            setParam (n + "Dst", (float) target);
            setParam (n + "Amt", 0.5f);
        }
        else
            flashMessage ("12 ROUTES PLEINES : retire-en une (onglet ROUTES, bouton x)");
        repaint();
    }

    void routeMenu (KnobComp& kc)
    {
        if (kc.target == 0)
            return;
        const auto names = MonSyntheProcessor::modSourceNames();
        juce::PopupMenu menu;
        menu.addSectionHeader ("MODULATION  " + MonSyntheProcessor::modTargetNames()[kc.target]);
        static const float amts[] = { -1.0f, -0.75f, -0.5f, -0.25f, 0.25f, 0.5f, 0.75f, 1.0f };
        for (int s = 1; s <= numSlots; ++s)
        {
            const juce::String n = "mx" + juce::String (s);
            const int src = (int) raw (n + "Src");
            if (src > 0 && (int) raw (n + "Dst") == kc.target && std::abs (raw (n + "Amt")) > 0.001f)
            {
                juce::PopupMenu sub;
                for (int k = 0; k < 8; ++k)
                    sub.addItem (1 + s * 100 + 1 + k, juce::String ((int) (amts[k] * 100)) + " %");
                sub.addSeparator();
                sub.addItem (1 + s * 100, "Retirer");
                menu.addSubMenu (names[src] + "   " + juce::String ((int) (raw (n + "Amt") * 100)) + " %", sub);
            }
        }
        juce::PopupMenu add;
        for (const auto& sd : kSources)
            add.addItem (5000 + sd.src, sd.name);
        menu.addSubMenu ("Ajouter une source", add);
        const int target = kc.target;
        juce::Component::SafePointer<Content> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options(), [safe, target] (int res)
        {
            if (safe == nullptr || res == 0) return;
            auto* c = safe.getComponent();
            if (res >= 5000) { c->assignRoute (res - 5000, target); return; }
            const int s = (res - 1) / 100, code = (res - 1) % 100;
            const juce::String n = "mx" + juce::String (s);
            if (code == 0) { c->setParam (n + "Amt", 0.0f); c->setParam (n + "Src", 0.0f); }
            else c->setParam (n + "Amt", amts[code - 1]);
            c->repaint();
        });
    }

    //------------------------------------------------------------ construction des modules
    void tableButton (bool forB, int x, int y, int w)
    {
        const juce::String id = forB ? "tableB" : "tableA";
        auto* b = button ("", x, y, w, 24, {});
        tableButtons.add (b);
        tableBtnForB.push_back (forB);
        b->onClick = [this, id, b]
        {
            const auto names = WavetableBank::tableNames();
            juce::PopupMenu menu;
            for (int c = 0; c < tablelab::numCategories(); ++c)
            {
                juce::PopupMenu sub;
                for (int t = 0; t < tablelab::numTables; ++t)
                    if (juce::String (tablelab::info (t).category) == tablelab::categoryName (c))
                        sub.addItem (1 + t, names[t], true, (int) raw (id) == t);
                menu.addSubMenu (tablelab::categoryName (c), sub);
            }
            juce::PopupMenu ak;
            for (int t = WavetableBank::numClassic; t < WavetableBank::numTables; ++t)
                ak.addItem (1 + t, names[t], true, (int) raw (id) == t);
            menu.addSubMenu ("AKWF (CC0)", ak);
            juce::PopupMenu us;
            for (int t = WavetableBank::numTables; t < WavetableBank::totalTables; ++t)
            {
                const int slot = t - WavetableBank::numTables;
                const bool loaded = proc.getUserTableName (slot) != "(vide)";
                us.addItem (1 + t, "FICHIER " + juce::String (slot + 1) + " : " + proc.getUserTableName (slot), loaded, (int) raw (id) == t);
            }
            us.addSeparator();
            for (int slot = 0; slot < WavetableBank::numUserTables; ++slot)
                us.addItem (9001 + slot, "Charger un fichier (.wav .aif .flac) dans l'emplacement " + juce::String (slot + 1) + "...");
            menu.addSubMenu ("MES FICHIERS", us);
            juce::Component::SafePointer<Content> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (b), [safe, id] (int r)
            {
                if (safe == nullptr || r <= 0) return;
                if (r >= 9001) { safe->chooseUserFile (r - 9001, id); return; }
                safe->setParam (id, (float) (r - 1));
                safe->refreshTexts();
            });
        };
    }

    // choisir un fichier audio pour l'emplacement perso `slot` ; la table est ensuite selectionnee sur l'oscillateur concerne
    void chooseUserFile (int slot, const juce::String& paramId)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choisir un fichier audio (table d'onde)", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        juce::Component::SafePointer<Content> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe, slot, paramId] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (safe != nullptr && f.existsAsFile())
                                      safe->loadUserFile (slot, f, paramId);
                              });
    }

    void loadUserFile (int slot, const juce::File& file, const juce::String& paramId)
    {
        juce::String error;
        if (proc.loadUserWavetable (slot, file, error))
        {
            setParam (paramId, (float) (WavetableBank::numTables + slot));
            flashMessage ("FICHIER " + juce::String (slot + 1) + " CHARGE : " + proc.getUserTableName (slot), true);
            refreshTexts();
        }
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MS1 : fichier non charge",
                                                    error.isNotEmpty() ? error : juce::String ("Import impossible."));
    }

    void buildOsc (bool forB, int x0)
    {
        const int role = forB ? 4 : 0;
        panels.push_back ({ { x0, 54, 340, 248 }, forB ? "OSCILLATEUR B" : "OSCILLATEUR A", role });
        tableButton (forB, x0 + 8, 80, 200);
        combo (forB ? "warpModeB" : "warpModeA", x0 + 214, 81, 118);
        auto* w = new WaveView (proc, forB);
        waves.add (w);
        addAndMakeVisible (w);
        w->setBounds (x0 + 8, 108, 324, 98);
        const int y = 214;
        knob (forB ? "oscBPos" : "position",  "POSITION", x0 + 6,   y, role);
        knob (forB ? "warpAmtB" : "warpAmtA", "WARP",     x0 + 70,  y, role);
        knob (forB ? "oscBOct" : "oscAOct",   "OCTAVE",   x0 + 134, y, role);
        knob (forB ? "oscBTune" : "oscATune", "ACCORD",   x0 + 198, y, role);
        knob (forB ? "oscBLevel" : "oscALevel", "NIVEAU", x0 + 262, y, role);
    }

    void buildMixer()
    {
        panels.push_back ({ { 696, 54, 496, 248 }, "MIXEUR  /  FM  /  BRUIT", 2 });
        combo ("noiseType", 704, 80, 130);
        combo ("fmMode", 842, 80, 100);
        combo ("phaseMode", 950, 80, 120);
        const char* r1[][2] = { { "noiseLevel", "BRUIT" }, { "noiseTone", "TON" }, { "noiseDecay", "DECAY" }, { "subLevel", "SUB" },
                                { "strLevel", "CORDE" }, { "strDecay", "DUREE" }, { "rsLevel", "RESO" }, { "rsDecay", "DUREE" } };
        const char* r2[][2] = { { "fmAmount", "FM" }, { "fmRatio", "RATIO" }, { "fmEnv", "ENV FM" }, { "ringAmount", "RING" },
                                { "amAmount", "AM" }, { "pitchEnvAmt", "ENV PITCH" }, { "pitchEnvDecay", "DUREE" }, { "oscPhase", "PHASE" } };
        for (int i = 0; i < 8; ++i)
        {
            knob (r1[i][0], r1[i][1], 700 + i * 61, 108, 2);
            knob (r2[i][0], r2[i][1], 700 + i * 61, 188, 2);
        }
    }

    void buildFilters()
    {
        panels.push_back ({ { 8, 308, 592, 146 }, "FILTRES", 1 });
        combo ("filterType", 16, 334, 150);
        combo ("f2Type", 336, 334, 110);
        combo ("f2Mode", 452, 334, 100);
        const char* a[][2] = { { "cutoff", "COUPURE" }, { "resonance", "RESO" }, { "drive", "DRIVE" }, { "fltEnvAmount", "ENV" }, { "fltKey", "CLAVIER" } };
        for (int i = 0; i < 5; ++i) knob (a[i][0], a[i][1], 16 + i * 60, 362, 1);
        const char* b[][2] = { { "f2Cutoff", "COUPURE 2" }, { "f2Res", "RESO 2" }, { "f2Mix", "MIX 2" }, { "f2Vowel", "VOYELLE" } };
        for (int i = 0; i < 4; ++i) knob (b[i][0], b[i][1], 336 + i * 60, 362, 1);
        auto* fv = new FilterView (proc);
        addAndMakeVisible (fv);
        filterView.reset (fv);
        fv->setBounds (172, 332, 158, 26);
    }

    void buildVoice()
    {
        panels.push_back ({ { 604, 308, 292, 146 }, "UNISON  /  VOIX", 3 });
        combo ("uniMode", 612, 334, 150);
        auto* m = new juce::ToggleButton ("MONO");
        addAndMakeVisible (m);
        toggles.add (m);
        m->setBounds (772, 334, 80, 22);
        monoAtt = std::make_unique<APVTS::ButtonAttachment> (apvts, "mono", *m);
        const char* a[][2] = { { "detune", "DESACCORD" }, { "spread", "STEREO" }, { "uniBlend", "BLEND" }, { "glide", "GLIDE" } };
        knob ("detune", "DESACCORD", 606, 362, 3);
        knob ("spread", "STEREO", 662, 362, 3);
        knob ("uniBlend", "BLEND", 718, 362, 3);
        knob ("glide", "GLIDE", 774, 362, 3);
        (void) a;
        knob ("unison", "VOIX", 830, 362, 3);
    }

    void buildInsert()
    {
        panels.push_back ({ { 900, 308, 292, 146 }, "INSERT  /  TIMBRE", 5 });
        combo ("distType", 908, 334, 140);
        knob ("distAmt", "QUANTITE", 904, 362, 5);
        knob ("distMix", "MIX", 960, 362, 5);
        knob ("tbAmt", "TIMBRE", 1016, 362, 5);
        knob ("tbDecay", "DUREE", 1072, 362, 5);
        knob ("tbEnd", "FIN", 1128, 362, 5);
    }

    void buildHeader()
    {
        prevBtn = button ("<", 330, 12, 30, 26, [this] { stepPreset (-1); });
        nextBtn = button (">", 700, 12, 30, 26, [this] { stepPreset (+1); });
        presetBtn = button ("", 364, 12, 332, 26, [this] { presetMenu(); });
        auto* ms = new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
        addAndMakeVisible (ms);
        masterSlider.reset (ms);
        ms->setBounds (820, 14, 160, 22);
        ms->setColour (juce::Slider::trackColourId, Pal::role (0));
        ms->setColour (juce::Slider::thumbColourId, Pal::role (0));
        masterAtt = std::make_unique<APVTS::SliderAttachment> (apvts, "master", *ms);
        const char* sz[] = { "P", "M", "G" };
        for (int i = 0; i < 3; ++i)
            button (sz[i], 990 + i * 28, 13, 26, 24, [this, i] { if (onSize) onSize (i == 0 ? 0.65f : i == 1 ? 0.85f : 1.0f); });
        combo ("quality", 1080, 13, 112);
        kbBtn = button ("CLAVIER", 738, 12, 76, 26, [this] { kbOn = ! kbOn; kbBtn->setToggleState (kbOn, juce::dontSendNotification); if (onKeyboard) onKeyboard (kbOn); });
    }

    void buildModulators()
    {
        panels.push_back ({ { 8, 460, 752, 312 }, "MODULATEURS    (glisse une source sur un potard)", 0 });
        // source pills
        int i = 0;
        for (const auto& sd : kSources)
        {
            auto* pl = new SourcePill (sd.src, sd.name, Pal::role (sd.src == 9 || (sd.src >= 10 && sd.src <= 12) ? 4 : (sd.src == 1 || sd.src == 8 || sd.src == 14 || sd.src == 15) ? 0 : (sd.src == 2 || sd.src == 3 || sd.src == 13) ? 1 : sd.src == 18 ? 5 : 3));
            pills.add (pl);
            addAndMakeVisible (pl);
            const int row = i < 9 ? 0 : 1, col = i < 9 ? i : i - 9;
            pl->setBounds (16 + col * 82, 512 + row * 28, 78, 24);
            ++i;
        }
        const char* tabs[] = { "ENVELOPPES", "LFO", "JEU", "SEQ", "ROUTES", "DESSIN" };
        for (int t = 0; t < 6; ++t)
            modTabBtn[t] = button (tabs[t], 16 + t * 92, 484, 88, 22, [this, t] { setModTab (t); });

        // --- enveloppes
        struct E { const char* a; const char* d; const char* s; const char* r; const char* name; int role; };
        const E es[] = { { "attack", "decay", "sustain", "release", "VOLUME", 0 },
                         { "fltAttack", "fltDecay", "fltSustain", "fltRelease", "FILTRE", 1 },
                         { "modAttack", "modDecay", "modSustain", "modRelease", "MOD", 2 } };
        for (int e = 0; e < 3; ++e)
        {
            const int x = 16 + e * 246;
            auto* v = new EnvView (proc, es[e].a, es[e].d, es[e].s, es[e].r, Pal::role (es[e].role));
            addAndMakeVisible (v);
            envViews.add (v);
            v->setBounds (x, 584, 238, 66);
            modTabComps[0].push_back (v);
            const char* nm[] = { "A", "D", "S", "R" };
            const char* ids[] = { es[e].a, es[e].d, es[e].s, es[e].r };
            for (int k = 0; k < 4; ++k)
            {
                auto* kc = knob (ids[k], nm[k], x + k * 59, 654, es[e].role);
                modTabComps[0].push_back (kc);
            }
        }
        modTabComps[0].push_back (knob ("modAmount", "QTE MOD", 700, 584, 2));
        // --- LFO : quatre colonnes titrees (le titre est dessine dans paint), un dessin anime par LFO, un bloc commun a droite
        const char* sh[] = { "lfoShape", "lfo2Shape", "lfo3Shape", "lfo4Shape" };
        const char* sy[] = { "lfoSync", "lfo2Sync", "lfo3Sync", "lfo4Sync" };
        const char* rt[] = { "lfoRate", "lfo2Rate", "lfo3Rate", "lfo4Rate" };
        for (int l = 0; l < 4; ++l)
        {
            const int x = lfoColX (l);
            modTabComps[1].push_back (combo (sh[l], x, 590, lfoColW));
            modTabComps[1].push_back (combo (sy[l], x, 616, lfoColW));
            auto* lv = new LfoView (proc, sh[l], sy[l], rt[l], Pal::role (0));
            addAndMakeVisible (lv);
            lfoViews.add (lv);
            lv->setBounds (x, 642, lfoColW, 48);
            modTabComps[1].push_back (lv);
            lfoRateKnob[l] = knob (rt[l], "VITESSE", x + (lfoColW - 60) / 2, 692, 0);
            modTabComps[1].push_back (lfoRateKnob[l]);
        }
        modTabComps[1].push_back (knob ("lfoFade", "MONTEE", 606, 596, 0));
        modTabComps[1].push_back (knob ("lfoDepth", "INTENSITE", 676, 596, 0));
        // --- jeu
        const char* mc[][2] = { { "macro1", "MACRO 1" }, { "macro2", "MACRO 2" }, { "macro3", "MACRO 3" }, { "macro4", "MACRO 4" },
                                { "velAmp", "VEL VOL" }, { "velFilter", "VEL FILTRE" }, { "ampKey", "NIV CLAVIER" }, { "bendRange", "BEND" } };
        for (int i2 = 0; i2 < 8; ++i2)
            modTabComps[2].push_back (knob (mc[i2][0], mc[i2][1], 16 + i2 * 80, 600, i2 < 4 ? 4 : 3));
    }

    void buildFx()
    {
        panels.push_back ({ { 764, 460, 428, 312 }, "EFFETS  /  SORTIE", 5 });
        const char* tabs[] = { "CHORUS", "DELAY", "REVERB", "PHASER" };
        for (int t = 0; t < 4; ++t)
            fxTabBtn[t] = button (tabs[t], 772 + t * 76, 484, 72, 22, [this, t] { setFxTab (t); });
        struct F { const char* id; const char* l; };
        const std::vector<F> fx[4] = {
            { { "chorusMix", "MIX" }, { "chorusRate", "VITESSE" }, { "chorusDepth", "PROFOND." }, { "chorusDelay", "DELAI" }, { "chorusFeedback", "FEEDBACK" } },
            { { "delayMix", "MIX" }, { "delayTime", "TEMPS" }, { "delayFeedback", "FEEDBACK" }, { "delayLP", "AIGU" }, { "delayHP", "GRAVE" } },
            { { "reverbMix", "MIX" }, { "reverbSize", "TAILLE" }, { "reverbDamp", "AMORTI" }, { "reverbPre", "PRE-DELAY" }, { "reverbLP", "AIGU" }, { "reverbHP", "GRAVE" } },
            { { "phaserMix", "MIX" }, { "phaserRate", "VITESSE" }, { "phaserDepth", "PROFOND." }, { "phaserFeedback", "FEEDBACK" }, { "phaserCentre", "CENTRE" } } };
        for (int t = 0; t < 4; ++t)
        {
            if (t == 1)
            {
                fxTabComps[1].push_back (combo ("delaySync", 772, 512, 100));
                fxTabComps[1].push_back (combo ("delayMode", 880, 512, 120));
            }
            int i = 0;
            for (const auto& f : fx[t])
            {
                fxTabComps[t].push_back (knob (f.id, f.l, 772 + (i % 6) * 66, 540, 5));
                ++i;
            }
        }
        panels.push_back ({ { 772, 626, 412, 140 }, "SORTIE", 3 });
        const char* o[][2] = { { "compThresh", "COMP SEUIL" }, { "compRatio", "RATIO" }, { "compMix", "COMP MIX" }, { "width", "LARGEUR" }, { "eqOut", "EQ" }, { "limCeil", "LIMITEUR" } };
        for (int i2 = 0; i2 < 6; ++i2)
            knob (o[i2][0], o[i2][1], 776 + i2 * 66, 650, 3);
    }

    void setModTab (int t)
    {
        curModTab = t;
        for (int i = 0; i < 6; ++i)
            for (auto* c : modTabComps[i]) c->setVisible (i == t);
        for (int i = 0; i < 6; ++i) modTabBtn[i]->setToggleState (i == t, juce::dontSendNotification);
        repaint();
    }
    void setFxTab (int t)
    {
        curFxTab = t;
        for (int i = 0; i < 4; ++i)
            for (auto* c : fxTabComps[i]) c->setVisible (i == t);
        for (int i = 0; i < 4; ++i) fxTabBtn[i]->setToggleState (i == t, juce::dontSendNotification);
        repaint();
    }

    //------------------------------------------------------------ sequenceur
    void buildSeq()
    {
        auto& tab = modTabComps[3];
        auto addBtn = [&] (const juce::String& text, int x, int y, int w, int h, std::function<void()> fn)
        {
            auto* b = button (text, x, y, w, h, std::move (fn));
            tab.push_back (b);
            return b;
        };

        // ligne A : transport, tempo, vitesse, longueur, duree de note, motifs
        playBtn = addBtn ("PLAY", 16, 580, 46, 24, {});
        playBtn->setClickingTogglesState (true);
        playBtn->setColour (juce::TextButton::buttonOnColourId, Pal::role (0));
        playAtt = std::make_unique<APVTS::ButtonAttachment> (apvts, "seqOn", *playBtn);
        recBtn = addBtn ("REC", 66, 580, 40, 24, {});
        recBtn->setClickingTogglesState (true);
        recBtn->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd0314a));
        recAtt = std::make_unique<APVTS::ButtonAttachment> (apvts, "seqRec", *recBtn);

        tempoSlider.reset (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
        tempoSlider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
        addAndMakeVisible (*tempoSlider);
        tempoSlider->setBounds (112, 580, 138, 24);
        tempoAtt = std::make_unique<APVTS::SliderAttachment> (apvts, "seqTempo", *tempoSlider);
        tab.push_back (tempoSlider.get());
        tab.push_back (combo ("seqRate", 256, 581, 62));
        tab.push_back (combo ("seqBars", 322, 581, 96));
        gateSlider.reset (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox));
        addAndMakeVisible (*gateSlider);
        gateSlider->setBounds (424, 580, 84, 24);
        gateSlider->setPopupDisplayEnabled (true, true, nullptr);
        gateAtt = std::make_unique<APVTS::SliderAttachment> (apvts, "seqGate", *gateSlider);
        tab.push_back (gateSlider.get());
        for (int i = 0; i < 8; ++i)
        {
            auto* b = addBtn (juce::String (i + 1), 520 + i * 28, 580, 26, 24, [this, i] { proc.sequencer.selectPattern (i); refreshTexts(); });
            patBtn[i] = b;
        }

        // ligne B : voies, outils, pages
        const char* lanes[] = { "NOTE", "VELO", "DUREE", "PROBA", "GLISSE", "MOD" };
        for (int i = 0; i < 6; ++i)
            laneBtn[i] = addBtn (lanes[i], 16 + i * 54, 610, 52, 22, [this, i] { stepGrid->lane = i; refreshTexts(); });
        addBtn ("ALEA", 344, 610, 50, 22, [this] { randomizeLane(); });
        addBtn ("VIDER", 396, 610, 50, 22, [this] { clearLane(); });
        addBtn ("<", 448, 610, 28, 22, [this] { proc.sequencer.rotate (-1, seqLength()); });
        addBtn (">", 478, 610, 28, 22, [this] { proc.sequencer.rotate (+1, seqLength()); });
        addBtn ("COPIE", 510, 610, 50, 22, [this] { clip = proc.sequencer.snapshot(); hasClip = true; });
        addBtn ("COLLE", 562, 610, 50, 22, [this] { if (hasClip) proc.sequencer.load (clip); });
        for (int i = 0; i < 4; ++i)
            pageBtn[i] = addBtn ("M" + juce::String (i + 1), 618 + i * 33, 610, 32, 22, [this, i] { stepGrid->page = i; refreshTexts(); });

        stepGrid = std::make_unique<SeqGrid> (proc);
        addAndMakeVisible (*stepGrid);
        stepGrid->setBounds (16, 638, 704, 128);
        tab.push_back (stepGrid.get());
    }

    //------------------------------------------------------------ onglet ROUTES : les 12 branchements, editables
    void buildRoutes()
    {
        auto& tab = modTabComps[4];
        const int colW = 356, rowH = 29, y0 = 592;
        for (int s = 1; s <= numSlots; ++s)
        {
            const juce::String n = "mx" + juce::String (s);
            const int col = (s - 1) / 6, row = (s - 1) % 6;
            const int x = 16 + col * (colW + 8), y = y0 + row * rowH;
            auto* cs = combo (n + "Src", x, y, 80);
            auto* cd = combo (n + "Dst", x + 84, y, 134);
            tab.push_back (cs);
            tab.push_back (cd);

            auto* sl = new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
            sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 38, 22);
            sl->setBounds (x + 222, y, 108, 22);
            addAndMakeVisible (sl);
            routeSliders.push_back (std::unique_ptr<juce::Slider> (sl));
            routeAmtAtt.push_back (std::make_unique<APVTS::SliderAttachment> (apvts, n + "Amt", *sl));
            sl->textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
            sl->valueFromTextFunction = [] (const juce::String& t) { return (double) t.retainCharacters ("-0123456789.").getFloatValue() / 100.0; };
            sl->updateText();
            tab.push_back (sl);

            tab.push_back (button ("x", x + 334, y, 22, 22, [this, n]
            {
                setParam (n + "Amt", 0.0f);
                setParam (n + "Src", 0.0f);
                setParam (n + "Dst", 0.0f);
                repaint();
            }));

            // une source et une cible choisies dans la liste : si la quantite est a zero, on la met a 50 % pour que ca s'entende
            auto fill = [this, n]
            {
                if ((int) raw (n + "Src") > 0 && (int) raw (n + "Dst") > 0 && std::abs (raw (n + "Amt")) < 0.001f)
                    setParam (n + "Amt", 0.5f);
            };
            cs->onChange = fill;
            cd->onChange = fill;
        }
    }

    //------------------------------------------------------------ onglet DESSIN : la courbe du LFO « dessine »
    void buildDraw()
    {
        auto& tab = modTabComps[5];
        drawView = std::make_unique<DrawLfoView> (proc);
        addAndMakeVisible (*drawView);
        drawView->setBounds (16, 572, 520, 158);
        tab.push_back (drawView.get());
        const char* names[5] = { "RAMPE", "SINUS", "ALEA", "ESCALIER", "PLAT" };
        for (int i = 0; i < 5; ++i)
            tab.push_back (button (names[i], 16 + i * 104, 738, 100, 22, [this, i] { drawView->setShape (i); }));
        tab.push_back (combo ("dwSync", 548, 574, 196));
        drawRateKnob = knob ("dwRate", "VITESSE", 548, 604, 3);
        tab.push_back (drawRateKnob);
        tab.push_back (knob ("dwSmooth", "LISSAGE", 616, 604, 3));
        tab.push_back (knob ("dwSteps", "PAS", 684, 604, 3));
    }

    int seqLength() const { return juce::jlimit (1, StepSequencerData::maxBars, (int) raw ("seqBars") + 1) * 16; }

    void randomizeLane()
    {
        auto& sq = proc.sequencer;
        juce::Random rng;
        const int len = seqLength(), lane = stepGrid->lane;
        static const int scale[] = { 0, 3, 5, 7, 10, 12 };
        const int root = juce::jlimit (36, 60, sq.get (StepSequencerData::laneNote, 0));
        for (int i = 0; i < len; ++i)
        {
            switch (lane)
            {
                case StepSequencerData::laneNote:
                    sq.on[(size_t) i] = rng.nextInt (100) < 55;
                    sq.set (lane, i, root + scale[rng.nextInt (6)] + (rng.nextInt (5) == 0 ? 12 : 0));
                    break;
                case StepSequencerData::laneVel:   sq.set (lane, i, 60 + rng.nextInt (68)); break;
                case StepSequencerData::laneLen:   sq.set (lane, i, 20 + rng.nextInt (81)); break;
                case StepSequencerData::laneProb:  { static const int p[] = { 100, 100, 75, 50 }; sq.set (lane, i, p[rng.nextInt (4)]); break; }
                case StepSequencerData::laneSlide: sq.set (lane, i, rng.nextInt (100) < 20 ? 1 : 0); break;
                default:                           sq.set (lane, i, rng.nextInt (101)); break;
            }
        }
        ++sq.revision;
    }

    void clearLane()
    {
        auto& sq = proc.sequencer;
        const int lane = stepGrid->lane;
        for (int i = 0; i < StepSequencerData::maxSteps; ++i)
        {
            if (lane == StepSequencerData::laneNote)
                sq.on[(size_t) i] = false;
            else
                sq.set (lane, i, StepSequencerData::laneDefault (lane));
        }
        ++sq.revision;
    }

    //------------------------------------------------------------ clavier a l'ecran
    void buildKeyboard()
    {
        keyboard = std::make_unique<juce::MidiKeyboardComponent> (proc.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard);
        keyboard->setAvailableRange (36, 96);
        keyboard->setKeyWidth (24.0f);
        keyboard->setLowestVisibleKey (36);
        keyboard->setWantsKeyboardFocus (true);
        keyboard->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, Pal::text.withMultipliedBrightness (0.85f));
        keyboard->setColour (juce::MidiKeyboardComponent::blackNoteColourId, Pal::bg.darker (0.4f));
        keyboard->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, Pal::line);
        keyboard->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Pal::role (0).withAlpha (0.85f));
        keyboard->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Pal::role (0).withAlpha (0.25f));
        keyboard->setBounds (8, H + 4, W - 16, KB - 8);
        addChildComponent (*keyboard);
    }

    void setKeyboardShown (bool shown)
    {
        keyboard->setVisible (shown);
        if (shown)
            keyboard->grabKeyboardFocus();
    }

    //------------------------------------------------------------ presets
    void stepPreset (int d)
    {
        const int n = MonSyntheProcessor::getNumFactoryPresets();
        if (n <= 0) return;
        presetIdx = (presetIdx + d + n) % n;
        proc.loadFactoryPreset (presetIdx);
        refreshTexts();
    }
    void presetMenu()
    {
        juce::PopupMenu menu;
        juce::StringArray cats;
        for (int i = 0; i < MonSyntheProcessor::getNumFactoryPresets(); ++i)
            cats.addIfNotAlreadyThere (MonSyntheProcessor::getFactoryPresetCategory (i));
        for (const auto& c : cats)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < MonSyntheProcessor::getNumFactoryPresets(); ++i)
                if (MonSyntheProcessor::getFactoryPresetCategory (i) == c)
                    sub.addItem (1 + i, MonSyntheProcessor::getFactoryPresetName (i), true, i == presetIdx);
            menu.addSubMenu (c, sub);
        }
        juce::Component::SafePointer<Content> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetBtn), [safe] (int r)
        {
            if (safe != nullptr && r > 0) { safe->presetIdx = r - 1; safe->proc.loadFactoryPreset (r - 1); safe->refreshTexts(); }
        });
    }

    void refreshTexts()
    {
        const auto names = WavetableBank::tableNames();
        for (int i = 0; i < tableButtons.size(); ++i)
        {
            const int ti = juce::jlimit (0, names.size() - 1, (int) raw (tableBtnForB[(size_t) i] ? "tableB" : "tableA"));
            tableButtons[i]->setButtonText (ti >= WavetableBank::numTables
                                                ? "FICHIER " + juce::String (ti - WavetableBank::numTables + 1) + " : " + proc.getUserTableName (ti - WavetableBank::numTables)
                                                : names[ti]);
        }
        if (stepGrid != nullptr)
        {
            for (int i = 0; i < 6; ++i) laneBtn[i]->setToggleState (stepGrid->lane == i, juce::dontSendNotification);
            for (int i = 0; i < 4; ++i) pageBtn[i]->setToggleState (stepGrid->page == i, juce::dontSendNotification);
            for (int i = 0; i < 8; ++i) patBtn[i]->setToggleState (proc.sequencer.currentPattern() == i, juce::dontSendNotification);
        }
        {
            static const char* sy[] = { "lfoSync", "lfo2Sync", "lfo3Sync", "lfo4Sync" };
            for (int l = 0; l < 4; ++l)
                if (lfoRateKnob[l] != nullptr)
                {
                    const bool synced = (int) raw (sy[l]) > 0;
                    lfoRateKnob[l]->label.setText (synced ? "SYNCHRO" : "VITESSE", juce::dontSendNotification);
                    lfoRateKnob[l]->slider.setEnabled (! synced);
                    lfoRateKnob[l]->setAlpha (synced ? 0.4f : 1.0f);
                }
            if (drawRateKnob != nullptr)
            {
                const bool synced = (int) raw ("dwSync") > 0;
                drawRateKnob->label.setText (synced ? "SYNCHRO" : "VITESSE", juce::dontSendNotification);
                drawRateKnob->slider.setEnabled (! synced);
                drawRateKnob->setAlpha (synced ? 0.4f : 1.0f);
            }
            if (modTabBtn[4] != nullptr)
                modTabBtn[4]->setButtonText ("ROUTES " + juce::String (usedRoutes()) + "/" + juce::String (numSlots));
        }
        const int n = MonSyntheProcessor::getNumFactoryPresets();
        presetBtn->setButtonText (n > 0 ? MonSyntheProcessor::getFactoryPresetName (juce::jlimit (0, n - 1, presetIdx)) : juce::String ("---"));
        repaint();
    }

    //------------------------------------------------------------ dessin
    void paint (juce::Graphics& g) override
    {
        g.fillAll (Pal::bg);
        g.setColour (Pal::text);
        g.setFont (Pal::mono (30.0f, true));
        g.drawText ("MS1", 16, 6, 120, 38, juce::Justification::centredLeft);
        g.setFont (Pal::mono (10.0f));
        g.setColour (Pal::dim);
        g.drawText ("ANKS Labs", 16, 34, 120, 12, juce::Justification::centredLeft);
        g.drawText ("VOLUME", 820, 2, 160, 12, juce::Justification::centredLeft);
        for (const auto& p : panels)
        {
            g.setColour (Pal::panel);
            g.fillRoundedRectangle (p.r.toFloat(), 6.0f);
            g.setColour (Pal::role (p.role).withAlpha (0.55f));
            g.drawRoundedRectangle (p.r.toFloat().reduced (0.5f), 6.0f, 1.0f);
            g.setColour (Pal::role (p.role));
            g.setFont (Pal::mono (11.0f, true));
            g.drawText (p.title, p.r.getX() + 10, p.r.getY() + 4, p.r.getWidth() - 20, 16, juce::Justification::centredLeft);
        }
        if (curModTab == 1)
        {
            for (int l = 0; l < 4; ++l)
            {
                g.setColour (Pal::role (0));
                g.setFont (Pal::mono (11.0f, true));
                g.drawText ("LFO " + juce::String (l + 1), lfoColX (l), 570, lfoColW, 16, juce::Justification::centredLeft);
            }
            g.setColour (Pal::role (0));
            g.setFont (Pal::mono (11.0f, true));
            g.drawText ("COMMUN", 606, 570, 140, 16, juce::Justification::centredLeft);
            g.setColour (Pal::dim);
            g.setFont (Pal::mono (8.5f));
            g.drawFittedText ("MONTEE : les 4 LFO demarrent a zero et montent en ce nombre de secondes.\n\nINTENSITE : envoie LFO 1 sur POSITION de l'oscillateur A (branchement fixe, en plus des routes).",
                              606, 676, 140, 92, juce::Justification::topLeft, 12);
        }
        if (curModTab == 5)
        {
            g.setColour (Pal::dim);
            g.setFont (Pal::mono (8.5f));
            g.drawFittedText ("Dessine la courbe a la souris dans le cadre ; clic droit = remet a zero.\n\nPAS : nombre de marches (2 a 32).\nLISSAGE : 0 = escalier, 1 = rampe.\n\nBranche la pastille DESSIN sur un potard comme n'importe quelle source.",
                              548, 684, 196, 84, juce::Justification::topLeft, 12);
        }
        if (curModTab == 4)
        {
            g.setColour (Pal::dim);
            g.setFont (Pal::mono (8.5f));
            for (int col = 0; col < 2; ++col)
            {
                const int x = 16 + col * 364;
                g.drawText ("SOURCE", x, 578, 80, 11, juce::Justification::centredLeft);
                g.drawText ("CIBLE", x + 84, 578, 134, 11, juce::Justification::centredLeft);
                g.drawText ("QUANTITE", x + 222, 578, 108, 11, juce::Justification::centredLeft);
            }
        }
        if (modMsg.isNotEmpty() && juce::Time::getMillisecondCounter() < modMsgUntil)
        {
            g.setColour (modMsgOk ? juce::Colour (0xff3ddc97) : juce::Colour (0xffd0314a));
            g.setFont (Pal::mono (9.5f, true));
            g.drawText (modMsg, 330, 463, 424, 14, juce::Justification::centredRight);
        }
        if (curModTab == 3)
        {
            g.setColour (Pal::dim);
            g.setFont (Pal::mono (8.5f));
            g.drawText ("TEMPO", 112, 568, 100, 11, juce::Justification::centredLeft);
            g.drawText ("PAS", 256, 568, 62, 11, juce::Justification::centredLeft);
            g.drawText ("LONGUEUR", 322, 568, 96, 11, juce::Justification::centredLeft);
            g.drawText ("DUREE NOTE", 424, 568, 90, 11, juce::Justification::centredLeft);
            g.drawText ("MOTIF", 520, 568, 90, 11, juce::Justification::centredLeft);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        for (auto* k : knobs)
        {
            if (! k->isVisible() || k->target == 0)
                continue;
            float total = 0.0f;
            for (int s = 1; s <= numSlots; ++s)
            {
                const juce::String n = "mx" + juce::String (s);
                if ((int) raw (n + "Src") > 0 && (int) raw (n + "Dst") == k->target)
                    total += raw (n + "Amt");
            }
            if (std::abs (total) < 0.001f)
                continue;
            auto& sl = k->slider;
            const auto b = sl.getBounds().toFloat() + k->getPosition().toFloat();
            const float rad = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 1.0f;
            const float a0 = juce::MathConstants<float>::pi * 1.2f, a1 = juce::MathConstants<float>::pi * 2.8f;
            const float pos = (float) sl.valueToProportionOfLength (sl.getValue());
            const float from = a0 + (a1 - a0) * pos;
            const float to = a0 + (a1 - a0) * juce::jlimit (0.0f, 1.0f, pos + total * 0.5f);
            juce::Path p;
            p.addCentredArc (b.getCentreX(), b.getCentreY(), rad, rad, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.strokePath (p, juce::PathStrokeType (2.6f));
        }
    }

    //------------------------------------------------------------ membres
    MonSyntheProcessor& proc;
    APVTS& apvts;
    std::vector<Panel> panels;
    juce::OwnedArray<KnobComp> knobs;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<SourcePill> pills;
    juce::OwnedArray<WaveView> waves;
    juce::OwnedArray<EnvView> envViews;
    juce::OwnedArray<LfoView> lfoViews;
    std::unique_ptr<DrawLfoView> drawView;
    KnobComp* drawRateKnob = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;
    bool modMsgOk = false;
    std::vector<std::unique_ptr<juce::Slider>> routeSliders;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> routeAmtAtt;
    juce::String modMsg;
    juce::uint32 modMsgUntil = 0;
    KnobComp* lfoRateKnob[4] {};
    juce::Array<juce::TextButton*> tableButtons;
    std::vector<bool> tableBtnForB;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtt;
    std::unique_ptr<APVTS::ButtonAttachment> monoAtt;
    std::unique_ptr<APVTS::SliderAttachment> masterAtt;
    std::unique_ptr<juce::Slider> masterSlider;
    std::unique_ptr<FilterView> filterView;
    juce::TextButton *prevBtn = nullptr, *nextBtn = nullptr, *presetBtn = nullptr;
    juce::TextButton* modTabBtn[6] {};
    juce::TextButton* fxTabBtn[4] {};
    std::vector<juce::Component*> modTabComps[6], fxTabComps[4];
    int curModTab = 0, curFxTab = 0, presetIdx = 0;
    std::function<void (float)> onSize;
    std::function<void (bool)> onKeyboard;
    static constexpr int KB = 72;
    juce::TextButton *playBtn = nullptr, *recBtn = nullptr, *patBtn[8] {}, *laneBtn[6] {}, *pageBtn[4] {}, *kbBtn = nullptr;
    std::unique_ptr<APVTS::ButtonAttachment> playAtt, recAtt;
    std::unique_ptr<juce::Slider> tempoSlider, gateSlider;
    std::unique_ptr<APVTS::SliderAttachment> tempoAtt, gateAtt;
    std::unique_ptr<SeqGrid> stepGrid;
    std::unique_ptr<juce::MidiKeyboardComponent> keyboard;
    StepSequencerData::PatData clip;
    bool hasClip = false, kbOn = false;
};

//==============================================================================
MS0Editor::MS0Editor (MonSyntheProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    Pal::update (0.52f);
    laf.refreshColours();
    setLookAndFeel (&laf);
    content = std::make_unique<Content> (p);
    content->setLookAndFeel (&laf);
    addAndMakeVisible (*content);
    content->refreshTexts();
    const juce::File sizeFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ANKS Labs/MS1size.txt");
    float s0 = 0.65f;
    if (sizeFile.existsAsFile())
        s0 = juce::jlimit (0.4f, 1.6f, sizeFile.loadFileAsString().getFloatValue());
    content->onSize = [this, sizeFile] (float s)
    {
        sizeFile.getParentDirectory().createDirectory();
        sizeFile.replaceWithText (juce::String (s));
        setSize ((int) (W * s), (int) (contentH() * s));
    };
    content->onKeyboard = [this] (bool shown)
    {
        kbShown = shown;
        content->setKeyboardShown (shown);
        getConstrainer()->setFixedAspectRatio ((double) W / (double) contentH());
        setSize (getWidth(), (int) std::lround ((double) getWidth() * contentH() / W));
    };
    kbShown = proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone;      // sans hote : le clavier est affiche d'office
    content->kbOn = kbShown;
    content->kbBtn->setToggleState (kbShown, juce::dontSendNotification);
    content->setKeyboardShown (kbShown);
    setResizable (true, true);
    setResizeLimits (W * 2 / 5, (H + 72) * 2 / 5, W * 2, (H + 72) * 2);
    getConstrainer()->setFixedAspectRatio ((double) W / (double) contentH());
    setSize ((int) (W * s0), (int) (contentH() * s0));
    startTimerHz (15);
}

MS0Editor::~MS0Editor()
{
    stopTimer();
    content->setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void MS0Editor::paint (juce::Graphics& g) { g.fillAll (Pal::bg); }

void MS0Editor::resized()
{
    content->setBounds (0, 0, W, contentH());
    content->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W));
}

bool MS0Editor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac")
            return true;
    }
    return false;
}

void MS0Editor::filesDropped (const juce::StringArray& files, int x, int)
{
    if (files.isEmpty())
        return;
    const float ux = (float) x / ((float) getWidth() / (float) W);      // x dans le repere 1200 px de l'interface
    const bool forB = ux >= 352.0f && ux < 692.0f;                     // depose sur l'oscillateur B -> FICHIER 2 ; ailleurs -> FICHIER 1 sur A
    content->loadUserFile (forB ? 1 : 0, juce::File (files[0]), forB ? "tableB" : "tableA");
}

void MS0Editor::timerCallback()
{
    content->refreshTexts();
}

void MS0Editor::showTabForSnapshot (int modTab, int fxTab)
{
    content->setModTab (modTab);
    content->setFxTab (fxTab);
}

void MS0Editor::snapshotSetup (bool keyboard, int seqLane)
{
    kbShown = keyboard;
    content->kbOn = keyboard;
    content->kbBtn->setToggleState (keyboard, juce::dontSendNotification);
    content->setKeyboardShown (keyboard);
    content->stepGrid->lane = seqLane;
    setSize (W, contentH());
}
