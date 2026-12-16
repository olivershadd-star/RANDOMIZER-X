// RANDOMIZER X - ANKS Labs
// Interface : Éditeur de notes (1.3.0)
#include "EditorCommon.h"

// ====================================================================== éditeur de notes (1.3.0)

NotesView::NotesView (RandomizerProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (false);
    trackBox.setTooltip (U ("La piste dont tu écris les notes"));
    trackBox.onChange = [this]
    {
        const int t = trackBox.getSelectedId() - 1;
        if (t >= 0 && t != track) { track = t; follow = true; refresh(); if (onTrackChange) onTrackChange (t); }
    };
    addAndMakeVisible (trackBox);
    slotBar.setTooltip (U ("La variante que tu écris. La choisir la fait aussi jouer (comme sur la ligne de la piste)."));
    slotBar.onChange = [this] (int s)
    {
        slot = s;
        follow = false;
        followBtn.setToggleState (false, juce::dontSendNotification);
        if (auto* prm = proc.apvts.getParameter ("var_" + juce::String (track + 1)))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) s));
            prm->endChangeGesture();
        }
        loadData();
        repaint();
    };
    addAndMakeVisible (slotBar);
    followBtn.setButtonText (U ("Suit la lecture"));
    followBtn.setClickingTogglesState (true);
    followBtn.setToggleState (true, juce::dontSendNotification);
    followBtn.setTooltip (U ("Allumé : la grille montre la variante qui joue (elle change avec l'automation d'Ableton ou l'arrange)"));
    followBtn.onClick = [this] { follow = followBtn.getToggleState(); tick(); };
    addAndMakeVisible (followBtn);
    lenBox.setTooltip (U ("Longueur du motif. En l'allongeant, le motif est recopié dans les nouvelles mesures : il ne reste qu'à changer ce que tu veux."));
    lenBox.onChange = [this] { const int l = lenBox.getSelectedId(); if (l > 0 && l != len) setLength (l); };
    addAndMakeVisible (lenBox);
    scaleBtn.setButtonText (U ("Gamme"));
    scaleBtn.setTooltip (U ("Gamme : seulement les notes de la gamme du morceau (on ne peut pas faire faux). Chromatique : les 12 notes."));
    scaleBtn.onClick = [this] { chroma = ! chroma; scaleBtn.setButtonText (chroma ? U ("Chromatique") : U ("Gamme")); buildRows(); repaint(); };
    addAndMakeVisible (scaleBtn);
    copyBtn.setButtonText (U ("Copier sur A à H"));
    copyBtn.setTooltip (U ("Recopie ce motif dans les 8 variantes : elles ne changeront plus que par leurs réglages"));
    copyBtn.onClick = [this] { proc.doCopyNotesToAll (track, slot); status (U ("Motif recopié dans les 8 variantes")); };
    addAndMakeVisible (copyBtn);
    clearBtn.setButtonText (U ("Effacer"));
    clearBtn.setTooltip (U ("Efface toutes les notes de cette variante (Annuler les remet)"));
    clearBtn.onClick = [this]
    {
        auto d = data;
        if (d.empty()) return;
        const int n = (int) d[0];
        if (kind == RandomizerProcessor::DrumNotes) for (int i = 0; i < 64; ++i) { d[(size_t) i + 1] = 0.0f; d[(size_t) (65 + i)] = 0.0f; d[(size_t) (129 + i)] = 0.0f; }
        else for (size_t i = 1; i < d.size(); ++i) d[i] = 0.0f;
        d[0] = (float) n;
        proc.setNoteData (track, slot, d);
        status (U ("Variante effacée : à toi d'écrire"));
    };
    addAndMakeVisible (clearBtn);
    fixBtn.setButtonText (U ("Notes figées"));
    fixBtn.setClickingTogglesState (true);
    fixBtn.setTooltip (U ("Figées : RANDOM, VARIATION et LIBERTÉ ne touchent plus aux notes (RANDOM change seulement le son). Se fige tout seul dès que tu écris une note."));
    fixBtn.onClick = [this] { proc.setNotesFixed (track, fixBtn.getToggleState()); };
    addAndMakeVisible (fixBtn);
    midiBtn.setClickingTogglesState (true);
    midiBtn.onClick = [this]
    {
        proc.setMidiIn (track, midiBtn.getToggleState());
        status (midiBtn.getToggleState() ? U ("Piste ") + juce::String (track + 1) + U (" jouée par Ableton : envoie-lui un clip MIDI sur le canal ") + juce::String (track + 1)
                                         : U ("La piste rejoue son propre séquenceur"));
    };
    addAndMakeVisible (midiBtn);
    convertBtn.setButtonText (U ("Convertir en notes"));
    convertBtn.setTooltip (U ("Remplace ce séquenceur qui écrit tout seul par une ligne de pas : ce qu'il joue maintenant devient des notes que tu peux changer"));
    convertBtn.onClick = [this]
    {
        if (proc.doConvertToSteps (track)) status (U ("Converti : la ligne est maintenant écrite en notes, dans les 8 variantes"));
        else status (U ("Impossible de convertir ce séquenceur"));
    };
    addAndMakeVisible (convertBtn);
    hint.setFont (font (11.0f));
    hint.setColour (juce::Label::textColourId, dim);
    hint.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (hint);
}

