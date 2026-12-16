// RANDOMIZER X - ANKS Labs
// Interface : Lignes de piste et aide
#include "EditorCommon.h"

// ====================================================================== ligne de piste
TrackRow::TrackRow (RandomizerProcessor& p, int t, std::function<void (int)> sel) : proc (p), track (t), onSelect (std::move (sel))
{
    for (auto* b : { &lock, &solo, &mute, &glide }) b->setClickingTogglesState (true);
    solo.onColour = juce::Colour (0xffe8d84a);
    mute.onColour = juce::Colour (0xffff7a6b);
    roll.onClick = [this] { proc.doRollTrack (track); onSelect (track); };
    solo.onClick = [this] { proc.setTrackSolo (track, solo.getToggleState()); };
    lock.onClick = [this] { proc.setTrackLocked (track, lock.getToggleState()); };
    mute.onClick = [this] { proc.setTrackMuted (track, mute.getToggleState()); };
    glide.onClick = [this] { proc.setTrackGlide (track, glide.getToggleState()); };
    roll.setTooltip (U ("Nouveau : refait cette piste (même rôle, même place) dans le style choisi"));
    lock.setTooltip (U ("Verrou : RANDOM, VARIATION et Random knobs ne touchent plus à cette piste"));
    solo.setTooltip (U ("Solo : n'écouter que cette piste (plusieurs possibles). Rien n'est effacé."));
    mute.setTooltip (U ("Muet : coupe le son de cette piste"));
    glide.setTooltip (U ("Glissé : quand la variante change, les réglages glissent sur une mesure au lieu de sauter"));
    for (auto* b : { &roll, &lock, &solo, &mute, &glide }) addAndMakeVisible (b);
    setTooltip (U ("Clic : voir la piste à droite. A-H : choisir la variante. Clic droit : plus d'options (nouvelles notes, changer le son, déplacer, retirer)."));
    refresh();
}

void TrackRow::chooseSlot (int s)
{
    auto* prm = proc.apvts.getParameter ("var_" + juce::String (track + 1));
    if (! prm) return;
    prm->beginChangeGesture();
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) s));
    prm->endChangeGesture();
    chosen = s;
    repaint();
    onSelect (track);
}

void TrackRow::refresh()
{
    auto& m = proc.getModel();
    present = track < (int) m.parts.size();
    setVisible (present);
    if (! present) return;
    auto& pt = m.parts[(size_t) track];
    role = juce::jmax (0, roleIndex (pt.role));
    name = U (kRoleNames[(size_t) role]);
    desc = U (pt.desc.c_str());
    if (pt.notesFixed) desc = U ("notes figées · ") + desc;
    if (pt.midiIn) desc = U ("MIDI canal ") + juce::String (track + 1) + U (" · ") + desc;
    // pistes liées : ce qui agit sur cette piste
    linkText.clear();
    static const char* const kinds[3] = { "pompe sur", "hachée par", "répond à" };
    for (auto& l : m.links)
        if (l.to == track && l.from >= 0 && l.from < (int) m.parts.size())
            linkText << (linkText.isEmpty() ? "" : " · ") << U (kinds[juce::jlimit (0, 2, l.kind)]) << " " << (l.from + 1) << " "
                     << U (kRoleNames[(size_t) juce::jmax (0, roleIndex (m.parts[(size_t) l.from].role))]);
    setTooltip ((linkText.isEmpty() ? juce::String() : U ("Pistes liées : ") + linkText + "\n")
                + U ("Double-clic : éditer les notes · clic droit : nouvelles notes, son, pistes liées, notes figées, jouée par Ableton"));
    lock.setToggleState (pt.locked, juce::dontSendNotification);
    mute.setToggleState (pt.mute, juce::dontSendNotification);
    glide.setToggleState (pt.glide, juce::dontSendNotification);
    solo.setToggleState (pt.solo, juce::dontSendNotification);
    auto pat = patternOf (m, track, proc.getPlayingSlot (track));
    steps = pat.v;
    stepLen = pat.len;
    stepLen16 = pat.stepLen16;
    chosen = -1;
    tick();
    repaint();
}

