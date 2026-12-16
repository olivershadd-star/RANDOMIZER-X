// RANDOMIZER X - ANKS Labs
// Interface : Vue Arrange (1.0.0)
#include "EditorCommon.h"

// ====================================================================== vue Arrange (1.0.0)

// interrupteur « Suit la lecture d'Ableton »
ArrangeView::ArrangeView (RandomizerProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    tools.setTooltip (U ("Sélection : déplacer et allonger les blocs · Dessin : peindre des blocs (et l'automation) · Ciseaux : couper un bloc"));
    tools.onChange = [this] (int) { brush.setVisible (tools.getSelected() == 1); repaint(); };
    addAndMakeVisible (tools);
    brush.setTooltip (U ("La variante que peint l'outil Dessin"));
    brush.setSelected (0);
    addChildComponent (brush);
    autoBtn.setButtonText (U ("Structure auto"));
    autoBtn.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    autoBtn.setColour (juce::TextButton::textColourOffId, accent);
    autoBtn.setColour (juce::ComboBox::outlineColourId, accent);
    autoBtn.setTooltip (U ("Écrit un morceau complet : intro, montée, break, drop, sortie, avec les blocs de chaque piste selon son rôle et l'automation de MOUVEMENT. À retoucher ensuite (Annuler pour revenir)."));
    autoBtn.onClick = [this]
    {
        proc.doStructureAuto();
        status (U ("Morceau écrit : ") + juce::String (proc.getSong().length) + U (" mesures. L'arrange joue quand Ableton joue (ou avec le bouton lecture du plugin)."));
        refresh();
    };
    addAndMakeVisible (autoBtn);
    clearBtn.setButtonText (U ("Vider la grille"));
    clearBtn.setTooltip (U ("Efface les blocs, les sections et la courbe de MOUVEMENT. Le rack repasse en Boucle. Annuler restaure la grille."));
    clearBtn.onClick = [this]
    {
        proc.clearArrangement();
        selTrack = selBlock = -1;
        status (U ("Grille vidée · lecture en boucle"));
        refresh();
    };
    addAndMakeVisible (clearBtn);
    exportBtn.setButtonText (U ("Exporter le morceau"));
    exportBtn.setTooltip (U ("Rend tout le morceau : un WAV + MIDI par piste, les bus A et B et le mix, dans Documents / ANKS Labs / RANDOMIZER X / Exports"));
    exportBtn.onClick = [this]
    {
        bool any = false;
        for (auto& pt : proc.getModel().parts) any |= ! pt.blocks.empty();
        if (! any) { status (U ("Rien à exporter : l'arrange est vide (Structure auto ou outil Dessin)")); return; }
        proc.startSongExport();
        exportBtn.setEnabled (false);
        status (U ("Export du morceau en cours..."));
    };
    addAndMakeVisible (exportBtn);
    setOpaque (true);
}

float ArrangeView::barW() const { return 1088.0f / (float) juce::jmax (1, proc.getSong().length); }

int ArrangeView::laneH() const
{
    const int n = juce::jmax (1, (int) proc.getModel().parts.size());
    return juce::jlimit (16, 36, (autoTop() - 6 - lanesTop()) / n);
}

int ArrangeView::laneAt (int y) const
{
    if (y >= 55 && y < 75) return -4;
    if (y >= 75 && y < lanesTop()) return -3;
    if (y >= autoTop() && y < autoTop() + 70) return -2;
    const int n = (int) proc.getModel().parts.size();
    if (y >= lanesTop() && y < lanesTop() + n * laneH()) return (y - lanesTop()) / laneH();
    return -1;
}

int ArrangeView::blockAt (int t, double bar) const
{
    const auto& m = proc.getModel();
    if (t < 0 || t >= (int) m.parts.size()) return -1;
    const auto& bl = m.parts[(size_t) t].blocks;
    for (size_t i = 0; i < bl.size(); ++i)
        if (bar >= bl[i].start && bar < bl[i].start + bl[i].len) return (int) i;
    return -1;
}

int ArrangeView::pointAt (juce::Point<float> p) const
{
    const auto& mv = proc.getSong().movement;
    for (size_t i = 0; i < mv.size(); ++i)
        if (p.getDistanceFrom ({ xOfBar (mv[i].first), yOfMove (mv[i].second) }) < 7.0f) return (int) i;
    return -1;
}

juce::String ArrangeView::trackName (int t) const
{
    const auto& m = proc.getModel();
    if (t < 0 || t >= (int) m.parts.size()) return {};
    const int ri = juce::jmax (0, roleIndex (m.parts[(size_t) t].role));
    int same = 0, idx = 0;
    for (int i = 0; i < (int) m.parts.size(); ++i)
        if (m.parts[(size_t) i].role == m.parts[(size_t) t].role) { ++same; if (i < t) ++idx; }
    return U (kRoleNames[(size_t) ri]) + (same > 1 ? " " + juce::String (idx + 1) : juce::String());
}

std::vector<SongBlock> ArrangeView::overwrite (std::vector<SongBlock> blocks, const SongBlock& nb)
{
    std::vector<SongBlock> out;
    const int a = nb.start, b = nb.start + nb.len;
    for (auto& x : blocks)
    {
        const int xa = x.start, xb = x.start + x.len;
        if (xb <= a || xa >= b) { out.push_back (x); continue; }
        if (xa < a) { auto l = x; l.len = a - xa; out.push_back (l); }
        if (xb > b) { auto r = x; r.start = b; r.len = xb - b; r.transition = false; out.push_back (r); }
    }
    out.push_back (nb);
    std::sort (out.begin(), out.end(), [] (const SongBlock& p, const SongBlock& q) { return p.start < q.start; });
    return out;
}