void NotesView::resized()
{
    trackBox.setBounds (16, 8, 230, 30);
    slotBar.setBounds (256, 8, 236, 30);
    followBtn.setBounds (498, 9, 112, 28);
    lenBox.setBounds (620, 8, 170, 30);
    scaleBtn.setBounds (800, 9, 110, 28);
    copyBtn.setBounds (920, 9, 130, 28);
    clearBtn.setBounds (1060, 9, 90, 28);
    fixBtn.setBounds (16, 46, 130, 28);
    midiBtn.setBounds (156, 46, 250, 28);
    convertBtn.setBounds (416, 46, 170, 28);
    hint.setBounds (596, 46, getWidth() - 612, 28);
}

void NotesView::setTrack (int t)
{
    if (t == track) return;
    track = t;
    follow = true;
    followBtn.setToggleState (true, juce::dontSendNotification);
    refresh();
}

void NotesView::refresh()
{
    const auto& m = proc.getModel();
    if (track >= (int) m.parts.size()) track = juce::jmax (0, (int) m.parts.size() - 1);
    trackBox.clear (juce::dontSendNotification);
    for (int t = 0; t < (int) m.parts.size(); ++t)
    {
        const auto& pt = m.parts[(size_t) t];
        trackBox.addItem (juce::String (t + 1) + U (" · ") + U (kRoleNames[(size_t) juce::jmax (0, roleIndex (pt.role))]) + U ("  ") + U (pt.desc.c_str()).upToFirstOccurrenceOf (U (" · "), false, false), t + 1);
    }
    trackBox.setSelectedId (track + 1, juce::dontSendNotification);
    kind = proc.noteKind (track);
    if (kind == RandomizerProcessor::DrumNotes || kind == RandomizerProcessor::MelodicNotes) proc.beginNoteEdit (track);
    if (follow) slot = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    slotBar.setSelected (slot);
    loadData();
    buildRows();
    const bool has = track < (int) m.parts.size();
    const bool editable = kind == RandomizerProcessor::DrumNotes || kind == RandomizerProcessor::MelodicNotes;
    const auto* pt = has ? &m.parts[(size_t) track] : nullptr;
    fixBtn.setToggleState (pt && pt->notesFixed, juce::dontSendNotification);
    fixBtn.setEnabled (pt && pt->noteModule >= 0);
    midiBtn.setToggleState (pt && pt->midiIn, juce::dontSendNotification);
    midiBtn.setEnabled (pt && pt->noteModule >= 0);
    midiBtn.setButtonText (U ("Jouée par Ableton (MIDI canal ") + juce::String (track + 1) + ")");
    midiBtn.setTooltip (U ("Allumé : la piste ne joue plus son séquenceur mais les notes MIDI qu'Ableton lui envoie sur le canal ") + juce::String (track + 1)
                        + U (".\nDans Ableton : une piste MIDI, « MIDI To » = la piste de RANDOMIZER X, puis RANDOMIZER X, puis le canal ") + juce::String (track + 1) + ".");
    convertBtn.setVisible (kind == RandomizerProcessor::AutoNotes);
    for (auto* c : { (juce::Component*) &slotBar, (juce::Component*) &lenBox, (juce::Component*) &copyBtn, (juce::Component*) &clearBtn })
        c->setEnabled (editable);
    scaleBtn.setVisible (kind == RandomizerProcessor::MelodicNotes);
    lenBox.clear (juce::dontSendNotification);
    if (editable)
    {
        std::vector<int> lens { 4, 8, 12, 16, 24, 32, 48, 64 };
        if (std::find (lens.begin(), lens.end(), len) == lens.end()) { lens.push_back (len); std::sort (lens.begin(), lens.end()); }
        for (int l : lens)
        {
            const double bars = l * stepLen16 / 16.0;
            lenBox.addItem (juce::String (l) + U (" pas · ") + (std::abs (bars - std::round (bars)) < 1e-6 ? juce::String ((int) std::round (bars)) : juce::String (bars, 2))
                            + (bars > 1.0 ? U (" mesures") : U (" mesure")), l);
        }
        lenBox.setSelectedId (len, juce::dontSendNotification);
    }
    // ce qu'il faut savoir sur cette piste
    juce::String h;
    if (! pt) h = U ("Aucune piste.");
    else if (pt->midiIn) h = U ("Jouée par Ableton : la grille ci-dessous ne joue pas tant que le MIDI est allumé.");
    else if (kind == RandomizerProcessor::AutoNotes) h = U ("Ce séquenceur écrit tout seul (") + U (m.modules[(size_t) pt->noteModule].type.c_str()) + U (") : « Convertir en notes » le rend modifiable.");
    else if (kind == RandomizerProcessor::NoNotes) h = U ("Cette piste joue un son tenu, sans séquenceur de notes. Tu peux la faire jouer par Ableton.");
    else if (pt->chordModule >= 0) h = U ("Les notes viennent des accords (HARMONIE) : ici tu écris le rythme des accords.");
    else if (kind == RandomizerProcessor::MelodicNotes)
    {
        bool trans = false;
        for (auto& c : m.cables) trans |= c.dst == pt->noteModule;
        h = trans ? U ("La ligne suit les accords : ce que tu écris est transposé à chaque accord.") : U ("Notes écrites dans la tonalité du morceau.");
    }
    else h = U ("Batterie : la hauteur de chaque barre est la force du coup.");
    hint.setText (h, juce::dontSendNotification);
    repaint();
}

