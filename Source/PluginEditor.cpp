// RANDOMIZER X - ANKS Labs
// Interface : Éditeur : fenêtre, barre du haut, vues, piste choisie
#include "Editor/EditorCommon.h"

// ====================================================================== éditeur

void RandomizerEditor::paintCanvas (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (bar);
    g.fillRect (0, 0, designW, 60);
    g.setColour (line2);
    g.fillRect (0, 60, designW, 1);
    g.fillRect (0, 104, designW, 1);
    g.fillRect (0, designH - 26, designW, 1);
    g.setColour (accent);
    g.setFont (titleFont (20.0f));
    g.drawText ("RANDOMIZER X", 16, 10, 130, 24, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (10.0f));
    g.drawText ("ANKS Labs  v" JucePlugin_VersionString, 16, 34, 130, 14, juce::Justification::centredLeft);
    g.setFont (font (8.5f, true));
    g.drawText ("MOUVEMENT", 1030, 12, 60, 12, juce::Justification::centredLeft);
    g.drawText (U ("LIBERTÉ"), 1112, 12, 50, 12, juce::Justification::centredLeft);
    g.setColour (text);
    g.drawText (juce::String (movementKnob.getValue(), 1), 1080, 12, 22, 12, juce::Justification::centredRight);
    g.drawText (juce::String (libertyKnob.getValue(), 2), 1156, 12, 26, 12, juce::Justification::centredRight);

    if (view == 0)
    {
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText ("RANDOM tire", 16, 68, 78, 30, juce::Justification::centredLeft);
        g.setFont (font (9.5f, true));
        g.drawText ("PISTES", 62, 116, 120, 18, juce::Justification::centredLeft);
        g.drawText (U ("MOTIF QUI JOUE"), 216, 116, 170, 18, juce::Justification::centredLeft);
        g.drawText ("VARIANTE", 404, 116, 170, 18, juce::Justification::centredLeft);
        g.drawText (U ("NOUVEAU · VERROU · SOLO · MUET · GLISSÉ"), 596, 116, 220, 18, juce::Justification::centredLeft);

        // panneau de la piste choisie
        auto card = juce::Rectangle<float> (832.0f, 116.0f, 432.0f, 136.0f);
        g.setColour (panel);
        g.fillRoundedRectangle (card, 12.0f);
        g.setColour (line2);
        g.drawRoundedRectangle (card, 12.0f, 1.0f);
        if (panelHas)
        {
            g.setColour (panelColour);
            g.fillRoundedRectangle (846.0f, 128.0f, 5.0f, 24.0f, 2.5f);
            g.setColour (text);
            g.setFont (titleFont (18.0f));
            const int tw = juce::jmin (260, juce::GlyphArrangement::getStringWidthInt (titleFont (18.0f), panelTitle) + 4);
            g.drawText (panelTitle, 860, 126, tw, 28, juce::Justification::centredLeft, true);
            if (panelFrag.isNotEmpty())
            {
                g.setFont (font (10.5f));
                const int fw = juce::jmin (1250 - (868 + tw), juce::GlyphArrangement::getStringWidthInt (font (10.5f), panelFrag) + 18);
                auto chip = juce::Rectangle<float> ((float) (868 + tw), 131.0f, (float) fw, 18.0f);
                g.setColour (juce::Colour (0xff6b4a1a));
                g.drawRoundedRectangle (chip, 9.0f, 1.0f);
                g.setColour (accent);
                g.drawText (panelFrag, chip, juce::Justification::centred, true);
            }
            // chaîne de modules
            float x = 846.0f, y = 160.0f;
            g.setFont (font (10.5f));
            for (size_t i = 0; i < panelChain.size(); ++i)
            {
                const auto& [nm, c] = panelChain[i];
                const float w = (float) juce::GlyphArrangement::getStringWidthInt (font (10.5f), nm) + 22.0f;
                if (x + w > 1252.0f) { x = 846.0f; y += 24.0f; }
                if (y > 184.0f) break;
                g.setColour (cell);
                g.fillRoundedRectangle (x, y, w, 20.0f, 5.0f);
                g.setColour (c);
                g.fillEllipse (x + 7.0f, y + 7.0f, 6.0f, 6.0f);
                g.setColour (text);
                g.drawText (nm, (int) x + 16, (int) y, (int) w - 18, 20, juce::Justification::centredLeft);
                x += w + 5.0f;
            }
        }
        else
        {
            g.setColour (dim);
            g.setFont (font (13.0f));
            g.drawText (U ("Aucune piste : + Piste, Noyaux ou RANDOM"), card.reduced (16.0f), juce::Justification::centredLeft);
        }
        auto kc = juce::Rectangle<float> (832.0f, 260.0f, 432.0f, 120.0f);
        g.setColour (panel);
        g.fillRoundedRectangle (kc, 12.0f);
        g.setColour (line2);
        g.drawRoundedRectangle (kc, 12.0f, 1.0f);
        g.setColour (dim);
        g.setFont (font (9.5f, true));
        g.drawText (U ("BOUTONS CLÉS · VARIANTE ") + juce::String::charToString ((juce::juce_wchar) ('A' + juce::jlimit (0, 7, proc.getPlayingSlot (selectedTrack)))),
                    846, 266, 300, 14, juce::Justification::centredLeft);
        for (int i = 0; i < keyKnobs.size() && i < keyNames.size(); ++i)
        {
            auto r = keyKnobs[i]->getBounds();
            g.setColour (soft);
            g.setFont (font (9.5f, true));
            g.drawText (keyNames[i], r.getX() - 6, 282, r.getWidth() + 12, 12, juce::Justification::centred, true);
        }
        g.setColour (dim);
        g.setFont (font (9.5f, true));
        g.drawText (U ("MODULATIONS ET MODULES"), 836, 390, 260, 16, juce::Justification::centredLeft);
    }
}

