// RANDOMIZER X - ANKS Labs
// Interface : Vue Rack (0.9.0)
#include "EditorCommon.h"

// ====================================================================== vue Rack (0.9.0)

juce::String RackView::originOf (const ModuleDesc& d)
{
    const juce::String h (d.help);
    if (d.type == "PLAITS") return "Mutable";
    if (h.contains ("FRAGMENT ENGINE")) return "FRAGMENT";
    if (h.contains ("Surge")) return "Surge";
    if (h.contains ("MODULAR")) return "MODULAR";
    if (h.contains ("RMC7")) return "RMC7";
    if (h.contains ("MS1")) return "MS1";
    return "ANKS";
}

juce::String RackView::portLabel (const ModuleDesc& d, bool input, int port)
{
    const auto& names = input ? d.ins : d.outs;
    if (port < 0 || port >= (int) names.size()) return {};
    const std::string& n = names[(size_t) port];
    if (n == "L") return input ? juce::String ("G") : U ("SORT. G");
    if (n == "R") return input ? juce::String ("D") : U ("SORT. D");
    if (n == "OUT") return U ("SORTIE");
    if (n == "IN") return U ("ENTRÉE");
    if (n == "GATE") return U ("PORTE");
    if (n == "PITCH") return U ("NOTE");
    if (n == "REPEAT") return U ("RÉPÈTE");
    if (n == "SLIDE") return U ("GLISSÉ");
    return juce::String (n);
}

int RackView::cableKind (const Model& m, int src, int port)
{
    if (src < 0 || src >= (int) m.modules.size()) return 0;
    auto* d = findModule (m.modules[(size_t) src].type);
    if (! d) return 0;
    if (d->category == "Sequenceurs") return 1;
    if (d->category == "Modulation" && d->type != "VCA") return 2;
    if (port >= 0 && port < (int) d->outs.size() && d->outs[(size_t) port] == "S&H") return 2;
    return 0;
}

juce::Colour RackView::kindColour (int k) { return k == 1 ? noteBlue : (k == 2 ? violet : accent); }

juce::String RackView::moduleTitle (const Model& m, int mi, int fromTrack)
{
    if (mi < 0 || mi >= (int) m.modules.size()) return "?";
    const auto& ms = m.modules[(size_t) mi];
    auto* d = findModule (ms.type);
    juce::String s = d ? rackName (*d) : juce::String (ms.type);
    if (ms.part >= 0 && ms.part != fromTrack && ms.part < (int) m.parts.size())
        s << U (" (piste ") << (ms.part + 1) << ")";
    return s;
}

// ---------------------------------------------------------------- un module
RackModule::RackModule (RackView& r, RandomizerProcessor& p, int t, int m) : module (m), track (t), rack (r), proc (p)
{
    const auto& model = proc.getModel();
    const auto& ms = model.modules[(size_t) module];
    desc = findModule (ms.type);
    if (! desc) { setSize (112, 80); return; }
    colour = familyColour (desc->category);
    modulator = RandomizerProcessor::isRackModulator (*desc);
    name = rackName (*desc);
    origin = RackView::originOf (*desc);
    nIn = juce::jmin ((int) desc->ins.size(), kMaxIn);
    nOut = juce::jmin ((int) desc->outs.size(), kMaxOut);
    setTooltip (U (desc->help.c_str()) + U ("\nGlisse le titre pour déplacer · clic droit : remplacer, retirer, aller à la source"));
    if (ms.type == "TRIGSEQ" || ms.type == "STEPSEQ" || ms.type == "EUCLID" || ms.type == "RANDOM" || ms.type == "TURING" || ms.type == "ARP") ledKind = 1;
    else if (ms.type == "STEPLFO") ledKind = 2;

    for (int k = 0; k < (int) desc->params.size(); ++k)
    {
        const auto& pd = desc->params[(size_t) k];
        if (screenParam < 0 && ledKind == 0 && ! pd.hidden && ! pd.choices.empty() && (pd.rebuild || pd.choices.size() >= 3)) screenParam = k;
        if (! rackShowsParam (*desc, k)) continue;
        pidx.push_back (k);
        const int idx = knobs.size();
        auto* s = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox));
        s->setRange (pd.min, pd.max, pd.steps > 0 ? 1.0 : 0.0);
        const juce::String unit = U (pd.unit);
        if ((unit == "Hz" || unit == "s" || unit == "ms") && pd.min > 0) s->setSkewFactorFromMidPoint (std::sqrt (pd.min * pd.max));
        s->setColour (juce::Slider::trackColourId, pd.varies ? colour : soft);
        s->setDoubleClickReturnValue (true, pd.def);
        s->setPopupMenuEnabled (false);
        s->setScrollWheelEnabled (false);
        s->setValue (proc.getKnob (module, k), juce::dontSendNotification);
        s->onValueChange = [this, s, k, idx]
        {
            proc.setKnob (module, k, (float) s->getValue());
            repaint (knobCell (idx));
            if (k == screenParam) repaint (0, kHead, getWidth(), 34);
        };
        s->addMouseListener (this, false);
        addAndMakeVisible (s);
    }

    const int nk = knobs.size();
    cols = nk <= 3 ? juce::jmax (1, nk) : (nk == 4 ? 2 : (nk <= 6 ? 3 : 4));
    const int rows = nk == 0 ? 0 : (nk + cols - 1) / cols;
    const int w = juce::jmax (juce::jmax (cols * kKnobW + 16, (nIn + nOut) * kJackW + 16), 112);
    topKnobs = kHead + (screenParam >= 0 ? 32 : 0) + (ledKind != 0 ? 28 : 0) + 6;
    setSize (w, topKnobs + rows * kKnobH + 6 + kJackRow);
    for (int i = 0; i < nk; ++i)
    {
        const auto c = knobCell (i);
        knobs[i]->setBounds (c.getX() + 7, c.getY(), 44, 44);
    }
    syncValues (proc.getPlayingSlot (track));
    tick (proc.getPlayPos16(), proc.getPlayingSlot (track));
}

juce::Rectangle<int> RackModule::knobCell (int i) const
{
    const int nk = knobs.size();
    const int row = i / cols, col = i % cols;
    const int inRow = juce::jmin (cols, nk - row * cols);
    const int x0 = (getWidth() - inRow * kKnobW) / 2;
    return { x0 + col * kKnobW, topKnobs + row * kKnobH, kKnobW, kKnobH };
}

juce::Rectangle<int> RackModule::ledArea() const
{
    return { 10, kHead + 6 + (screenParam >= 0 ? 32 : 0), getWidth() - 20, 20 };
}

int RackModule::knobIndexOf (const juce::Component* c) const
{
    for (int i = 0; i < knobs.size(); ++i) if (knobs[i] == c) return i;
    return -1;
}

juce::Point<float> RackModule::jackCentre (bool input, int port) const
{
    const float y = (float) (getHeight() - kJackRow) + 13.0f;
    if (input) return { 8.0f + kJackW * 0.5f + (float) port * kJackW, y };
    return { (float) getWidth() - 8.0f - kJackW * 0.5f - (float) (nOut - 1 - port) * kJackW, y };
}

int RackModule::jackAt (juce::Point<float> p, bool& input) const
{
    if (p.y < (float) (getHeight() - kJackRow) - 4.0f) return -1;
    for (int i = 0; i < nIn; ++i)
    {
        auto c = jackCentre (true, i);
        if (std::abs (p.x - c.x) < 15.0f && p.y > c.y - 13.0f && p.y < c.y + 22.0f) { input = true; return i; }
    }
    for (int i = 0; i < nOut; ++i)
    {
        auto c = jackCentre (false, i);
        if (std::abs (p.x - c.x) < 15.0f && p.y > c.y - 13.0f && p.y < c.y + 22.0f) { input = false; return i; }
    }
    return -1;
}

int RackModule::knobAt (juce::Point<float> p) const
{
    for (int i = 0; i < knobs.size(); ++i)
        if (knobCell (i).toFloat().contains (p)) return pidx[(size_t) i];
    return -1;
}

juce::Point<float> RackModule::knobCentre (int param) const
{
    for (int i = 0; i < knobs.size(); ++i)
        if (pidx[(size_t) i] == param) return knobs[i]->getBounds().toFloat().getCentre();
    return { -1.0f, -1.0f };
}

juce::String RackModule::knobLabel (int param) const
{
    if (! desc || param < 0 || param >= (int) desc->params.size()) return {};
    return paramLabel (desc->params[(size_t) param]);
}