void NotesView::loadData()
{
    data = proc.getNoteData (track, slot);
    len = data.empty() ? 16 : juce::jlimit (1, 64, (int) data[0]);
    module = -1;
    stepLen16 = 1.0;
    const auto& m = proc.getModel();
    baseMidi = 48 + m.root;
    if (track < (int) m.parts.size())
    {
        module = m.parts[(size_t) track].noteModule;
        if (module >= 0 && module < (int) m.modules.size())
            if (auto* d = findModule (m.modules[(size_t) module].type))
            {
                const auto& mp = m.modules[(size_t) module].p;
                const int k = d->param ("DIV"), o = d->param ("OCT");
                if (k >= 0 && k < (int) mp.size()) stepLen16 = divFactor ((int) std::lround (mp[(size_t) k]));
                if (o >= 0 && o < (int) mp.size()) baseMidi += 12 * (int) std::lround (mp[(size_t) o]);
            }
    }
}

void NotesView::buildRows()
{
    rows.clear();
    if (kind != RandomizerProcessor::MelodicNotes) return;
    const auto sc = Scale::byIndex (proc.getModel().scale);
    std::vector<int> v;
    for (int semi = 24; semi >= -12; --semi)
        if (chroma || sc.semiToDegree (semi) > -1000) v.push_back (semi);
    // les notes déjà écrites hors de la gamme restent visibles
    for (int i = 0; i < len; ++i)
        if (isStart (i) || isTie (i))
        {
            const int semi = (int) std::lround (data[(size_t) (2 + i * 4)]);
            if (std::find (v.begin(), v.end(), semi) == v.end()) v.push_back (semi);
        }
    std::sort (v.begin(), v.end(), std::greater<int>());
    rows = v;
}