RandomizerEditor::RandomizerEditor (RandomizerProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    canvas.ed = this;
    addAndMakeVisible (canvas);
    tooltips = std::make_unique<juce::TooltipWindow> (nullptr, 500);

    auto add = [this] (juce::Component& c) { canvas.addAndMakeVisible (c); };

    // ---------------------------------------------------------------- barre du haut
    styleBox.onChange = [this] { proc.setStyleIndex (styleBox.getSelectedId() - 1); updateStyleInfo(); };
    add (styleBox);
    randomBtn.setButtonText ("RANDOM");
    randomBtn.setColour (juce::TextButton::buttonColourId, accent);
    randomBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff1a1206));
    randomBtn.onClick = [this] { proc.doRandom(); };
    randomBtn.setTooltip (U ("Construit un nouveau rack dans le style choisi (les pistes verrouillées restent)"));
    variationBtn.setButtonText ("VARIATION");
    variationBtn.onClick = [this]
    {
        static const float amounts[3] = { 0.25f, 0.5f, 0.85f };
        proc.doVariation (amounts[(size_t) juce::jlimit (0, 2, amountBar.getSelected())]);
    };
    variationBtn.setTooltip (U ("Garde les modules, change le rythme et une partie des réglages de la variante qui joue"));
    amountBar.setSelected (1);
    amountBar.setTooltip (U ("Force de VARIATION"));
    knobsBtn.onClick = [this] { proc.doRandomKnobs(); };
    knobsBtn.setTooltip (U ("Random knobs : change tous les réglages, garde les câbles et les motifs"));
    undoBtn.onClick = [this] { proc.undo(); };
    undoBtn.setTooltip (U ("Annuler : revient à l'état d'avant le dernier changement"));
    viewTabs.onChange = [this] (int v) { setView (v); };
    viewTabs.setTooltip (U ("Pistes : tes pistes et leurs modules · Rack : le patch d'une piste, à câbler à la main · Mixeur : la table de mixage · Arrange : le morceau en blocs de variantes · Notes : écrire les notes d'une piste"));
    movementKnob.setColour (juce::Slider::trackColourId, violet);
    movementKnob.setTooltip (U ("MOUVEMENT : profondeur de toutes les modulations (0 = tout figé, 1 = comme tiré, 2 = double). Automatisable dans Ableton."));
    movementAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "movement", movementKnob);
    movementKnob.onValueChange = [this] { canvas.repaint (1026, 8, 160, 18); };
    libertyKnob.setColour (juce::Slider::trackColourId, juce::Colour (0xff4cc27a));
    libertyKnob.setTooltip (U ("LIBERTÉ : à 0 les motifs se répètent à l'identique. Plus haut, ils vivent (un coup en moins, une note fantôme, un roulement, un saut d'octave...) "
                               "et certaines phrases de 8 mesures finissent par une surprise (roulement, trou, écho jeté dans le delay). Automatisable dans Ableton."));
    libertyAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "liberty", libertyKnob);
    libertyKnob.onValueChange = [this] { canvas.repaint (1026, 8, 160, 18); };
    previewBtn.round = true;
    previewBtn.setClickingTogglesState (true);
    previewBtn.setToggleState (proc.preview.load(), juce::dontSendNotification);
    previewBtn.onClick = [this] { proc.preview.store (previewBtn.getToggleState()); };
    previewBtn.setTooltip (U ("Écoute : fait tourner le rack même quand Ableton est à l'arrêt"));
    helpBtn.setButtonText ("?");
    helpBtn.onClick = [this] { help.setVisible (true); help.toFront (false); };
    helpBtn.setTooltip (U ("Mode d'emploi"));
    for (juce::Component* c : { (juce::Component*) &randomBtn, (juce::Component*) &variationBtn, (juce::Component*) &amountBar, (juce::Component*) &knobsBtn,
                                (juce::Component*) &undoBtn, (juce::Component*) &viewTabs, (juce::Component*) &movementKnob, (juce::Component*) &libertyKnob,
                                (juce::Component*) &previewBtn, (juce::Component*) &helpBtn })
        add (*c);

    // ---------------------------------------------------------------- barre des pistes
    modeBar.onChange = [this] (int i) { proc.keepTracks = i == 0; };
    modeBar.setTooltip (U ("Mes pistes : RANDOM refait tes pistes dans le même ordre. Le style choisit : RANDOM décide combien de pistes et lesquelles."));
    addTrackBtn.setButtonText (U ("+ Piste"));
    addTrackBtn.setTooltip (U ("Ajoute une piste du rôle que tu choisis (16 au maximum), faite pour aller avec le reste"));
    addTrackBtn.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (U ("Ajouter une piste :"));
        const bool full = (int) proc.getModel().parts.size() >= kMaxTracks;
        for (int r = 0; r < kNumRoles; ++r) menu.addItem (r + 1, U (kRoleNames[(size_t) r]), ! full);
        if (full) menu.addItem (100, U ("(16 pistes : c'est le maximum)"), false);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addTrackBtn), [this] (int r)
        {
            if (r < 1 || r > kNumRoles) return;
            proc.doAddTrack (kRoles[(size_t) r - 1]);
            selectTrack ((int) proc.getModel().parts.size() - 1);
        });
    };
    badBtn.setButtonText (U ("Mauvais tirage"));
    badBtn.setTooltip (U ("Ce tirage sonne faux ? Clique : RANDOMIZER X note ce mélange (style, variante, surprises) et le fera sortir moins souvent, "
                          "sans jamais l'interdire. Tes signalements sont gardés dans Documents / ANKS Labs / RANDOMIZER X / MauvaisTirages.json"));
    badBtn.onClick = [this] { status.setText (proc.reportBadDraw(), juce::dontSendNotification); };
    noyauBtn.setButtonText (U ("Noyaux"));
    noyauBtn.setTooltip (U ("Charger une liste de pistes toute faite (ou la tienne), enregistrer tes pistes, ou tout vider"));
    noyauBtn.onClick = [this]
    {
        auto list = proc.getNoyaux();
        juce::PopupMenu menu;
        menu.addSectionHeader (U ("Charger un noyau (tiré dans le style choisi) :"));
        for (size_t i = 0; i < list.size(); ++i)
        {
            juce::String roles;
            for (auto& r : list[i].roles) roles << (roles.isEmpty() ? "" : ", ") << U (kRoleNames[(size_t) juce::jmax (0, roleIndex (r))]);
            menu.addItem ((int) i + 1, list[i].name + "  (" + roles + ")");
        }
        menu.addSeparator();
        menu.addItem (1000, U ("Enregistrer mes pistes comme noyau..."), ! proc.getModel().parts.empty());
        menu.addItem (1001, U ("Tout vider (le style choisira au prochain RANDOM)"), ! proc.getModel().parts.empty());
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&noyauBtn), [this, list] (int r)
        {
            if (r >= 1 && r <= (int) list.size()) { proc.keepTracks = true; refreshModeButtons(); proc.loadNoyau (list[(size_t) r - 1]); selectTrack (0); }
            else if (r == 1001) { proc.doClearTracks(); proc.keepTracks = false; refreshModeButtons(); }
            else if (r == 1000)
            {
                auto* w = new juce::AlertWindow (U ("Enregistrer le noyau"), U ("Nom du noyau (ex. Indus 7 pistes) :"), juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", "", U ("Nom"));
                w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton (U ("Annuler"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int res)
                {
                    if (res == 1)
                    {
                        const bool ok = proc.saveNoyau (w->getTextEditorContents ("name"));
                        status.setText (ok ? U ("Noyau enregistré dans Documents / ANKS Labs / RANDOMIZER X / Noyaux") : U ("Noyau non enregistré (nom vide ?)"), juce::dontSendNotification);
                    }
                }), true);
            }
        });
    };
    evolveBtn.setButtonText (U ("Évolution"));
    evolveBtn.setClickingTogglesState (true);
    evolveBtn.setTooltip (U ("Évolution : chaque piste change toute seule de variante par phrases de 4 ou 8 mesures. Coupe-la pour piloter les variantes toi-même."));
    evolveAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "evolve", evolveBtn);
    multiBtn.setButtonText ("Multi-sorties");
    multiBtn.setClickingTogglesState (true);
    multiBtn.setToggleState (proc.multiOut.load(), juce::dontSendNotification);
    multiBtn.onClick = [this] { proc.multiOut.store (multiBtn.getToggleState()); };
    multiBtn.setTooltip (U ("Chaque piste sort UNIQUEMENT par sa propre sortie (Piste 1 à 16) : une piste Ableton par piste RANDOMIZER X. Les bus A et B restent sur la sortie principale."));
    barsBox.addItemList ({ "4 mesures", "8 mesures", "16 mesures" }, 1);
    barsBox.setSelectedItemIndex (0, juce::dontSendNotification);
    barsBox.setTooltip (U ("Longueur des boucles exportées"));
    exportBtn.setButtonText ("Exporter");
    exportBtn.onClick = [this]
    {
        static const int bars[3] = { 4, 8, 16 };
        juce::String msg;
        juce::MouseCursor::showWaitCursor();
        auto folder = proc.exportLoops (bars[(size_t) juce::jlimit (0, 2, barsBox.getSelectedItemIndex())], msg);
        juce::MouseCursor::hideWaitCursor();
        status.setText (msg + " dans " + folder.getFullPathName(), juce::dontSendNotification);
        folder.revealToUser();
    };
    exportBtn.setTooltip (U ("Exporte une boucle WAV + MIDI par piste, les bus A et B, et le mix"));
    moreBtn.setTooltip (U ("Dossier RANDOMIZER X, styles perso"));
    moreBtn.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.addItem (1, U ("Ouvrir le dossier RANDOMIZER X (exports, styles, noyaux)"));
        menu.addItem (2, U ("Recharger mes styles et fragments perso"));
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreBtn), [this] (int r)
        {
            if (r == 1) { auto f = proc.getUserFolder(); f.createDirectory(); f.revealToUser(); }
            else if (r == 2)
            {
                proc.reloadStyles();
                rebuild();
                auto err = proc.getStyleErrors();
                status.setText (err.isEmpty() ? juce::String (proc.getStyles().size()) + U (" styles chargés") : U ("Erreur de style : ") + err, juce::dontSendNotification);
            }
        });
    };
    styleInfo.setFont (font (11.0f));
    styleInfo.setColour (juce::Label::textColourId, dim);
    styleInfo.setMinimumHorizontalScale (0.85f);
    // tempo du rack (1.3.0) : en gros ; double-clic pour le changer (application seule) ; orange quand Ableton n'est pas dans la plage du style
    tempoLabel.setFont (titleFont (12.0f));
    tempoLabel.setJustificationType (juce::Justification::centred);
    tempoLabel.setColour (juce::Label::textColourId, text);
    tempoLabel.setColour (juce::Label::backgroundColourId, panel);
    tempoLabel.setColour (juce::Label::outlineColourId, line);
    tempoLabel.setEditable (true, true, false);
    tempoLabel.onTextChange = [this]
    {
        const double v = tempoLabel.getText().replaceCharacter (',', '.').retainCharacters ("0123456789.").getDoubleValue();
        if (v >= 40.0 && v <= 250.0) proc.doSetTempo (v);
        updateStyleInfo();
    };
    add (tempoLabel);
    playbackModeBtn.setButtonText (U ("Boucle"));
    playbackModeBtn.setClickingTogglesState (true);
    playbackModeBtn.setTooltip (U ("Change le mode de lecture. En Boucle, la grille et sa courbe de MOUVEMENT sont mises en pause."));
    playbackModeBtn.onClick = [this]
    {
        proc.setSongOn (playbackModeBtn.getToggleState());
        updateStyleInfo();
    };
    add (playbackModeBtn);
    status.setFont (font (11.0f));
    status.setColour (juce::Label::textColourId, dim);
    status.setText (U ("Clique sur ? pour le mode d'emploi. Survole un bouton pour voir ce qu'il fait."), juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &modeBar, (juce::Component*) &addTrackBtn, (juce::Component*) &noyauBtn, (juce::Component*) &badBtn, (juce::Component*) &styleInfo,
                                (juce::Component*) &evolveBtn, (juce::Component*) &multiBtn, (juce::Component*) &barsBox, (juce::Component*) &exportBtn,
                                (juce::Component*) &moreBtn, (juce::Component*) &status })
        add (*c);
    refreshModeButtons();

    // ---------------------------------------------------------------- barre du mixeur
    autoLevelBtn.setButtonText (U ("Mise à niveau auto"));
    autoLevelBtn.setClickingTogglesState (true);
    autoLevelBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff1e2a22));
    autoLevelBtn.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffbfe8cc));
    autoLevelBtn.onClick = [this] { proc.setAutoLevel (autoLevelBtn.getToggleState()); };
    autoLevelBtn.setTooltip (U ("À chaque tirage et à chaque changement de son, la piste est mesurée et calée sur le niveau de son rôle. Tes faders ne bougent pas."));
    mixInfo.setFont (font (11.0f));
    mixInfo.setColour (juce::Label::textColourId, dim);
    add (autoLevelBtn);
    add (mixInfo);

    // ---------------------------------------------------------------- vue Pistes
    for (int t = 0; t < kMaxTracks; ++t)
    {
        rows.push_back (std::make_unique<TrackRow> (proc, t, [this] (int tr) { selectTrack (tr); }));
        rows.back()->onEditNotes = [this] (int tr) { selectTrack (tr); setView (4); };
        add (*rows.back());
    }
    soundBtn.setButtonText (U ("Changer le son"));
    soundBtn.setTooltip (U ("Garde le rythme et les notes, change ce qui joue"));
    soundBtn.onClick = [this] { showSoundMenu (selectedTrack, &soundBtn); };
    notesBtn.setButtonText (U ("Nouvelles notes"));
    notesBtn.setTooltip (U ("Garde le son, tire un nouveau motif (dans les 8 variantes)"));
    notesBtn.onClick = [this] { proc.doRerollNotes (selectedTrack); };
    fxBtn.setButtonText (U ("+ Effet"));
    fxBtn.setTooltip (U ("Ajoute un effet à la fin de la piste, juste avant sa sortie"));
    fxBtn.onClick = [this] { showFxMenu (selectedTrack, &fxBtn); };
    remakeBtn.setButtonText (U ("Refaire B-H"));
    remakeBtn.setTooltip (U ("Refait les variantes B à H de cette piste à partir de A"));
    remakeBtn.onClick = [this] { proc.doRemakeSlots (selectedTrack); };
    cablesBtn.setButtonText (U ("Câbles"));
    cablesBtn.setClickingTogglesState (true);
    cablesBtn.onClick = [this] { showCables = cablesBtn.getToggleState(); rebuildDetail(); };
    cablesBtn.setTooltip (U ("Affiche les câbles qui arrivent sur chaque module"));
    for (auto* b : { &soundBtn, &notesBtn, &fxBtn, &remakeBtn, &cablesBtn }) add (*b);
    detailView.setViewedComponent (&detailContent, false);
    detailView.setScrollBarsShown (true, false);
    detailView.setScrollBarThickness (8);
    add (detailView);

    // ---------------------------------------------------------------- vue Mixeur
    for (int t = 0; t < kMaxTracks; ++t)
    {
        strips.push_back (std::make_unique<MixerStrip> (proc, t));
        canvas.addChildComponent (*strips.back());
    }
    for (int b = 0; b < 2; ++b) { busStrips[b] = std::make_unique<BusStrip> (proc, b); canvas.addChildComponent (*busStrips[b]); }
    master = std::make_unique<MasterStrip> (proc);
    canvas.addChildComponent (*master);

    // ---------------------------------------------------------------- vue Rack
    rack = std::make_unique<RackView> (proc);
    rack->onSelectTrack = [this] (int t) { selectTrack (t); };
    rack->onStatus = [this] (const juce::String& s) { status.setText (s, juce::dontSendNotification); };
    canvas.addChildComponent (*rack);

    // ---------------------------------------------------------------- vue Arrange
    arrange = std::make_unique<ArrangeView> (proc);
    arrange->onStatus = [this] (const juce::String& s) { status.setText (s, juce::dontSendNotification); };
    canvas.addChildComponent (*arrange);
    notes = std::make_unique<NotesView> (proc);
    notes->onStatus = [this] (const juce::String& s) { status.setText (s, juce::dontSendNotification); };
    notes->onTrackChange = [this] (int t) { selectTrack (t); };
    canvas.addChildComponent (*notes);

    canvas.addChildComponent (help);
    selectedTrack = 0;
    layoutCanvas();

    // taille de départ : la plus grande qui tient sur l'écran
    double scale = 1.0;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        auto area = d->userArea;
        scale = juce::jmin (1.0, area.getWidth() * 0.94 / designW, area.getHeight() * 0.86 / designH);
    }
    scale = juce::jmax (0.5, scale);
    setResizable (true, true);
    setResizeLimits (designW / 2, designH / 2, designW * 2, designH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) designW / designH);
    setSize ((int) (designW * scale), (int) (designH * scale));

    rebuild();
    setView (0);
    startTimerHz (15);
}