void RackModule::syncValues (int)
{
    for (int i = 0; i < knobs.size(); ++i)
    {
        const int k = pidx[(size_t) i];
        if (! knobs[i]->isMouseButtonDown()) knobs[i]->setValue (proc.getKnob (module, k), juce::dontSendNotification);
        knobs[i]->setTooltip (rack.knobTip (module, k));
    }
    repaint();
}

void RackModule::tick (double pos16, int slot)
{
    for (int i = 0; i < knobs.size(); ++i)
        updateModulationIndicator (proc, *knobs[i], module, pidx[(size_t) i]);
    if (ledKind == 0) return;
    const auto& m = proc.getModel();
    std::vector<float> v;
    int step = -1;
    if (ledKind == 1)
    {
        auto pat = patternOf (m, track, slot, module);
        if (pat.len > 0 && pat.stepLen16 > 0) step = (int) std::floor (pos16 / pat.stepLen16) % pat.len;
        // 16 pas à la fois : la mesure qui joue
        const int page = step >= 16 ? step / 16 : 0;
        for (int k = page * 16; k < (int) pat.v.size() && k < page * 16 + 16; ++k) v.push_back (pat.v[(size_t) k]);
        if (step >= 0) step -= page * 16;
    }
    else
    {
        const auto& ms = m.modules[(size_t) module];
        std::vector<float> data = ms.data;
        if (track < (int) m.parts.size())
        {
            const auto& pt = m.parts[(size_t) track];
            for (size_t k = 0; k < pt.modules.size(); ++k)
                if (pt.modules[k] == module && slot >= 0 && slot < kNumSlots && k < pt.slots[(size_t) slot].data.size() && ! pt.slots[(size_t) slot].data[k].empty())
                    data = pt.slots[(size_t) slot].data[k];
        }
        const int steps = juce::jlimit (1, 16, (int) std::lround (proc.getKnob (module, desc->param ("STEPS"))));
        static const double len[] = { 0.5, 1, 2, 4, 8, 16 };
        const double sl = len[(size_t) juce::jlimit (0, 5, (int) std::lround (proc.getKnob (module, desc->param ("RATE"))))];
        for (int i = 0; i < steps; ++i) v.push_back (i < (int) data.size() ? data[(size_t) i] : 0.0f);
        step = (int) std::floor (pos16 / sl) % steps;
    }
    if (step < 0) step = -1;
    if (v != leds || step != ledStep)
    {
        leds = std::move (v);
        ledStep = step;
        repaint (ledArea().expanded (2));
    }
}

void RackModule::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const int w = getWidth(), h = getHeight();
    juce::Path shape;
    shape.addRoundedRectangle (b.reduced (1.0f), 10.0f);
    g.setColour (modBg);
    g.fillPath (shape);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (shape);
        g.setColour (colour);
        g.fillRect (0.0f, 0.0f, b.getWidth(), 3.0f);
        g.setColour (juce::Colour (0xff18191e));
        g.fillRect (0.0f, (float) (h - kJackRow), b.getWidth(), (float) kJackRow);
    }
    g.setColour (modLine);
    g.fillRect (1, kHead, w - 2, 1);
    g.fillRect (1, h - kJackRow, w - 2, 1);
    g.setColour (selected ? accent : juce::Colour (0xff2a2d36));
    g.strokePath (shape, juce::PathStrokeType (selected ? 2.0f : 1.0f));

    g.setColour (text);
    g.setFont (titleFont (12.5f));
    g.drawText (name, 10, 3, w - 66, kHead - 3, juce::Justification::centredLeft, true);
    g.setColour (dim);
    g.setFont (font (8.5f));
    g.drawText (origin.toUpperCase(), w - 62, 3, 54, kHead - 3, juce::Justification::centredRight, true);
    if (! desc) return;

    if (screenParam >= 0)
    {
        auto sr = juce::Rectangle<float> (10.0f, (float) kHead + 6.0f, (float) w - 20.0f, 24.0f);
        g.setColour (juce::Colour (0xff0f1013));
        g.fillRoundedRectangle (sr, 4.0f);
        g.setColour (modLine);
        g.drawRoundedRectangle (sr, 4.0f, 1.0f);
        const auto& pd = desc->params[(size_t) screenParam];
        g.setColour (colour);
        g.setFont (font (11.0f));
        g.drawText (valueText (pd, proc.getKnob (module, screenParam)), sr.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    if (ledKind != 0 && ! leds.empty())
    {
        const auto la = ledArea().toFloat();
        const int n = (int) leds.size();
        const float gap = 3.0f, bw = juce::jmax (2.0f, (la.getWidth() - gap * (float) (n - 1)) / (float) n);
        for (int i = 0; i < n; ++i)
        {
            const float v = leds[(size_t) i];
            float hh;
            juce::Colour c = ledKind == 1 ? noteBlue : violet;
            if (ledKind == 1) hh = v <= 0.0f ? 5.0f : (v >= 0.99f ? 18.0f : 12.0f);
            else hh = 4.0f + (juce::jlimit (-1.0f, 1.0f, v) + 1.0f) * 0.5f * 14.0f;
            if (ledKind == 1 && v <= 0.0f) c = cell2;
            if (i == ledStep) c = ledKind == 1 && v <= 0.0f ? juce::Colour (0xff4a4e5a) : c.brighter (0.6f);
            g.setColour (c);
            g.fillRoundedRectangle (la.getX() + (float) i * (bw + gap), la.getBottom() - hh, bw, hh, 2.0f);
        }
    }
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto c = knobCell (i);
        const auto& pd = desc->params[(size_t) pidx[(size_t) i]];
        g.setColour (dim);
        g.setFont (font (8.5f, true));
        g.drawText (paramLabel (pd).toUpperCase(), c.getX(), c.getY() + 44, c.getWidth(), 11, juce::Justification::centred, true);
        g.setColour (text);
        g.setFont (font (10.5f, true));
        g.drawText (valueText (pd, knobs[i]->getValue()), c.getX(), c.getY() + 54, c.getWidth(), 12, juce::Justification::centred, true);
    }

    // prises : l'anneau prend la couleur du câble branché
    const auto& m = proc.getModel();
    auto ring = [&] (bool input, int port)
    {
        int kind = -1;
        for (auto& cb : m.cables)
        {
            if (input && cb.dst == module && cb.dstPort == port) kind = RackView::cableKind (m, cb.src, cb.srcPort);
            if (! input && cb.src == module && cb.srcPort == port) kind = RackView::cableKind (m, module, port);
        }
        if (! input && modulator && track < (int) m.parts.size())
            for (auto& r : m.parts[(size_t) track].routes) if (r.src == module && r.srcPort == port) kind = 2;
        return kind < 0 ? juce::Colour (0xff4a4e5a) : RackView::kindColour (kind);
    };
    if (nOut > 0)
    {
        const auto a = jackCentre (false, 0);
        g.setColour (juce::Colour (0xff22252d));
        g.fillRoundedRectangle (a.x - kJackW * 0.5f + 2.0f, a.y - 10.0f, (float) (nOut * kJackW) - 4.0f, 30.0f, 6.0f);
    }
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool input = pass == 0;
        for (int i = 0; i < (input ? nIn : nOut); ++i)
        {
            const auto c = jackCentre (input, i);
            g.setColour (juce::Colour (0xff0b0c0e));
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (c));
            g.setColour (ring (input, i));
            g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (c), 2.0f);
            g.setColour (dim);
            g.setFont (font (8.0f));
            g.drawText (RackView::portLabel (*desc, input, i), (int) c.x - kJackW / 2, (int) c.y + 8, kJackW, 11, juce::Justification::centred, true);
        }
    }
}

void RackModule::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
    {
        rack.selectModule (module);
        const int i = knobIndexOf (e.eventComponent);
        if (i >= 0 && e.mods.isPopupMenu()) rack.showKnobMenu (*this, pidx[(size_t) i]);
        return;
    }
    rack.selectModule (module);
    bool input = false;
    const int j = jackAt (e.position, input);
    if (j >= 0)
    {
        if (e.mods.isPopupMenu()) rack.showJackMenu (*this, input, j);
        else { dragMode = 1; rack.beginCable (*this, input, j, e); }
        return;
    }
    if (e.mods.isPopupMenu()) { rack.showModuleMenu (*this); return; }
    dragMode = 2;
    dragFrom = getPosition();
}