juce::Rectangle<int> NotesView::gridArea() const { return { 64, 112, getWidth() - 80, getHeight() - 112 - 30 }; }
juce::Rectangle<int> NotesView::laneArea() const { auto g = gridArea(); return g.withHeight (juce::jmin (300, g.getHeight() - 90)); }
float NotesView::xOf (int step) const { auto g = gridArea(); return (float) g.getX() + (float) g.getWidth() * (float) step / (float) juce::jmax (1, len); }
int NotesView::stepAt (float x) const
{
    auto g = gridArea();
    return juce::jlimit (0, juce::jmax (0, len - 1), (int) std::floor ((x - (float) g.getX()) / ((float) g.getWidth() / (float) juce::jmax (1, len))));
}
float NotesView::yOfRow (int r) const { auto g = gridArea(); return (float) g.getY() + (float) g.getHeight() * (float) r / (float) juce::jmax (1, (int) rows.size()); }
int NotesView::rowAt (float y) const
{
    auto g = gridArea();
    if (rows.empty()) return -1;
    return juce::jlimit (0, (int) rows.size() - 1, (int) std::floor ((y - (float) g.getY()) / ((float) g.getHeight() / (float) rows.size())));
}
int NotesView::rowOfSemi (int semi) const
{
    for (size_t r = 0; r < rows.size(); ++r) if (rows[r] == semi) return (int) r;
    return -1;
}

bool NotesView::isStart (int i) const
{
    const size_t k = (size_t) (1 + i * 4);
    return i >= 0 && i < len && k < data.size() && data[k] > 0.5f && data[k] <= 1.5f;
}
bool NotesView::isTie (int i) const
{
    const size_t k = (size_t) (1 + i * 4);
    return i >= 0 && i < len && k < data.size() && data[k] > 1.5f;
}
int NotesView::noteStartOf (int i) const
{
    if (isStart (i)) return i;
    if (! isTie (i)) return -1;
    int j = i - 1;
    while (j >= 0 && isTie (j)) --j;
    return isStart (j) ? j : -1;
}
int NotesView::noteEnd (int start) const
{
    int e = start;
    while (isTie (e + 1)) ++e;
    return e;
}

void NotesView::begin()
{
    if (gestured) return;
    gestured = true;
    proc.noteGesture (track);
}

void NotesView::write (int index, float v)
{
    if (index < 0 || (size_t) index >= data.size()) return;
    if (std::abs (data[(size_t) index] - v) < 1e-6f) return;
    data[(size_t) index] = v;
    proc.setNoteValue (track, slot, index, v);
}

void NotesView::clearTiesAfter (int i)
{
    for (int j = i + 1; isTie (j); ++j) write (1 + j * 4, 0.0f);
}

// la note qui commence à start dure jusqu'à end (les pas d'après sont des tenues)
void NotesView::setNoteSpan (int start, int end)
{
    if (! isStart (start)) return;
    const float semi = data[(size_t) (2 + start * 4)];
    int j = start + 1;
    for (; j <= end && j < len && ! isStart (j); ++j) { write (1 + j * 4, 2.0f); write (2 + j * 4, semi); }
    for (; isTie (j); ++j) write (1 + j * 4, 0.0f);
}

void NotesView::deleteNote (int start)
{
    const int e = noteEnd (start);
    for (int j = start; j <= e; ++j) { write (1 + j * 4, 0.0f); write (3 + j * 4, 0.0f); write (4 + j * 4, 0.0f); }
}

void NotesView::setLength (int newLen)
{
    if (data.empty()) return;
    auto d = data;
    const int old = juce::jmax (1, len);
    newLen = juce::jlimit (1, 64, newLen);
    if (kind == RandomizerProcessor::DrumNotes)
        for (int i = old; i < newLen; ++i)
        {
            d[(size_t) i + 1] = data[(size_t) (i % old) + 1];
            d[(size_t) (65 + i)] = data[(size_t) (65 + i % old)];
            d[(size_t) (129 + i)] = data[(size_t) (129 + i % old)];
        }
    else
        for (int i = old; i < newLen; ++i)
            for (int f = 0; f < 4; ++f) d[(size_t) (1 + i * 4 + f)] = data[(size_t) (1 + (i % old) * 4 + f)];
    d[0] = (float) newLen;
    proc.setNoteData (track, slot, d);
    status (newLen > old ? U ("Motif allongé : les nouvelles mesures reprennent le début") : U ("Motif raccourci"));
}