RandomizerEditor::~RandomizerEditor()
{
    stopTimer();
    evolveAttach.reset();
    movementAttach.reset();
    libertyAttach.reset();
    strips.clear();
    master.reset();
    rack.reset();
    arrange.reset();
    keyKnobs.clear();
    setLookAndFeel (nullptr);
}

void RandomizerEditor::showSoundMenu (int t, juce::Component* target)
{
    if (t < 0 || t >= (int) proc.getModel().parts.size()) return;
    auto opts = proc.soundOptions (proc.getModel().parts[(size_t) t].role);
    juce::PopupMenu menu;
    menu.addSectionHeader (U ("Jouer cette piste avec :"));
    for (size_t i = 0; i < opts.size(); ++i) menu.addItem ((int) i + 1, U (opts[i].label.c_str()));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, t] (int r) { if (r > 0) proc.doChangeSound (t, r - 1); });
}

void RandomizerEditor::showFxMenu (int t, juce::Component* target)
{
    auto opts = proc.effectOptions (t);
    juce::PopupMenu menu;
    menu.addSectionHeader (U ("Ajouter à la fin de la piste :"));
    std::vector<std::pair<juce::String, juce::PopupMenu>> groups;
    for (size_t i = 0; i < opts.size(); ++i)
    {
        const juce::String full = U (opts[i].second.c_str());
        if (! full.contains ("|")) { menu.addItem ((int) i + 1, full); continue; }
        const juce::String g = full.upToFirstOccurrenceOf ("|", false, false), n = full.fromFirstOccurrenceOf ("|", false, false);
        auto it = std::find_if (groups.begin(), groups.end(), [&] (auto& e) { return e.first == g; });
        if (it == groups.end()) { groups.push_back ({ g, {} }); it = groups.end() - 1; }
        it->second.addItem ((int) i + 1, n);
    }
    for (auto& g : groups) menu.addSubMenu (g.first, g.second);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, t, opts] (int r) { if (r > 0) proc.doInsertEffect (t, opts[(size_t) r - 1].first); });
}

