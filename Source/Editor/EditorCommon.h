// RANDOMIZER X - ANKS Labs
// Ce que tous les fichiers de l'interface partagent : couleurs, polices, petites fonctions d'affichage (0.2.1).
#pragma once

#include "../PluginEditor.h"

#include <FontData.h>

using namespace rr;

// Le look actif (une seule instance pour toute l'interface)
inline RRLook* theLook = nullptr;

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

juce::String noteName (int midi)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[(size_t) ((midi % 12 + 12) % 12)]) + juce::String (midi / 12 - 2);   // C3 = 60, comme Ableton
}
const char* const kCondShort[8] = { "", "1:2", "2:2", "1:4", "4:4", "roul.", "hors", "50%" };
const char* const kCondLong[8] = { "Toujours", "Un tour sur deux (1:2)", "L'autre tour sur deux (2:2)", "Un tour sur quatre (1:4)", "Le dernier tour sur quatre (4:4)",
                                   "Seulement dans les roulements surprises", "Jamais dans les roulements surprises", "Une fois sur deux, au hasard" };

void updateModulationIndicator (RandomizerProcessor& proc, juce::Slider& knob, int module, int param)
{
    if (! knob.isShowing()) return;
    const auto value = proc.getModulatedKnob (module, param);
    const double position = std::isfinite (value) ? knob.valueToProportionOfLength (value) : -1.0;
    auto& props = knob.getProperties();
    if (std::abs (position - (double) props.getWithDefault ("modulatedPosition", -1.0)) < 0.001) return;
    props.set ("modulatedPosition", position);
    knob.repaint();
}
}
