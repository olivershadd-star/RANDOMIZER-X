// RANDOMIZER X - ANKS Labs
// Interface : Panneau de modulations et cartes de module
#include "EditorCommon.h"

// ====================================================================== modulations d'une piste
static juce::String moduleName (const rr::Model& m, int mi)
{
    if (mi < 0 || mi >= (int) m.modules.size()) return "?";
    auto& ms = m.modules[(size_t) mi];
    juce::String n = U (ms.label.empty() ? ms.type.c_str() : ms.label.c_str());
    return n.fromFirstOccurrenceOf (U (" · "), false, false).isEmpty() ? n : n.fromFirstOccurrenceOf (U (" · "), false, false);
}

static juce::String routeName (const rr::Model& m, const rr::Part& pt, int k)
{
    auto& r = pt.routes[(size_t) k];
    juce::String s = juce::String (k + 1) + ". " + moduleName (m, r.src) + U ("  >  ");
    if (r.dst < 0) return s + U ("profondeur de la liaison ") + juce::String (r.dstParam + 1);
    auto* d = r.dst < (int) m.modules.size() ? findModule (m.modules[(size_t) r.dst].type) : nullptr;
    juce::String pn = d && r.dstParam >= 0 && r.dstParam < (int) d->params.size() ? juce::String (d->params[(size_t) r.dstParam].label ? d->params[(size_t) r.dstParam].label : d->params[(size_t) r.dstParam].name) : juce::String ("?");
    return s + moduleName (m, r.dst) + " / " + pn;
}

ModPanel::ModPanel (RandomizerProcessor& p, int t, juce::Colour c) : proc (p), track (t), colour (c)
{
    addBtn.setButtonText (U ("+ Modulation"));
    addBtn.setTooltip (U ("Relie une source (LFO en pas, LFO, macro lente, suiveur du kick) a n'importe quel reglage de la piste, ou a la profondeur d'une autre liaison"));
    addBtn.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (addBtn);
    auto& m = proc.getModel();
    if (track < 0 || track >= (int) m.parts.size()) return;
    auto& pt = m.parts[(size_t) track];
    for (int k = 0; k < (int) pt.routes.size(); ++k)
    {
        auto* l = names.add (new juce::Label());
        l->setText (routeName (m, pt, k), juce::dontSendNotification);
        l->setColour (juce::Label::textColourId, text);
        l->setFont (font (11.5f));
        addAndMakeVisible (l);
        auto* s = depths.add (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
        s->setRange (-1.0, 1.0, 0.01);
        s->setDoubleClickReturnValue (true, 0.0);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s->setColour (juce::Slider::trackColourId, colour.withAlpha (0.8f));
        s->setTooltip (U ("Profondeur dans la variante qui joue (double-clic : coupee). Chaque variante A-H garde la sienne."));
        s->onValueChange = [this, k, s] { proc.setRouteDepth (track, k, (float) s->getValue()); };
        addAndMakeVisible (s);
        auto* b = dels.add (new juce::TextButton ("X"));
        b->setTooltip (U ("Supprime cette liaison"));
        b->onClick = [this, k] { auto& pr = proc; const int tr = track; juce::MessageManager::callAsync ([&pr, tr, k] { pr.doRemoveRoute (tr, k); }); };
        addAndMakeVisible (b);
    }
    syncValues();
}

int ModPanel::preferredHeight() const { return 34 + names.size() * 24 + 8; }

void ModPanel::syncValues()
{
    auto& m = proc.getModel();
    if (track < 0 || track >= (int) m.parts.size()) return;
    auto& pt = m.parts[(size_t) track];
    const int slot = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    for (int k = 0; k < depths.size() && k < (int) pt.routes.size(); ++k)
        depths[k]->setValue (pt.routes[(size_t) k].depth[(size_t) slot], juce::dontSendNotification);
    repaint();
}

void ModPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (panel2);
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (b.withHeight (4.0f), 2.0f);
    g.setColour (text);
    g.setFont (font (13.0f, true));
    static const char* slotNames = "ABCDEFGH";
    const int slot = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    juce::String t = U ("MODULATIONS  -  variante ") + juce::String::charToString ((juce::juce_wchar) slotNames[slot]);
    if (names.isEmpty()) t << U ("  (aucune : la piste est figee)");
    g.drawText (t, 10, 8, getWidth() - 150, 18, juce::Justification::centredLeft, true);
}

void ModPanel::resized()
{
    addBtn.setBounds (getWidth() - 132, 6, 124, 24);
    const int w = getWidth();
    for (int k = 0; k < names.size(); ++k)
    {
        const int y = 34 + k * 24;
        names[k]->setBounds (8, y, w - 250, 22);
        depths[k]->setBounds (w - 240, y, 200, 22);
        dels[k]->setBounds (w - 36, y + 1, 28, 20);
    }
}