void RackModule::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (dragMode == 1) rack.dragCable (e);
    else if (dragMode == 2)
    {
        const auto now = rack.toContent (e.getScreenPosition().toFloat()), down = rack.toContent (e.getMouseDownScreenPosition().toFloat());
        const auto off = (now - down) / rack.getZoom();
        setTopLeftPosition ((int) juce::jmax (0.0f, snap8 ((float) dragFrom.x + off.x)), (int) juce::jmax (0.0f, snap8 ((float) dragFrom.y + off.y)));
        rack.moduleMoved (*this, false);
    }
}

void RackModule::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    const int mode = dragMode;
    dragMode = 0;
    if (mode == 1) rack.endCable (e);
    else if (mode == 2 && getPosition() != dragFrom) rack.moduleMoved (*this, true);
}

void RackModule::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent != this || ! desc) return;
    bool input = false;
    const int j = jackAt (e.position, input);
    if (j >= 0) setTooltip (rack.jackTip (module, input, j));
    else setTooltip (U (desc->help.c_str()) + U ("\nGlisse le titre pour déplacer · clic droit : remplacer, retirer, aller à la source"));
    setMouseCursor (j >= 0 ? juce::MouseCursor::CrosshairCursor : (e.position.y < kHead ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor));
}

// ---------------------------------------------------------------- la toile, les câbles, la liste
struct RackView::Content : public juce::Component
{
    RackView& rack;
    explicit Content (RackView& r) : rack (r) {}
    void paint (juce::Graphics& g) override
    {
        g.fillAll (rackBg);
        g.setColour (juce::Colour (0xff23252d));
        const float step = 16.0f * rack.zoom;
        const auto clip = g.getClipBounds().toFloat();
        for (float x = std::floor (clip.getX() / step) * step + step * 0.5f; x < clip.getRight(); x += step)
            for (float y = std::floor (clip.getY() / step) * step + step * 0.5f; y < clip.getBottom(); y += step)
                g.fillRect (x - 0.75f, y - 0.75f, 1.5f, 1.5f);
        if (rack.mods.empty())
        {
            g.setColour (dim);
            g.setFont (font (14.0f));
            g.drawText (U ("Pas de piste : ajoute-en une avec + Piste dans l'onglet Pistes, ou appuie sur RANDOM."), getLocalBounds().reduced (40), juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this) return;
        rack.selectModule (-1);
        if (e.mods.isPopupMenu()) rack.showRackMenu();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) rack.setZoom (rack.zoom + (w.deltaY > 0 ? 0.1f : -0.1f));
        else Component::mouseWheelMove (e, w);
    }
};

struct RackView::CableLayer : public juce::Component
{
    RackView& rack;
    explicit CableLayer (RackView& r) : rack (r) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override { rack.paintCables (g); }
};

struct RackView::AddSlot : public juce::Component, public juce::SettableTooltipClient
{
    RackView& rack;
    explicit AddSlot (RackView& r) : rack (r) { setTooltip (U ("Ajoute une source de modulation à la piste, puis glisse sa sortie sur un bouton")); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.5f);
        juce::Path p, d;
        p.addRoundedRectangle (b, 10.0f);
        const float dl[] = { 6.0f, 4.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (d, p, dl, 2);
        g.setColour (juce::Colour (isMouseOver() ? 0xff6a6e7a : 0xff3a3e4a));
        g.fillPath (d);
        g.setColour (isMouseOver() ? soft : dim);
        g.setFont (font (11.0f));
        g.drawFittedText (U ("+ source de modulation"), getLocalBounds().reduced (12), juce::Justification::centred, 2);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { rack.showAddSourceMenu(); }
};

struct RackView::Picker : public juce::Component, public juce::SettableTooltipClient
{
    RackView& rack;
    explicit Picker (RackView& r) : rack (r) { setTooltip (U ("La piste affichée dans le rack")); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (panel2);
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (line);
        g.drawRoundedRectangle (b, 8.0f, 1.0f);
        const auto& m = rack.proc.getModel();
        juce::String s = U ("Aucune piste");
        juce::Colour c = dim;
        if (rack.track < (int) m.parts.size())
        {
            const auto& pt = m.parts[(size_t) rack.track];
            const int role = juce::jmax (0, roleIndex (pt.role));
            c = roleColour (role);
            const juce::String d = U (pt.desc.c_str());
            const juce::String frag = d.contains ("[") ? d.fromFirstOccurrenceOf ("[", false, false).upToFirstOccurrenceOf ("]", false, false) : d.upToFirstOccurrenceOf (U (" ·"), false, false);
            s = U ("Piste ") + juce::String (rack.track + 1) + U (" · ") + U (kRoleNames[(size_t) role]) + (frag.isNotEmpty() ? U (" · ") + frag : juce::String());
        }
        g.setColour (c);
        g.fillEllipse (12.0f, b.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (text);
        g.setFont (font (12.0f));
        g.drawText (s, 28, 0, getWidth() - 50, getHeight(), juce::Justification::centredLeft, true);
        juce::Path ch;
        const float cx = (float) getWidth() - 16.0f, cy = b.getCentreY();
        ch.startNewSubPath (cx - 4.0f, cy - 2.0f);
        ch.lineTo (cx, cy + 2.0f);
        ch.lineTo (cx + 4.0f, cy - 2.0f);
        g.setColour (dim);
        g.strokePath (ch, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        const auto& m = rack.proc.getModel();
        juce::PopupMenu menu;
        menu.addSectionHeader (U ("Afficher la piste :"));
        for (size_t i = 0; i < m.parts.size(); ++i)
        {
            const int role = juce::jmax (0, roleIndex (m.parts[i].role));
            menu.addItem ((int) i + 1, U ("Piste ") + juce::String ((int) i + 1) + U (" · ") + U (kRoleNames[(size_t) role]) + U (" — ") + U (m.parts[i].desc.c_str()), true, (int) i == rack.track);
        }
        auto* rv = &rack;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [rv] (int r)
        {
            if (r <= 0) return;
            if (rv->onSelectTrack) rv->onSelectTrack (r - 1);
            else rv->setTrack (r - 1);
        });
    }
};

struct RackView::Browser : public juce::Component
{
    struct Item { const ModuleDesc* d; int cat; juce::String origin; };
    struct Row { int cat, item; };   // item -1 : en-tête de catégorie

    struct List : public juce::Component, public juce::TooltipClient
    {
        Browser& br;
        int pressed = -1;
        explicit List (Browser& b) : br (b) {}
        int rowY (int r) const { int y = 0; for (int i = 0; i < r; ++i) y += br.rows[(size_t) i].item < 0 ? 26 : 30; return y; }
        int rowAt (int y) const
        {
            int yy = 0;
            for (size_t i = 0; i < br.rows.size(); ++i)
            {
                const int h = br.rows[i].item < 0 ? 26 : 30;
                if (y >= yy && y < yy + h) return (int) i;
                yy += h;
            }
            return -1;
        }
        int height() const { return rowY ((int) br.rows.size()) + 4; }
        void paint (juce::Graphics& g) override
        {
            int y = 0;
            for (auto& r : br.rows)
            {
                if (r.item < 0)
                {
                    int count = 0;
                    for (auto& it : br.items) count += it.cat == r.cat && br.matches (it) ? 1 : 0;
                    g.setColour (familyColour (kRackCats[r.cat]));
                    g.fillRoundedRectangle (4.0f, (float) y + 9.0f, 8.0f, 8.0f, 2.0f);
                    g.setColour (text);
                    g.setFont (font (11.5f, true));
                    g.drawText (U (kRackCatNames[r.cat]), 20, y, getWidth() - 60, 26, juce::Justification::centredLeft);
                    g.setColour (dim);
                    g.setFont (font (10.5f));
                    g.drawText (juce::String (count) + (br.open[(size_t) r.cat] ? U ("  ▾") : U ("  ▸")), getWidth() - 50, y, 46, 26, juce::Justification::centredRight);
                    y += 26;
                }
                else
                {
                    const auto& it = br.items[(size_t) r.item];
                    auto cellR = juce::Rectangle<float> (14.0f, (float) y + 2.0f, (float) getWidth() - 16.0f, 26.0f);
                    g.setColour (panel2);
                    g.fillRoundedRectangle (cellR, 6.0f);
                    g.setColour (cell2);
                    g.drawRoundedRectangle (cellR, 6.0f, 1.0f);
                    g.setColour (text);
                    g.setFont (font (11.0f));
                    g.drawText (rackName (*it.d), cellR.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);
                    g.setColour (dim);
                    g.setFont (font (9.5f));
                    g.drawText (it.origin, cellR.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, true);
                    y += 30;
                }
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            pressed = -1;
            const int r = rowAt (e.y);
            if (r < 0) return;
            const auto row = br.rows[(size_t) r];
            if (row.item < 0) { br.open[(size_t) row.cat] = ! br.open[(size_t) row.cat]; br.refreshRows(); return; }
            pressed = row.item;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (pressed >= 0 && e.getDistanceFromDragStart() > 4) br.rack.ghostMove (br.items[(size_t) pressed].d->type, e);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (pressed >= 0 && br.rack.ghost.active) br.rack.ghostDrop (e);
            pressed = -1;
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int r = rowAt (e.y);
            if (r >= 0 && br.rows[(size_t) r].item >= 0) br.rack.addModuleAuto (br.items[(size_t) br.rows[(size_t) r].item].d->type);
        }
        juce::String getTooltip() override
        {
            const int r = rowAt (getMouseXYRelative().y);
            if (r < 0 || br.rows[(size_t) r].item < 0) return U ("Clique sur une famille pour l'ouvrir ou la fermer");
            const auto& it = br.items[(size_t) br.rows[(size_t) r].item];
            return U (it.d->help.c_str()) + U ("\nGlisse-le dans le rack (ou double-clic)");
        }
    };

