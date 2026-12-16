// RANDOMIZER X - ANKS Labs
// Interface : Look, boutons à icône, barres de segments
#include "EditorCommon.h"

// ====================================================================== look
RRLook::RRLook()
{
    regular = juce::Typeface::createSystemTypefaceFor (FontData::InterRegular_ttf, (size_t) FontData::InterRegular_ttfSize);
    semi = juce::Typeface::createSystemTypefaceFor (FontData::InterSemiBold_ttf, (size_t) FontData::InterSemiBold_ttfSize);
    title = juce::Typeface::createSystemTypefaceFor (FontData::SpaceGroteskBold_ttf, (size_t) FontData::SpaceGroteskBold_ttfSize);
    theLook = this;

    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::buttonColourId, panel2);
    setColour (juce::TextButton::buttonOnColourId, cell2);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, accent);
    setColour (juce::ComboBox::backgroundColourId, panel2);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::PopupMenu::backgroundColourId, panel2);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, cell2);
    setColour (juce::PopupMenu::highlightedTextColourId, accent);
    setColour (juce::PopupMenu::headerTextColourId, dim);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, soft);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::backgroundColourId, cell);
    setColour (juce::Slider::thumbColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, panel2);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, line);
    setColour (juce::ScrollBar::thumbColourId, cell2.brighter (0.2f));
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.4f));
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::TextEditor::backgroundColourId, cell);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::AlertWindow::backgroundColourId, panel2);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::BubbleComponent::backgroundColourId, panel2);
    setColour (juce::BubbleComponent::outlineColourId, line);
}

RRLook::~RRLook() { if (theLook == this) theLook = nullptr; }

juce::Typeface::Ptr RRLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() && regular)
        return f.isBold() && semi ? semi : regular;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void RRLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float sw = juce::jmax (2.5f, r * 0.15f);
    const float ra = r * 0.8f;
    juce::PathStrokeType st (sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path track, val;
    track.addCentredArc (c.x, c.y, ra, ra, 0, start, end, true);
    g.setColour (cell2);
    g.strokePath (track, st);
    const float ang = start + pos * (end - start);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float from = bipolar ? (start + end) * 0.5f : start;
    if (std::abs (ang - from) > 0.01f)
    {
        val.addCentredArc (c.x, c.y, ra, ra, 0, juce::jmin (from, ang), juce::jmax (from, ang), true);
        g.setColour (s.findColour (juce::Slider::trackColourId));
        g.strokePath (val, st);
    }
    // Aiguille blanche : réglage de base. Le repère violet suit la valeur jouée.
    const double live = (double) s.getProperties().getWithDefault ("modulatedPosition", -1.0);
    if (live >= 0.0)
    {
        const float rm = r * 0.98f;
        const float actual = start + (float) live * (end - start);
        g.setColour (violet);
        if (std::abs (actual - ang) > 0.01f)
        {
            juce::Path mp;
            mp.addCentredArc (c.x, c.y, rm, rm, 0, juce::jmin (ang, actual), juce::jmax (ang, actual), true);
            g.strokePath (mp, juce::PathStrokeType (juce::jmax (1.8f, sw * 0.6f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.fillEllipse (c.x + rm * std::sin (actual) - 2.0f, c.y - rm * std::cos (actual) - 2.0f, 4.0f, 4.0f);
    }
    g.setColour (cell2.brighter (0.05f));
    g.fillEllipse (juce::Rectangle<float> (ra * 1.1f, ra * 1.1f).withCentre (c));
    const juce::Point<float> tip (c.x + ra * 0.5f * std::sin (ang), c.y - ra * 0.5f * std::cos (ang));
    g.setColour (text);
    g.drawLine ({ c, tip }, juce::jmax (1.8f, sw * 0.7f));
}

void RRLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& s)
{
    const auto col = s.findColour (juce::Slider::trackColourId);
    if (style == juce::Slider::LinearVertical)
    {
        // fader : rainure + poignée
        const float gx = (float) x + (float) w * 0.5f;
        g.setColour (juce::Colour (0xff0f1013));
        g.fillRoundedRectangle (gx - 2.0f, (float) y, 4.0f, (float) h, 2.0f);
        auto thumb = juce::Rectangle<float> (juce::jmin (26.0f, (float) w - 2.0f), 14.0f).withCentre ({ gx, pos });
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (thumb.translated (0, 2), 3.0f);
        g.setColour (s.isMouseOverOrDragging() ? juce::Colours::white : juce::Colour (0xffd9dce3));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (bg);
        g.fillRect (thumb.reduced (4.0f, 6.0f));
        return;
    }
    const bool mini = (bool) s.getProperties().getWithDefault ("mini", false);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float th = mini ? 5.0f : 4.0f;
    auto r = juce::Rectangle<float> ((float) x, (float) y + ((float) h - th) * 0.5f, (float) w, th);
    g.setColour (cell2);
    g.fillRoundedRectangle (r, th * 0.5f);
    const float zero = bipolar ? r.getCentreX() : r.getX();
    g.setColour (col);
    g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (zero, pos), r.getY(), std::abs (pos - zero), th), th * 0.5f);
    if (bipolar) { g.setColour (line.brighter (0.2f)); g.fillRect (r.getCentreX() - 0.5f, r.getY() - 2.0f, 1.0f, th + 4.0f); }
    if (! mini)
    {
        g.setColour (s.isMouseOverOrDragging() ? juce::Colours::white : text);
        g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ pos, r.getCentreY() }));
    }
    else if (s.isMouseOverOrDragging())
    {
        g.setColour (text);
        g.fillRect (pos - 1.0f, r.getY() - 2.0f, 2.0f, th + 4.0f);
    }
}

void RRLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
    if (! b.isEnabled()) c = c.withMultipliedAlpha (0.5f);
    else if (down) c = c.brighter (0.15f);
    else if (over) c = c.brighter (0.07f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 7.0f);
    if (! b.getToggleState() && base == panel2)
    {
        g.setColour (line);
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
    }
}

juce::Font RRLook::getTextButtonFont (juce::TextButton&, int h) { return font (juce::jlimit (11.0f, 14.0f, (float) h * 0.42f), true); }

void RRLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    juce::Path p;
    const float cx = (float) w - 16.0f, cy = (float) h * 0.5f;
    p.startNewSubPath (cx - 4.0f, cy - 2.0f);
    p.lineTo (cx, cy + 2.0f);
    p.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (dim);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font RRLook::getComboBoxFont (juce::ComboBox& b) { return font (juce::jlimit (11.0f, 14.0f, (float) b.getHeight() * 0.42f), true); }
void RRLook::positionComboBoxText (juce::ComboBox& b, juce::Label& l) { l.setBounds (6, 0, b.getWidth() - 28, b.getHeight()); l.setFont (getComboBoxFont (b)); }
juce::Font RRLook::getPopupMenuFont() { return font (14.0f); }
juce::Font RRLook::getLabelFont (juce::Label& l) { return font (l.getFont().getHeight(), l.getFont().isBold()); }

juce::Label* RRLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (11.0f, true));
    l->setColour (juce::Label::textColourId, soft);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

// ====================================================================== bouton à icône, segments
IconButton::IconButton (Icon i, juce::String letter) : juce::Button ({}), icon (i), text (std::move (letter)) {}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    juce::Colour fill = on ? onColour.withAlpha (0.2f) : cell;
    if (! isEnabled()) fill = fill.withMultipliedAlpha (0.5f);
    else if (down) fill = fill.brighter (0.15f);
    else if (over) fill = fill.brighter (0.08f);
    if (round)
    {
        g.setColour (fill.withAlpha (on ? 0.3f : 0.0f));
        g.fillEllipse (r);
        g.setColour (onColour);
        g.drawEllipse (r.reduced (1.0f), 2.0f);
    }
    else
    {
        g.setColour (fill);
        g.fillRoundedRectangle (r, 6.0f);
    }
    const juce::Colour c = round ? onColour : (on ? onColour : (over ? ::text : soft));
    if (icon == Letter)
    {
        g.setColour (c);
        g.setFont (font (11.5f, true));
        g.drawText (text, getLocalBounds(), juce::Justification::centred);
    }
    else drawIcon (g, icon, r, c, on);
}

SegmentBar::SegmentBar (juce::StringArray l) : labels (std::move (l)), enabled ((size_t) labels.size(), true) {}

void SegmentBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    const float w = (r.getWidth() - 4.0f) / (float) juce::jmax (1, labels.size());
    for (int i = 0; i < labels.size(); ++i)
    {
        auto s = juce::Rectangle<float> (r.getX() + 2.0f + w * (float) i, r.getY() + 2.0f, w, r.getHeight() - 4.0f);
        if (i == selected)
        {
            g.setColour (cell2);
            g.fillRoundedRectangle (s, 6.0f);
        }
        g.setColour (! enabled[(size_t) i] ? dim.withAlpha (0.45f) : (i == selected ? accent : soft));
        g.setFont (font (juce::jlimit (10.5f, 13.0f, s.getHeight() * 0.42f), i == selected));
        g.drawText (labels[i], s, juce::Justification::centred);
    }
}

void SegmentBar::mouseDown (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, labels.size() - 1, (int) ((float) e.x / ((float) getWidth() / (float) juce::jmax (1, labels.size()))));
    if (! enabled[(size_t) i]) { if (onDisabledClick) onDisabledClick (i); return; }
    if (i == selected) return;
    selected = i;
    repaint();
    if (onChange) onChange (i);
}
