// RANDOMIZER X - ANKS Labs
// Processeur : Éditeur de notes et tempo
#include "ProcCommon.h"

// ====================================================================== éditeur de notes (1.3.0)
namespace
{
size_t fullNoteSize (const std::string& type) { return type == "TRIGSEQ" ? (size_t) 193 : (type == "STEPSEQ" ? (size_t) 257 : (size_t) 0); }
}

int RandomizerProcessor::noteK (int track) const
{
    if (! validTrack (track)) return -1;
    const auto& pt = model.parts[(size_t) track];
    for (size_t k = 0; k < pt.modules.size(); ++k) if (pt.modules[k] == pt.noteModule) return (int) k;
    return -1;
}

int RandomizerProcessor::noteKind (int track) const
{
    if (! validTrack (track)) return NoNotes;
    const auto& pt = model.parts[(size_t) track];
    if (pt.noteModule < 0 || pt.noteModule >= (int) model.modules.size()) return NoNotes;
    const auto& t = model.modules[(size_t) pt.noteModule].type;
    if (t == "TRIGSEQ") return DrumNotes;
    if (t == "STEPSEQ") return MelodicNotes;
    if (t == "TURING" || t == "ARP" || t == "EUCLID" || t == "RANDOM") return AutoNotes;
    return NoNotes;
}

std::vector<float> RandomizerProcessor::getNoteData (int track, int slot) const
{
    const int kind = noteKind (track);
    if (kind != DrumNotes && kind != MelodicNotes) return {};
    const auto& pt = model.parts[(size_t) track];
    const auto& ms = model.modules[(size_t) pt.noteModule];
    std::vector<float> d = ms.data.empty() ? Generator::defaultData (ms.type) : ms.data;
    const int k = noteK (track);
    slot = juce::jlimit (0, kNumSlots - 1, slot);
    const auto& sd = pt.slots[(size_t) slot].data;
    if (k >= 0 && k < (int) sd.size() && ! sd[(size_t) k].empty()) d = sd[(size_t) k];
    if (d.size() < fullNoteSize (ms.type)) d.resize (fullNoteSize (ms.type), 0.0f);
    if (d[0] < 1.0f) d[0] = 16.0f;
    return d;
}

bool RandomizerProcessor::beginNoteEdit (int track)
{
    const int kind = noteKind (track);
    if (kind != DrumNotes && kind != MelodicNotes) return false;
    auto& pt = model.parts[(size_t) track];
    auto& ms = model.modules[(size_t) pt.noteModule];
    const size_t full = fullNoteSize (ms.type);
    bool changed = false;
    if (ms.data.empty()) { ms.data = Generator::defaultData (ms.type); changed = true; }
    if (ms.data.size() < full) { ms.data.resize (full, 0.0f); changed = true; }
    const int k = noteK (track);
    for (auto& sl : pt.slots)
    {
        if (k < 0 || k >= (int) sl.data.size()) continue;
        auto& d = sl.data[(size_t) k];
        if (d.empty()) { d = ms.data; changed = true; }
        if (d.size() < full) { d.resize (full, 0.0f); changed = true; }
    }
    if (changed) rebuildRuntime();
    return true;
}

void RandomizerProcessor::fixNotesRaw (int track, bool fixed)
{
    if (! validTrack (track)) return;
    auto& pt = model.parts[(size_t) track];
    pt.notesFixed = fixed;
    if (pt.noteModule < 0) return;
    auto& ms = model.modules[(size_t) pt.noteModule];
    const auto* d = findModule (ms.type);
    const int a = d ? d->param ("ALIVE") : -1;
    if (a < 0 || a >= (int) ms.p.size()) return;
    // figées : plus de retouches à chaque tour ; libérées : le réglage revient au milieu de sa plage
    float v = 0.0f;
    if (! fixed)
        v = (size_t) a < ms.range.size() && ms.range[(size_t) a].second > 0.0f ? 0.5f * (ms.range[(size_t) a].first + ms.range[(size_t) a].second) : 0.3f;
    ms.p[(size_t) a] = v;
    const int k = noteK (track);
    for (auto& sl : pt.slots)
        if (k >= 0 && k < (int) sl.p.size() && a < (int) sl.p[(size_t) k].size()) sl.p[(size_t) k][(size_t) a] = v;
}

void RandomizerProcessor::noteGesture (int track)
{
    if (! validTrack (track)) return;
    pushUndo();
    if (! model.parts[(size_t) track].notesFixed)
    {
        fixNotesRaw (track, true);
        rebuildRuntime();
    }
}

