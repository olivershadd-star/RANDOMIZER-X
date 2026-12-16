// RANDOMIZER X - ANKS Labs
// Processeur : Vue Rack : poser, câbler, remplacer, retirer
#include "ProcCommon.h"

// ====================================================================== vue Rack (0.9.0)
bool RandomizerProcessor::isRackModulator (const ModuleDesc& d)
{
    return (d.category == "Modulation" && d.type != "VCA") || (d.category == "Sequenceurs" && d.type != "CLOCK");
}

namespace
{
// où se branche la note d'un séquenceur (export MIDI, motif affiché, sidechain du kick)
void setNotePorts (Part& pt, int mi, const std::string& type)
{
    pt.noteModule = mi;
    if (type == "STEPSEQ" || type == "RANDOM") { pt.notePitchPort = 0; pt.noteGatePort = 1; }
    else { pt.notePitchPort = -1; pt.noteGatePort = 0; }
}
}

int RandomizerProcessor::doAddModule (int track, const std::string& type, float x, float y)
{
    if (! validTrack (track)) return -1;
    const ModuleDesc* d = findModule (type);
    if (! d || type == "OUT" || type == "CLOCK" || type == "HARMONY") return -1;
    pushUndo();
    int mi = -1;
    if (type == "STEPLFO" || type == "MACRO" || type == "FOLLOW")
    {
        // sources de modulation : réglées dans le style, comme le bouton « + Modulation »
        Rng r ((uint32_t) random.nextInt());
        Recipe R = styles.empty() ? Recipe() : styles[(size_t) styleIndex];
        mi = Generator::addModSourcePublic (model, R, r, track, type);
    }
    if (mi < 0)
    {
        auto& pt = model.parts[(size_t) track];
        ModuleState ms;
        ms.type = type;
        ms.part = track;
        ms.label = std::string (kRoleNames[(size_t) juce::jmax (0, roleIndex (pt.role))]) + " · " + type;
        for (auto& pd : d->params) { ms.p.push_back (pd.def); ms.range.emplace_back (pd.def, pd.def); }
        ms.data = Generator::defaultData (type);
        // un séquenceur est calculé avant les sons de la piste, le reste juste avant sa sortie
        int at = pt.outModule >= 0 ? pt.outModule : (int) model.modules.size();
        if (d->category == "Sequenceurs")
            for (int m : pt.modules) at = juce::jmin (at, m);
        mi = model.insertModule (at, ms);
        auto& pt2 = model.parts[(size_t) track];
        if (pt2.noteModule < 0 && d->category == "Sequenceurs") setNotePorts (pt2, mi, type);
    }
    if (mi < 0) { undoStack.pop_back(); return -1; }
    model.modules[(size_t) mi].x = x;
    model.modules[(size_t) mi].y = y;
    rebuildRuntime();
    return mi;
}

bool RandomizerProcessor::canConnect (int src, int srcPort, int dst, int dstPort) const
{
    const int nm = (int) model.modules.size();
    if (src < 0 || src >= nm || dst < 0 || dst >= nm || src == dst) return false;
    auto* sd = findModule (model.modules[(size_t) src].type);
    auto* dd = findModule (model.modules[(size_t) dst].type);
    if (! sd || ! dd || srcPort < 0 || srcPort >= (int) sd->outs.size() || dstPort < 0 || dstPort >= (int) dd->ins.size()) return false;
    if (srcPort >= kMaxOut || dstPort >= kMaxIn) return false;
    for (auto& c : model.cables)
        if (c.src == src && c.srcPort == srcPort && c.dst == dst && c.dstPort == dstPort) return false;
    return true;
}

bool RandomizerProcessor::doConnect (int src, int srcPort, int dst, int dstPort)
{
    if (! canConnect (src, srcPort, dst, dstPort)) return false;
    pushUndo();
    model.cables.push_back ({ src, srcPort, dst, dstPort, 1.0f });
    rebuildRuntime();
    return true;
}