void RandomizerEditor::refreshModeButtons() { modeBar.setSelected (proc.keepTracks ? 0 : 1); }

void RandomizerEditor::setView (int v)
{
    view = v;
    viewTabs.setSelected (v);
    const bool pistes = v == 0, mixer = v == 2, rackView = v == 1, arrangeView = v == 3, notesView = v == 4;
    for (auto& r : rows) { r->refresh(); if (! pistes) r->setVisible (false); }
    for (juce::Component* c : { (juce::Component*) &modeBar, (juce::Component*) &addTrackBtn, (juce::Component*) &noyauBtn, (juce::Component*) &badBtn, (juce::Component*) &styleInfo,
                                (juce::Component*) &soundBtn, (juce::Component*) &notesBtn, (juce::Component*) &fxBtn,
                                (juce::Component*) &remakeBtn, (juce::Component*) &cablesBtn, (juce::Component*) &detailView })
        c->setVisible (pistes);
    for (auto* k : keyKnobs) k->setVisible (pistes);
    autoLevelBtn.setVisible (mixer);
    mixInfo.setVisible (mixer);
    for (auto& s : strips) { s->refresh(); if (! mixer) s->setVisible (false); }
    for (auto& b : busStrips) { b->setVisible (mixer); b->refresh(); }
    master->setVisible (mixer);
    master->refresh();
    for (juce::Component* c : { (juce::Component*) &evolveBtn, (juce::Component*) &multiBtn, (juce::Component*) &barsBox, (juce::Component*) &exportBtn, (juce::Component*) &moreBtn })
        c->setVisible (! rackView && ! arrangeView && ! notesView);
    rack->setVisible (rackView);
    notes->setVisible (notesView);
    if (notesView) { notes->setTrack (selectedTrack); notes->refresh(); }
    if (rackView) rack->setTrack (selectedTrack);
    arrange->setVisible (arrangeView);
    if (arrangeView) arrange->refresh();
    canvas.repaint();
}