void NotesView::tick()
{
    const int playing = juce::jlimit (0, kNumSlots - 1, proc.getPlayingSlot (track));
    if (follow && playing != slot && drag == None)
    {
        slot = playing;
        slotBar.setSelected (slot);
        loadData();
        repaint();
    }
    int st = -1;
    if (len > 0 && (proc.isHostPlaying() || proc.preview.load()))
        st = (int) std::fmod (std::floor (proc.getPlayPos16() / juce::jmax (0.01, stepLen16)), (double) len);
    if (st != playStep)
    {
        playStep = st;
        repaint (gridArea().expanded (2, 24));
    }
}

void NotesView::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (line2);
    g.fillRect (0, 82, getWidth(), 1);
    const auto& m = proc.getModel();
    const juce::Colour col = track < (int) m.parts.size() ? roleColour (roleIndex (m.parts[(size_t) track].role)) : accent;
    auto ga = gridArea();
    const bool editable = kind == RandomizerProcessor::DrumNotes || kind == RandomizerProcessor::MelodicNotes;
    if (! editable)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (ga.toFloat(), 12.0f);
        g.setColour (dim);
        g.setFont (font (15.0f));
        g.drawFittedText (hint.getText(), ga.reduced (40), juce::Justification::centred, 3);
        return;
    }
    const float cw = (float) ga.getWidth() / (float) juce::jmax (1, len);
    // règle : mesures et temps
    g.setFont (font (10.0f, true));
    for (int i = 0; i < len; ++i)
    {
        const double pos = i * stepLen16;
        if (std::fmod (pos, 4.0) > 1e-6) continue;
        const int bar = (int) (pos / 16.0) + 1, beat = (int) std::fmod (pos / 4.0, 4.0) + 1;
        g.setColour (beat == 1 ? soft : dim);
        g.drawText (juce::String (bar) + "." + juce::String (beat), (int) xOf (i) + 3, ga.getY() - 22, 40, 18, juce::Justification::centredLeft);
    }
    if (kind == RandomizerProcessor::DrumNotes)
    {
        auto lane = laneArea();
        g.setColour (dim);
        g.setFont (font (10.0f, true));
        g.drawText (U ("FORCE"), 12, lane.getY(), 48, 16, juce::Justification::centredLeft);
        g.drawText (U ("CONDITION"), 12, lane.getBottom() + 10, 52, 18, juce::Justification::centredLeft);
        g.drawText (U ("ROULEMENT"), 12, lane.getBottom() + 34, 52, 18, juce::Justification::centredLeft);
        for (int i = 0; i < len; ++i)
        {
            const double pos = i * stepLen16;
            auto c = juce::Rectangle<float> (xOf (i) + 1.0f, (float) lane.getY(), cw - 2.0f, (float) lane.getHeight());
            g.setColour (((int) (pos / 4.0)) % 2 == 0 ? cell : cell2.darker (0.15f));
            g.fillRoundedRectangle (c, 3.0f);
            const float v = data[(size_t) i + 1];
            const int cond = (int) std::lround (data[(size_t) (65 + i)]);
            const int rat = (int) std::lround (data[(size_t) (129 + i)]);
            if (v > 0.0f)
            {
                auto b = c.reduced (2.0f, 0.0f);
                b = b.withTop (b.getBottom() - b.getHeight() * juce::jlimit (0.05f, 1.0f, v));
                g.setColour (col.withAlpha (cond > 0 ? 0.45f : (v > 0.9f ? 1.0f : 0.8f)));
                g.fillRoundedRectangle (b, 3.0f);
                if (rat >= 2)
                {
                    g.setColour (bg.withAlpha (0.6f));
                    for (int q = 1; q < rat; ++q) g.fillRect (b.getX(), b.getY() + b.getHeight() * (float) q / (float) rat - 1.0f, b.getWidth(), 2.0f);
                }
            }
            g.setFont (font (9.5f, true));
            if (cond > 0 && v > 0.0f)
            {
                g.setColour (accent);
                g.drawFittedText (U (kCondShort[(size_t) juce::jlimit (0, 7, cond)]), juce::Rectangle<int> ((int) xOf (i), lane.getBottom() + 10, (int) cw, 18), juce::Justification::centred, 1, 0.6f);
            }
            if (rat >= 2 && v > 0.0f)
            {
                g.setColour (soft);
                g.drawText ("x" + juce::String (rat), (int) xOf (i), lane.getBottom() + 34, (int) cw, 18, juce::Justification::centred);
            }
        }
        if (playStep >= 0 && playStep < len)
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRect (xOf (playStep), (float) lane.getY(), cw, (float) lane.getHeight());
        }
        g.setColour (line);
        for (int i = 0; i <= len; ++i)
            if (std::fmod (i * stepLen16, 16.0) < 1e-6) g.fillRect (xOf (i) - 1.0f, (float) lane.getY() - 4.0f, 2.0f, (float) lane.getHeight() + 60.0f);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (U ("Clic : un coup (sa hauteur = sa force) · glisser : peindre · clic sur un coup : l'enlever · glisser en hauteur : sa force · clic droit : force, condition, roulement"),
                    ga.getX(), lane.getBottom() + 62, ga.getWidth(), 20, juce::Justification::centredLeft);
        return;
    }

    // piano roll
    const float rh = (float) ga.getHeight() / (float) juce::jmax (1, (int) rows.size());
    for (size_t r = 0; r < rows.size(); ++r)
    {
        const int semi = rows[r];
        const float y = yOfRow ((int) r);
        const bool root = ((semi % 12) + 12) % 12 == 0;
        g.setColour (root ? cell2 : (r % 2 == 0 ? cell : cell.darker (0.12f)));
        g.fillRect ((float) ga.getX(), y, (float) ga.getWidth(), rh - 1.0f);
        g.setColour (root ? soft : dim);
        g.setFont (font (juce::jlimit (8.0f, 11.0f, rh * 0.7f), root));
        g.drawText (noteName (baseMidi + semi), 8, (int) y, 52, (int) rh, juce::Justification::centredRight);
    }
    g.setColour (line);
    for (int i = 0; i <= len; ++i)
    {
        const double pos = i * stepLen16;
        if (std::fmod (pos, 16.0) < 1e-6) g.fillRect (xOf (i) - 1.0f, (float) ga.getY(), 2.0f, (float) ga.getHeight());
        else if (std::fmod (pos, 4.0) < 1e-6) { g.setColour (line2); g.fillRect (xOf (i), (float) ga.getY(), 1.0f, (float) ga.getHeight()); g.setColour (line); }
    }
    if (playStep >= 0 && playStep < len)
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (xOf (playStep), (float) ga.getY(), cw, (float) ga.getHeight());
    }
    int prevEnd = -1, prevRow = -1;
    for (int i = 0; i < len; ++i)
    {
        if (! isStart (i)) continue;
        const int e = noteEnd (i);
        const int r = rowOfSemi ((int) std::lround (data[(size_t) (2 + i * 4)]));
        if (r < 0) continue;
        const bool acc = data[(size_t) (3 + i * 4)] > 0.5f, slide = data[(size_t) (4 + i * 4)] > 0.5f;
        auto b = juce::Rectangle<float> (xOf (i) + 1.0f, yOfRow (r) + 1.0f, xOf (e + 1) - xOf (i) - 2.0f, rh - 3.0f);
        if (slide && prevEnd == i - 1 && prevRow >= 0)
        {
            g.setColour (col.withAlpha (0.7f));
            g.drawLine (xOf (i), yOfRow (prevRow) + rh * 0.5f, xOf (i) + 6.0f, yOfRow (r) + rh * 0.5f, 2.0f);
        }
        g.setColour (acc ? col.brighter (0.3f) : col.withAlpha (0.85f));
        g.fillRoundedRectangle (b, 3.0f);
        if (acc) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (b, 3.0f, 1.2f); }
        prevEnd = e;
        prevRow = r;
    }
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText (U ("Clic : une note · glisser à droite : la prolonger · glisser en haut ou en bas : changer sa hauteur · clic sur une note : l'enlever · clic droit : accent, glissé, durée"),
                ga.getX(), ga.getBottom() + 6, ga.getWidth(), 20, juce::Justification::centredLeft);
}

