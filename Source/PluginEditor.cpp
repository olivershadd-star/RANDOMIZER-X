// RANDOMIZER X - ANKS Labs
#include "PluginEditor.h"

#include <FontData.h>

using namespace rr;

namespace
{
// couleurs de la maquette 0.8.0
const juce::Colour bg (0xff121317), bar (0xff16171c), panel (0xff1a1c22), panel2 (0xff1e2027), cell (0xff22252d), cell2 (0xff2a2d36),
                   line (0xff2e313b), line2 (0xff23252d), text (0xffe7e8ec), dim (0xff9a9eaa), soft (0xffc9ccd4), accent (0xfff0a030), violet (0xffa678e0);

juce::Colour roleColour (int r)
{
    static const juce::uint32 c[13] = { 0xffe5533d, 0xffe98a3a, 0xffe9a83a, 0xffd9c84a, 0xffb5cc4a, 0xff5cc47a, 0xff3fb8b0,
                                        0xff4a9be8, 0xff7a7ff0, 0xffa678e0, 0xffc46ad0, 0xff9d7fb8, 0xffd0608f };
    return juce::Colour (c[(size_t) juce::jlimit (0, 12, r)]);
}

juce::Colour familyColour (const std::string& cat)
{
    if (cat == "Sequenceurs") return juce::Colour (0xff5b8def);
    if (cat == "Sources" || cat == "Batteries") return juce::Colour (0xffe8a33d);
    if (cat == "Filtres") return juce::Colour (0xffd4624a);
    if (cat == "Modulation") return violet;
    if (cat == "Effets") return juce::Colour (0xff3fb59a);
    return juce::Colour (0xff8a8f9c);
}

RRLook* theLook = nullptr;

juce::Font font (float h, bool bold = false)
{
    if (theLook && (bold ? theLook->semi : theLook->regular)) return juce::Font (juce::FontOptions (bold ? theLook->semi : theLook->regular).withHeight (h));
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}
juce::Font titleFont (float h)
{
    if (theLook && theLook->title) return juce::Font (juce::FontOptions (theLook->title).withHeight (h));
    return font (h, true);
}
juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

// Motif d'une piste pour la ligne : 16 pas au plus (0 rien, 0.6 coup, 1 accent)
struct Pattern { std::vector<float> v; int len = 0; double stepLen16 = 1.0; };
Pattern patternOf (const Model& m, int pi, int slot, int module = -1)
{
    Pattern p;
    if (pi < 0 || pi >= (int) m.parts.size()) return p;
    const auto& pt = m.parts[(size_t) pi];
    const int nm = module >= 0 ? module : pt.noteModule;
    if (nm < 0 || nm >= (int) m.modules.size()) return p;
    const auto& ms = m.modules[(size_t) nm];
    auto* d = findModule (ms.type);
    if (! d) return p;
    std::vector<float> data = ms.data, prm = ms.p;
    for (size_t k = 0; k < pt.modules.size(); ++k)
        if (pt.modules[k] == nm && slot >= 0 && slot < kNumSlots)
        {
            const auto& sl = pt.slots[(size_t) slot];
            if (k < sl.data.size() && ! sl.data[k].empty()) data = sl.data[k];
            if (k < sl.p.size() && sl.p[k].size() == prm.size()) prm = sl.p[k];
        }
    auto param = [&] (const char* n, float def) { const int k = d->param (n); return k >= 0 && k < (int) prm.size() ? prm[(size_t) k] : def; };
    p.stepLen16 = divFactor ((int) std::lround (param ("DIV", 0)));
    if (ms.type == "TRIGSEQ" && ! data.empty())
    {
        p.len = juce::jlimit (1, 64, (int) data[0]);
        for (int i = 0; i < p.len; ++i)
        {
            const float x = (size_t) i + 1 < data.size() ? data[(size_t) i + 1] : 0.0f;
            const bool cond = (size_t) (65 + i) < data.size() && data[(size_t) (65 + i)] > 0.0f;   // coup conditionnel (1.2.0) : plus pâle
            p.v.push_back (x <= 0 ? 0.0f : (cond ? 0.3f : (x > 0.85f ? 1.0f : 0.6f)));
        }
    }
    else if (ms.type == "TURING" || ms.type == "ARP")
    {
        // motif qui change tout seul (registre qui mute, arpège) : tous les pas, pâles
        p.len = ms.type == "TURING" ? juce::jlimit (2, 16, (int) std::lround (param ("LENGTH", 8))) : 16;
        const float dens = param ("DENS", 1.0f);
        for (int i = 0; i < p.len; ++i) p.v.push_back (dens > 0.05f ? 0.3f : 0.0f);
    }
    else if (ms.type == "STEPSEQ" && ! data.empty())
    {
        p.len = juce::jlimit (1, 64, (int) data[0]);
        auto at = [&] (int i, int f) { const size_t k = 1 + (size_t) i * 4 + (size_t) f; return k < data.size() ? data[k] : 0.0f; };
        for (int i = 0; i < p.len; ++i) p.v.push_back (at (i, 0) > 0.5f ? (at (i, 2) > 0.5f ? 1.0f : 0.6f) : 0.0f);
    }
    else if (ms.type == "EUCLID")
    {
        const int steps = juce::jlimit (2, 32, (int) std::lround (param ("STEPS", 16)));
        const int hits = juce::jlimit (0, steps, (int) std::lround (param ("HITS", 4)));
        const int rot = (int) std::lround (param ("ROT", 0));
        p.len = steps;
        for (int i = 0; i < std::min (16, steps); ++i)
        {
            const int k = ((i + rot) % steps + steps) % steps;
            p.v.push_back (hits > 0 && ((k * hits) % steps) < hits ? 0.6f : 0.0f);
        }
    }
    else if (ms.type == "RANDOM" && data.size() >= 33)
    {
        p.len = juce::jlimit (1, 16, (int) data[0]);
        for (int i = 0; i < p.len; ++i) p.v.push_back (data[(size_t) (2 + i * 2)] > 0.5f ? 0.6f : 0.0f);
    }
    return p;
}

void drawIcon (juce::Graphics& g, IconButton::Icon icon, juce::Rectangle<float> r, juce::Colour c, bool on)
{
    g.setColour (c);
    const auto cx = r.getCentreX(), cy = r.getCentreY();
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    juce::PathStrokeType st (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    switch (icon)
    {
        case IconButton::Dice:
        {
            auto q = juce::Rectangle<float> (s * 0.5f, s * 0.5f).withCentre ({ cx, cy });
            g.drawRoundedRectangle (q, s * 0.1f, 1.5f);
            const float d = s * 0.065f;
            for (auto pt : { juce::Point<float> (-0.13f, -0.13f), juce::Point<float> (0.13f, 0.13f), juce::Point<float> (0, 0) })
                g.fillEllipse (cx + pt.x * s - d, cy + pt.y * s - d, d * 2, d * 2);
            break;
        }
        case IconButton::Lock:
        {
            auto body = juce::Rectangle<float> (s * 0.42f, s * 0.3f).withCentre ({ cx, cy + s * 0.08f });
            g.drawRoundedRectangle (body, 1.5f, 1.5f);
            juce::Path sh;
            sh.addCentredArc (cx, body.getY(), s * 0.12f, s * 0.14f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (sh, st);
            break;
        }
        case IconButton::Glide:
        {
            juce::Path p;
            p.startNewSubPath (cx - s * 0.28f, cy + s * 0.12f);
            p.cubicTo (cx - s * 0.08f, cy + s * 0.12f, cx - s * 0.08f, cy - s * 0.14f, cx + s * 0.02f, cy - s * 0.14f);
            p.cubicTo (cx + s * 0.12f, cy - s * 0.14f, cx + s * 0.12f, cy + s * 0.12f, cx + s * 0.28f, cy + s * 0.12f);
            g.strokePath (p, st);
            break;
        }
        case IconButton::Knobs:
        {
            g.drawEllipse (juce::Rectangle<float> (s * 0.42f, s * 0.42f).withCentre ({ cx, cy }), 1.5f);
            g.setColour (accent);
            g.drawLine (cx, cy, cx + s * 0.12f, cy - s * 0.12f, 1.8f);
            break;
        }
        case IconButton::Undo:
        {
            juce::Path p;
            p.startNewSubPath (cx - s * 0.08f, cy - s * 0.2f);
            p.lineTo (cx - s * 0.24f, cy - s * 0.06f);
            p.lineTo (cx - s * 0.08f, cy + s * 0.08f);
            p.startNewSubPath (cx - s * 0.22f, cy - s * 0.06f);
            p.lineTo (cx + s * 0.06f, cy - s * 0.06f);
            p.addCentredArc (cx + s * 0.06f, cy + s * 0.08f, s * 0.14f, s * 0.14f, 0, 0, juce::MathConstants<float>::pi, false);
            g.strokePath (p, st);
            break;
        }
        case IconButton::Play:
        {
            if (on) g.fillRect (juce::Rectangle<float> (s * 0.24f, s * 0.24f).withCentre ({ cx, cy }));
            else
            {
                juce::Path p;
                p.addTriangle (cx - s * 0.1f, cy - s * 0.15f, cx - s * 0.1f, cy + s * 0.15f, cx + s * 0.16f, cy);
                g.fillPath (p);
            }
            break;
        }
        case IconButton::More:
        {
            const float d = s * 0.05f;
            for (int i = -1; i <= 1; ++i) g.fillEllipse (cx + (float) i * s * 0.16f - d, cy - d, d * 2, d * 2);
            break;
        }
        default: break;
    }
}
}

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

static void updateModulationIndicator (RandomizerProcessor& proc, juce::Slider& knob, int module, int param)
{
    if (! knob.isShowing()) return;
    const auto value = proc.getModulatedKnob (module, param);
    const double position = std::isfinite (value) ? knob.valueToProportionOfLength (value) : -1.0;
    auto& props = knob.getProperties();
    if (std::abs (position - (double) props.getWithDefault ("modulatedPosition", -1.0)) < 0.001) return;
    props.set ("modulatedPosition", position);
    knob.repaint();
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

// ====================================================================== table de mixage
namespace
{
void setupMini (MiniSlider& m, juce::Component& parent, const juce::String& label, float lo, float hi, double def, bool bipolar, juce::Colour col,
                std::function<juce::String (double)> fmt, const juce::String& tip)
{
    m.label = label;
    m.s.setRange (lo, hi, 0.0);
    m.s.getProperties().set ("mini", true);
    m.s.getProperties().set ("bipolar", bipolar);
    m.s.setColour (juce::Slider::trackColourId, col);
    m.s.textFromValueFunction = std::move (fmt);
    m.s.setTooltip (tip);
    m.s.setPopupDisplayEnabled (true, false, nullptr);
    m.s.setDoubleClickReturnValue (true, def);
    parent.addAndMakeVisible (m.s);
}

juce::String fmtDb (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
juce::String fmtPct (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; }
juce::String fmtHz (double v) { return v <= 25.0 ? U ("coupé") : juce::String (juce::roundToInt (v)) + " Hz"; }
juce::String fmtPan (double v) { return std::abs (v) < 0.02 ? U ("centre") : (v < 0 ? "G " : "D ") + juce::String (juce::roundToInt (std::abs (v) * 100.0)); }

void drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float peak)
{
    g.setColour (juce::Colour (0xff1c1e24));
    g.fillRoundedRectangle (r, 2.0f);
    const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
    const float lvl = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
    if (lvl <= 0) return;
    auto f = r.withTop (r.getBottom() - r.getHeight() * lvl);
    juce::ColourGradient grad (juce::Colour (0xff4cc27a), r.getX(), r.getBottom(), juce::Colour (0xffe5533d), r.getX(), r.getY(), false);
    grad.addColour (0.70, juce::Colour (0xff4cc27a));
    grad.addColour (0.86, juce::Colour (0xffe5c24a));
    g.setGradientFill (grad);
    g.fillRoundedRectangle (f, 2.0f);
}

void drawFaderScale (juce::Graphics& g, const juce::Slider& f, int x, int w)
{
    g.setColour (line);
    for (double db : { 6.0, 0.0, -6.0, -12.0, -24.0, -48.0 })
    {
        if (db < f.getMinimum() || db > f.getMaximum()) continue;
        const float y = (float) f.getY() + (float) f.getPositionOfValue (db);
        g.fillRect ((float) x, y, (float) w, std::abs (db) < 0.01 ? 1.5f : 1.0f);
    }
}

void paintMinis (juce::Graphics& g, const juce::OwnedArray<MiniSlider>& minis)
{
    g.setFont (font (8.5f, true));
    g.setColour (dim);
    for (auto* m : minis)
        g.drawText (m->label, m->s.getX() - 24, m->s.getY(), 22, m->s.getHeight(), juce::Justification::centredLeft);
}
}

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

// ====================================================================== éditeur
namespace
{
// Les 4 boutons clés d'une piste : les réglages qui changent le plus le son
std::vector<std::pair<int, int>> pickKeyParams (const Model& m, int pi)
{
    std::vector<std::pair<int, int>> out;
    if (pi < 0 || pi >= (int) m.parts.size()) return out;
    static const char* const prio[] = { "CUTOFF", "HARMO", "TIMBRE", "MORPH", "CUT", "RES", "DECAY", "BRIGHT", "POSITION", "DENSITY", "WARP", "DETUNE",
                                        "FMAMT", "INDEX", "TONE", "DRIVE", "ENV", "SIZE", "SCATTER", "FEEDBACK", "AMOUNT", "SYNC", "COLOR", "MIX", "LEVEL" };
    auto ok = [&] (int mi) { auto* d = findModule (m.modules[(size_t) mi].type); return d && d->category != "Sequenceurs" && d->category != "Modulation" && d->type != "OUT"; };
    auto has = [&] (int mi, int k) { for (auto& e : out) if (e.first == mi && e.second == k) return true; return false; };
    for (auto* n : prio)
        for (int mi : m.parts[(size_t) pi].modules)
        {
            if (out.size() >= 4) return out;
            if (! ok (mi)) continue;
            auto* d = findModule (m.modules[(size_t) mi].type);
            const int k = d->param (n);
            if (k < 0 || ! modulatable (d->params[(size_t) k]) || has (mi, k)) continue;
            out.push_back ({ mi, k });
            break;
        }
    for (int mi : m.parts[(size_t) pi].modules)
    {
        if (out.size() >= 4 || ! ok (mi)) continue;
        auto* d = findModule (m.modules[(size_t) mi].type);
        for (int k = 0; k < (int) d->params.size() && out.size() < 4; ++k)
            if (modulatable (d->params[(size_t) k]) && ! has (mi, k)) out.push_back ({ mi, k });
    }
    return out;
}
}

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

// ====================================================================== vue Rack (0.9.0)
namespace
{
constexpr int kKnobW = 58, kKnobH = 66, kJackW = 38, kHead = 29, kJackRow = 36;
const juce::Colour rackBg (0xff101115), modBg (0xff1c1e24), modLine (0xff262932), noteBlue (0xff5b8def);

const char* const kRackCats[6] = { "Sequenceurs", "Sources", "Batteries", "Filtres", "Modulation", "Effets" };
const char* const kRackCatNames[6] = { "Séquenceurs", "Sources", "Batteries", "Filtres", "Modulation", "Effets" };

bool rackShowsParam (const ModuleDesc& d, int k)
{
    const auto& pd = d.params[(size_t) k];
    if (pd.hidden) return false;
    // la sortie : niveau et pano ici, le reste dans le Mixeur
    if (d.type == "OUT") return std::string (pd.name) == "LEVEL" || std::string (pd.name) == "PAN";
    return true;
}

juce::String paramLabel (const ParamDesc& pd) { return U (pd.label ? pd.label : pd.name); }

juce::String valueText (const ParamDesc& pd, double v)
{
    if (! pd.choices.empty())
    {
        const int i = juce::jlimit (0, (int) pd.choices.size() - 1, (int) std::lround (v - pd.min));
        return U (pd.choices[(size_t) i]);
    }
    const juce::String unit = U (pd.unit);
    const juce::String u = unit.isNotEmpty() ? " " + unit : juce::String();
    if (pd.steps > 0) return juce::String ((int) std::lround (v)) + u;
    if (unit == "Hz" && v >= 1000.0) return juce::String (v / 1000.0, v >= 10000.0 ? 1 : 2) + " kHz";
    if (std::abs (v) >= 100) return juce::String (juce::roundToInt (v)) + u;
    if (std::abs (v) >= 10) return juce::String (v, 1) + u;
    return juce::String (v, 2) + u;
}

juce::String rackName (const ModuleDesc& d)
{
    if (d.type == "OUT") return U ("SORTIE");
    if (d.type == "STEPLFO") return U ("LFO EN PAS");
    if (d.type == "MACRO") return U ("MACRO LENTE");
    if (d.type == "FOLLOW") return U ("SUIVEUR");
    if (d.type == "ADSR") return U ("ENVELOPPE");
    if (d.type == "CLOCK") return U ("HORLOGE");
    if (d.type == "HARMONY") return U ("HARMONIE");
    return juce::String (d.type);
}

// Les modules qu'on peut poser à la main (pas l'horloge, l'harmonie, la sortie ni les anciens instruments complets)
std::vector<const ModuleDesc*> rackCatalog()
{
    static const char* const skip[] = { "CLOCK", "HARMONY", "OUT", "MS1", "FXR", "KIT", "RESO" };
    std::vector<const ModuleDesc*> v;
    for (auto& d : catalog())
    {
        bool s = false;
        for (auto* k : skip) s |= d.type == k;
        bool known = false;
        for (auto* c : kRackCats) known |= d.category == c;
        if (! s && known) v.push_back (&d);
    }
    return v;
}

int rackCatIndex (const std::string& cat)
{
    for (int i = 0; i < 6; ++i) if (cat == kRackCats[i]) return i;
    return -1;
}

float snap8 (float v) { return std::round (v / 8.0f) * 8.0f; }
}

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

// ====================================================================== vue Arrange (1.0.0)
namespace
{
juce::Colour sectionColour (const std::string& name)
{
    switch (SongGen::kindOf (name))
    {
        case SongGen::Intro: return juce::Colour (0xff5b8def);
        case SongGen::Build: return juce::Colour (0xffe8a33d);
        case SongGen::Break: return juce::Colour (0xffa678e0);
        case SongGen::Outro: return juce::Colour (0xff8a8f9c);
        default: break;
    }
    return name == "DROP" ? juce::Colour (0xffe5533d) : juce::Colour (0xff3fb8b0);
}

const char* const kSectionNames[] = { "INTRO", "COUPLET", "MONTÉE", "BREAK", "DROP", "PONT", "SORTIE" };
}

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

// ====================================================================== éditeur de notes (1.3.0)
namespace
{
juce::String noteName (int midi)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[(size_t) ((midi % 12 + 12) % 12)]) + juce::String (midi / 12 - 2);   // C3 = 60, comme Ableton
}
const char* const kCondShort[8] = { "", "1:2", "2:2", "1:4", "4:4", "roul.", "hors", "50%" };
const char* const kCondLong[8] = { "Toujours", "Un tour sur deux (1:2)", "L'autre tour sur deux (2:2)", "Un tour sur quatre (1:4)", "Le dernier tour sur quatre (4:4)",
                                   "Seulement dans les roulements surprises", "Jamais dans les roulements surprises", "Une fois sur deux, au hasard" };
}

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