void RandomizerEditor::rebuild()
{
    styleBox.clear (juce::dontSendNotification);
    std::string fam;
    auto& st = proc.getStyles();
    for (size_t i = 0; i < st.size(); ++i)
    {
        if (st[i].family() != fam) { fam = st[i].family(); styleBox.addSectionHeading (U (fam.c_str())); }
        styleBox.addItem (U (st[i].name().c_str()) + (st[i].file.empty() ? "" : "  (perso)"), (int) i + 1);
    }
    styleBox.setSelectedId (proc.getStyleIndex() + 1, juce::dontSendNotification);
    updateStyleInfo();
    for (auto& r : rows) r->refresh();
    if (view != 0) for (auto& r : rows) r->setVisible (false);
    for (auto& s : strips) { s->refresh(); if (view != 2) s->setVisible (false); }
    for (auto& b : busStrips) b->refresh();
    master->refresh();
    autoLevelBtn.setToggleState (proc.getModel().autoLevel, juce::dontSendNotification);
    rebuildDetail();
    undoBtn.setEnabled (proc.canUndo());
    lastVersion = proc.getModelVersion();
}

void RandomizerEditor::updateStyleInfo()
{
    auto& st = proc.getStyles();
    auto& m = proc.getModel();
    static const char* keyNames12[12] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
    static const char* scales[8] = { "mineur", "phrygien", "dorien", "majeur", "mineur harm.", "penta mineur", "lydien", "in-sen" };
    juce::String s;
    s << U (keyNames12[(size_t) ((m.root % 12 + 12) % 12)]) << " " << scales[(size_t) juce::jlimit (0, 7, m.scale)] << U (" · ")
      << juce::String ((int) m.parts.size()) << " pistes";
    if (! m.beat.empty() && m.beat != "-")
        if (auto* b = findBeat (m.beat)) s << U (" · beat ") << b->name;
    int surprises = 0;
    juce::String surpriseList;
    for (auto& pt : m.parts)
        if (! pt.surprise.empty())
        {
            ++surprises;
            const auto at = pt.desc.rfind ("[");
            surpriseList << "\n  " << U (pt.role.c_str()) << " : " << (at != std::string::npos ? U (pt.desc.substr (at).c_str()) : U (pt.surprise.c_str()));
        }
    if (! m.variante.empty()) s << U (" · ") << U (m.variante.c_str());
    if (surprises > 0) s << U (" · ") << juce::String (surprises) << (surprises > 1 ? U (" surprises") : U (" surprise"));
    styleInfo.setText (s, juce::dontSendNotification);
    // tempo : celui du rack ; dans Ableton, orange quand le projet n'est pas dans la plage du style
    const auto [lo, hi] = proc.styleTempoRange();
    const double host = proc.getHostTempo();
    const bool inAbleton = proc.hostGivesTempo();
    const bool followingHost = inAbleton && proc.isHostPlaying();
    const bool off = followingHost && (host < lo - 1.0 || host > hi + 1.0);
    const auto tempoText = juce::String (m.tempo, m.tempo == std::round (m.tempo) ? 0 : 1);
    playbackModeBtn.setToggleState (m.song.on, juce::dontSendNotification);
    playbackModeBtn.setButtonText (m.song.on ? U ("Arrangement") : U ("Boucle"));
    if (! tempoLabel.isBeingEdited()) tempoLabel.setText (tempoText + " BPM", juce::dontSendNotification);
    tempoLabel.setColour (juce::Label::textColourId, off ? juce::Colours::black : text);
    tempoLabel.setColour (juce::Label::backgroundColourId, off ? accent : panel);
    tempoLabel.setTooltip (followingHost
        ? (off ? U ("Ce style se joue entre ") + juce::String ((int) lo) + U (" et ") + juce::String ((int) hi) + U (" BPM, mais Ableton est à ") + juce::String ((int) std::lround (host))
                 + U (" BPM : mets le tempo d'Ableton à ") + juce::String ((int) std::lround (m.tempo)) + U (" BPM (un plugin ne peut pas le changer lui-même).")
               : U ("Tempo conseillé pour ce rack. Ableton commande le tempo (") + juce::String ((int) std::lround (host)) + U (" BPM en ce moment)."))
        : U ("Tempo du rack (style : ") + juce::String ((int) lo) + "-" + juce::String ((int) hi) + U (" BPM). Clique pour saisir le tempo de lecture locale."));
    if (off && ! tempoOff)
        status.setText (U ("Mets le tempo d'Ableton à ") + juce::String ((int) std::lround (m.tempo)) + U (" BPM : ce style se joue entre ") + juce::String ((int) lo)
                        + U (" et ") + juce::String ((int) hi) + U (" BPM (Ableton est à ") + juce::String ((int) std::lround (host)) + ")", juce::dontSendNotification);
    tempoOff = off;
    if (! st.empty())
    {
        const auto& R = st[(size_t) proc.getStyleIndex()];
        styleBox.setTooltip (U (R.name().c_str()) + " : " + U (R.description().c_str()) + U ("\nChoisis un style, puis appuie sur RANDOM."));
        styleInfo.setTooltip (U ("Rack : ") + U (m.styleName.c_str())
                              + U ("\nVariante : ") + (m.variante.empty() ? U ("recette de base") : U (m.variante.c_str()))
                              + U ("\nOuverture : ") + juce::String ((int) std::lround (m.ouverture * 100.0f)) + " %"
                              + U ("\nSurprises : ") + (surprises > 0 ? surpriseList : U ("aucune"))
                              + U ("\nStyle choisi : ") + U (R.description().c_str()));
    }
    const auto& b = m.buses;
    mixInfo.setText (U ("Bus A : ") + (b[0].type == "REVERB2" ? U ("réverbe Surge") : U ("réverbe")) + U ("   ·   Bus B : delay calé sur le tempo   ·   la colle et le plafond du master sont à droite"),
                     juce::dontSendNotification);
}