void RandomizerProcessor::setNoteValue (int track, int slot, int index, float value)
{
    const int kind = noteKind (track);
    if ((kind != DrumNotes && kind != MelodicNotes) || index < 0) return;
    auto& pt = model.parts[(size_t) track];
    auto& ms = model.modules[(size_t) pt.noteModule];
    slot = juce::jlimit (0, kNumSlots - 1, slot);
    const int k = noteK (track);
    if (k >= 0 && k < (int) pt.slots[(size_t) slot].data.size())
    {
        auto& d = pt.slots[(size_t) slot].data[(size_t) k];
        if ((size_t) index < d.size()) d[(size_t) index] = value;
    }
    if (slot == 0 && (size_t) index < ms.data.size()) ms.data[(size_t) index] = value;   // le module garde la variante A
    post ({ SetData, pt.noteModule, slot * 1024 + index, value });
}

void RandomizerProcessor::setNoteData (int track, int slot, const std::vector<float>& data, bool undoPoint)
{
    const int kind = noteKind (track);
    if ((kind != DrumNotes && kind != MelodicNotes) || data.empty()) return;
    if (undoPoint) pushUndo();
    auto& pt = model.parts[(size_t) track];
    auto& ms = model.modules[(size_t) pt.noteModule];
    std::vector<float> d = data;
    if (d.size() < fullNoteSize (ms.type)) d.resize (fullNoteSize (ms.type), 0.0f);
    slot = juce::jlimit (0, kNumSlots - 1, slot);
    const int k = noteK (track);
    if (k >= 0 && k < (int) pt.slots[(size_t) slot].data.size()) pt.slots[(size_t) slot].data[(size_t) k] = d;
    if (slot == 0) ms.data = d;
    fixNotesRaw (track, true);
    rebuildRuntime();
}

void RandomizerProcessor::doCopyNotesToAll (int track, int slot)
{
    const auto d = getNoteData (track, slot);
    if (d.empty()) return;
    pushUndo();
    auto& pt = model.parts[(size_t) track];
    const int k = noteK (track);
    for (auto& sl : pt.slots) if (k >= 0 && k < (int) sl.data.size()) sl.data[(size_t) k] = d;
    model.modules[(size_t) pt.noteModule].data = d;
    fixNotesRaw (track, true);
    rebuildRuntime();
}

void RandomizerProcessor::setNotesFixed (int track, bool fixed)
{
    if (! validTrack (track) || model.parts[(size_t) track].notesFixed == fixed) return;
    pushUndo();
    fixNotesRaw (track, fixed);
    rebuildRuntime();
}

void RandomizerProcessor::setMidiIn (int track, bool on)
{
    if (! validTrack (track) || model.parts[(size_t) track].midiIn == on) return;
    pushUndo();
    model.parts[(size_t) track].midiIn = on;
    rebuildRuntime();
}

// Ce que joue le séquenceur d'une piste pendant len pas, dans une variante, écrit en pas de STEPSEQ
std::vector<float> RandomizerProcessor::captureSteps (int track, int slot, int len, double stepLen16) const
{
    std::vector<float> d (257, 0.0f);
    d[0] = (float) len;
    Model mm = model;
    for (auto& pt : mm.parts) pt.midiIn = false;
    Runtime rt (mm, 48000.0);
    rt.liberty = 0.0f;
    rt.surprises = false;
    rt.recordNotes = true;
    const double bpm = 120.0, sr48 = 48000.0, inc16 = bpm / 60.0 * 4.0 / sr48;
    const double total16 = len * stepLen16;
    const int total = (int) std::ceil (total16 / inc16) + 512;
    std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
    std::vector<float*> ptrs;
    for (auto& b : buf) ptrs.push_back (b.data());
    int desired[kMaxTracks];
    for (auto& v : desired) v = slot;
    double pos = 0.0;
    for (int done = 0; done < total; done += 512) { rt.process (pos, bpm, true, 512, ptrs.data(), false, desired); pos += 512 * inc16; }
    if (track < 0 || track >= (int) rt.capture.size()) return d;
    const auto& ev = rt.capture[(size_t) track];
    for (size_t e = 0; e < ev.size(); ++e)
    {
        if (! ev[e].on) continue;
        const double p0 = ev[e].pos16;
        const int st = (int) std::floor (p0 / stepLen16 + 0.25);
        if (st < 0 || st >= len) continue;
        double offPos = total16;
        for (size_t f = e + 1; f < ev.size(); ++f) if (! ev[f].on && ev[f].note == ev[e].note) { offPos = ev[f].pos16; break; }
        const int steps = juce::jlimit (1, len - st, (int) std::lround ((offPos - p0) / stepLen16));
        const float note = (float) (ev[e].note - 48 - model.root);
        d[(size_t) (1 + st * 4)] = 1.0f;
        d[(size_t) (2 + st * 4)] = note;
        d[(size_t) (3 + st * 4)] = ev[e].vel > 0.9f ? 1.0f : 0.0f;
        for (int t = 1; t < steps; ++t)
        {
            const size_t q = (size_t) (1 + (st + t) * 4);
            d[q] = 2.0f;           // tenue
            d[q + 1] = note;
        }
    }
    return d;
}