void RandomizerProcessor::doRewire (int cable, int dst, int dstPort)
{
    if (cable < 0 || cable >= (int) model.cables.size()) return;
    const Cable c = model.cables[(size_t) cable];
    if (dst == c.dst && dstPort == c.dstPort) return;
    if (dst >= 0 && ! canConnect (c.src, c.srcPort, dst, dstPort)) return;
    pushUndo();
    if (dst < 0) model.cables.erase (model.cables.begin() + cable);
    else { model.cables[(size_t) cable].dst = dst; model.cables[(size_t) cable].dstPort = dstPort; }
    rebuildRuntime();
}

void RandomizerProcessor::doDisconnectAll (int module)
{
    if (module < 0 || module >= (int) model.modules.size()) return;
    bool any = false;
    for (auto& c : model.cables) any |= c.src == module || c.dst == module;
    if (! any) return;
    pushUndo();
    std::vector<Cable> kept;
    for (auto& c : model.cables) if (c.src != module && c.dst != module) kept.push_back (c);
    model.cables = std::move (kept);
    rebuildRuntime();
}

bool RandomizerProcessor::canDeleteModule (int module) const
{
    return module >= 0 && module < (int) model.modules.size() && model.modules[(size_t) module].part >= 0
           && model.modules[(size_t) module].type != "OUT";
}

void RandomizerProcessor::doDeleteModule (int module)
{
    if (! canDeleteModule (module)) return;
    pushUndo();
    model.removeModule (module);
    rebuildRuntime();
}

void RandomizerProcessor::setModulePos (int module, float x, float y)
{
    if (module < 0 || module >= (int) model.modules.size()) return;
    model.modules[(size_t) module].x = juce::jmax (0.0f, x);
    model.modules[(size_t) module].y = juce::jmax (0.0f, y);
}

void RandomizerProcessor::doReplaceModule (int module, const std::string& type)
{
    if (module < 0 || module >= (int) model.modules.size()) return;
    const ModuleDesc* nd = findModule (type);
    const int part = model.modules[(size_t) module].part;
    if (! canReplace (module, type)) return;
    pushUndo();
    replaceModuleRaw (module, type);
    rebuildRuntime();
    if (nd->category == "Sources" || nd->category == "Batteries") scheduleAutoLevel ({ part });
}

bool RandomizerProcessor::canReplace (int module, const std::string& type) const
{
    if (module < 0 || module >= (int) model.modules.size()) return false;
    const auto& old = model.modules[(size_t) module];
    const ModuleDesc* od = findModule (old.type);
    const ModuleDesc* nd = findModule (type);
    const int part = old.part;
    if (! od || ! nd || part < 0 || part >= (int) model.parts.size() || old.type == type) return false;
    return ! (old.type == "OUT" || type == "OUT" || type == "CLOCK" || type == "HARMONY");
}