void RandomizerEditor::selectTrack (int t)
{
    if (view == 1 && rack && t != rack->getTrack()) rack->setTrack (t);
    if (view == 4 && notes) notes->setTrack (t);
    if (t == selectedTrack && ! cards.empty()) return;
    selectedTrack = t;
    rebuildDetail();
}

void RandomizerEditor::rebuildDetail()
{
    auto& m = proc.getModel();
    if (selectedTrack >= (int) m.parts.size()) selectedTrack = juce::jmax (0, (int) m.parts.size() - 1);
    for (int r = 0; r < (int) rows.size(); ++r) rows[(size_t) r]->setSelected (r == selectedTrack);
    cards.clear();
    modPanel.reset();
    keyKnobs.clear();
    keyTargets.clear();
    keyNames.clear();
    detailContent.removeAllChildren();
    panelHas = selectedTrack < (int) m.parts.size();
    panelChain.clear();
    for (auto* b : { &remakeBtn, &soundBtn, &fxBtn, &notesBtn }) b->setEnabled (panelHas);
    if (panelHas)
    {
        const auto& pt = m.parts[(size_t) selectedTrack];
        const int role = juce::jmax (0, roleIndex (pt.role));
        panelColour = roleColour (role);
        panelTitle = U ("Piste ") + juce::String (selectedTrack + 1) + U (" · ") + U (kRoleNames[(size_t) role]);
        const juce::String d = U (pt.desc.c_str());
        panelFrag = d.contains ("[") ? d.fromFirstOccurrenceOf ("[", false, false).upToFirstOccurrenceOf ("]", false, false) : juce::String();
        for (int mi : pt.modules)
        {
            auto* md = findModule (m.modules[(size_t) mi].type);
            if (! md || md->category == "Modulation") continue;
            panelChain.push_back ({ md->type == "OUT" ? U ("SORTIE") : juce::String (md->type), familyColour (md->category) });
        }
        notesBtn.setEnabled (pt.noteModule >= 0);
        notesBtn.setButtonText (pt.straightKick ? U ("Quatre temps") : U ("Nouvelles notes"));
        notesBtn.setTooltip (pt.straightKick ? U ("Rétablit les quatre temps du kick et garde le son")
                                            : U ("Garde le son, tire un nouveau motif (dans les 8 variantes)"));

        // boutons clés
        keyTargets = pickKeyParams (m, selectedTrack);
        for (size_t i = 0; i < keyTargets.size(); ++i)
        {
            const auto [mi, k] = keyTargets[i];
            auto* md = findModule (m.modules[(size_t) mi].type);
            const auto& pd = md->params[(size_t) k];
            auto* s = keyKnobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow));
            s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 16);
            s->setRange (pd.min, pd.max, pd.steps > 0 ? 1.0 : 0.0);
            const juce::String unit = pd.unit;
            if ((unit == "Hz" || unit == "s") && pd.min > 0) s->setSkewFactorFromMidPoint (std::sqrt (pd.min * pd.max));
            s->textFromValueFunction = [unit] (double v)
            {
                if (std::abs (v) >= 100) return juce::String (juce::roundToInt (v)) + (unit.isNotEmpty() ? " " + unit : juce::String());
                if (std::abs (v) >= 10) return juce::String (v, 1) + (unit.isNotEmpty() ? " " + unit : juce::String());
                return juce::String (v, 2) + (unit.isNotEmpty() ? " " + unit : juce::String());
            };
            s->setColour (juce::Slider::trackColourId, panelColour);
            s->setValue (proc.getKnob (mi, k), juce::dontSendNotification);
            const int mm = mi, kk = k;
            s->onValueChange = [this, s, mm, kk] { proc.setKnob (mm, kk, (float) s->getValue()); };
            s->setTooltip (U (m.modules[(size_t) mi].label.empty() ? m.modules[(size_t) mi].type.c_str() : m.modules[(size_t) mi].label.c_str()) + U (" · ")
                           + U (pd.label ? pd.label : pd.name) + U ("\nLe repère violet suit la valeur modulée"));
            keyNames.add (U (pd.label ? pd.label : pd.name).toUpperCase());
            s->setBounds (848 + (int) i * 104, 296, 92, 78);
            s->setVisible (view == 0);
            canvas.addChildComponent (s);
        }

        // modulations + modules
        const int w = detailView.getWidth() - 12;
        int y = 0;
        modPanel = std::make_unique<ModPanel> (proc, selectedTrack, panelColour);
        const int h = modPanel->preferredHeight();
        modPanel->setBounds (0, 0, juce::jmax (100, w), h);
        detailContent.addAndMakeVisible (*modPanel);
        y += h;
        for (int mi : pt.modules)
        {
            auto card = std::make_unique<ModuleCard> (proc, mi, showCables, panelColour);
            const int ch = card->preferredHeight();
            card->setBounds (0, y, juce::jmax (100, w), ch);
            y += ch;
            detailContent.addAndMakeVisible (*card);
            cards.push_back (std::move (card));
        }
        detailContent.setSize (juce::jmax (w, 10), y + 10);
    }
    else detailContent.setSize (10, 10);
    lastSlots.clear();
    canvas.repaint();
}