    RackView& rack;
    juce::TextEditor search;
    juce::Viewport vp;
    List list { *this };
    std::vector<Item> items;
    std::array<bool, 6> open { { false, true, false, false, false, false } };
    std::vector<Row> rows;

    explicit Browser (RackView& r) : rack (r)
    {
        for (auto* d : rackCatalog())
        {
            const int c = rackCatIndex (d->category);
            if (c >= 0) items.push_back ({ d, c, RackView::originOf (*d) });
        }
        std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.cat < b.cat; });
        search.setTextToShowWhenEmpty (U ("Chercher un module"), dim);
        search.setFont (font (11.5f));
        search.setColour (juce::TextEditor::backgroundColourId, panel2);
        search.setColour (juce::TextEditor::outlineColourId, line);
        search.setColour (juce::TextEditor::focusedOutlineColourId, accent.withAlpha (0.6f));
        search.setColour (juce::TextEditor::textColourId, text);
        search.setIndents (10, 7);
        search.onTextChange = [this] { refreshRows(); };
        addAndMakeVisible (search);
        vp.setViewedComponent (&list, false);
        vp.setScrollBarsShown (true, false);
        vp.setScrollBarThickness (6);
        addAndMakeVisible (vp);
        refreshRows();
    }
    bool matches (const Item& it) const
    {
        const auto q = search.getText().trim();
        if (q.isEmpty()) return true;
        return juce::String (it.d->type).containsIgnoreCase (q) || it.origin.containsIgnoreCase (q) || U (it.d->help.c_str()).containsIgnoreCase (q);
    }
    void refreshRows()
    {
        rows.clear();
        const bool searching = search.getText().trim().isNotEmpty();
        for (int c = 0; c < 6; ++c)
        {
            bool any = false;
            for (auto& it : items) any |= it.cat == c && matches (it);
            if (! any && searching) continue;
            rows.push_back ({ c, -1 });
            if (! open[(size_t) c] && ! searching) continue;
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].cat == c && matches (items[i])) rows.push_back ({ c, (int) i });
        }
        list.setSize (juce::jmax (10, vp.getWidth() - 8), list.height());
        list.repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (bar);
        g.fillRoundedRectangle (b, 12.0f);
        g.setColour (line2);
        g.drawRoundedRectangle (b, 12.0f, 1.0f);
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawFittedText (U ("Glisse un module dans le rack, puis tire ses câbles d'une prise à l'autre."), 12, getHeight() - 50, getWidth() - 24, 40, juce::Justification::centredLeft, 3);
    }
    void resized() override
    {
        search.setBounds (10, 10, getWidth() - 20, 30);
        vp.setBounds (6, 48, getWidth() - 10, getHeight() - 48 - 56);
        refreshRows();
    }
};

// ---------------------------------------------------------------- la vue
RackView::RackView (RandomizerProcessor& p) : proc (p)
{
    picker = std::make_unique<Picker> (*this);
    addAndMakeVisible (*picker);
    cablesBar.setSelected (1);
    cablesBar.onChange = [this] (int i) { cablesMode = i; cables->repaint(); repaint(); };
    cablesBar.setTooltip (U ("Câbles affichés : aucun, ceux du module choisi, ou tous. Les prises gardent leur couleur quand un câble est branché."));
    addAndMakeVisible (cablesBar);
    arrangeBtn.setButtonText (U ("Ranger"));
    arrangeBtn.setTooltip (U ("Range les modules : modulations en haut, le son de gauche à droite jusqu'à la sortie"));
    arrangeBtn.onClick = [this] { arrange (true); updateContentSize(); cables->repaint(); };
    addAndMakeVisible (arrangeBtn);
    zoomOutBtn.setButtonText (U ("−"));
    zoomInBtn.setButtonText ("+");
    zoomOutBtn.onClick = [this] { setZoom (zoom - 0.1f); };
    zoomInBtn.onClick = [this] { setZoom (zoom + 0.1f); };
    zoomOutBtn.setTooltip (U ("Dézoomer (ou Ctrl + molette)"));
    zoomInBtn.setTooltip (U ("Zoomer (ou Ctrl + molette)"));
    for (auto* b : { &zoomOutBtn, &zoomInBtn })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        b->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (*b);
    }
    browser = std::make_unique<Browser> (*this);
    addAndMakeVisible (*browser);
    content = std::make_unique<Content> (*this);
    cables = std::make_unique<CableLayer> (*this);
    addSlot = std::make_unique<AddSlot> (*this);
    content->addAndMakeVisible (*addSlot);
    content->addAndMakeVisible (*cables);
    vp.setViewedComponent (content.get(), false);
    vp.setScrollBarThickness (8);
    addAndMakeVisible (vp);
    setOpaque (true);
}

RackView::~RackView()
{
    mods.clear();
    vp.setViewedComponent (nullptr, false);
}

juce::Point<float> RackView::toContent (juce::Point<float> screen) const { return content->getLocalPoint (nullptr, screen); }

void RackView::setTrack (int t)
{
    if (t != track) selectedModule = -1;
    track = juce::jmax (0, t);
    rebuild();
}

void RackView::rebuild()
{
    const auto& m = proc.getModel();
    cdrag = {};
    mods.clear();
    if (m.parts.empty())
    {
        track = 0;
        selectedModule = -1;
        addSlot->setVisible (false);
        updateContentSize();
        picker->repaint();
        content->repaint();
        repaint();
        return;
    }
    track = juce::jlimit (0, (int) m.parts.size() - 1, track);
    const auto& pt = m.parts[(size_t) track];
    bool selOk = false;
    for (int mi : pt.modules)
    {
        if (mi < 0 || mi >= (int) m.modules.size()) continue;
        auto rm = std::make_unique<RackModule> (*this, proc, track, mi);
        rm->setTransform (juce::AffineTransform::scale (zoom));
        content->addAndMakeVisible (*rm);
        selOk |= mi == selectedModule;
        mods.push_back (std::move (rm));
    }
    if (! selOk)
    {
        selectedModule = mods.empty() ? -1 : mods.front()->module;
        for (auto& rm : mods)
            if (rm->desc && (rm->desc->category == "Sources" || rm->desc->category == "Batteries")) { selectedModule = rm->module; break; }
    }
    for (auto& rm : mods) rm->setSelected (rm->module == selectedModule);
    addSlot->setVisible (true);
    arrange (false);
    cables->toFront (false);
    updateContentSize();
    lastSlot = proc.getPlayingSlot (track);
    picker->repaint();
    cables->repaint();
    repaint();
}

int RackView::topRowBottom() const
{
    int h = 120;
    for (auto& rm : mods)
        if (rm->desc && rm->desc->category == "Modulation" && rm->desc->type != "VCA") h = juce::jmax (h, rm->getHeight());
    return 12 + h;
}