void ModPanel::showAddMenu()
{
    auto& m = proc.getModel();
    if (track < 0 || track >= (int) m.parts.size()) return;
    auto targets = proc.modTargets (track);
    auto sources = proc.modSources (track);
    const int nRoutes = (int) m.parts[(size_t) track].routes.size();
    // actions : (source existante ou nouveau type) -> (module, réglage) ; module -1 = profondeur d'une liaison
    struct Act { int src; std::string newType; int dst, param; };
    auto acts = std::make_shared<std::vector<Act>>();
    auto targetMenu = [&] (int src, const std::string& type)
    {
        juce::PopupMenu tm;
        juce::PopupMenu cur;
        int curModule = -2;
        juce::String curName;
        auto flush = [&] { if (curModule != -2 && cur.getNumItems() > 0) tm.addSubMenu (curName, cur); cur = juce::PopupMenu(); };
        for (auto& t : targets)
        {
            if (t.module != curModule) { flush(); curModule = t.module; curName = moduleName (m, t.module); }
            acts->push_back ({ src, type, t.module, t.param });
            cur.addItem ((int) acts->size(), t.name.fromFirstOccurrenceOf (" / ", false, false));
        }
        flush();
        if (nRoutes > 0)
        {
            juce::PopupMenu meta;
            for (int k = 0; k < nRoutes; ++k)
            {
                if (m.parts[(size_t) track].routes[(size_t) k].dst < 0) continue;
                acts->push_back ({ src, type, -1, k });
                meta.addItem ((int) acts->size(), routeName (m, m.parts[(size_t) track], k));
            }
            if (meta.getNumItems() > 0) tm.addSubMenu (U ("Profondeur d'une liaison (modulation de modulation)"), meta);
        }
        return tm;
    };
    juce::PopupMenu menu;
    if (! sources.empty())
    {
        menu.addSectionHeader (U ("Source deja dans la piste :"));
        for (int s : sources) menu.addSubMenu (moduleName (m, s), targetMenu (s, {}));
    }
    menu.addSectionHeader (U ("Nouvelle source :"));
    menu.addSubMenu (U ("LFO en pas (rythmique)"), targetMenu (-1, "STEPLFO"));
    menu.addSubMenu (U ("LFO cale sur le morceau"), targetMenu (-1, "LFO"));
    menu.addSubMenu (U ("Macro lente (4 a 32 mesures)"), targetMenu (-1, "MACRO"));
    menu.addSubMenu (U ("Suiveur du kick (pompe)"), targetMenu (-1, "FOLLOW"));
    auto& pr = proc;
    const int tr = track;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addBtn), [&pr, tr, acts] (int r)
    {
        if (r <= 0 || r > (int) acts->size()) return;
        const Act a = (*acts)[(size_t) r - 1];
        int src = a.src;
        if (src < 0) src = pr.doAddModSource (tr, a.newType);
        if (src < 0) return;
        pr.doAddRoute (tr, src, a.dst, a.param);
    });
}