void ArrangeView::editBlocks (int t, std::function<void (std::vector<SongBlock>&)> fn, bool undo)
{
    const auto& m = proc.getModel();
    if (t < 0 || t >= (int) m.parts.size()) return;
    auto v = m.parts[(size_t) t].blocks;
    if (undo) proc.songUndoPoint();
    fn (v);
    proc.setBlocks (t, v);
    repaint();
}

void ArrangeView::layoutHeads()
{
    const auto& m = proc.getModel();
    const int n = juce::jmin ((int) m.parts.size(), kMaxTracks);
    while (muteBtns.size() < kMaxTracks)
    {
        const int t = muteBtns.size();
        auto* mb = muteBtns.add (new juce::TextButton ("M"));
        auto* sb = soloBtns.add (new juce::TextButton ("S"));
        for (auto* b : { mb, sb })
        {
            b->setClickingTogglesState (false);
            b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff22252d));
            b->setColour (juce::TextButton::buttonOnColourId, accent);
            b->setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1206));
            addChildComponent (b);
        }
        mb->setTooltip (U ("Muet"));
        sb->setTooltip (U ("Solo"));
        mb->onClick = [this, t] { const auto& mm = proc.getModel(); if (t < (int) mm.parts.size()) proc.setTrackMuted (t, ! mm.parts[(size_t) t].mute); };
        sb->onClick = [this, t] { const auto& mm = proc.getModel(); if (t < (int) mm.parts.size()) proc.setTrackSolo (t, ! mm.parts[(size_t) t].solo); };
    }
    const int lh = laneH();
    for (int t = 0; t < kMaxTracks; ++t)
    {
        const bool vis = t < n;
        muteBtns[t]->setVisible (vis);
        soloBtns[t]->setVisible (vis);
        if (! vis) continue;
        const int bh = juce::jmin (20, lh - 6), y = laneY (t) + (lh - bh) / 2;
        muteBtns[t]->setBounds (118, y, 22, bh);
        soloBtns[t]->setBounds (143, y, 22, bh);
        muteBtns[t]->setToggleState (m.parts[(size_t) t].mute, juce::dontSendNotification);
        soloBtns[t]->setToggleState (m.parts[(size_t) t].solo, juce::dontSendNotification);
    }
    numLanes = n;
}

void ArrangeView::refresh()
{
    lastSong = proc.getSongVersion();
    lastModel = proc.getModelVersion();
    const auto& m = proc.getModel();
    if (selTrack >= (int) m.parts.size() || (selTrack >= 0 && selBlock >= (int) m.parts[(size_t) selTrack].blocks.size())) selTrack = selBlock = -1;
    layoutHeads();
    clearBtn.setEnabled (m.song.on || ! m.song.sections.empty() || ! m.song.movement.empty()
                         || m.song.loopEnd > m.song.loopStart
                         || std::any_of (m.parts.begin(), m.parts.end(), [] (const auto& p) { return ! p.blocks.empty(); }));
    repaint();
}

void ArrangeView::tick()
{
    if (! isShowing()) return;
    if (proc.getSongVersion() != lastSong || proc.getModelVersion() != lastModel)
    {
        if (drag == None) refresh();
        else { lastSong = proc.getSongVersion(); repaint(); }
    }
    // tête de lecture
    const double bar = proc.getPlayPos16() / 16.0;
    const double x = xOfBar (bar);
    if (std::abs (x - lastPlayX) > 0.5)
    {
        repaint ((int) lastPlayX - 8, 75, 17, autoTop() + 72 - 75);
        repaint ((int) x - 8, 75, 17, autoTop() + 72 - 75);
        lastPlayX = x;
    }
    // export en arrière-plan
    if (proc.songExportRunning())
        exportBtn.setButtonText (U ("Export... ") + juce::String (juce::roundToInt (proc.songExportProgress() * 100.0f)) + " %");
    juce::String msg;
    juce::File folder;
    if (proc.takeSongExportResult (msg, folder))
    {
        exportBtn.setEnabled (true);
        exportBtn.setButtonText (U ("Exporter le morceau"));
        status (folder.exists() ? msg + U (" dans ") + folder.getFullPathName() : msg);
        if (folder.exists()) folder.revealToUser();
    }
}

void ArrangeView::resized()
{
    tools.setBounds (16, 7, 230, 30);
    autoBtn.setBounds (256, 7, 136, 30);
    brush.setBounds (612, 7, 232, 30);
    clearBtn.setBounds (950, 7, 160, 30);
    exportBtn.setBounds (1124, 7, 140, 30);
    layoutHeads();
}