void RackView::arrange (bool force)
{
    const auto& m = proc.getModel();
    std::vector<RackModule*> top, chain;
    for (auto& rm : mods) (rm->desc && rm->desc->category == "Modulation" && rm->desc->type != "VCA" ? top : chain).push_back (rm.get());
    auto px = [&] (RackModule* rm) { return m.modules[(size_t) rm->module].x; };
    auto py = [&] (RackModule* rm) { return m.modules[(size_t) rm->module].y; };
    const int rowY = topRowBottom() + 28;

    // rangée des modulations
    bool topMissing = force, chainMissing = force;
    for (auto* rm : top) topMissing |= px (rm) < 0;
    for (auto* rm : chain) chainMissing |= px (rm) < 0;
    if (topMissing)
    {
        int right = 16;
        if (! force)
            for (auto* rm : top) if (px (rm) >= 0 && py (rm) < (float) rowY) right = juce::jmax (right, (int) px (rm) + rm->getWidth() + 18);
        for (auto* rm : top)
            if (force || px (rm) < 0) { proc.setModulePos (rm->module, (float) right, 12.0f); right += rm->getWidth() + 18; }
    }
    // la chaîne du son, en colonnes : chaque module après ce qui l'alimente (dans l'ordre de calcul)
    if (chainMissing)
    {
        std::sort (chain.begin(), chain.end(), [] (RackModule* a, RackModule* b) { return a->module < b->module; });
        std::map<int, int> depth;
        int maxD = 0;
        for (auto* rm : chain)
        {
            if (rm->desc && rm->desc->type == "OUT") continue;
            int d = 0;
            for (auto& c : m.cables)
                if (c.dst == rm->module && c.src < rm->module && depth.count (c.src)) d = juce::jmax (d, depth[c.src] + 1);
            depth[rm->module] = d;
            maxD = juce::jmax (maxD, d);
        }
        for (auto* rm : chain) if (! depth.count (rm->module)) depth[rm->module] = maxD + 1;
        int cx = 16;
        for (int d = 0; d <= maxD + 1; ++d)
        {
            int colW = 0, cy = rowY;
            for (auto* rm : chain)
                if (depth[rm->module] == d)
                {
                    proc.setModulePos (rm->module, (float) cx, (float) cy);
                    cy += rm->getHeight() + 16;
                    colW = juce::jmax (colW, rm->getWidth());
                }
            if (colW > 0) cx += colW + 18;
        }
    }
    for (auto& rm : mods) rm->setTopLeftPosition ((int) px (rm.get()), (int) py (rm.get()));
    placeAddSlot();
}

void RackView::placeAddSlot()
{
    const int rowY = topRowBottom() + 28;
    int right = 16;
    for (auto& rm : mods)
        if (rm->desc && rm->desc->category == "Modulation" && rm->desc->type != "VCA" && rm->getY() < rowY)
            right = juce::jmax (right, rm->getRight() + 18);
    addSlot->setTransform (juce::AffineTransform::scale (zoom));
    addSlot->setBounds (right, 12, 130, topRowBottom() - 12);
}

void RackView::updateContentSize()
{
    int r = 0, b = 0;
    for (auto& rm : mods) { r = juce::jmax (r, rm->getRight()); b = juce::jmax (b, rm->getBottom()); }
    if (addSlot->isVisible()) { r = juce::jmax (r, addSlot->getRight()); b = juce::jmax (b, addSlot->getBottom()); }
    const int w = juce::jmax (vp.getWidth() - 10, (int) ((float) (r + 200) * zoom));
    const int h = juce::jmax (vp.getHeight() - 10, (int) ((float) (b + 160) * zoom));
    content->setSize (w, h);
    cables->setBounds (content->getLocalBounds());
}

void RackView::setZoom (float z)
{
    zoom = juce::jlimit (0.5f, 1.5f, std::round (z * 10.0f) / 10.0f);
    for (auto& rm : mods) rm->setTransform (juce::AffineTransform::scale (zoom));
    placeAddSlot();
    updateContentSize();
    content->repaint();
    cables->repaint();
    repaint (1150, 0, 130, 44);
}

void RackView::selectModule (int mi)
{
    if (mi == selectedModule) return;
    selectedModule = mi;
    for (auto& rm : mods) rm->setSelected (rm->module == mi);
    cables->repaint();
    repaint (0, getHeight() - 50, getWidth(), 50);
}

void RackView::moduleMoved (RackModule& rm, bool done)
{
    cables->repaint();
    if (! done) return;
    proc.setModulePos (rm.module, (float) rm.getX(), (float) rm.getY());
    placeAddSlot();
    updateContentSize();
}

void RackView::tick()
{
    if (! isShowing()) return;
    const double pos = proc.getPlayPos16();
    const int slot = proc.getPlayingSlot (track);
    for (auto& rm : mods) rm->tick (pos, slot);
    if (slot != lastSlot)
    {
        lastSlot = slot;
        for (auto& rm : mods) rm->syncValues (slot);
        cables->repaint();
    }
}

RackModule* RackView::findTarget (juce::Point<float> cp, bool& input, int& port, int& knob) const
{
    port = knob = -1;
    for (auto it = mods.rbegin(); it != mods.rend(); ++it)
    {
        auto* rm = it->get();
        const auto lp = rm->getLocalPoint (content.get(), cp);
        if (! rm->getLocalBounds().toFloat().expanded (6.0f).contains (lp)) continue;
        port = rm->jackAt (lp, input);
        if (port < 0) knob = rm->knobAt (lp);
        return rm;
    }
    return nullptr;
}

void RackView::beginCable (RackModule& rm, bool input, int port, const juce::MouseEvent& e)
{
    const auto& m = proc.getModel();
    cdrag = {};
    cdrag.active = true;
    cdrag.module = rm.module;
    cdrag.input = input;
    cdrag.port = port;
    if (input)
        for (int i = (int) m.cables.size() - 1; i >= 0; --i)
            if (m.cables[(size_t) i].dst == rm.module && m.cables[(size_t) i].dstPort == port) { cdrag.cable = i; break; }
    cdrag.pos = toContent (e.getScreenPosition().toFloat());
    cables->repaint();
}

void RackView::dragCable (const juce::MouseEvent& e)
{
    if (! cdrag.active) return;
    cdrag.pos = toContent (e.getScreenPosition().toFloat());
    const auto vpPt = vp.getLocalPoint (nullptr, e.getScreenPosition());
    vp.autoScroll (vpPt.x, vpPt.y, 30, 12);
    cables->repaint();
}

void RackView::endCable (const juce::MouseEvent& e)
{
    if (! cdrag.active) return;
    const auto drag = cdrag;
    cdrag = {};
    cables->repaint();
    const auto& m = proc.getModel();
    bool tin = false;
    int tport = -1, tknob = -1;
    auto* t = findTarget (toContent (e.getScreenPosition().toFloat()), tin, tport, tknob);
    auto* sd = findModule (m.modules[(size_t) drag.module].type);
    if (! sd) return;
    if (drag.input)
    {
        if (drag.cable >= 0)
        {
            if (t && tport >= 0 && tin)
            {
                if (t->module != drag.module || tport != drag.port) { proc.doRewire (drag.cable, t->module, tport); status (U ("Câble déplacé")); }
            }
            else if (! (t && tport >= 0))
            {
                proc.doRewire (drag.cable, -1, -1);
                status (U ("Câble débranché (Annuler pour le remettre)"));
            }
        }
        else if (t && tport >= 0 && ! tin)
        {
            if (proc.doConnect (t->module, tport, drag.module, drag.port)) status (U ("Branché : ") + moduleTitle (m, t->module, track) + U (" → ") + moduleTitle (m, drag.module, track));
        }
        return;
    }
    // depuis une sortie
    if (t && tport >= 0 && tin)
    {
        if (proc.doConnect (drag.module, drag.port, t->module, tport))
            status (U ("Branché : ") + moduleTitle (m, drag.module, track) + U (" · ") + portLabel (*sd, false, drag.port) + U (" → ") + moduleTitle (m, t->module, track)
                    + U (" · ") + portLabel (*t->desc, true, tport));
        else status (U ("Ce câble existe déjà"));
        return;
    }
    if (t && tknob >= 0)
    {
        if (! RandomizerProcessor::isRackModulator (*sd)) { status (U ("Seules les sources de modulation (LFO, macro, enveloppe, suiveur, séquenceur) modulent un bouton. Branche plutôt ce câble sur une entrée.")); return; }
        if (t->module == drag.module) { status (U ("Un module ne se module pas lui-même")); return; }
        if (! t->desc || ! modulatable (t->desc->params[(size_t) tknob])) { status (U ("Ce réglage ne se module pas (liste de choix ou son à recharger)")); return; }
        for (auto& r : m.parts[(size_t) track].routes)
            if (r.src == drag.module && r.srcPort == drag.port && r.dst == t->module && r.dstParam == tknob) { status (U ("Ce bouton est déjà modulé par cette source")); return; }
        proc.doAddRoute (track, drag.module, t->module, tknob, drag.port);
        status (t->knobLabel (tknob) + U (" modulé par ") + moduleTitle (m, drag.module, track) + U (" (profondeur réglable dans l'onglet Pistes, clic droit sur le bouton pour retirer)"));
    }
}