void TrackRow::tick()
{
    if (! present) return;
    const float pk = proc.getPartPeak (track);
    const int s = proc.getPlayingSlot (track);
    int c = 0;
    if (auto* prm = proc.apvts.getRawParameterValue ("var_" + juce::String (track + 1))) c = (int) std::lround (prm->load());
    bool dirty = false;
    if (s != playing)
    {
        // la variante a changé : son motif aussi
        auto pat = patternOf (proc.getModel(), track, s);
        steps = pat.v; stepLen = pat.len; stepLen16 = pat.stepLen16;
        dirty = true;
    }
    if (c != chosen || s != playing) { chosen = c; playing = s; dirty = true; }
    int st = -1;
    if (stepLen > 0 && (proc.isHostPlaying() || proc.preview.load()))
        st = (int) (std::fmod (std::floor (proc.getPlayPos16() / juce::jmax (0.01, stepLen16)), (double) stepLen));
    if (st != playStep) { playStep = st; dirty = true; }
    const float nm = std::max (pk, meter * 0.8f);
    if (std::abs (nm - meter) > 0.005f) { meter = nm; dirty = true; }
    if (dirty) repaint();
}

void TrackRow::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f, 1.0f);
    const auto col = roleColour (role);
    g.setColour (selected ? juce::Colour (0xff22252e) : panel);
    g.fillRoundedRectangle (b, 7.0f);
    if (selected) { g.setColour (accent); g.drawRoundedRectangle (b, 7.0f, 1.2f); }
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRoundedRectangle (b, 7.0f);
        g.reduceClipRegion (clip);
        g.setColour (col);
        g.fillRect (b.withWidth (4.0f));
    }
    const int h = getHeight();
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (juce::String (track + 1), 10, 0, 20, h, juce::Justification::centredRight);
    g.setColour (text);
    g.setFont (font (12.5f, true));
    g.drawText (name, 38, h / 2 - 15, 150, 16, juce::Justification::centredLeft);
    if (linkText.isNotEmpty())
    {
        // pistes liées : deux anneaux et ce qui agit sur la piste
        const float lx = 38.0f + (float) juce::GlyphArrangement::getStringWidthInt (font (12.5f, true), name) + 8.0f, ly = (float) h * 0.5f - 7.0f;
        g.setColour (violet);
        g.drawEllipse (lx, ly - 3.0f, 8.0f, 6.0f, 1.4f);
        g.drawEllipse (lx + 5.0f, ly - 3.0f, 8.0f, 6.0f, 1.4f);
        g.setFont (font (9.5f));
        g.drawText (linkText, (int) lx + 16, h / 2 - 15, juce::jmax (0, 196 - ((int) lx + 16)), 16, juce::Justification::centredLeft, true);
    }
    g.setColour (dim);
    g.setFont (font (10.0f));
    g.drawText (desc, 38, h / 2 + 1, 150, 13, juce::Justification::centredLeft, true);
    // motif qui avance
    // un motif de 2 mesures (ou plus) : on montre la mesure qui joue
    const int page = playStep >= 16 ? playStep / 16 : 0;
    for (int i = 0; i < 16; ++i)
    {
        auto r = juce::Rectangle<float> (200.0f + (float) i * 11.0f, (float) h * 0.5f - 8.0f, 9.0f, 16.0f);
        const int k = page * 16 + i;
        const float v = k < (int) steps.size() ? steps[(size_t) k] : -1.0f;
        if (v > 0) g.setColour (col.withAlpha (v > 0.8f ? 1.0f : (v < 0.45f ? 0.3f : 0.6f)));   // pâle : coup conditionnel ou motif qui mute
        else g.setColour (v < 0 ? panel.brighter (0.02f) : (i % 4 == 0 ? cell2 : cell));
        g.fillRoundedRectangle (r, 2.0f);
        if (k == playStep) { g.setColour (text); g.drawRoundedRectangle (r.expanded (1.0f), 2.5f, 1.4f); }
    }
    if (stepLen > 16)
    {
        g.setColour (dim);
        g.setFont (font (8.5f));
        g.drawText (juce::String (page + 1) + "/" + juce::String ((stepLen + 15) / 16), 200, h / 2 + 8, 176, 10, juce::Justification::centredRight);
    }
    // variantes A-H
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto r = slotCell (s).toFloat();
        const bool on = s == chosen;
        g.setColour (on ? col : cell);
        g.fillRoundedRectangle (r, 4.0f);
        if (s == playing && playing != chosen) { g.setColour (col); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.4f); }
        g.setColour (on ? bg : dim);
        g.setFont (font (11.0f, true));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + s)), r, juce::Justification::centred);
    }
    // vumètre
    auto mb = juce::Rectangle<float> ((float) getWidth() - 14.0f, 6.0f, 6.0f, (float) h - 12.0f);
    g.setColour (cell);
    g.fillRoundedRectangle (mb, 3.0f);
    const float lvl = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (meter, -60.0f) + 60.0f) / 60.0f);
    g.setColour (meter > 0.98f ? juce::Colour (0xffe5533d) : col);
    g.fillRoundedRectangle (mb.withTop (mb.getBottom() - mb.getHeight() * lvl), 3.0f);
}