juce::String NotesView::getTooltip()
{
    if (kind == RandomizerProcessor::DrumNotes) return U ("Clic : ajouter un coup (la hauteur du clic = sa force) · glisser : peindre des coups · clic sur un coup : l'enlever · clic droit : force, condition, roulement");
    if (kind == RandomizerProcessor::MelodicNotes) return U ("Clic : poser une note · glisser à droite : la prolonger · glisser en haut ou en bas : changer sa hauteur · clic sur une note : l'enlever · clic droit : accent, glissé, durée");
    return {};
}

void NotesView::mouseDown (const juce::MouseEvent& e)
{
    drag = None;
    downPos = e.position;
    gestured = false;
    auto ga = gridArea();
    if (kind == RandomizerProcessor::DrumNotes)
    {
        auto lane = laneArea();
        if (! lane.expanded (0, 60).contains (e.getPosition()) || e.position.x < (float) ga.getX()) return;
        const int i = stepAt (e.position.x);
        if (e.mods.isPopupMenu()) { showStepMenu (i); return; }
        if (! lane.contains (e.getPosition())) return;
        const float v = juce::jlimit (0.15f, 1.0f, ((float) lane.getBottom() - e.position.y) / (float) lane.getHeight());
        dragStep = i;
        dragVel = v;
        if (data[(size_t) i + 1] <= 0.0f)
        {
            begin();
            write (i + 1, v);
            drag = Add;
        }
        else drag = Candidate;
        repaint();
        return;
    }
    if (kind != RandomizerProcessor::MelodicNotes || ! ga.contains (e.getPosition())) return;
    const int i = stepAt (e.position.x), r = rowAt (e.position.y);
    if (r < 0) return;
    const int s = noteStartOf (i);
    if (e.mods.isPopupMenu()) { if (s >= 0) showNoteMenu (s); return; }
    dragStep = i;
    dragRow = r;
    if (s >= 0 && rowOfSemi ((int) std::lround (data[(size_t) (2 + s * 4)])) == r)
    {
        dragStart = s;
        drag = Candidate;
        return;
    }
    // nouvelle note : coupe celle qui passait là
    begin();
    write (1 + i * 4, 1.0f);
    write (2 + i * 4, (float) rows[(size_t) r]);
    write (3 + i * 4, 0.0f);
    write (4 + i * 4, 0.0f);
    clearTiesAfter (i);
    dragStart = i;
    drag = NewNote;
    status (U ("Note ") + noteName (baseMidi + rows[(size_t) r]) + U (" au pas ") + juce::String (i + 1));
    repaint();
}