void RandomizerEditor::timerCallback()
{
    if (proc.getModelVersion() != lastVersion)
    {
        lastVersion = proc.getModelVersion();
        updateStyleInfo();
        for (auto& r : rows) { r->refresh(); if (view != 0) r->setVisible (false); }
        for (auto& s : strips) { s->refresh(); if (view != 2) s->setVisible (false); }
        for (auto& b : busStrips) b->refresh();
        master->refresh();
        autoLevelBtn.setToggleState (proc.getModel().autoLevel, juce::dontSendNotification);
        rebuildDetail();
        if (view == 1) rack->setTrack (selectedTrack);
        if (view == 4) notes->refresh();
        undoBtn.setEnabled (proc.canUndo());
    }
    if (view == 0) for (auto& r : rows) r->tick();
    if (view == 4) notes->tick();
    if (view == 1) rack->tick();
    if (view == 3) arrange->tick();
    if (proc.getSongVersion() != lastSongVersion)
    {
        lastSongVersion = proc.getSongVersion();
        undoBtn.setEnabled (proc.canUndo());
        if (proc.getSong().on != lastSongOn) { lastSongOn = proc.getSong().on; updateStyleInfo(); canvas.repaint (980, 8, 80, 44); }
    }
    if (view == 2)
    {
        for (auto& s : strips) s->tick();
        for (auto& b : busStrips) b->tick();
        master->tick();
    }
    // la variante a changé : les boutons de la piste affichée suivent
    std::vector<int> slots { proc.getPlayingSlot (selectedTrack) };
    if (slots != lastSlots)
    {
        lastSlots = slots;
        for (auto& c : cards) c->syncValues();
        if (modPanel) modPanel->syncValues();
        const auto& m = proc.getModel();
        if (selectedTrack < (int) m.parts.size())
        {
            for (int i = 0; i < keyKnobs.size() && i < (int) keyTargets.size(); ++i)
            {
                const auto [mi, k] = keyTargets[(size_t) i];
                if (! keyKnobs[i]->isMouseButtonDown()) keyKnobs[i]->setValue (proc.getKnob (mi, k), juce::dontSendNotification);
                keyKnobs[i]->repaint();
            }
        }
        canvas.repaint (832, 260, 432, 24);
    }
    if (view == 0)
    {
        for (auto& card : cards) card->updateModulation();
        for (int i = 0; i < keyKnobs.size() && i < (int) keyTargets.size(); ++i)
        {
            const auto [module, param] = keyTargets[(size_t) i];
            updateModulationIndicator (proc, *keyKnobs[i], module, param);
        }
    }
    if (++tickCount % 15 == 0) updateStyleInfo();
}