void TrackRow::resized()
{
    const int y = (getHeight() - 26) / 2;
    int x = 580;
    for (auto* b : { &roll, &lock, &solo, &mute, &glide }) { b->setBounds (x, y, 26, 26); x += 30; }
}

void TrackRow::mouseDown (const juce::MouseEvent& e)
{
    if (! present) return;
    if (e.mods.isPopupMenu()) { onSelect (track); showMenu(); return; }
    for (int s = 0; s < kNumSlots; ++s)
        if (slotCell (s).expanded (1, 4).contains (e.getPosition())) { chooseSlot (s); return; }
    onSelect (track);
}

void TrackRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! present || e.mods.isPopupMenu()) return;
    for (int s = 0; s < kNumSlots; ++s) if (slotCell (s).expanded (1, 4).contains (e.getPosition())) return;
    if (onEditNotes) onEditNotes (track);
}

void TrackRow::showMenu()
{
    auto& m = proc.getModel();
    if (track >= (int) m.parts.size()) return;
    juce::PopupMenu menu, sound;
    auto opts = proc.soundOptions (m.parts[(size_t) track].role);
    for (size_t i = 0; i < opts.size(); ++i) sound.addItem (100 + (int) i, U (opts[i].label.c_str()));
    menu.addSectionHeader (U ("Piste ") + juce::String (track + 1) + U (" · ") + name);
    menu.addItem (1, m.parts[(size_t) track].straightKick ? U ("Rétablir les quatre temps")
                                                        : U ("Nouvelles notes, même son"),
                  m.parts[(size_t) track].noteModule >= 0);
    menu.addSubMenu (U ("Changer le son (mêmes notes)"), sound);
    menu.addItem (2, U ("Refaire les variantes B à H"));
    menu.addSeparator();
    menu.addItem (3, U ("Monter"), track > 0);
    menu.addItem (4, U ("Descendre"), track + 1 < (int) m.parts.size());
    // pistes liées (1.2.0)
    juce::PopupMenu links, pump, chop, answer, avoid;
    for (int o = 0; o < (int) m.parts.size(); ++o)
    {
        if (o == track) continue;
        const juce::String nm = U ("Piste ") + juce::String (o + 1) + U (" · ") + U (kRoleNames[(size_t) juce::jmax (0, roleIndex (m.parts[(size_t) o].role))]);
        pump.addItem (1000 + o, nm);
        chop.addItem (1100 + o, nm);
        answer.addItem (1200 + o, nm);
        avoid.addItem (1300 + o, nm);
    }
    links.addSubMenu (U ("Pompe sur... (baisse quand l'autre piste frappe)"), pump);
    links.addSubMenu (U ("Hachée par... (ne passe que pendant ses notes)"), chop);
    links.addSubMenu (U ("Répond à... (se tait quand l'autre joue)"), answer);
    links.addSubMenu (U ("Laisser la place à... (retire mes notes sur ses coups)"), avoid);
    static const char* const kinds[3] = { "pompe sur", "hachée par", "répond à" };
    bool any = false;
    for (size_t li = 0; li < m.links.size(); ++li)
    {
        const auto& l = m.links[li];
        if (l.to != track && l.from != track) continue;
        if (! any) links.addSeparator();
        any = true;
        const auto rn = [&] (int t2) { return juce::String (t2 + 1) + " " + U (kRoleNames[(size_t) juce::jmax (0, roleIndex (m.parts[(size_t) t2].role))]); };
        links.addItem (1400 + (int) li, U ("Retirer : ") + rn (l.to) + " " + U (kinds[juce::jlimit (0, 2, l.kind)]) + " " + rn (l.from)
                                            + " (" + juce::String (juce::roundToInt (l.amount * 100.0f)) + " %)");
    }
    menu.addSubMenu (U ("Pistes liées"), links);
    menu.addSeparator();
    const auto& pt = m.parts[(size_t) track];
    menu.addItem (6, U ("Éditer les notes (vue Notes)"), pt.noteModule >= 0);
    menu.addItem (8, U ("Notes figées (RANDOM ne change que le son)"), pt.noteModule >= 0, pt.notesFixed);
    menu.addItem (7, U ("Jouée par Ableton (MIDI canal ") + juce::String (track + 1) + ")", pt.noteModule >= 0, pt.midiIn);
    menu.addSeparator();
    menu.addItem (5, U ("Retirer la piste"));
    auto& pr = proc;
    const int t = track;
    auto sel = onSelect;
    auto edit = onEditNotes;
    const bool fixedNow = pt.notesFixed, midiNow = pt.midiIn;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [&pr, t, sel, edit, fixedNow, midiNow] (int r)
    {
        if (r == 6) { if (edit) edit (t); return; }
        if (r == 7) { pr.setMidiIn (t, ! midiNow); return; }
        if (r == 8) { pr.setNotesFixed (t, ! fixedNow); return; }
        if (r >= 1000 && r < 1100) pr.doAddLink (r - 1000, t, 0, 0.65f);
        else if (r >= 1100 && r < 1200) pr.doAddLink (r - 1100, t, 1, 0.85f);
        else if (r >= 1200 && r < 1300) pr.doAddLink (r - 1200, t, 2, 0.8f);
        else if (r >= 1300 && r < 1400) pr.doAvoid (t, r - 1300);
        else if (r >= 1400 && r < 1500) pr.doRemoveLink (r - 1400);
        else if (r == 1) pr.doRerollNotes (t);
        else if (r == 2) pr.doRemakeSlots (t);
        else if (r == 3) { pr.doMoveTrack (t, -1); sel (t - 1); }
        else if (r == 4) { pr.doMoveTrack (t, 1); sel (t + 1); }
        else if (r == 5) pr.doRemoveTrack (t);
        else if (r >= 100) pr.doChangeSound (t, r - 100);
    });
}

