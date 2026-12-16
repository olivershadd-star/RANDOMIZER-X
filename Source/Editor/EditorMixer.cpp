// RANDOMIZER X - ANKS Labs
// Interface : Table de mixage : tranches, bus, master
#include "EditorCommon.h"

// ====================================================================== table de mixage

MixerStrip::MixerStrip (RandomizerProcessor& p, int t) : proc (p), track (t)
{
    mini ("GRA", "EQLOW", -12, 12, true, U ("Graves (120 Hz) : double-clic = 0"));
    mini ("MED", "EQMID", -12, 12, true, U ("Médiums (1 kHz) : double-clic = 0"));
    mini ("AIG", "EQHIGH", -12, 12, true, U ("Aigus (6 kHz) : double-clic = 0"));
    mini ("BAS", "LOWCUT", 20, 500, false, U ("Coupe-bas : enlève le grave sous cette fréquence (tout à gauche = coupé)"));
    mini ("REV", "SENDA", 0, 1, false, U ("Envoi vers le bus A (réverbe)"));
    mini ("DLY", "SENDB", 0, 1, false, U ("Envoi vers le bus B (delay)"));
    mini ("POM", "DUCK", 0, 1, false, U ("Pompe : la piste se baisse sous le kick (sidechain)"));
    mini ("PAN", "PAN", -1, 1, true, U ("Pano : double-clic = centre"));
    minis[3]->s.setSkewFactorFromMidPoint (100.0);
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 18);
    fader.setTooltip (U ("Volume de la piste (automatisable dans Ableton : « Piste ") + juce::String (track + 1) + U (" - volume »). Double-clic = 0 dB, clic sur la valeur pour la taper."));
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, proc.volParamId (track), fader);
    fader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (fader);
    for (auto* b : { &muteBtn, &soloBtn })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a1c1c));
    muteBtn.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffff7a6b));
    soloBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a3514));
    soloBtn.setColour (juce::TextButton::textColourOnId, juce::Colour (0xffe8d84a));
    muteBtn.onClick = [this] { proc.setTrackMuted (track, muteBtn.getToggleState()); };
    soloBtn.onClick = [this] { proc.setTrackSolo (track, soloBtn.getToggleState()); };
    muteBtn.setTooltip (U ("Muet"));
    soloBtn.setTooltip (U ("Solo"));
    refresh();
}

MixerStrip::~MixerStrip() { attach.reset(); }

MiniSlider& MixerStrip::mini (const juce::String& label, const char* param, float lo, float hi, bool bipolar, const juce::String& tip)
{
    auto* m = minis.add (new MiniSlider());
    params.push_back (param);
    const juce::String pn (param);
    std::function<juce::String (double)> fmt = pn.startsWith ("EQ") ? fmtDb : (pn == "LOWCUT" ? fmtHz : (pn == "PAN" ? fmtPan : fmtPct));
    setupMini (*m, *this, label, lo, hi, pn == "LOWCUT" ? 20.0 : 0.0, bipolar, accent, fmt, tip);
    const char* prm = param;
    m->s.onValueChange = [this, m, prm] { proc.setOutParam (track, prm, (float) m->s.getValue()); };
    return *m;
}

void MixerStrip::refresh()
{
    auto& m = proc.getModel();
    present = track < (int) m.parts.size();
    setVisible (present);
    if (! present) return;
    auto& pt = m.parts[(size_t) track];
    role = juce::jmax (0, roleIndex (pt.role));
    for (int i = 0; i < minis.size(); ++i)
    {
        minis[i]->s.setColour (juce::Slider::trackColourId, i == 6 ? violet : roleColour (role));
        if (! minis[i]->s.isMouseButtonDown()) minis[i]->s.setValue (proc.getOutParam (track, params[(size_t) i]), juce::dontSendNotification);
    }
    muteBtn.setToggleState (pt.mute, juce::dontSendNotification);
    soloBtn.setToggleState (pt.solo, juce::dontSendNotification);
    repaint();
}

void MixerStrip::tick()
{
    if (! present) return;
    const float l = std::max (proc.getTrackMeter (track, 0), ml * 0.82f), r = std::max (proc.getTrackMeter (track, 1), mr * 0.82f);
    if (std::abs (l - ml) > 0.002f || std::abs (r - mr) > 0.002f) { ml = l; mr = r; repaint (36, fader.getY(), 22, fader.getHeight()); }
}

void MixerStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    const auto col = roleColour (role);
    g.setColour (panel);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (line2);
    g.drawRoundedRectangle (b, 8.0f, 1.0f);
    g.setColour (col);
    g.fillRoundedRectangle (b.withHeight (4.0f), 2.0f);
    g.setColour (text);
    g.setFont (font (11.0f, true));
    g.drawText (U (kRoleNames[(size_t) role]), 0, 8, getWidth(), 14, juce::Justification::centred, true);
    g.setColour (dim);
    g.setFont (font (9.5f));
    g.drawText (U ("piste ") + juce::String (track + 1), 0, 21, getWidth(), 12, juce::Justification::centred);
    paintMinis (g, minis);
    g.setColour (line2);
    g.fillRect (6, 88, getWidth() - 12, 1);
    g.fillRect (6, 160, getWidth() - 12, 1);
    drawFaderScale (g, fader, 4, 8);
    const int top = fader.getY() + 7, h = fader.getHeight() - 18 - 14;
    drawMeter (g, { 40.0f, (float) top, 5.0f, (float) h }, ml);
    drawMeter (g, { 47.0f, (float) top, 5.0f, (float) h }, mr);
}