void RandomizerEditor::paint (juce::Graphics& g) { g.fillAll (bg); }

void RandomizerEditor::paintCanvasOver (juce::Graphics& g)
{
    // l'arrange joue le morceau : un point orange sur son onglet
    if (! proc.getSong().on) return;
    const auto r = viewTabs.getBounds();
    g.setColour (accent);
    g.fillEllipse ((float) r.getRight() - 12.0f, (float) r.getY() + 6.0f, 6.0f, 6.0f);
}

void RandomizerEditor::layoutCanvas()
{
    canvas.setBounds (0, 0, designW, designH);
    // barre du haut
    styleBox.setBounds (142, 6, 168, 28);
    tempoLabel.setBounds (142, 36, 76, 19);
    playbackModeBtn.setBounds (224, 36, 86, 19);
    randomBtn.setBounds (318, 10, 112, 40);
    variationBtn.setBounds (438, 12, 96, 36);
    amountBar.setBounds (542, 12, 124, 36);
    knobsBtn.setBounds (672, 12, 36, 36);
    undoBtn.setBounds (712, 12, 36, 36);
    viewTabs.setBounds (754, 12, 266, 36);
    movementKnob.setBounds (1026, 28, 78, 18);
    libertyKnob.setBounds (1108, 28, 76, 18);
    previewBtn.setBounds (1188, 10, 40, 40);
    helpBtn.setBounds (1236, 15, 30, 30);
    // barre des pistes / du mixeur
    modeBar.setBounds (96, 68, 214, 30);
    addTrackBtn.setBounds (318, 68, 80, 30);
    noyauBtn.setBounds (404, 68, 80, 30);
    badBtn.setBounds (490, 68, 106, 30);
    styleInfo.setBounds (602, 68, 218, 30);
    autoLevelBtn.setBounds (16, 68, 170, 30);
    mixInfo.setBounds (194, 68, 626, 30);
    evolveBtn.setBounds (828, 68, 92, 30);
    multiBtn.setBounds (926, 68, 104, 30);
    barsBox.setBounds (1036, 68, 100, 30);
    exportBtn.setBounds (1142, 68, 84, 30);
    moreBtn.setBounds (1232, 68, 34, 30);
    // vue Pistes
    for (int r = 0; r < (int) rows.size(); ++r) rows[(size_t) r]->setBounds (16, 136 + r * 37, 800, 35);
    soundBtn.setBounds (846, 214, 100, 28);
    notesBtn.setBounds (950, 214, 104, 28);
    fxBtn.setBounds (1058, 214, 90, 28);
    remakeBtn.setBounds (1152, 214, 100, 28);
    cablesBtn.setBounds (1180, 388, 84, 22);
    detailView.setBounds (832, 414, 432, designH - 26 - 6 - 414);
    // vue Mixeur
    for (int t = 0; t < (int) strips.size(); ++t) strips[(size_t) t]->setBounds (16 + t * 62, 116, 58, designH - 26 - 8 - 116);
    for (int b = 0; b < 2; ++b) busStrips[b]->setBounds (1016 + b * 62, 116, 58, designH - 26 - 8 - 116);
    master->setBounds (1144, 116, 120, designH - 26 - 8 - 116);
    rack->setBounds (0, 61, designW, designH - 26 - 61);
    arrange->setBounds (0, 61, designW, designH - 26 - 61);
    notes->setBounds (0, 61, designW, designH - 26 - 61);
    status.setBounds (16, designH - 26, designW - 32, 26);
    help.setBounds (0, 0, designW, designH);
}

void RandomizerEditor::resized()
{
    const float s = juce::jmin ((float) getWidth() / designW, (float) getHeight() / designH);
    const float ox = ((float) getWidth() - designW * s) * 0.5f, oy = ((float) getHeight() - designH * s) * 0.5f;
    canvas.setTransform (juce::AffineTransform::scale (s).translated (ox, oy));
}