// Remplace un module en gardant ses câbles (par nom de prise) et ses réglages (par nom) ; sans annulation ni reconstruction
void RandomizerProcessor::replaceModuleRaw (int module, const std::string& type)
{
    if (! canReplace (module, type)) return;
    auto& old = model.modules[(size_t) module];
    const ModuleDesc* od = findModule (old.type);
    const ModuleDesc* nd = findModule (type);
    const int part = old.part;
    auto& pt = model.parts[(size_t) part];

    // réglages : repris par nom quand le nouveau module a le même, sinon valeur par défaut
    auto mapParams = [&] (const std::vector<float>& op)
    {
        std::vector<float> np;
        for (auto& pd : nd->params)
        {
            const int k = od->param (pd.name);
            np.push_back (k >= 0 && k < (int) op.size() ? clampf (op[(size_t) k], pd.min, pd.max) : pd.def);
        }
        return np;
    };
    std::vector<std::pair<float, float>> nr;
    for (auto& pd : nd->params)
    {
        const int k = od->param (pd.name);
        if (k >= 0 && k < (int) old.range.size()) nr.push_back ({ clampf (old.range[(size_t) k].first, pd.min, pd.max), clampf (old.range[(size_t) k].second, pd.min, pd.max) });
        else nr.push_back ({ pd.def, pd.def });
    }
    const bool seqNew = nd->category == "Sequenceurs";
    auto newData = Generator::defaultData (type);
    old.p = mapParams (old.p);
    old.range = nr;
    old.data = newData;
    old.type = type;
    old.label = std::string (kRoleNames[(size_t) juce::jmax (0, roleIndex (pt.role))]) + " · " + type;
    for (size_t k = 0; k < pt.modules.size(); ++k)
        if (pt.modules[k] == module)
            for (auto& sl : pt.slots)
            {
                if (k < sl.p.size()) sl.p[k] = mapParams (sl.p[k]);
                if (k < sl.data.size()) sl.data[k] = newData;
            }

    // câbles : chaque prise est retrouvée par son nom (ou sa voisine : OUT <-> L, IN <-> L, GATE <-> TRIG)
    auto portOf = [] (const std::vector<std::string>& names, const std::string& n) -> int
    {
        auto find = [&] (const char* s) { for (size_t i = 0; i < names.size(); ++i) if (names[i] == s) return (int) i; return -1; };
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == n) return (int) i;
        if (n == "OUT" || n == "IN") return find ("L");
        if (n == "L") { const int o = find ("OUT"); return o >= 0 ? o : find ("IN"); }
        if (n == "R") return -2; // un son mono ne garde que la gauche
        if (n == "GATE") return find ("TRIG");
        if (n == "TRIG") return find ("GATE");
        return -1;
    };
    std::vector<Cable> kept, extra;
    for (auto c : model.cables)
    {
        if (c.src == module)
        {
            const std::string outName = od->outs[(size_t) c.srcPort];
            const int p = portOf (nd->outs, outName);
            if (p < 0) continue;
            c.srcPort = p;
            // un son devenu stéréo : la droite part aussi vers l'entrée droite
            if (outName == "OUT" && nd->outs[(size_t) p] == "L")
            {
                auto* dd = findModule (model.modules[(size_t) c.dst].type);
                const int rOut = nd->out ("R");
                if (dd && rOut >= 0 && dd->ins[(size_t) c.dstPort] == "L" && dd->in ("R") >= 0) extra.push_back ({ c.src, rOut, c.dst, dd->in ("R"), c.amt });
            }
        }
        if (c.dst == module)
        {
            const std::string inName = od->ins[(size_t) c.dstPort];
            const int p = portOf (nd->ins, inName);
            if (p < 0) continue;
            c.dstPort = p;
            if (inName == "IN" && nd->ins[(size_t) p] == "L" && nd->in ("R") >= 0) extra.push_back ({ c.src, c.srcPort, c.dst, nd->in ("R"), c.amt });
        }
        if (c.srcPort >= kMaxOut || c.dstPort >= kMaxIn) continue;
        kept.push_back (c);
    }
    for (auto& c : extra)
    {
        bool dup = false;
        for (auto& k : kept) dup |= (k.src == c.src && k.srcPort == c.srcPort && k.dst == c.dst && k.dstPort == c.dstPort);
        if (! dup) kept.push_back (c);
    }
    model.cables = std::move (kept);

    // modulations : le réglage visé est retrouvé par son nom, sinon la liaison part
    for (auto& p2 : model.parts)
        for (int k = (int) p2.routes.size() - 1; k >= 0; --k)
        {
            auto& r = p2.routes[(size_t) k];
            bool drop = false;
            if (r.dst == module)
            {
                const int q = nd->param (od->params[(size_t) juce::jlimit (0, (int) od->params.size() - 1, r.dstParam)].name);
                if (q < 0 || ! modulatable (nd->params[(size_t) q])) drop = true;
                else r.dstParam = q;
            }
            if (! drop && r.src == module)
            {
                if (nd->outs.empty() || ! isRackModulator (*nd)) drop = true;
                else r.srcPort = juce::jmax (0, portOf (nd->outs, od->outs[(size_t) juce::jlimit (0, (int) od->outs.size() - 1, r.srcPort)]));
            }
            if (drop) p2.eraseRoute (k);
        }

    // séquenceur principal de la piste
    if (pt.noteModule == module && ! seqNew) pt.noteModule = -1;
    else if (seqNew && (pt.noteModule == module || pt.noteModule < 0)) setNotePorts (pt, module, type);
    if (pt.chordModule == module) pt.chordModule = -1;
}