// ====================================================================== carte de module
ModuleCard::ModuleCard (RandomizerProcessor& p, int m, bool cables, juce::Colour c) : proc (p), module (m), colour (c), showCables (cables)
{
    auto& model = proc.getModel();
    auto& ms = model.modules[(size_t) module];
    auto* d = findModule (ms.type);
    if (! d) return;
    setTooltip (juce::String (d->type) + " : " + d->help);
    if (proc.canRemoveModule (module))
    {
        removeBtn.setButtonText (U ("Retirer"));
        removeBtn.setTooltip (U ("Enleve ce module : le son passe directement au module suivant"));
        removeBtn.onClick = [this] { auto& pr = proc; const int mi = module; juce::MessageManager::callAsync ([&pr, mi] { pr.doRemoveModule (mi); }); };
        addAndMakeVisible (removeBtn);
    }
    for (size_t k = 0; k < d->params.size(); ++k)
    {
        auto& pd = d->params[k];
        if (pd.hidden) continue;
        pidx.push_back ((int) k);
        auto* s = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s->setColour (juce::Slider::textBoxTextColourId, dim.brighter (0.3f));
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
        double interval = pd.steps > 0 ? 1.0 : 0.0;
        s->setRange (pd.min, pd.max, interval);
        bool logScale = juce::String (pd.unit) == "Hz" || juce::String (pd.unit) == "s" || juce::String (pd.unit) == "ms";
        if (logScale && pd.min > 0) s->setSkewFactorFromMidPoint (std::sqrt (pd.min * pd.max));
        s->setColour (juce::Slider::trackColourId, pd.varies ? colour : text.withAlpha (0.85f));
        std::vector<const char*> choices = pd.choices;
        juce::String unit = pd.unit;
        float mn = pd.min;
        s->textFromValueFunction = [choices, unit, interval, mn] (double v)
        {
            if (! choices.empty())
            {
                int i = juce::jlimit (0, (int) choices.size() - 1, (int) std::lround (v - mn));
                return juce::String (choices[(size_t) i]);
            }
            if (interval > 0) return juce::String ((int) std::lround (v)) + (unit.isNotEmpty() ? " " + unit : juce::String());
            if (std::abs (v) >= 100) return juce::String (juce::roundToInt (v)) + (unit.isNotEmpty() ? " " + unit : juce::String());
            if (std::abs (v) >= 10) return juce::String (v, 1) + (unit.isNotEmpty() ? " " + unit : juce::String());
            return juce::String (v, 2) + (unit.isNotEmpty() ? " " + unit : juce::String());
        };
        s->setValue (proc.getKnob (module, (int) k), juce::dontSendNotification);
        s->updateText();
        const int pk = (int) k;
        s->onValueChange = [this, s, pk] { proc.setKnob (module, pk, (float) s->getValue()); };
        s->setTooltip (U (pd.rebuild ? "Change le son charge (le module se recharge quand tu laches le bouton)"
                          : pd.varies ? "Reglable. Peut etre different dans chaque variante A-H (bouge avec Variation et Random knobs)"
                                      : "Reglable. Le meme dans les 8 variantes"));
        addAndMakeVisible (s);
        auto* l = names.add (new juce::Label ({}, U (pd.label ? pd.label : pd.name)));
        l->setFont (font (10.5f, true));
        l->setColour (juce::Label::textColourId, dim);
        l->setJustificationType (juce::Justification::centred);
        l->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (l);
    }
    if (showCables)
    {
        for (auto& cb : model.cables)
            if (cb.dst == module)
            {
                auto& src = model.modules[(size_t) cb.src];
                auto* sd = findModule (src.type);
                juce::String line = juce::String ("<- ") + (src.label.empty() ? src.type : src.label) + " . " + (sd ? sd->outs[(size_t) cb.srcPort] : "?")
                                    + "  ->  " + d->ins[(size_t) cb.dstPort];
                if (std::abs (cb.amt - 1.0f) > 0.01f) line << "  (x" << juce::String (cb.amt, 2) << ")";
                cableLines.add (line);
            }
        if (cableLines.isEmpty()) cableLines.add ("(aucun cable entrant)");
    }
}

int ModuleCard::preferredHeight() const
{
    int rowsK = (knobs.size() + 3) / 4;
    return 30 + rowsK * 82 + (showCables ? 8 + cableLines.size() * 14 : 0) + 6;
}

void ModuleCard::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (panel);
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (colour);
    g.fillRoundedRectangle (b.withHeight (4.0f), 2.0f);
    auto& ms = proc.getModel().modules[(size_t) module];
    g.setColour (text);
    g.setFont (font (13.0f, true));
    const int right = removeBtn.isVisible() ? 160 : 80;
    g.drawText (U (ms.label.empty() ? ms.type.c_str() : ms.label.c_str()), 10, 8, getWidth() - right, 18, juce::Justification::centredLeft, true);
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText (ms.type, getWidth() - right, 8, 70, 18, juce::Justification::centredRight);
    if (showCables)
    {
        int y = 30 + ((knobs.size() + 3) / 4) * 82 + 4;
        g.setFont (font (11.0f));
        g.setColour (colour.withAlpha (0.9f));
        for (auto& l : cableLines) { g.drawText (l, 10, y, getWidth() - 16, 14, juce::Justification::centredLeft, true); y += 14; }
    }
}

void ModuleCard::resized()
{
    removeBtn.setBounds (getWidth() - 82, 6, 74, 20);
    const int w = (getWidth() - 12) / 4;
    for (int i = 0; i < knobs.size(); ++i)
    {
        int col = i % 4, row = i / 4;
        int x = 6 + col * w, y = 30 + row * 82;
        names[i]->setBounds (x, y, w, 14);
        knobs[i]->setBounds (x + 4, y + 14, w - 8, 64);
    }
}

void ModuleCard::syncValues()
{
    for (int i = 0; i < knobs.size(); ++i)
        if (! knobs[i]->isMouseButtonDown())
            knobs[i]->setValue (proc.getKnob (module, pidx[(size_t) i]), juce::dontSendNotification);
}


void ModuleCard::updateModulation()
{
    for (int i = 0; i < knobs.size(); ++i)
        updateModulationIndicator (proc, *knobs[i], module, pidx[(size_t) i]);
}