void RackView::paintCables (juce::Graphics& g)
{
    const auto& m = proc.getModel();
    if (mods.empty() || track >= (int) m.parts.size()) return;
    std::map<int, RackModule*> vis;
    for (auto& rm : mods) vis[rm->module] = rm.get();
    auto jackPt = [&] (RackModule* rm, bool in, int port) { return content->getLocalPoint (rm, rm->jackCentre (in, port)); };
    const float th = juce::jmax (1.5f, 3.0f * zoom);
    auto curve = [&] (juce::Point<float> a, juce::Point<float> b)
    {
        juce::Path p;
        p.startNewSubPath (a);
        const float sag = (30.0f + 0.18f * std::abs (b.x - a.x) / zoom + 0.1f * std::abs (b.y - a.y) / zoom) * zoom;
        p.cubicTo (a.x, a.y + sag, b.x, b.y + sag, b.x, b.y);
        return p;
    };
    auto drawCable = [&] (juce::Point<float> a, juce::Point<float> b, juce::Colour c, float alpha)
    {
        auto p = curve (a, b);
        g.setColour (juce::Colours::black.withAlpha (0.4f * alpha));
        g.strokePath (p, juce::PathStrokeType (th + 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillEllipse (juce::Rectangle<float> (th * 2.0f, th * 2.0f).withCentre (a));
        g.fillEllipse (juce::Rectangle<float> (th * 2.0f, th * 2.0f).withCentre (b));
    };
    auto tag = [&] (juce::Point<float> at, const juce::String& s, juce::Colour c, juce::Colour fill)
    {
        const auto f = font (10.0f * zoom);
        const float w = (float) juce::GlyphArrangement::getStringWidthInt (f, s) + 16.0f * zoom, h = 18.0f * zoom;
        auto r = juce::Rectangle<float> (w, h).withCentre (at);
        g.setColour (fill);
        g.fillRoundedRectangle (r, h * 0.5f);
        g.setColour (c);
        g.drawRoundedRectangle (r, h * 0.5f, 1.0f);
        g.setColour (text);
        g.setFont (f);
        g.drawText (s, r, juce::Justification::centred, false);
    };
    auto shown = [&] (int a, int b) { return cablesMode == 2 || (cablesMode == 1 && (a == selectedModule || b == selectedModule)); };

    for (size_t i = 0; i < m.cables.size(); ++i)
    {
        const auto& c = m.cables[i];
        if (cdrag.active && (int) i == cdrag.cable) continue;
        auto si = vis.find (c.src), di = vis.find (c.dst);
        if ((si == vis.end() && di == vis.end()) || ! shown (c.src, c.dst)) continue;
        const auto col = kindColour (cableKind (m, c.src, c.srcPort));
        if (si != vis.end() && di != vis.end()) { drawCable (jackPt (si->second, false, c.srcPort), jackPt (di->second, true, c.dstPort), col, 1.0f); continue; }
        // un câble qui vient d'ailleurs (horloge, harmonie, une autre piste) : un bout de câble et son nom
        const bool in = di != vis.end();
        auto* rm = in ? di->second : si->second;
        const auto a = jackPt (rm, in, in ? c.dstPort : c.srcPort);
        const auto b = a + juce::Point<float> (0.0f, 30.0f * zoom);
        g.setColour (col);
        g.drawLine ({ a, b }, th);
        const int other = in ? c.src : c.dst;
        juce::String s = in ? U ("← ") : U ("→ ");
        s << moduleTitle (m, other, track);
        if (auto* od = findModule (m.modules[(size_t) other].type)) s << U (" · ") << portLabel (*od, ! in, in ? c.srcPort : c.dstPort);
        tag (b + juce::Point<float> (0.0f, 9.0f * zoom), s, col, juce::Colour (0xff1e2027));
    }

    // modulations : pointillés violets de la source vers le bouton
    const int slot = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    for (auto& r : m.parts[(size_t) track].routes)
    {
        if (r.dst < 0) continue;
        auto si = vis.find (r.src), di = vis.find (r.dst);
        if (si == vis.end() || di == vis.end() || ! shown (r.src, r.dst)) continue;
        auto kc = di->second->knobCentre (r.dstParam);
        const auto b = content->getLocalPoint (di->second, kc.x < 0 ? juce::Point<float> ((float) di->second->getWidth() * 0.5f, 14.0f) : kc);
        const auto a = jackPt (si->second, false, juce::jlimit (0, juce::jmax (0, (int) si->second->desc->outs.size() - 1), r.srcPort));
        const float d = r.depth[(size_t) slot];
        const float alpha = std::abs (d) < 1e-3f ? 0.3f : 1.0f;
        auto p = curve (a, b);
        juce::Path dp;
        const float dl[] = { 6.0f * zoom, 4.0f * zoom };
        juce::PathStrokeType (th * 0.85f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (dp, p, dl, 2);
        g.setColour (violet.withAlpha (alpha));
        g.fillPath (dp);
        g.fillEllipse (juce::Rectangle<float> (th * 2.0f, th * 2.0f).withCentre (a));
        if (cablesMode == 1 && r.dst == selectedModule)
        {
            const juce::String s = di->second->knobLabel (r.dstParam) + U (" modulé par ") + moduleTitle (m, r.src, track) + U (" · ")
                                   + (d >= 0 ? "+" : "") + juce::String (d, 2) + U (" en ") + juce::String::charToString ((juce::juce_wchar) ('A' + slot));
            tag (p.getPointAlongPath (p.getLength() * 0.22f), s, violet, juce::Colour (0xff2a2140));
        }
    }

    // le câble qu'on tire
    if (cdrag.active)
    {
        auto it = vis.find (cdrag.module);
        if (it == vis.end()) return;
        juce::Point<float> a = jackPt (it->second, cdrag.input, cdrag.port);
        juce::Colour col = accent;
        if (cdrag.input && cdrag.cable >= 0 && cdrag.cable < (int) m.cables.size())
        {
            const auto& c = m.cables[(size_t) cdrag.cable];
            col = kindColour (cableKind (m, c.src, c.srcPort));
            auto si = vis.find (c.src);
            if (si != vis.end()) a = jackPt (si->second, false, c.srcPort);
        }
        else if (! cdrag.input) col = kindColour (cableKind (m, cdrag.module, cdrag.port));
        drawCable (a, cdrag.pos, col, 0.9f);
    }
}

juce::String RackView::jackTip (int module, bool input, int port) const
{
    const auto& m = proc.getModel();
    auto* d = findModule (m.modules[(size_t) module].type);
    if (! d) return {};
    juce::String s = (input ? U ("Entrée ") : U ("Sortie ")) + portLabel (*d, input, port);
    int n = 0;
    for (auto& c : m.cables)
    {
        if (input && c.dst == module && c.dstPort == port)
        {
            auto* sd = findModule (m.modules[(size_t) c.src].type);
            s << "\n" << U ("← ") << moduleTitle (m, c.src, track) << (sd ? U (" · ") + portLabel (*sd, false, c.srcPort) : juce::String());
            ++n;
        }
        if (! input && c.src == module && c.srcPort == port)
        {
            auto* dd = findModule (m.modules[(size_t) c.dst].type);
            s << "\n" << U ("→ ") << moduleTitle (m, c.dst, track) << (dd ? U (" · ") + portLabel (*dd, true, c.dstPort) : juce::String());
            ++n;
        }
    }
    if (! input && track < (int) m.parts.size())
        for (auto& r : m.parts[(size_t) track].routes)
            if (r.src == module && r.srcPort == port && r.dst >= 0)
            {
                auto* dd = findModule (m.modules[(size_t) r.dst].type);
                s << "\n" << U ("→ ") << moduleTitle (m, r.dst, track) << U (" · ")
                  << (dd && r.dstParam >= 0 && r.dstParam < (int) dd->params.size() ? paramLabel (dd->params[(size_t) r.dstParam]) : juce::String ("?")) << U (" (modulation)");
                ++n;
            }
    if (n == 0)
        s << "\n" << (input ? U ("Rien de branché : tire un câble depuis une sortie.")
                            : (RandomizerProcessor::isRackModulator (*d) ? U ("Tire un câble vers une entrée, ou vers un bouton pour le moduler.") : U ("Tire un câble vers une entrée.")));
    else s << "\n" << (input ? U ("Tire le câble pour le déplacer ou le débrancher · clic droit : débrancher") : U ("Clic droit : débrancher"));
    return s;
}

juce::String RackView::knobTip (int module, int param) const
{
    const auto& m = proc.getModel();
    auto* d = findModule (m.modules[(size_t) module].type);
    if (! d || param < 0 || param >= (int) d->params.size()) return {};
    const auto& pd = d->params[(size_t) param];
    juce::String s = paramLabel (pd) + (pd.varies ? U (" · différent dans chaque variante A-H") : U (" · le même dans les 8 variantes"));
    const int slot = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    if (track < (int) m.parts.size())
        for (auto& r : m.parts[(size_t) track].routes)
            if (r.dst == module && r.dstParam == param)
                s << "\n" << U ("Modulé par ") << moduleTitle (m, r.src, track) << U (" · ") << (r.depth[(size_t) slot] >= 0 ? "+" : "")
                  << juce::String (r.depth[(size_t) slot], 2) << U (" en ") << juce::String::charToString ((juce::juce_wchar) ('A' + slot));
    s << "\n" << U ("Double-clic : valeur de départ · clic droit : modulations");
    return s;
}

void RackView::showModuleMenu (RackModule& rm)
{
    const auto& m = proc.getModel();
    if (! rm.desc) return;
    const int mi = rm.module, ver = proc.getModelVersion();
    juce::PopupMenu menu;
    menu.addSectionHeader (rackName (*rm.desc) + U (" · ") + originOf (*rm.desc));
    // remplacer par un module de la même famille (sons : Sources et Batteries ensemble)
    std::vector<std::string> types;
    juce::PopupMenu repl;
    if (rm.desc->type != "OUT")
    {
        const bool sound = rm.desc->category == "Sources" || rm.desc->category == "Batteries";
        std::map<juce::String, juce::PopupMenu> byOrigin;
        for (auto* d : rackCatalog())
        {
            const bool same = sound ? (d->category == "Sources" || d->category == "Batteries") : d->category == rm.desc->category;
            if (! same || d->type == rm.desc->type) continue;
            types.push_back (d->type);
            byOrigin[originOf (*d)].addItem ((int) types.size(), rackName (*d));
        }
        for (auto& [o, sub] : byOrigin) repl.addSubMenu (o, sub);
        menu.addSubMenu (U ("Remplacer par"), repl, ! types.empty());
    }
    // aller à la source : ce qui entre dans ce module (câbles et modulations)
    std::vector<int> sources;
    juce::PopupMenu src;
    auto addSrc = [&] (int s, const juce::String& what)
    {
        if (std::find (sources.begin(), sources.end(), s) != sources.end()) return;
        bool here = false;
        for (auto& o : mods) here |= o->module == s;
        sources.push_back (s);
        src.addItem (1000 + (int) sources.size(), moduleTitle (m, s, track) + U (" — ") + what + (here ? juce::String() : U (" (hors du rack)")), here || m.modules[(size_t) s].part >= 0);
    };
    for (auto& c : m.cables) if (c.dst == mi && c.src != mi) addSrc (c.src, U ("câble"));
    if (track < (int) m.parts.size())
        for (auto& r : m.parts[(size_t) track].routes) if (r.dst == mi && r.src >= 0) addSrc (r.src, U ("modulation"));
    menu.addSubMenu (U ("Aller à la source"), src, ! sources.empty());
    bool anyCable = false, anyRoute = false;
    for (auto& c : m.cables) anyCable |= c.src == mi || c.dst == mi;
    if (track < (int) m.parts.size()) for (auto& r : m.parts[(size_t) track].routes) anyRoute |= r.src == mi || r.dst == mi;
    menu.addItem (2001, U ("Débrancher tous ses câbles"), anyCable);
    menu.addItem (2002, U ("Retirer ses modulations"), anyRoute);
    menu.addSeparator();
    menu.addItem (2003, U ("Retirer ce module"), proc.canDeleteModule (mi));
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, mi, ver, types, sources] (int r)
    {
        if (r <= 0 || proc.getModelVersion() != ver) return;
        const auto& mm = proc.getModel();
        if (r >= 1 && r <= (int) types.size())
        {
            proc.doReplaceModule (mi, types[(size_t) r - 1]);
            status (U ("Remplacé par ") + juce::String (types[(size_t) r - 1]) + U (" : les câbles et réglages de même nom sont gardés"));
        }
        else if (r > 1000 && r <= 1000 + (int) sources.size())
        {
            const int s = sources[(size_t) (r - 1001)];
            const int part = mm.modules[(size_t) s].part;
            if (part >= 0 && part != track) { if (onSelectTrack) onSelectTrack (part); else setTrack (part); }
            selectModule (s);
            for (auto& o : mods)
                if (o->module == s) vp.setViewPosition (juce::jmax (0, (int) ((float) o->getX() * zoom) - 60), juce::jmax (0, (int) ((float) o->getY() * zoom) - 40));
        }
        else if (r == 2001) { proc.doDisconnectAll (mi); status (U ("Câbles débranchés (Annuler pour les remettre)")); }
        else if (r == 2002) proc.doRemoveRoutesOf (track, mi);
        else if (r == 2003) { proc.doDeleteModule (mi); status (U ("Module retiré : ce qui le traversait passe au module suivant")); }
    });
}

void RackView::showJackMenu (RackModule& rm, bool input, int port)
{
    const auto& m = proc.getModel();
    const int mi = rm.module, ver = proc.getModelVersion();
    juce::PopupMenu menu;
    menu.addSectionHeader ((input ? U ("Entrée ") : U ("Sortie ")) + portLabel (*rm.desc, input, port));
    std::vector<int> list;
    for (size_t i = 0; i < m.cables.size(); ++i)
    {
        const auto& c = m.cables[i];
        if (input ? (c.dst == mi && c.dstPort == port) : (c.src == mi && c.srcPort == port))
        {
            list.push_back ((int) i);
            const int other = input ? c.src : c.dst;
            auto* od = findModule (m.modules[(size_t) other].type);
            menu.addItem ((int) list.size(), U ("Débrancher ") + (input ? U ("← ") : U ("→ ")) + moduleTitle (m, other, track)
                                                 + (od ? U (" · ") + portLabel (*od, ! input, input ? c.srcPort : c.dstPort) : juce::String()));
        }
    }
    if (list.empty()) menu.addItem (999, U ("Rien de branché ici"), false);
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, ver, list] (int r)
    {
        if (r <= 0 || r > (int) list.size() || proc.getModelVersion() != ver) return;
        proc.doRewire (list[(size_t) r - 1], -1, -1);
        status (U ("Câble débranché (Annuler pour le remettre)"));
    });
}