void MixerStrip::resized()
{
    static const int ys[8] = { 40, 56, 72, 94, 112, 128, 144, 166 };
    for (int i = 0; i < minis.size(); ++i) minis[i]->s.setBounds (26, ys[i], getWidth() - 30, 14);
    fader.setBounds (2, 190, 36, getHeight() - 190 - 32);
    muteBtn.setBounds (4, getHeight() - 28, 24, 22);
    soloBtn.setBounds (getWidth() - 28, getHeight() - 28, 24, 22);
}

// ---------------------------------------------------------------- bus A et B
BusStrip::BusStrip (RandomizerProcessor& p, int b) : proc (p), bus (b)
{
    fader.setRange (-60.0, 6.0, 0.1);
    fader.setSkewFactorFromMidPoint (-12.0);
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 18);
    fader.textFromValueFunction = [] (double v) { return v <= -59.9 ? juce::String ("-inf") : juce::String (v, 1); };
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.onValueChange = [this] { proc.setBusLevel (bus, (float) fader.getValue()); };
    fader.setTooltip (U (bus == 0 ? "Retour de la réverbe (bus A)" : "Retour du delay (bus B)"));
    addAndMakeVisible (fader);
    refresh();
}

void BusStrip::refresh()
{
    const auto& m = proc.getModel();
    const std::string type = m.buses[(size_t) bus].type;
    std::vector<std::tuple<juce::String, juce::String, juce::String>> want;   // réglage, étiquette, aide
    if (type == "REVERB2") { want = { { "Room Size", "TAI", U ("Taille de la salle") }, { "Decay Time", "DUR", U ("Durée de la réverbe") }, { "HF Damping", "AMO", U ("Amorti des aigus") } }; kind = U ("Réverbe"); }
    else if (type == "REVERB") { want = { { "SIZE", "TAI", U ("Taille") }, { "DAMP", "AMO", U ("Amorti des aigus") }, { "WIDTH", "LAR", U ("Largeur") } }; kind = U ("Réverbe"); }
    else { want = { { "TIME", "TPS", U ("Temps (calé sur le tempo)") }, { "FDBK", "REI", U ("Réinjection : nombre de répétitions") }, { "TONE", "TON", U ("Couleur des répétitions") } }; kind = type == "DUBDELAY" ? U ("Delay dub") : juce::String ("Delay"); }
    if (minis.size() != (int) want.size() || params.empty() || params[0] != std::get<0> (want[0]))
    {
        minis.clear();
        params.clear();
        auto* d = findModule (type);
        for (auto& [prm, lab, tip] : want)
        {
            const int k = d ? d->param (prm.toStdString()) : -1;
            if (k < 0) continue;
            const auto& pd = d->params[(size_t) k];
            auto* ms = minis.add (new MiniSlider());
            params.push_back (prm);
            std::vector<const char*> choices = pd.choices;
            const float mn = pd.min;
            setupMini (*ms, *this, lab, pd.min, pd.max, pd.def, false, bus == 0 ? juce::Colour (0xff8fb3ff) : juce::Colour (0xff7fd6c2),
                       [choices, mn] (double v) { if (! choices.empty()) return juce::String (choices[(size_t) juce::jlimit (0, (int) choices.size() - 1, (int) std::lround (v - mn))]); return juce::String (v, 2); },
                       tip);
            if (pd.steps > 0) ms->s.setRange (pd.min, pd.max, 1.0);
            const juce::String pname = prm;
            ms->s.onValueChange = [this, ms, pname] { proc.setBusParam (bus, pname.toRawUTF8(), (float) ms->s.getValue()); };
        }
        resized();
    }
    for (int i = 0; i < minis.size(); ++i)
        if (! minis[i]->s.isMouseButtonDown()) minis[i]->s.setValue (proc.getBusParam (bus, params[(size_t) i].toRawUTF8()), juce::dontSendNotification);
    if (! fader.isMouseButtonDown()) fader.setValue (proc.getBusLevel (bus), juce::dontSendNotification);
    repaint();
}

void BusStrip::tick()
{
    const float v = std::max (proc.getBusMeter (bus), meter * 0.82f);
    if (std::abs (v - meter) > 0.002f) { meter = v; repaint (36, fader.getY(), 22, fader.getHeight()); }
}

void BusStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff17181d));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (line2);
    g.drawRoundedRectangle (b, 8.0f, 1.0f);
    g.setColour (juce::Colour (0xff8a8f9c));
    g.fillRoundedRectangle (b.withHeight (4.0f), 2.0f);
    g.setColour (text);
    g.setFont (font (11.0f, true));
    g.drawText (bus == 0 ? "Bus A" : "Bus B", 0, 8, getWidth(), 14, juce::Justification::centred);
    g.setColour (dim);
    g.setFont (font (9.5f));
    g.drawText (kind, 0, 21, getWidth(), 12, juce::Justification::centred);
    paintMinis (g, minis);
    drawFaderScale (g, fader, 4, 8);
    const int top = fader.getY() + 7, h = fader.getHeight() - 18 - 14;
    drawMeter (g, { 42.0f, (float) top, 8.0f, (float) h }, meter);
}

void BusStrip::resized()
{
    for (int i = 0; i < minis.size(); ++i) minis[i]->s.setBounds (26, 40 + i * 16, getWidth() - 30, 14);
    fader.setBounds (2, 190, 36, getHeight() - 190 - 32);
}

// ---------------------------------------------------------------- master
MasterStrip::MasterStrip (RandomizerProcessor& p) : proc (p)
{
    setupMini (glue, *this, "COLLE", 0, 1, 0.4, false, accent, fmtPct, U ("Colle : compression douce du mix (le rack sonne plus soudé)"));
    setupMini (ceiling, *this, "PLAF.", -6, 0, -0.3, false, accent, fmtDb, U ("Plafond : le niveau maximum du mix, jamais dépassé"));
    glue.s.onValueChange = [this] { proc.setGlue ((float) glue.s.getValue()); };
    ceiling.s.onValueChange = [this] { proc.setCeiling ((float) ceiling.s.getValue()); };
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    fader.setTooltip (U ("Volume général (automatisable)"));
    attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "master", fader);
    fader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (fader);
    refresh();
}

MasterStrip::~MasterStrip() { attach.reset(); }

void MasterStrip::refresh()
{
    const auto& m = proc.getModel();
    if (! glue.s.isMouseButtonDown()) glue.s.setValue (m.glue, juce::dontSendNotification);
    if (! ceiling.s.isMouseButtonDown()) ceiling.s.setValue (m.ceiling, juce::dontSendNotification);
}

void MasterStrip::tick()
{
    ml = std::max (proc.getMasterMeter (0), ml * 0.82f);
    mr = std::max (proc.getMasterMeter (1), mr * 0.82f);
    gr = proc.getGainReduction();
    lufs = lufs * 0.8f + 0.2f * proc.getLoudness();
    repaint();
}

void MasterStrip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (panel);
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (juce::Colour (0xff3a2c14));
    g.drawRoundedRectangle (b, 10.0f, 1.0f);
    g.setColour (accent);
    g.fillRoundedRectangle (b.withHeight (4.0f), 2.0f);
    g.setFont (titleFont (14.0f));
    g.drawText ("MASTER", 0, 10, getWidth(), 18, juce::Justification::centred);
    g.setFont (font (8.5f, true));
    g.setColour (dim);
    g.drawText ("COLLE", 8, glue.s.getY() - 12, 60, 11, juce::Justification::centredLeft);
    g.drawText (U ("PLAFOND ") + juce::String (ceiling.s.getValue(), 1) + " dB", 8, ceiling.s.getY() - 12, getWidth() - 16, 11, juce::Justification::centredLeft);
    // réduction de gain
    g.drawText (U ("RÉDUCTION"), 8, 112, 80, 11, juce::Justification::centredLeft);
    auto grb = juce::Rectangle<float> (8.0f, 126.0f, (float) getWidth() - 16.0f, 6.0f);
    g.setColour (juce::Colour (0xff1c1e24));
    g.fillRoundedRectangle (grb, 3.0f);
    const float frac = juce::jlimit (0.0f, 1.0f, -gr / 12.0f);
    g.setColour (juce::Colour (0xffe5c24a));
    g.fillRoundedRectangle (grb.withLeft (grb.getRight() - grb.getWidth() * frac), 3.0f);
    g.setColour (soft);
    g.setFont (font (10.0f));
    g.drawText (juce::String (gr, 1) + " dB", 8, 134, getWidth() - 16, 12, juce::Justification::centredRight);
    // vumètres + LUFS
    drawFaderScale (g, fader, 6, 8);
    const int top = fader.getY() + 7, h = fader.getHeight() - 18 - 14;
    drawMeter (g, { (float) getWidth() - 36.0f, (float) top, 10.0f, (float) h }, ml);
    drawMeter (g, { (float) getWidth() - 22.0f, (float) top, 10.0f, (float) h }, mr);
    g.setColour (text);
    g.setFont (font (16.0f, true));
    g.drawText (lufs <= -69.0f ? juce::String ("-") : juce::String (lufs, 1), 0, getHeight() - 44, getWidth(), 20, juce::Justification::centred);
    g.setColour (dim);
    g.setFont (font (9.5f));
    g.drawText ("LUFS", 0, getHeight() - 24, getWidth(), 14, juce::Justification::centred);
}

void MasterStrip::resized()
{
    glue.s.setBounds (8, 52, getWidth() - 16, 14);
    ceiling.s.setBounds (8, 88, getWidth() - 16, 14);
    fader.setBounds (4, 160, 48, getHeight() - 160 - 52);
}