bool RandomizerProcessor::doConvertToSteps (int track)
{
    if (noteKind (track) != AutoNotes) return false;
    const int mi = model.parts[(size_t) track].noteModule;
    const std::string oldType = model.modules[(size_t) mi].type;
    const bool drum = oldType == "EUCLID";
    const std::string newType = drum ? "TRIGSEQ" : "STEPSEQ";
    if (! canReplace (mi, newType)) return false;
    const auto* od = findModule (oldType);
    const int k = noteK (track);
    // le motif de chaque variante, calculé avant le remplacement
    std::array<std::vector<float>, kNumSlots> datas;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto& pt0 = model.parts[(size_t) track];
        std::vector<float> p = model.modules[(size_t) mi].p;
        if (k >= 0 && k < (int) pt0.slots[(size_t) s].p.size() && pt0.slots[(size_t) s].p[(size_t) k].size() == p.size()) p = pt0.slots[(size_t) s].p[(size_t) k];
        auto P = [&] (const char* n, float def) { const int q = od->param (n); return q >= 0 && q < (int) p.size() ? p[(size_t) q] : def; };
        if (drum)
        {
            std::vector<float> d (193, 0.0f);
            const int steps = juce::jlimit (2, 32, (int) std::lround (P ("STEPS", 16)));
            const int hits = juce::jlimit (0, steps, (int) std::lround (P ("HITS", 4)));
            const int rot = (int) std::lround (P ("ROT", 0));
            d[0] = (float) steps;
            for (int i = 0; i < steps; ++i)
            {
                const int q = ((i + rot) % steps + steps) % steps;
                if (hits > 0 && (q * hits) % steps < hits) d[(size_t) i + 1] = i == 0 ? 1.0f : 0.8f;
            }
            datas[(size_t) s] = d;
        }
        else
        {
            const double stepLen16 = rr::divFactor ((int) std::lround (P ("DIV", 0)));
            int len = oldType == "TURING" ? juce::jlimit (2, 16, (int) std::lround (P ("LENGTH", 8))) : (oldType == "ARP" ? 32 : 16);
            if (len * stepLen16 > 64.0) len = juce::jmax (1, (int) (64.0 / stepLen16));
            datas[(size_t) s] = captureSteps (track, s, len, stepLen16);
        }
    }
    pushUndo();
    replaceModuleRaw (mi, newType);
    // les notes écrites sont absolues : ce qui entrait dans l'ancien séquenceur (TRANS, notes de l'harmonie) est débranché
    model.cables.erase (std::remove_if (model.cables.begin(), model.cables.end(), [mi] (const Cable& c) { return c.dst == mi; }), model.cables.end());
    auto& ms = model.modules[(size_t) mi];
    auto& pt = model.parts[(size_t) track];
    const auto* nd = findModule (newType);
    const int oct = nd ? nd->param ("OCT") : -1;
    if (! drum && oct >= 0)
    {
        ms.p[(size_t) oct] = 0.0f;
        for (auto& sl : pt.slots) if (k >= 0 && k < (int) sl.p.size() && oct < (int) sl.p[(size_t) k].size()) sl.p[(size_t) k][(size_t) oct] = 0.0f;
    }
    for (int s = 0; s < kNumSlots; ++s)
        if (k >= 0 && k < (int) pt.slots[(size_t) s].data.size()) pt.slots[(size_t) s].data[(size_t) k] = datas[(size_t) s];
    ms.data = datas[0];
    pt.noteModule = mi;
    pt.notePitchPort = drum ? -1 : 0;
    pt.noteGatePort = drum ? 0 : 1;
    pt.desc += " · notes ecrites";
    fixNotesRaw (track, true);
    rebuildRuntime();
    return true;
}

// ====================================================================== tempo (1.3.0)
std::pair<double, double> RandomizerProcessor::styleTempoRange() const
{
    for (auto& st : styles) if (st.id() == model.styleId) return Generator::tempoRange (st);
    if (! styles.empty()) return Generator::tempoRange (styles[(size_t) styleIndex]);
    return { 120.0, 130.0 };
}

void RandomizerProcessor::doSetTempo (double bpm)
{
    bpm = juce::jlimit (40.0, 250.0, std::round (bpm * 10.0) / 10.0);
    if (std::abs (bpm - model.tempo) < 0.05) return;
    pushUndo();
    model.tempo = bpm;
    styleTempo.store (bpm);
    ++modelVersion;
}