void RackView::showKnobMenu (RackModule& rm, int param)
{
    const auto& m = proc.getModel();
    if (! rm.desc || param < 0 || param >= (int) rm.desc->params.size() || track >= (int) m.parts.size()) return;
    const int mi = rm.module, ver = proc.getModelVersion();
    juce::PopupMenu menu;
    menu.addSectionHeader (rm.knobLabel (param));
    std::vector<int> routes;
    const auto& rs = m.parts[(size_t) track].routes;
    for (size_t i = 0; i < rs.size(); ++i)
        if (rs[i].dst == mi && rs[i].dstParam == param)
        {
            routes.push_back ((int) i);
            menu.addItem ((int) routes.size(), U ("Retirer la modulation par ") + moduleTitle (m, rs[i].src, track));
        }
    if (routes.empty()) menu.addItem (998, U ("Pas de modulation : glisse ici la sortie d'un LFO ou d'une macro"), false);
    menu.addSeparator();
    menu.addItem (999, U ("Valeur de départ"));
    const float def = rm.desc->params[(size_t) param].def;
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, ver, routes, mi, param, def] (int r)
    {
        if (r <= 0 || proc.getModelVersion() != ver) return;
        if (r == 999)
        {
            proc.setKnob (mi, param, def);
            for (auto& o : mods) if (o->module == mi) o->syncValues (proc.getPlayingSlot (track));
            return;
        }
        if (r <= (int) routes.size()) proc.doRemoveRoute (track, routes[(size_t) r - 1]);
    });
}