void ArrangeView::paint (juce::Graphics& g)
{
    const auto& m = proc.getModel();
    const auto& song = m.song;
    const float bw = barW();
    const int lh = laneH(), n = (int) m.parts.size(), lanesBottom = lanesTop() + n * lh;
    g.fillAll (bg);
    g.setColour (line2);
    g.fillRect (0, 43, getWidth(), 1);
    g.setColour (dim);
    g.setFont (font (11.0f));
    if (tools.getSelected() == 1) g.drawText (U ("Variante peinte"), 506, 7, 100, 30, juce::Justification::centredRight);
    else g.drawText (U ("intro · montée · break · drop · sortie, à retoucher"), 402, 7, 400, 30, juce::Justification::centredLeft);

    // têtes de pistes
    g.setFont (font (9.5f, true));
    g.drawText (U ("PISTES"), 16, 79, 140, 18, juce::Justification::bottomLeft);
    for (int t = 0; t < n; ++t)
    {
        const int y = laneY (t), ri = juce::jmax (0, roleIndex (m.parts[(size_t) t].role));
        g.setColour (roleColour (ri));
        g.fillRoundedRectangle (16.0f, (float) y + 6.0f, 4.0f, (float) lh - 12.0f, 2.0f);
        g.setColour (text);
        g.setFont (font (12.0f, true));
        g.drawText (trackName (t), 28, y, 88, lh, juce::Justification::centredLeft, true);
        g.setColour (juce::Colour (0xff1c1e24));
        g.fillRect (16, y + lh - 1, 150, 1);
    }
    g.setColour (violet);
    g.fillRoundedRectangle (16.0f, (float) autoTop() + 15.0f, 4.0f, 40.0f, 2.0f);
    g.setColour (juce::Colour (0xffc7a8f0));
    g.setFont (font (11.0f, true));
    g.drawText (U ("MOUVEMENT"), 28, autoTop() + 18, 130, 16, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (U ("automation"), 28, autoTop() + 36, 130, 16, juce::Justification::centredLeft);

    // sections
    for (auto& s : song.sections)
    {
        const auto c = sectionColour (s.name);
        auto r = juce::Rectangle<float> (xOfBar (s.start), 55.0f, (float) s.len * bw - 2.0f, 18.0f);
        g.setColour (c.withAlpha (0.18f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (c.withAlpha (0.53f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (text);
        g.setFont (font (10.0f, true));
        g.drawText (U (s.name.c_str()), r.reduced (6.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    if (song.sections.empty())
    {
        g.setColour (dim);
        g.setFont (font (10.0f));
        g.drawText (U ("pas de sections (clic droit ici, ou Structure auto)"), 178, 55, 400, 18, juce::Justification::centredLeft);
    }
    // règle et boucle
    g.setColour (line2);
    g.fillRect (174, 100, 1090, 1);
    if (song.loopEnd > song.loopStart)
    {
        auto r = juce::Rectangle<float> (xOfBar (song.loopStart), 79.0f, (float) (song.loopEnd - song.loopStart) * bw, 14.0f);
        g.setColour (accent.withAlpha (0.15f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (accent.withAlpha (0.4f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }
    const int step = bw * 4.0f >= 40.0f ? 4 : (bw * 8.0f >= 40.0f ? 8 : 16);
    g.setFont (font (9.5f));
    g.setColour (dim);
    for (int b = 0; b < song.length; b += step) g.drawText (juce::String (b + 1), (int) xOfBar (b) + 3, 81, 40, 12, juce::Justification::centredLeft);

    // grille des pistes
    g.setColour (juce::Colour (0xff15161b));
    g.fillRect (174, lanesTop(), 1090, n * lh);
    for (int b = 0; b <= song.length; ++b)
    {
        if (bw < 5.0f && b % 4 != 0) continue;
        g.setColour (b % 4 == 0 ? juce::Colour (0xff262932) : juce::Colour (0xff1c1e24));
        g.fillRect ((int) xOfBar (b), lanesTop(), 1, n * lh);
    }
    for (auto& s : song.sections)
    {
        g.setColour (juce::Colour (0xff343844));
        g.fillRect ((int) xOfBar (s.start), lanesTop(), 1, n * lh + (autoTop() + 70 - lanesBottom));
    }
    for (int t = 0; t < n; ++t)
    {
        g.setColour (juce::Colour (0xff1c1e24));
        g.fillRect (174, laneY (t) + lh - 1, 1090, 1);
    }
    // blocs
    bool anyBlock = false;
    const float alpha = song.on ? 1.0f : 0.55f;
    for (int t = 0; t < n; ++t)
    {
        const auto c = roleColour (juce::jmax (0, roleIndex (m.parts[(size_t) t].role)));
        const auto& bl = m.parts[(size_t) t].blocks;
        const float pad = (float) lh * 0.14f;
        for (size_t i = 0; i < bl.size(); ++i)
        {
            anyBlock = true;
            const auto& b = bl[i];
            auto r = juce::Rectangle<float> (xOfBar (b.start) + 1.0f, (float) laneY (t) + pad, juce::jmax (2.0f, (float) b.len * bw - 2.0f), (float) lh - 2.0f * pad);
            if (b.transition)
            {
                juce::ColourGradient gr (c.withAlpha (0.06f * alpha), r.getX(), 0.0f, c.withAlpha (0.36f * alpha), juce::jmin (r.getRight(), r.getX() + 44.0f), 0.0f, false);
                g.setGradientFill (gr);
            }
            else g.setColour (c.withAlpha (0.18f * alpha));
            g.fillRoundedRectangle (r, 4.0f);
            const bool sel = t == selTrack && (int) i == selBlock;
            g.setColour (sel ? accent : c.withAlpha (alpha));
            g.drawRoundedRectangle (r, 4.0f, sel ? 2.0f : 1.0f);
            if (r.getWidth() >= 12.0f)
            {
                g.setColour (c.withAlpha (alpha));
                g.setFont (font (juce::jmin (11.0f, (float) lh * 0.36f), true));
                const juce::String letter = juce::String::charToString ((juce::juce_wchar) ('A' + b.slot));
                g.drawText (letter, r.withTrimmedLeft (5.0f), juce::Justification::centredLeft, false);
                if (r.getWidth() >= 70.0f && ! b.note.empty() && lh >= 22)
                {
                    g.setColour (soft.withAlpha (alpha));
                    g.setFont (font (9.5f));
                    g.drawText (U (b.note.c_str()), r.withTrimmedLeft (18.0f).withTrimmedRight (4.0f), juce::Justification::centredLeft, true);
                }
            }
        }
    }
    if (n == 0)
    {
        g.setColour (dim);
        g.setFont (font (14.0f));
        g.drawText (U ("Pas de piste : RANDOM, ou + Piste dans l'onglet Pistes."), 174, lanesTop() + 40, 1090, 30, juce::Justification::centred);
    }
    else if (! anyBlock)
    {
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawFittedText (U ("L'arrange est vide. « Structure auto » écrit un morceau complet (intro, montée, break, drop, sortie),\nou prends l'outil Dessin et peins des blocs : un bloc = une variante A-H qui joue, vide = la piste se tait."),
                          juce::Rectangle<int> (200, lanesTop() + 20, 1040, juce::jmax (60, n * lh - 40)), juce::Justification::centred, 3);
    }
    else if (! song.on)
    {
        auto r = juce::Rectangle<float> (180.0f, (float) lanesTop() + 4.0f, 560.0f, 22.0f);
        g.setColour (juce::Colour (0xee1e2027));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (soft);
        g.setFont (font (11.0f));
        g.drawText (U ("Arrange coupé : allume « Suit la lecture d'Ableton » pour jouer le morceau"), r.reduced (10.0f, 0.0f), juce::Justification::centredLeft);
    }

    // automation de MOUVEMENT
    const int at = autoTop();
    g.setColour (juce::Colour (0xff17161d));
    g.fillRect (174, at, 1090, 70);
    g.setColour (juce::Colour (0xff1c1e24));
    g.fillRect (16, at + 69, 1248, 1);
    const auto& mv = song.movement;
    if (mv.empty())
    {
        const float y = yOfMove (proc.apvts.getRawParameterValue ("movement")->load());
        juce::Path p;
        p.startNewSubPath (174.0f, y);
        p.lineTo (1264.0f, y);
        juce::Path d;
        const float dl[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (d, p, dl, 2);
        g.setColour (violet.withAlpha (0.6f));
        g.fillPath (d);
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawText (U ("Pas d'automation : c'est le bouton MOUVEMENT qui décide. Outil Dessin (ou clic) pour en tracer une."), 182, at + 4, 900, 14, juce::Justification::centredLeft);
    }
    else
    {
        juce::Path line, fill;
        line.startNewSubPath (174.0f, yOfMove (mv.front().second));
        for (auto& [b, v] : mv) line.lineTo (xOfBar (b), yOfMove (v));
        line.lineTo (1264.0f, yOfMove (mv.back().second));
        fill = line;
        fill.lineTo (1264.0f, (float) at + 70.0f);
        fill.lineTo (174.0f, (float) at + 70.0f);
        fill.closeSubPath();
        g.setColour (violet.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (violet);
        g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (size_t i = 0; i < mv.size(); ++i)
        {
            const bool hot = (int) i == dragPoint || pointAt (mouse) == (int) i;
            g.setColour (hot ? text : violet);
            g.fillEllipse (juce::Rectangle<float> (hot ? 9.0f : 6.0f, hot ? 9.0f : 6.0f).withCentre ({ xOfBar (mv[i].first), yOfMove (mv[i].second) }));
        }
    }

    // tête de lecture
    if (song.on || proc.songPlaying() || proc.preview.load())
    {
        const float x = xOfBar (proc.getPlayPos16() / 16.0);
        if (x >= 174.0f && x <= 1264.0f)
        {
            g.setColour (accent);
            g.fillRect (x - 1.0f, 79.0f, 2.0f, (float) (at + 70 - 79));
            juce::Path tri;
            tri.addTriangle (x - 7.0f, 77.0f, x + 7.0f, 77.0f, x, 86.0f);
            g.fillPath (tri);
        }
    }

    // pied
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (U ("Un bloc = une variante A-H qui joue · vide = la piste se tait · dégradé = transition qui fait glisser les boutons"), 16, getHeight() - 26, 760, 22, juce::Justification::centredLeft);
    const double bpm = proc.getHostTempo() > 20.0 ? proc.getHostTempo() : m.tempo;
    const int secs = (int) std::lround (song.length * 4.0 * 60.0 / juce::jmax (40.0, bpm));
    juce::String info = juce::String (song.length) + U (" mesures · ") + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2)
                        + U (" à ") + juce::String ((int) std::lround (bpm)) + " BPM";
    if (song.loopEnd > song.loopStart) info << U (" · boucle ") << (song.loopStart + 1) << "-" << song.loopEnd;
    g.drawText (info, getWidth() - 476, getHeight() - 26, 460, 22, juce::Justification::centredRight);
}

juce::String ArrangeView::getTooltip()
{
    const auto& m = proc.getModel();
    const int lane = laneAt ((int) mouse.y);
    const double bar = barAt (mouse.x);
    if (mouse.x < 174.0f)
        return lane >= 0 ? U ("Clic droit : vider la piste, ou l'écrire selon les sections") : juce::String();
    if (lane >= 0)
    {
        const int b = blockAt (lane, bar);
        if (b < 0) return trackName (lane) + U (" se tait ici · double-clic : nouveau bloc · outil Dessin pour peindre · clic droit : remplir");
        const auto& bl = m.parts[(size_t) lane].blocks[(size_t) b];
        juce::String s = trackName (lane) + U (" · bloc ") + juce::String::charToString ((juce::juce_wchar) ('A' + bl.slot));
        if (bl.transition && b > 0) s << U (" (transition depuis ") << juce::String::charToString ((juce::juce_wchar) ('A' + m.parts[(size_t) lane].blocks[(size_t) b - 1].slot)) << ")";
        s << U (" · mesures ") << (bl.start + 1) << "-" << (bl.start + bl.len);
        s << U ("\nGlisse pour déplacer (Alt : copier), tire un bord pour allonger · touches A-H : variante, T : transition, Suppr : silence")
          << U ("\nClic droit : Varier (léger, moyen, fort), Transition, Couper, Silence");
        return s;
    }
    if (lane == -2) return U ("Automation du bouton MOUVEMENT (profondeur de toutes les modulations) : clic pour ajouter un point, glisser pour le bouger, outil Dessin pour tracer · clic droit : retirer");
    if (lane == -3) return U ("Clic : écouter à partir d'ici (lecture du plugin) · glisser : boucle d'écoute · clic droit : longueur du morceau");
    if (lane == -4) return U ("Sections du morceau (repères) · clic droit : ajouter, renommer, supprimer");
    return {};
}

void ArrangeView::mouseMove (const juce::MouseEvent& e)
{
    mouse = e.position;
    const int lane = laneAt (e.y);
    auto cur = juce::MouseCursor::NormalCursor;
    if (lane >= 0 && e.x >= 174 && tools.getSelected() == 0)
    {
        const int b = blockAt (lane, barAt (e.position.x));
        if (b >= 0)
        {
            const auto& bl = proc.getModel().parts[(size_t) lane].blocks[(size_t) b];
            const float x0 = xOfBar (bl.start), x1 = xOfBar (bl.start + bl.len);
            cur = (e.position.x - x0 < 6.0f || x1 - e.position.x < 6.0f) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor;
        }
    }
    else if (lane >= 0 && e.x >= 174 && tools.getSelected() == 2) cur = juce::MouseCursor::IBeamCursor;
    else if (lane == -2 && e.x >= 174) cur = juce::MouseCursor::CrosshairCursor;
    setMouseCursor (cur);
    if (lane == -2) repaint (174, autoTop(), 1090, 70);
}

void ArrangeView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    mouse = e.position;
    drag = None;
    dragMoved = false;
    const auto& m = proc.getModel();
    const int lane = laneAt (e.y);
    const double bar = barAt (e.position.x);
    const auto& song = m.song;
    if (e.x < 174)
    {
        if (lane >= 0 && e.mods.isPopupMenu()) showLaneMenu (lane, -1.0);
        return;
    }
    if (lane == -4) { if (e.mods.isPopupMenu()) showSectionMenu (bar); return; }
    if (lane == -3)
    {
        if (e.mods.isPopupMenu()) { showRulerMenu (bar); return; }
        drag = Loop;
        dragBar0 = bar;
        loopA0 = song.loopStart;
        loopB0 = song.loopEnd;
        return;
    }
    if (lane == -2)
    {
        const int pt = pointAt (e.position);
        if (e.mods.isPopupMenu()) { showAutoMenu (pt, bar); return; }
        curveOrig = song.movement;
        proc.songUndoPoint();
        if (tools.getSelected() == 1)
        {
            drag = Curve;
            const float q = (float) (std::round (bar * 2.0) / 2.0);
            curveOrig.erase (std::remove_if (curveOrig.begin(), curveOrig.end(), [q] (const std::pair<float, float>& p) { return std::abs (p.first - q) < 1e-3f; }), curveOrig.end());
            curveOrig.push_back ({ q, moveAtY (e.position.y) });
            std::sort (curveOrig.begin(), curveOrig.end());
            proc.setMovementCurve (curveOrig);
            dragBar0 = q;
            repaint (174, autoTop(), 1090, 70);
            return;
        }
        if (pt >= 0) { drag = Point; dragPoint = pt; return; }
        auto v = song.movement;
        v.push_back ({ (float) (std::round (bar * 4.0) / 4.0), moveAtY (e.position.y) });
        std::sort (v.begin(), v.end());
        proc.setMovementCurve (v);
        for (size_t i = 0; i < proc.getSong().movement.size(); ++i)
            if (std::abs (proc.getSong().movement[i].first - (float) (std::round (bar * 4.0) / 4.0)) < 1e-3f) dragPoint = (int) i;
        drag = Point;
        curveOrig = proc.getSong().movement;
        repaint();
        return;
    }
    if (lane < 0) { selTrack = selBlock = -1; repaint(); return; }

    const int b = blockAt (lane, bar);
    if (e.mods.isPopupMenu())
    {
        if (b >= 0) { selTrack = lane; selBlock = b; repaint(); showBlockMenu (lane, b, bar); }
        else showLaneMenu (lane, bar);
        return;
    }
    dragTrack = lane;
    dragOrig = m.parts[(size_t) lane].blocks;
    dragBar0 = bar;
    switch (tools.getSelected())
    {
        case 1: // dessin
        {
            proc.songUndoPoint();
            drag = Paint;
            SongBlock nb;
            nb.start = (int) std::floor (bar);
            nb.len = 1;
            nb.slot = brush.getSelected();
            nb.note = SongGen::noteFor (nb.slot, false);
            dragBlock = nb;
            proc.setBlocks (lane, overwrite (dragOrig, nb));
            selTrack = lane;
            selBlock = blockAt (lane, nb.start);
            break;
        }
        case 2: // ciseaux
        {
            if (b < 0) return;
            const auto blk = dragOrig[(size_t) b];
            const int cut = (int) std::lround (bar);
            if (cut <= blk.start || cut >= blk.start + blk.len) { status (U ("Coupe entre deux mesures, à l'intérieur du bloc")); return; }
            editBlocks (lane, [b, cut] (std::vector<SongBlock>& v)
            {
                auto right = v[(size_t) b];
                right.start = cut;
                right.len = v[(size_t) b].start + v[(size_t) b].len - cut;
                right.transition = false;
                v[(size_t) b].len = cut - v[(size_t) b].start;
                v.insert (v.begin() + b + 1, right);
            });
            status (U ("Bloc coupé à la mesure ") + juce::String (cut + 1));
            break;
        }
        default: // sélection
        {
            if (b < 0) { selTrack = selBlock = -1; repaint(); return; }
            selTrack = lane;
            selBlock = b;
            dragBlock = dragOrig[(size_t) b];
            const float x0 = xOfBar (dragBlock.start), x1 = xOfBar (dragBlock.start + dragBlock.len);
            drag = e.position.x - x0 < 6.0f ? ResizeL : (x1 - e.position.x < 6.0f ? ResizeR : Move);
            dragCopy = drag == Move && e.mods.isAltDown();
            repaint();
            break;
        }
    }
}

void ArrangeView::mouseDrag (const juce::MouseEvent& e)
{
    mouse = e.position;
    if (drag == None) return;
    const double bar = barAt (e.position.x);
    const int len = proc.getSong().length;
    if (! dragMoved && e.getDistanceFromDragStart() < 3) return;
    if (drag == Loop)
    {
        const int a = (int) std::floor (juce::jmin (bar, dragBar0)), b = (int) std::ceil (juce::jmax (bar, dragBar0));
        proc.setSongLoop (a, juce::jmax (b, a + 1));
        dragMoved = true;
        repaint (174, 55, 1090, 46);
        return;
    }
    if (drag == Point)
    {
        auto v = curveOrig;
        if (dragPoint < 0 || dragPoint >= (int) v.size()) return;
        const float lo = dragPoint > 0 ? v[(size_t) dragPoint - 1].first : 0.0f;
        const float hi = dragPoint + 1 < (int) v.size() ? v[(size_t) dragPoint + 1].first : (float) len;
        v[(size_t) dragPoint] = { juce::jlimit (lo, hi, (float) (std::round (bar * 4.0) / 4.0)), moveAtY (e.position.y) };
        proc.setMovementCurve (v);
        dragMoved = true;
        repaint (174, autoTop(), 1090, 70);
        return;
    }
    if (drag == Curve)
    {
        // trace à main levée : chaque demi-mesure traversée prend la hauteur de la souris
        const float q = (float) (std::round (bar * 2.0) / 2.0), prev = (float) dragBar0;
        const float lo = juce::jmin (q, prev), hi = juce::jmax (q, prev);
        curveOrig.erase (std::remove_if (curveOrig.begin(), curveOrig.end(), [&] (const std::pair<float, float>& p)
                                         { return (p.first > lo + 1e-3f && p.first < hi - 1e-3f) || std::abs (p.first - q) < 1e-3f; }),
                         curveOrig.end());
        curveOrig.push_back ({ q, moveAtY (e.position.y) });
        std::sort (curveOrig.begin(), curveOrig.end());
        proc.setMovementCurve (curveOrig);
        dragBar0 = q;
        dragMoved = true;
        repaint (174, autoTop(), 1090, 70);
        return;
    }
    if (dragTrack < 0) return;
    if (! dragMoved && drag != Paint) proc.songUndoPoint();
    dragMoved = true;
    SongBlock nb = dragBlock;
    std::vector<SongBlock> base = dragOrig;
    if (drag == Paint)
    {
        const int a = (int) std::floor (juce::jmin (bar, dragBar0)), b = (int) std::floor (juce::jmax (bar, dragBar0)) + 1;
        nb.start = juce::jlimit (0, len - 1, a);
        nb.len = juce::jlimit (1, len - nb.start, b - a);
    }
    else
    {
        // le bloc d'origine sort de la piste (sauf copie), puis on le repose
        if (! dragCopy && selBlock >= 0)
        {
            base.clear();
            for (auto& x : dragOrig) if (! (x.start == dragBlock.start && x.len == dragBlock.len && x.slot == dragBlock.slot)) base.push_back (x);
        }
        const int end0 = dragBlock.start + dragBlock.len;
        if (drag == Move) nb.start = juce::jlimit (0, len - nb.len, dragBlock.start + (int) std::lround (bar - dragBar0));
        else if (drag == ResizeL) { nb.start = juce::jlimit (0, end0 - 1, (int) std::lround (bar)); nb.len = end0 - nb.start; }
        else if (drag == ResizeR) { const int e1 = juce::jlimit (nb.start + 1, len, (int) std::lround (bar)); nb.len = e1 - nb.start; }
    }
    auto v = overwrite (base, nb);
    proc.setBlocks (dragTrack, v);
    selTrack = dragTrack;
    selBlock = blockAt (dragTrack, nb.start);
    repaint();
}

void ArrangeView::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Loop && ! dragMoved)
    {
        // un clic sur la règle : on écoute à partir de là
        proc.setSongLoop (loopA0, loopB0);
        proc.setPreviewBar (std::floor (barAt (e.position.x)));
        if (! proc.preview.load() && ! proc.isHostPlaying()) status (U ("Tête de lecture placée : clique sur le bouton lecture (en haut à droite) pour écouter d'ici"));
    }
    else if (drag == Loop) status (U ("Boucle d'écoute : mesures ") + juce::String (proc.getSong().loopStart + 1) + "-" + juce::String (proc.getSong().loopEnd)
                                   + U (" (dans le plugin ; dans Ableton, c'est la boucle d'Ableton qui compte)"));
    drag = None;
    dragPoint = -1;
    dragTrack = -1;
    refresh();
}

void ArrangeView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int lane = laneAt (e.y);
    if (lane < 0 || e.x < 174) return;
    const double bar = barAt (e.position.x);
    if (blockAt (lane, bar) >= 0) return;
    const auto& bl = proc.getModel().parts[(size_t) lane].blocks;
    SongBlock nb;
    nb.start = (int) std::floor (bar);
    nb.slot = 0;
    int next = proc.getSong().length;
    for (auto& b : bl)
    {
        if (b.start + b.len <= nb.start) nb.slot = b.slot;   // la variante du bloc d'avant
        if (b.start > nb.start) next = juce::jmin (next, b.start);
    }
    nb.len = juce::jmax (1, juce::jmin (4, next - nb.start));
    editBlocks (lane, [nb] (std::vector<SongBlock>& v) { v = overwrite (v, nb); });
    selTrack = lane;
    selBlock = blockAt (lane, nb.start);
}

bool ArrangeView::keyPressed (const juce::KeyPress& k)
{
    if (selTrack < 0 || selBlock < 0) return false;
    const int t = selTrack, b = selBlock;
    const auto c = juce::CharacterFunctions::toUpperCase (k.getTextCharacter());
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        editBlocks (t, [b] (std::vector<SongBlock>& v) { if (b < (int) v.size()) v.erase (v.begin() + b); });
        selTrack = selBlock = -1;
        return true;
    }
    if (c >= 'A' && c <= 'H')
    {
        editBlocks (t, [b, c] (std::vector<SongBlock>& v) { if (b < (int) v.size()) { v[(size_t) b].slot = (int) (c - 'A'); v[(size_t) b].note = SongGen::noteFor (v[(size_t) b].slot, v[(size_t) b].transition); } });
        return true;
    }
    if (c == 'T')
    {
        editBlocks (t, [b] (std::vector<SongBlock>& v) { if (b < (int) v.size()) { v[(size_t) b].transition = ! v[(size_t) b].transition; v[(size_t) b].note = SongGen::noteFor (v[(size_t) b].slot, v[(size_t) b].transition); } });
        return true;
    }
    return false;
}

void ArrangeView::showBlockMenu (int t, int b, double bar)
{
    const auto& bl = proc.getModel().parts[(size_t) t].blocks;
    if (b < 0 || b >= (int) bl.size()) return;
    const auto blk = bl[(size_t) b];
    const int ver = proc.getSongVersion(), mver = proc.getModelVersion();
    juce::PopupMenu menu, var, vary;
    menu.addSectionHeader (trackName (t) + U (" · bloc ") + juce::String::charToString ((juce::juce_wchar) ('A' + blk.slot)) + U (" · mesures ")
                           + juce::String (blk.start + 1) + "-" + juce::String (blk.start + blk.len));
    for (int s = 0; s < kNumSlots; ++s) var.addItem (100 + s, juce::String::charToString ((juce::juce_wchar) ('A' + s)), true, s == blk.slot);
    menu.addSubMenu (U ("Variante"), var);
    vary.addItem (201, U ("Léger"));
    vary.addItem (202, U ("Moyen"));
    vary.addItem (203, U ("Fort"));
    menu.addSubMenu (U ("Varier (nouvelle variante tirée de celle-ci)"), vary);
    menu.addItem (300, U ("Transition (les boutons glissent depuis le bloc d'avant)"), true, blk.transition);
    const int cut = (int) std::lround (bar);
    menu.addItem (301, U ("Couper ici (mesure ") + juce::String (cut + 1) + ")", cut > blk.start && cut < blk.start + blk.len);
    menu.addItem (302, U ("Dupliquer après"));
    menu.addSeparator();
    menu.addItem (303, U ("Silence (retirer le bloc)"));
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, t, b, cut, ver, mver] (int r)
    {
        if (r <= 0 || proc.getSongVersion() != ver || proc.getModelVersion() != mver) return;
        if (r >= 100 && r < 100 + kNumSlots)
            editBlocks (t, [b, r] (std::vector<SongBlock>& v) { v[(size_t) b].slot = r - 100; v[(size_t) b].note = SongGen::noteFor (r - 100, v[(size_t) b].transition); });
        else if (r >= 201 && r <= 203)
        {
            static const float amounts[3] = { 0.25f, 0.5f, 0.85f };
            const int s = proc.doVaryBlock (t, b, amounts[r - 201]);
            if (s >= 0) status (U ("Bloc varié : il joue maintenant la variante ") + juce::String::charToString ((juce::juce_wchar) ('A' + s)));
            else status (U ("Impossible de varier ce bloc"));
        }
        else if (r == 300)
            editBlocks (t, [b] (std::vector<SongBlock>& v) { v[(size_t) b].transition = ! v[(size_t) b].transition; v[(size_t) b].note = SongGen::noteFor (v[(size_t) b].slot, v[(size_t) b].transition); });
        else if (r == 301)
            editBlocks (t, [b, cut] (std::vector<SongBlock>& v)
            {
                auto right = v[(size_t) b];
                right.start = cut;
                right.len = v[(size_t) b].start + v[(size_t) b].len - cut;
                right.transition = false;
                v[(size_t) b].len = cut - v[(size_t) b].start;
                v.insert (v.begin() + b + 1, right);
            });
        else if (r == 302)
        {
            const int len = proc.getSong().length;
            editBlocks (t, [b, len] (std::vector<SongBlock>& v)
            {
                auto c = v[(size_t) b];
                c.start += c.len;
                if (c.start >= len) return;
                c.len = juce::jmin (c.len, len - c.start);
                c.transition = false;
                v = overwrite (v, c);
            });
        }
        else if (r == 303) { editBlocks (t, [b] (std::vector<SongBlock>& v) { v.erase (v.begin() + b); }); selTrack = selBlock = -1; }
        repaint();
    });
}

void ArrangeView::showLaneMenu (int t, double bar)
{
    const auto& song = proc.getSong();
    const int ver = proc.getSongVersion(), mver = proc.getModelVersion();
    juce::PopupMenu menu, here, section, all;
    menu.addSectionHeader (trackName (t));
    const SongSection* sec = nullptr;
    if (bar >= 0)
    {
        for (int s = 0; s < kNumSlots; ++s) here.addItem (100 + s, juce::String::charToString ((juce::juce_wchar) ('A' + s)));
        menu.addSubMenu (U ("Bloc de 4 mesures ici"), here);
        for (auto& s : song.sections) if (bar >= s.start && bar < s.start + s.len) sec = &s;
        if (sec)
        {
            for (int s = 0; s < kNumSlots; ++s) section.addItem (200 + s, juce::String::charToString ((juce::juce_wchar) ('A' + s)));
            menu.addSubMenu (U ("Remplir la section ") + U (sec->name.c_str()), section);
        }
    }
    for (int s = 0; s < kNumSlots; ++s) all.addItem (300 + s, juce::String::charToString ((juce::juce_wchar) ('A' + s)));
    menu.addSubMenu (U ("Remplir tout le morceau"), all);
    menu.addItem (400, U ("Écrire cette piste selon les sections (Structure auto pour elle seule)"));
    menu.addSeparator();
    menu.addItem (401, U ("Vider la piste (elle se tait tout le morceau)"));
    const int a = sec ? sec->start : 0, l = sec ? sec->len : 0, start = (int) std::floor (juce::jmax (0.0, bar)), len = song.length;
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, t, a, l, start, len, ver, mver] (int r)
    {
        if (r <= 0 || proc.getSongVersion() != ver || proc.getModelVersion() != mver) return;
        auto mk = [] (int s, int n, int slot) { SongBlock b; b.start = s; b.len = n; b.slot = slot; b.note = SongGen::noteFor (slot, false); return b; };
        if (r >= 100 && r < 108) editBlocks (t, [&] (std::vector<SongBlock>& v) { v = overwrite (v, mk (start, juce::jmin (4, len - start), r - 100)); });
        else if (r >= 200 && r < 208) editBlocks (t, [&] (std::vector<SongBlock>& v) { v = overwrite (v, mk (a, l, r - 200)); });
        else if (r >= 300 && r < 308) editBlocks (t, [&] (std::vector<SongBlock>& v) { v.clear(); v.push_back (mk (0, len, r - 300)); });
        else if (r == 400) proc.doFillTrack (t);
        else if (r == 401) editBlocks (t, [] (std::vector<SongBlock>& v) { v.clear(); });
        selTrack = selBlock = -1;
        repaint();
    });
}

void ArrangeView::showSectionMenu (double bar)
{
    const auto& song = proc.getSong();
    int idx = -1;
    for (size_t i = 0; i < song.sections.size(); ++i)
        if (bar >= song.sections[i].start && bar < song.sections[i].start + song.sections[i].len) idx = (int) i;
    juce::PopupMenu menu, rename, add;
    for (int i = 0; i < 7; ++i) { rename.addItem (100 + i, U (kSectionNames[i])); add.addItem (200 + i, U (kSectionNames[i])); }
    if (idx >= 0)
    {
        menu.addSectionHeader (U (song.sections[(size_t) idx].name.c_str()));
        menu.addSubMenu (U ("Renommer en"), rename);
        menu.addItem (300, U ("Supprimer la section"));
    }
    else menu.addSubMenu (U ("Nouvelle section ici (8 mesures)"), add);
    menu.addSeparator();
    menu.addItem (301, U ("Refaire les sections (intro, montée, break, drop, sortie)"));
    const int start = (int) std::floor (bar), ver = proc.getSongVersion();
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, idx, start, ver] (int r)
    {
        if (r <= 0 || proc.getSongVersion() != ver) return;
        auto secs = proc.getSong().sections;
        if (r == 301) { proc.doSongSections(); repaint(); return; }
        proc.songUndoPoint();
        if (r >= 100 && r < 107 && idx >= 0) secs[(size_t) idx].name = kSectionNames[r - 100];
        else if (r == 300 && idx >= 0) secs.erase (secs.begin() + idx);
        else if (r >= 200 && r < 207)
        {
            int end = juce::jmin (proc.getSong().length, start + 8);
            for (auto& s : secs) if (s.start > start) end = juce::jmin (end, s.start);
            secs.push_back ({ start, juce::jmax (1, end - start), kSectionNames[r - 200] });
        }
        proc.setSections (secs);
        repaint();
    });
}

void ArrangeView::showRulerMenu (double bar)
{
    const auto& song = proc.getSong();
    juce::PopupMenu menu, len;
    static const int lengths[] = { 16, 32, 48, 64, 96, 128 };
    for (int i = 0; i < 6; ++i) len.addItem (100 + i, juce::String (lengths[i]) + U (" mesures"), true, song.length == lengths[i]);
    menu.addSubMenu (U ("Longueur du morceau"), len);
    menu.addItem (200, U ("Écouter à partir de la mesure ") + juce::String ((int) std::floor (bar) + 1));
    menu.addItem (201, U ("Enlever la boucle d'écoute"), song.loopEnd > song.loopStart);
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, bar] (int r)
    {
        if (r >= 100 && r < 106) { proc.setSongLength (lengths[r - 100]); refresh(); }
        else if (r == 200) { proc.setPreviewBar (std::floor (bar)); proc.preview.store (true); status (U ("Écoute à partir de la mesure ") + juce::String ((int) std::floor (bar) + 1)); }
        else if (r == 201) { proc.setSongLoop (0, 0); repaint(); }
    });
}

void ArrangeView::showAutoMenu (int point, double bar)
{
    juce::PopupMenu menu;
    if (point >= 0) menu.addItem (1, U ("Retirer ce point"));
    menu.addItem (2, U ("Refaire l'automation selon les sections"));
    menu.addItem (3, U ("Effacer l'automation (le bouton MOUVEMENT reprend la main)"), ! proc.getSong().movement.empty());
    juce::ignoreUnused (bar);
    const int ver = proc.getSongVersion();
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, point, ver] (int r)
    {
        if (r <= 0 || proc.getSongVersion() != ver) return;
        if (r == 2) { proc.doSongMovement(); repaint(); return; }
        proc.songUndoPoint();
        auto v = proc.getSong().movement;
        if (r == 1 && point >= 0 && point < (int) v.size()) v.erase (v.begin() + point);
        else if (r == 3) v.clear();
        proc.setMovementCurve (v);
        repaint();
    });
}