void NotesView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == None) return;
    if (kind == RandomizerProcessor::DrumNotes)
    {
        auto lane = laneArea();
        const int i = stepAt (e.position.x);
        const float v = juce::jlimit (0.15f, 1.0f, ((float) lane.getBottom() - e.position.y) / (float) lane.getHeight());
        if (drag == Candidate)
        {
            if (i != dragStep) { begin(); drag = Erase; write (dragStep + 1, 0.0f); write (65 + dragStep, 0.0f); write (129 + dragStep, 0.0f); }
            else if (std::abs (e.position.y - downPos.y) > 3.0f) { begin(); drag = Velocity; }
        }
        if (drag == Velocity) write (dragStep + 1, v);
        else if (drag == Add && data[(size_t) i + 1] <= 0.0f) write (i + 1, i == dragStep ? v : dragVel);
        else if (drag == Add && i == dragStep) write (i + 1, v);
        else if (drag == Erase && data[(size_t) i + 1] > 0.0f) { write (i + 1, 0.0f); write (65 + i, 0.0f); write (129 + i, 0.0f); }
        if (drag == Velocity || (drag == Add && i == dragStep)) { dragVel = v; status (U ("Force ") + juce::String (juce::roundToInt (v * 100.0f)) + " %"); }
        repaint();
        return;
    }
    const int i = stepAt (e.position.x), r = rowAt (e.position.y);
    if (drag == Candidate)
    {
        if (i != dragStep && i > dragStart) { begin(); drag = Resize; }
        else if (r != dragRow && r >= 0) { begin(); drag = Transpose; }
    }
    if (drag == NewNote || drag == Resize)
    {
        setNoteSpan (dragStart, juce::jmax (dragStart, i));
        status (U ("Durée : ") + juce::String (noteEnd (dragStart) - dragStart + 1) + U (" pas"));
    }
    else if (drag == Transpose && r >= 0)
    {
        const float semi = (float) rows[(size_t) r];
        const int end = noteEnd (dragStart);
        for (int j = dragStart; j <= end; ++j) write (2 + j * 4, semi);
        dragRow = r;
        status (U ("Note ") + noteName (baseMidi + rows[(size_t) r]));
    }
    repaint();
}