// ====================================================================== aide
void HelpPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.82f));
    auto r = getLocalBounds().reduced (150, 40).toFloat();
    g.setColour (panel2);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (accent);
    g.drawRoundedRectangle (r, 12.0f, 1.5f);
    auto t = r.reduced (34.0f, 22.0f);
    g.setFont (titleFont (26.0f));
    g.drawText (U ("Comment ça marche"), t.removeFromTop (38.0f), juce::Justification::centredLeft);
    struct Step { const char* title; const char* body; };
    static const Step steps[] = {
        { "1. Choisis un style et appuie sur RANDOM", "Le rack se construit tout seul, en suivant une variante de la recette du style. Règle le tempo d'Ableton sur celui affiché (orange = hors du style). Un tirage sonne faux ? MAUVAIS TIRAGE." },
        { "2. Tes pistes (16 au maximum)", "+ PISTE ajoute une piste, NOYAUX une liste toute faite. Sur chaque ligne : motif, variantes A à H, Nouveau, Verrou, Solo, Muet, Glissé. Clic droit : nouvelles notes, changer le son, pistes liées (pompe, hachée, répond), déplacer, retirer." },
        { "3. Les variantes A à H, LIBERTÉ", "A = l'original, B-C léger, D-E moyen, F-G fort, H allégé. LIBERTÉ fait vivre les motifs (jamais deux tours pareils) et réserve des surprises en fin de phrase." },
        { "4. Retoucher une piste, écrire ses notes", "Clic sur une piste : ses modules, boutons clés et modulations. Double-clic ou onglet Notes : la grille de ses notes, à changer à la main (elles se figent). Ou fais-la jouer par un clip MIDI d'Ableton." },
        { "5. Le Rack", "Le patch de la piste, module par module. Glisse un module de la liste dans le rack, tire un câble d'une sortie vers une entrée, glisse la sortie d'un LFO sur un bouton pour le moduler. Clic droit : remplacer, retirer, aller à la source." },
        { "6. Le Mixeur", "Un fader par piste (automatisable : « Piste 1 - volume »), EQ, coupe-bas, envois vers la réverbe (A) et le delay (B), pompe, pano. Mise à niveau auto : chaque piste est calée sur son rôle à chaque tirage." },
        { "7. L'Arrange", "Le morceau en blocs : un bloc = une variante qui joue, vide = la piste se tait. STRUCTURE AUTO écrit intro, montée, break, drop, sortie ; l'arrange suit la lecture d'Ableton." },
        { "8. Récupérer le son", "EXPORTER sort une boucle WAV + MIDI par piste (bus A et B et mix compris), EXPORTER LE MORCEAU tout l'arrange. Ou MULTI-SORTIES : une sortie par piste dans Ableton." },
    };
    for (auto& s : steps)
    {
        t.removeFromTop (4.0f);
        g.setColour (accent);
        g.setFont (font (15.0f, true));
        g.drawText (U (s.title), t.removeFromTop (20.0f), juce::Justification::centredLeft);
        g.setColour (text);
        g.setFont (font (13.5f));
        g.drawFittedText (U (s.body), t.removeFromTop (40.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }
    g.setColour (dim);
    g.setFont (font (13.0f));
    g.drawText (U ("Clique n'importe où pour fermer. Survole un bouton pour voir ce qu'il fait."), t, juce::Justification::bottomLeft);
}