void RackView::showRackMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, U ("Ranger les modules"));
    menu.addItem (2, U ("Ajouter une source de modulation..."));
    menu.showMenuAsync (juce::PopupMenu::Options(), [this] (int r)
    {
        if (r == 1) { arrange (true); updateContentSize(); cables->repaint(); }
        else if (r == 2) showAddSourceMenu();
    });
}

void RackView::showAddSourceMenu()
{
    if (track >= (int) proc.getModel().parts.size()) return;
    static const char* const types[] = { "STEPLFO", "LFO", "MACRO", "ADSR", "FOLLOW" };
    static const char* const names[] = { "LFO en pas (16 valeurs qui défilent)", "LFO calé sur le tempo", "Macro lente (4 à 32 mesures)", "Enveloppe (sur la porte)", "Suiveur (le kick fait respirer le son)" };
    juce::PopupMenu menu;
    menu.addSectionHeader (U ("Nouvelle source de modulation :"));
    for (int i = 0; i < 5; ++i) if (findModule (types[i])) menu.addItem (i + 1, U (names[i]));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addSlot.get()), [this] (int r)
    {
        if (r >= 1 && r <= 5) addModuleAuto (types[r - 1]);
    });
}

void RackView::addModuleAuto (const std::string& type)
{
    const auto* d = findModule (type);
    if (! d || track >= (int) proc.getModel().parts.size()) return;
    const bool topRow = d->category == "Modulation" && d->type != "VCA";
    const int rowY = topRowBottom() + 28;
    int x = 16;
    for (auto& rm : mods)
    {
        const bool inTop = rm->getY() < rowY;
        if (inTop == topRow) x = juce::jmax (x, rm->getRight() + 18);
    }
    const int mi = proc.doAddModule (track, type, (float) x, topRow ? 12.0f : (float) rowY);
    if (mi < 0) { status (U ("Impossible d'ajouter ") + juce::String (type)); return; }
    selectedModule = mi;
    status (rackName (*d) + U (" ajouté : ") + (topRow ? U ("glisse sa sortie sur un bouton pour le moduler") : U ("tire ses câbles d'une sortie vers une entrée")));
}

void RackView::ghostMove (const std::string& type, const juce::MouseEvent& e)
{
    ghost.active = true;
    ghost.type = type;
    ghost.pos = getLocalPoint (nullptr, e.getScreenPosition().toFloat());
    if (vp.getBounds().toFloat().contains (ghost.pos))
    {
        const auto vpPt = vp.getLocalPoint (nullptr, e.getScreenPosition());
        vp.autoScroll (vpPt.x, vpPt.y, 30, 12);
    }
    repaint();
}

void RackView::ghostDrop (const juce::MouseEvent& e)
{
    const auto type = ghost.type;
    ghost = {};
    repaint();
    const auto p = getLocalPoint (nullptr, e.getScreenPosition().toFloat());
    if (! vp.getBounds().toFloat().contains (p) || track >= (int) proc.getModel().parts.size()) return;
    const auto cp = toContent (e.getScreenPosition().toFloat()) / zoom;
    const int mi = proc.doAddModule (track, type, juce::jmax (0.0f, snap8 (cp.x - 20.0f)), juce::jmax (0.0f, snap8 (cp.y - 12.0f)));
    if (mi < 0) { status (U ("Impossible d'ajouter ") + juce::String (type)); return; }
    selectedModule = mi;
    if (auto* d = findModule (type))
        status (rackName (*d) + U (" ajouté : ") + (RandomizerProcessor::isRackModulator (*d) && d->category == "Modulation" ? U ("glisse sa sortie sur un bouton pour le moduler")
                                                                                                                         : U ("tire ses câbles d'une sortie vers une entrée")));
}

void RackView::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (line2);
    g.fillRect (0, 43, getWidth(), 1);
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText (U ("Câbles"), 326, 7, 46, 30, juce::Justification::centredRight);
    // légende
    int x = 600;
    const std::pair<const char*, juce::Colour> leg[] = { { "audio", accent }, { "note / porte", noteBlue }, { "modulation", violet } };
    g.setFont (font (10.5f));
    for (auto& [n, c] : leg)
    {
        g.setColour (c);
        g.fillRect (x, 21, 14, 3);
        g.setColour (soft);
        const int w = juce::GlyphArrangement::getStringWidthInt (font (10.5f), U (n));
        g.drawText (U (n), x + 18, 7, w + 4, 30, juce::Justification::centredLeft);
        x += 18 + w + 16;
    }
    // zoom
    auto zb = juce::Rectangle<float> (1156.0f, 7.0f, 108.0f, 30.0f);
    g.setColour (panel2);
    g.fillRoundedRectangle (zb, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (zb, 8.0f, 1.0f);
    g.setColour (soft);
    g.setFont (font (11.0f));
    g.drawText (juce::String (juce::roundToInt (zoom * 100.0f)) + " %", 1186, 7, 48, 30, juce::Justification::centred);
    // cadre du rack et barre d'aide
    auto fr = juce::Rectangle<float> (228.0f, 55.0f, (float) getWidth() - 244.0f, (float) getHeight() - 63.0f);
    g.setColour (rackBg);
    g.fillRoundedRectangle (fr, 12.0f);
    g.setColour (line2);
    g.drawRoundedRectangle (fr, 12.0f, 1.0f);
    auto hb = juce::Rectangle<float> (fr.getX() + 12.0f, fr.getBottom() - 38.0f, fr.getWidth() - 24.0f, 30.0f);
    g.setColour (juce::Colour (0xff16171c));
    g.fillRoundedRectangle (hb, 8.0f);
    g.setColour (line2);
    g.drawRoundedRectangle (hb, 8.0f, 1.0f);
    const auto& m = proc.getModel();
    int nRoutes = 0;
    if (track < (int) m.parts.size()) for (auto& r : m.parts[(size_t) track].routes) nRoutes += r.dst >= 0 ? 1 : 0;
    const juce::String count = juce::String ((int) mods.size()) + U (" modules · ") + juce::String (nRoutes) + (nRoutes > 1 ? U (" modulations") : U (" modulation"));
    juce::String hint = U ("Glisse une sortie de LFO ou de macro sur n'importe quel bouton pour le moduler · clic droit sur un module : Remplacer par…, Retirer, Aller à la source");
    if (cablesMode == 1 && selectedModule >= 0 && selectedModule < (int) m.modules.size())
        hint = moduleTitle (m, selectedModule, track) + U (" choisi : seuls ses câbles sont dessinés · ") + hint;
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (count, hb.reduced (12.0f, 0.0f).toNearestInt(), juce::Justification::centredRight);
    g.drawText (hint, hb.reduced (12.0f, 0.0f).withTrimmedRight (140.0f).toNearestInt(), juce::Justification::centredLeft, true);
}

void RackView::paintOverChildren (juce::Graphics& g)
{
    if (! ghost.active) return;
    auto* d = findModule (ghost.type);
    auto r = juce::Rectangle<float> (130.0f, 44.0f).withPosition (ghost.pos.translated (-20.0f, -12.0f));
    g.setColour (modBg.withAlpha (0.92f));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (d ? familyColour (d->category) : accent);
    g.drawRoundedRectangle (r, 8.0f, 2.0f);
    g.setColour (text);
    g.setFont (titleFont (12.0f));
    g.drawText (d ? rackName (*d) : juce::String (ghost.type), r.reduced (10.0f, 0.0f), juce::Justification::centredLeft, true);
}

void RackView::resized()
{
    picker->setBounds (16, 7, 300, 30);
    cablesBar.setBounds (378, 7, 210, 30);
    arrangeBtn.setBounds (1068, 7, 80, 30);
    zoomOutBtn.setBounds (1160, 10, 24, 24);
    zoomInBtn.setBounds (1236, 10, 24, 24);
    browser->setBounds (16, 55, 200, getHeight() - 63);
    vp.setBounds (229, 56, getWidth() - 246, getHeight() - 63 - 2 - 44);
    updateContentSize();
}