void NotesView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Candidate)
    {
        begin();
        if (kind == RandomizerProcessor::DrumNotes) { write (dragStep + 1, 0.0f); write (65 + dragStep, 0.0f); write (129 + dragStep, 0.0f); }
        else if (dragStart >= 0) deleteNote (dragStart);
    }
    if (kind == RandomizerProcessor::MelodicNotes && drag != None) buildRows();
    drag = None;
    gestured = false;
    repaint();
}

void NotesView::showStepMenu (int step)
{
    if (step < 0 || step >= len) return;
    juce::PopupMenu menu, force, cond, rat;
    const float v = data[(size_t) step + 1];
    const int c = (int) std::lround (data[(size_t) (65 + step)]), rt = (int) std::lround (data[(size_t) (129 + step)]);
    force.addItem (1, U ("Fort (100 %)"), true, v > 0.95f);
    force.addItem (2, U ("Normal (75 %)"), true, v > 0.6f && v <= 0.95f);
    force.addItem (3, U ("Léger (40 %)"), true, v > 0.3f && v <= 0.6f);
    force.addItem (4, U ("Fantôme (25 %)"), true, v > 0.0f && v <= 0.3f);
    for (int k = 0; k < 8; ++k) cond.addItem (10 + k, U (kCondLong[k]), true, c == k);
    rat.addItem (20, U ("Aucun"), true, rt < 2);
    for (int k = 2; k <= 4; ++k) rat.addItem (20 + k, juce::String (k) + U (" coups"), true, rt == k);
    menu.addSectionHeader (U ("Pas ") + juce::String (step + 1));
    menu.addSubMenu (U ("Force"), force);
    menu.addSubMenu (U ("Condition"), cond);
    menu.addSubMenu (U ("Roulement"), rat);
    menu.addSeparator();
    menu.addItem (30, U ("Retirer le coup"), v > 0.0f);
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, step] (int r)
    {
        if (r <= 0 || step >= len) return;
        begin();
        static const float forces[5] = { 0.0f, 1.0f, 0.75f, 0.42f, 0.25f };
        if (r >= 1 && r <= 4) write (step + 1, forces[r]);
        else if (r >= 10 && r < 18) { if (data[(size_t) step + 1] <= 0.0f) write (step + 1, 0.6f); write (65 + step, (float) (r - 10)); }
        else if (r >= 20 && r <= 24) { if (data[(size_t) step + 1] <= 0.0f) write (step + 1, 0.75f); write (129 + step, r == 20 ? 0.0f : (float) (r - 20)); }
        else if (r == 30) { write (step + 1, 0.0f); write (65 + step, 0.0f); write (129 + step, 0.0f); }
        gestured = false;
        repaint();
    });
}

void NotesView::showNoteMenu (int start)
{
    juce::PopupMenu menu, dur;
    const bool acc = data[(size_t) (3 + start * 4)] > 0.5f, slide = data[(size_t) (4 + start * 4)] > 0.5f;
    const int cur = noteEnd (start) - start + 1;
    for (int d : { 1, 2, 3, 4, 6, 8, 12, 16 }) if (start + d <= len) dur.addItem (100 + d, juce::String (d) + U (" pas"), true, cur == d);
    menu.addSectionHeader (U ("Note ") + noteName (baseMidi + (int) std::lround (data[(size_t) (2 + start * 4)])) + U (", pas ") + juce::String (start + 1));
    menu.addItem (1, U ("Accent"), true, acc);
    menu.addItem (2, U ("Glisser depuis la note d'avant"), start > 0, slide);
    menu.addSubMenu (U ("Durée"), dur);
    menu.addSeparator();
    menu.addItem (3, U ("Supprimer la note"));
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, start, acc, slide] (int r)
    {
        if (r <= 0 || ! isStart (start)) return;
        begin();
        if (r == 1) write (3 + start * 4, acc ? 0.0f : 1.0f);
        else if (r == 2) write (4 + start * 4, slide ? 0.0f : 1.0f);
        else if (r == 3) deleteNote (start);
        else if (r > 100) setNoteSpan (start, start + (r - 100) - 1);
        gestured = false;
        repaint();
    });
}
