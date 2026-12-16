// RANDOMIZER X - ANKS Labs
// Processeur : Actions : RANDOM, pistes, boutons, sons, effets, modulations, pistes liées
#include "ProcCommon.h"

// ====================================================================== actions
void RandomizerProcessor::pushUndo()
{
    undoStack.push_back (model.toJson().dump());
    if (undoStack.size() > 40) undoStack.erase (undoStack.begin());
}

bool RandomizerProcessor::undo()
{
    if (undoStack.empty()) return false;
    Model m = Model::fromJson (Json::parse (undoStack.back()));
    undoStack.pop_back();
    model = m;
    for (size_t i = 0; i < styles.size(); ++i) if (styles[i].id() == model.styleId) styleIndex = (int) i;
    rebuildRuntime();
    return true;
}

std::vector<int> RandomizerProcessor::currentSlots() const
{
    std::vector<int> v;
    for (size_t i = 0; i < model.parts.size(); ++i) v.push_back (getPlayingSlot ((int) i));
    return v;
}

void RandomizerProcessor::doRandom()
{
    if (styles.empty()) return;
    pushUndo();
    const auto memo = memoSong();
    const auto& R = styles[(size_t) styleIndex];
    const uint32_t seed = (uint32_t) random.nextInt();
    if (keepTracks && ! model.parts.empty())
    {
        std::vector<std::string> roles;
        for (auto& pt : model.parts) roles.push_back (pt.role);
        model = Generator::fromRoles (R, seed, roles, &model);
    }
    else
    {
        model = Generator::random (R, seed, &model);
        for (int t = 0; t < kMaxTracks; ++t) if (! validTrack (t) || ! model.parts[(size_t) t].locked) resetTrackParams (t);
    }
    restoreSong (memo);
    model.song.on = false;
    rebuildRuntime();
    scheduleAutoLevel ({});
}

void RandomizerProcessor::doVariation (float amount)
{
    if (styles.empty()) return;
    pushUndo();
    Generator::variation (model, styles[(size_t) styleIndex], amount, (uint32_t) random.nextInt(), currentSlots());
    rebuildRuntime();
}

void RandomizerProcessor::doRandomKnobs()
{
    pushUndo();
    Generator::randomKnobs (model, (uint32_t) random.nextInt(), currentSlots());
    rebuildRuntime();
}

void RandomizerProcessor::doRollTrack (int track)
{
    if (styles.empty() || ! validTrack (track)) return;
    pushUndo();
    const auto memo = memoSong();
    const auto links = model.links;
    Generator::rerollTrack (model, styles[(size_t) styleIndex], track, (uint32_t) random.nextInt());
    restoreSong (memo);
    model.links = links;   // la piste refaite garde sa place : ses liens restent
    rebuildRuntime();
    scheduleAutoLevel ({ track });
}

void RandomizerProcessor::doAddTrack (const std::string& role)
{
    if (styles.empty() || (int) model.parts.size() >= kMaxTracks) return;
    pushUndo();
    const auto memo = memoSong();
    const int t = Generator::addTrack (model, styles[(size_t) styleIndex], role, (uint32_t) random.nextInt());
    if (t < 0) { undoStack.pop_back(); return; }
    resetTrackParams (t);
    restoreSong (memo);
    rebuildRuntime();
    scheduleAutoLevel ({ t });
}

void RandomizerProcessor::doRemoveTrack (int track)
{
    if (! validTrack (track)) return;
    pushUndo();
    model.removePart (track);
    shiftTrackParams (track, -1);
    rebuildRuntime();
}

void RandomizerProcessor::doClearTracks()
{
    pushUndo();
    for (int i = (int) model.parts.size() - 1; i >= 0; --i) model.removePart (i);
    for (int t = 0; t < kMaxTracks; ++t) resetTrackParams (t);
    rebuildRuntime();
}

void RandomizerProcessor::doMoveTrack (int track, int delta)
{
    const int to = track + delta;
    if (! validTrack (track) || ! validTrack (to) || delta == 0) return;
    pushUndo();
    model.movePart (track, to);
    // fader et variante suivent la piste
    auto* va = apvts.getParameter ("var_" + juce::String (track + 1)), *vb = apvts.getParameter ("var_" + juce::String (to + 1));
    auto* fa = apvts.getParameter (volParamId (track)), *fb = apvts.getParameter (volParamId (to));
    if (va && vb) { const float x = va->getValue(); va->setValueNotifyingHost (vb->getValue()); vb->setValueNotifyingHost (x); }
    if (fa && fb) { const float x = fa->getValue(); fa->setValueNotifyingHost (fb->getValue()); fb->setValueNotifyingHost (x); }
    rebuildRuntime();
}

void RandomizerProcessor::doRerollNotes (int track)
{
    if (styles.empty() || ! validTrack (track)) return;
    pushUndo();
    if (! Generator::rerollNotes (model, styles[(size_t) styleIndex], track, (uint32_t) random.nextInt())) { undoStack.pop_back(); return; }
    model.parts[(size_t) track].notesFixed = false;   // nouvelles notes demandées : la piste n'est plus figée
    rebuildRuntime();
}

void RandomizerProcessor::resetTrackParams (int t)
{
    if (t < 0 || t >= kMaxTracks) return;
    if (auto* f = apvts.getParameter (volParamId (t))) f->setValueNotifyingHost (f->getDefaultValue());
    if (auto* v = apvts.getParameter ("var_" + juce::String (t + 1))) v->setValueNotifyingHost (v->getDefaultValue());
}

void RandomizerProcessor::shiftTrackParams (int from, int delta)
{
    if (delta != -1) return;
    for (int t = from; t < kMaxTracks; ++t)
    {
        auto* f = apvts.getParameter (volParamId (t)), *v = apvts.getParameter ("var_" + juce::String (t + 1));
        auto* fn = t + 1 < kMaxTracks ? apvts.getParameter (volParamId (t + 1)) : nullptr;
        auto* vn = t + 1 < kMaxTracks ? apvts.getParameter ("var_" + juce::String (t + 2)) : nullptr;
        if (f) f->setValueNotifyingHost (fn ? fn->getValue() : f->getDefaultValue());
        if (v) v->setValueNotifyingHost (vn ? vn->getValue() : v->getDefaultValue());
    }
}

void RandomizerProcessor::doRemakeSlots (int track)
{
    if (styles.empty() || ! validTrack (track)) return;
    pushUndo();
    Generator::makeSlots (model, styles[(size_t) styleIndex], track, (uint32_t) random.nextInt());
    rebuildRuntime();
}

void RandomizerProcessor::setTrackLocked (int track, bool locked)
{
    if (! validTrack (track)) return;
    model.parts[(size_t) track].locked = locked;
    ++modelVersion;
}

void RandomizerProcessor::setTrackMuted (int track, bool muted)
{
    if (! validTrack (track)) return;
    model.parts[(size_t) track].mute = muted;
    applyMutes();
    ++modelVersion;
}

void RandomizerProcessor::setTrackGlide (int track, bool glide)
{
    if (! validTrack (track)) return;
    model.parts[(size_t) track].glide = glide;
    post ({ SetGlide, track, 0, glide ? 1.0f : 0.0f });
    ++modelVersion;
}

void RandomizerProcessor::setTrackLevel (int track, float db)
{
    if (! validTrack (track)) return;
    int om = model.parts[(size_t) track].outModule;
    auto* d = om >= 0 ? findModule (model.modules[(size_t) om].type) : nullptr;
    if (d) setKnob (om, d->param ("LEVEL"), db);
}

// ---------------------------------------------------------------- noyaux
std::vector<RandomizerProcessor::Noyau> RandomizerProcessor::getNoyaux() const
{
    std::vector<Noyau> v {
        { U8 ("Techno 6 pistes"), { "KICK", "HAT", "CLAP", "PERC", "BASS", "ATMOS" } },
        { U8 ("Techno percussive 8 pistes"), { "KICK", "HAT", "PERC", "PERC", "PERC", "CLAP", "BASS", "FX" } },
        { U8 ("Electro 7 pistes"), { "KICK", "SNARE", "HAT", "PERC", "BASS", "LEAD", "CHORD" } },
        { U8 ("Indus 8 pistes"), { "KICK", "SNARE", "PERC", "PERC", "BASS", "DRONE", "ATMOS", "FX" } },
        { U8 ("Ambient 6 pistes"), { "PAD", "DRONE", "ATMOS", "PERC", "LEAD", "FX" } },
    };
    auto dir = getUserFolder().getChildFile ("Noyaux");
    for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.json"))
    {
        Json j = Json::parse (f.loadFileAsString().toStdString());
        Noyau n { f.getFileNameWithoutExtension(), {}, true };
        auto& r = j.get ("roles");
        for (size_t i = 0; i < r.size(); ++i) if (roleIndex (r[i].str()) >= 0) n.roles.push_back (r[i].str());
        if (! n.roles.empty()) v.push_back (n);
    }
    return v;
}

void RandomizerProcessor::loadNoyau (const Noyau& n)
{
    if (styles.empty() || n.roles.empty()) return;
    pushUndo();
    const auto memo = memoSong();
    model = Generator::fromRoles (styles[(size_t) styleIndex], (uint32_t) random.nextInt(), n.roles);
    for (int t = 0; t < kMaxTracks; ++t) resetTrackParams (t);
    restoreSong (memo);
    rebuildRuntime();
    scheduleAutoLevel ({});
}

bool RandomizerProcessor::saveNoyau (const juce::String& name)
{
    if (model.parts.empty() || name.trim().isEmpty()) return false;
    Json j = Json::object();
    Json r = Json::array();
    for (auto& pt : model.parts) r.push (pt.role);
    j.set ("roles", r);
    auto dir = getUserFolder().getChildFile ("Noyaux");
    dir.createDirectory();
    return dir.getChildFile (juce::File::createLegalFileName (name.trim()) + ".json").replaceWithText (juce::String (j.dump()));
}

float RandomizerProcessor::getKnob (int module, int param) const
{
    if (module < 0 || module >= (int) model.modules.size()) return 0.0f;
    auto& ms = model.modules[(size_t) module];
    if (param < 0 || param >= (int) ms.p.size()) return 0.0f;
    int part = ms.part;
    if (part >= 0 && part < (int) model.parts.size())
    {
        auto& pt = model.parts[(size_t) part];
        int slot = getPlayingSlot (part);
        for (size_t k = 0; k < pt.modules.size(); ++k)
            if (pt.modules[k] == module && k < pt.slots[(size_t) slot].p.size() && (size_t) param < pt.slots[(size_t) slot].p[k].size())
                return pt.slots[(size_t) slot].p[k][(size_t) param];
    }
    return ms.p[(size_t) param];
}

float RandomizerProcessor::getModulatedKnob (int module, int param)
{
    std::lock_guard<std::mutex> lock (swapMutex);
    return active && active->buildId == builtId ? active->modulatedParam (module, param)
                                                : std::numeric_limits<float>::quiet_NaN();
}

void RandomizerProcessor::setKnob (int module, int param, float value)
{
    if (module < 0 || module >= (int) model.modules.size()) return;
    auto& ms = model.modules[(size_t) module];
    auto* d = findModule (ms.type);
    if (! d || param < 0 || param >= (int) ms.p.size()) return;
    const auto& desc = d->params[(size_t) param];
    value = clampf (value, desc.min, desc.max);
    const bool varies = desc.varies;
    bool relative = false;
    float offset = 0.0f;
    int part = ms.part;
    if (part >= 0 && part < (int) model.parts.size())
    {
        auto& pt = model.parts[(size_t) part];
        int slot = getPlayingSlot (part);
        const bool routed = std::any_of (pt.routes.begin(), pt.routes.end(), [module, param] (const auto& route)
            { return route.dst == module && route.dstParam == param; });
        relative = varies && desc.steps == 0 && ! desc.rebuild && (routed || ! model.song.on);
        if (relative)
        {
            const float previous = getKnob (module, param);
            offset = logScaled (desc) ? std::log2 (value / previous) : value - previous;
        }
        for (size_t k = 0; k < pt.modules.size(); ++k)
            if (pt.modules[k] == module)
                for (int s = 0; s < kNumSlots; ++s)
                    if ((! varies || relative || s == slot) && k < pt.slots[(size_t) s].p.size()
                        && (size_t) param < pt.slots[(size_t) s].p[k].size())
                    {
                        auto& base = pt.slots[(size_t) s].p[k][(size_t) param];
                        base = relative ? offsetKnob (desc, base, offset) : value;
                    }
        if (relative) ms.p[(size_t) param] = offsetKnob (desc, ms.p[(size_t) param], offset);
        else if (! varies || slot == 0) ms.p[(size_t) param] = value;
        // la plage de tirage suit la main de l'utilisateur
        auto& rg = ms.range[(size_t) param];
        if (rg.second - rg.first > 1e-6f) { rg.first = std::min (rg.first, value); rg.second = std::max (rg.second, value); }
    }
    else ms.p[(size_t) param] = value;
    post ({ relative ? OffsetParam : SetParam, module, param, relative ? offset : value, nullptr, builtId });
    // preset, kit, instrument : le module est reconstruit (un peu après, le temps de finir de tourner le bouton)
    if (d->params[(size_t) param].rebuild)
    {
        if (std::find (moduleRebuilds.begin(), moduleRebuilds.end(), module) == moduleRebuilds.end()) moduleRebuilds.push_back (module);
        lastRebuildRequest = juce::Time::getMillisecondCounter();
    }
}

void RandomizerProcessor::timerCallback()
{
    // l'ancien moteur, une fois remplacé, ne sert plus : on rend sa mémoire
    if (swapMutex.try_lock())
    {
        if (! pendingFresh && pending != nullptr) { delete pending; pending = nullptr; }
        swapMutex.unlock();
    }
    if (! moduleRebuilds.empty() && juce::Time::getMillisecondCounter() - lastRebuildRequest > 250) flushModuleRebuilds();
    applyLevelResults();
}

void RandomizerProcessor::flushModuleRebuilds()
{
    for (int mi : moduleRebuilds)
    {
        if (mi < 0 || mi >= (int) model.modules.size()) continue;
        auto& ms = model.modules[(size_t) mi];
        std::vector<float> p (ms.p.size());
        for (size_t k = 0; k < p.size(); ++k) p[k] = getKnob (mi, (int) k);
        auto fresh = Runtime::makeModule (ms, p, sr);
        post ({ ReplaceModule, mi, builtId, 0.0f, fresh.release() });
    }
    moduleRebuilds.clear();
}

// ---------------------------------------------------------------- solo, son, effets
bool RandomizerProcessor::anySolo() const
{
    for (auto& pt : model.parts) if (pt.solo) return true;
    return false;
}

void RandomizerProcessor::applyMutes()
{
    const bool solo = anySolo();
    for (size_t i = 0; i < model.parts.size(); ++i)
    {
        auto& pt = model.parts[i];
        post ({ SetMute, (int) i, 0, (pt.mute || (solo && ! pt.solo)) ? 1.0f : 0.0f });
    }
}

void RandomizerProcessor::setTrackSolo (int track, bool solo)
{
    if (! validTrack (track)) return;
    model.parts[(size_t) track].solo = solo;
    applyMutes();
    ++modelVersion;
}

std::vector<Generator::SoundOption> RandomizerProcessor::soundOptions (const std::string& role) const
{
    std::vector<Generator::SoundOption> v;
    for (auto& o : Generator::soundOptions (role))
        if (o.needs == nullptr || findModule (o.needs) != nullptr) v.push_back (o);
    return v;
}

void RandomizerProcessor::doChangeSound (int track, int option)
{
    if (styles.empty() || ! validTrack (track)) return;
    auto opts = soundOptions (model.parts[(size_t) track].role);
    if (option < 0 || option >= (int) opts.size()) return;
    pushUndo();
    const auto memo = memoSong();
    const auto links = model.links;
    Generator::changeSound (model, styles[(size_t) styleIndex], track, opts[(size_t) option].merge);
    restoreSong (memo);
    model.links = links;
    rebuildRuntime();
    scheduleAutoLevel ({ track });
}

std::vector<std::pair<std::string, std::string>> RandomizerProcessor::effectOptions (int track) const
{
    std::vector<std::pair<std::string, std::string>> v;
    if (! validTrack (track)) return v;
    const bool stereo = Generator::chainIsStereo (model, track);
    auto addIf = [&] (const char* type, const char* name) { if (findModule (type)) v.push_back ({ type, name }); };
    // "Groupe|Nom" : l'éditeur range les effets en sous-menus
    addIf ("SCHORUS", "Surge|Chorus");
    addIf ("FLANGER", "Surge|Flanger");
    addIf ("SPHASER", "Surge|Phaser");
    addIf ("SHEPARD", "Surge|Phaser de Shepard");
    addIf ("TREMOLO", "Surge|Tremolo");
    addIf ("FREQSHIFT", "Surge|Decaleur de frequence");
    addIf ("RINGMOD", "Surge|Modulateur en anneau");
    addIf ("PHASEMOD", "Surge|Modulation de phase");
    addIf ("TREEMONSTER", "Surge|Treemonster (anneau suiveur)");
    addIf ("NOISEAM", "Surge|Bruit module");
    addIf ("BITCRUSH", "Surge|Bitcrusher");
    addIf ("SLEWER", "Surge|Slewer");
    addIf ("SHAPER", "Surge|Distorsion (18 formes)");
    addIf ("FMFILTER", "Surge|Filtre FM");
    addIf ("AUTOWAH", "Surge|Auto-wah");
    addIf ("MORPHEQ", "Surge|EQ morphing");
    addIf ("TILTEQ", "Surge|EQ en pente");
    addIf ("COMP", "Surge|Compresseur");
    addIf ("MICROGATE", "Surge|Microgate (boucles)");
    addIf ("WIDENER", "Surge|Elargisseur");
    addIf ("STRINGRES", "Surge|Resonateur a cordes");
    addIf ("RES4", "Surge|Resonateur 4 voix (accords)");
    addIf ("SHORTDELAY", "Surge|Delay court");
    addIf ("SDELAY", "Surge|Delay stereo (insert)");
    addIf ("REVERB1", "Surge|Reverbe 1 (insert)");
    addIf ("REVERB2", "Surge|Reverbe 2 (insert)");
    addIf ("GRANULAR", "MODULAR|Granulaire");
    addIf ("FREEZE", "MODULAR|Gel spectral");
    addIf ("COMBULATOR", "MODULAR|Combulator (peignes)");
    addIf ("FRAGMENT", "FRAGMENT ENGINE|Fragment cale sur le tempo");
    addIf ("MFX", "RMC7|Effet MFX (filtres, disto, lo-fi, slicer...)");
    addIf ("SCATTER", "RMC7|Scatter (stutter, roll, tape stop)");
    addIf ("DUBDELAY", "Dub|Delay dub (bande, auto-oscillation)");
    addIf ("SPRING", "Dub|Reverbe a ressort");
    addIf ("CHORUS", "Origine|Chorus");
    addIf ("PHASER", "Origine|Phaser");
    if (! stereo)
    {
        addIf ("FILTER", "Origine|Filtre Surge (15 modeles)");
        addIf ("DIST", "Origine|Distorsion");
        addIf ("CRUSH", "Origine|Crusher");
        addIf ("FOLD", "Origine|Replieur");
    }
    addIf ("DELAY", "Envoi delay");
    addIf ("REVERB", "Envoi reverbe");
    return v;
}

void RandomizerProcessor::doInsertEffect (int track, const std::string& type)
{
    if (! validTrack (track)) return;
    pushUndo();
    if (Generator::insertEffect (model, track, type) < 0) { undoStack.pop_back(); return; }
    rebuildRuntime();
}

// ====================================================================== modulations
std::vector<RandomizerProcessor::ModTarget> RandomizerProcessor::modTargets (int track) const
{
    std::vector<ModTarget> v;
    if (! validTrack (track)) return v;
    for (int mi : model.parts[(size_t) track].modules)
    {
        auto& ms = model.modules[(size_t) mi];
        auto* d = findModule (ms.type);
        if (! d || d->category == "Sequenceurs" || d->category == "Modulation") continue;
        for (int k = 0; k < (int) d->params.size(); ++k)
            if (modulatable (d->params[(size_t) k]))
            {
                const auto& pd = d->params[(size_t) k];
                v.push_back ({ mi, k, juce::String (ms.label.empty() ? ms.type : ms.label) + " / " + (pd.label ? pd.label : pd.name) });
            }
    }
    return v;
}

std::vector<int> RandomizerProcessor::modSources (int track) const
{
    std::vector<int> v;
    if (! validTrack (track)) return v;
    for (int mi : model.parts[(size_t) track].modules)
    {
        auto* d = findModule (model.modules[(size_t) mi].type);
        if (d && d->category == "Modulation" && ! d->outs.empty() && d->type != "VCA" && d->type != "ADSR") v.push_back (mi);
    }
    return v;
}

int RandomizerProcessor::doAddModSource (int track, const std::string& type)
{
    if (! validTrack (track) || ! findModule (type)) return -1;
    pushUndo();
    Rng r ((uint32_t) random.nextInt());
    Recipe R = styles.empty() ? Recipe() : styles[(size_t) styleIndex];
    const int mi = Generator::addModSourcePublic (model, R, r, track, type);
    if (mi < 0) { undoStack.pop_back(); return -1; }
    rebuildRuntime();
    return mi;
}

void RandomizerProcessor::doAddRoute (int track, int srcModule, int dstModule, int dstParam, int srcPort)
{
    if (! validTrack (track) || srcModule < 0 || srcModule >= (int) model.modules.size() || dstModule < -1 || dstModule >= (int) model.modules.size()) return;
    if (dstModule < 0 && (dstParam < 0 || dstParam >= (int) model.parts[(size_t) track].routes.size())) return;
    pushUndo();
    ModRoute rt;
    rt.src = srcModule;
    rt.srcPort = juce::jmax (0, srcPort);
    rt.dst = dstModule;
    rt.dstParam = dstParam;
    rt.depth.fill (dstModule < 0 ? 0.6f : 0.3f);
    model.parts[(size_t) track].routes.push_back (rt);
    rebuildRuntime();
}

void RandomizerProcessor::doRemoveRoute (int track, int route)
{
    if (! validTrack (track) || route < 0 || route >= (int) model.parts[(size_t) track].routes.size()) return;
    pushUndo();
    model.parts[(size_t) track].eraseRoute (route);
    rebuildRuntime();
}

void RandomizerProcessor::doRemoveRoutesOf (int track, int module)
{
    if (! validTrack (track)) return;
    auto& rs = model.parts[(size_t) track].routes;
    bool any = false;
    for (auto& r : rs) any |= r.src == module || r.dst == module;
    if (! any) return;
    pushUndo();
    for (int k = (int) rs.size() - 1; k >= 0; --k)
        if (k < (int) rs.size() && (rs[(size_t) k].src == module || rs[(size_t) k].dst == module)) model.parts[(size_t) track].eraseRoute (k);
    rebuildRuntime();
}

void RandomizerProcessor::setRouteDepth (int track, int route, float depth)
{
    if (! validTrack (track) || route < 0 || route >= (int) model.parts[(size_t) track].routes.size()) return;
    const int slot = juce::jlimit (0, kNumSlots - 1, getPlayingSlot (track));
    model.parts[(size_t) track].routes[(size_t) route].depth[(size_t) slot] = juce::jlimit (-1.0f, 1.0f, depth);
    post ({ SetRouteDepth, track, route * kNumSlots + slot, depth });
}

void RandomizerProcessor::doRemoveModule (int module)
{
    if (! canRemoveModule (module)) return;
    pushUndo();
    model.removeModule (module);
    rebuildRuntime();
}

// ====================================================================== pistes liées (1.2.0)
void RandomizerProcessor::doAddLink (int from, int to, int kind, float amount)
{
    if (! validTrack (from) || ! validTrack (to) || from == to || kind < 0 || kind > 2) return;
    pushUndo();
    // un seul lien de chaque sorte par piste visée
    model.links.erase (std::remove_if (model.links.begin(), model.links.end(), [&] (const TrackLink& l) { return l.to == to && l.kind == kind; }), model.links.end());
    model.links.push_back ({ from, to, kind, juce::jlimit (0.0f, 1.0f, amount) });
    rebuildRuntime();
}

void RandomizerProcessor::doRemoveLink (int index)
{
    if (index < 0 || index >= (int) model.links.size()) return;
    pushUndo();
    model.links.erase (model.links.begin() + index);
    rebuildRuntime();
}

void RandomizerProcessor::doSetLinkAmount (int index, float amount)
{
    if (index < 0 || index >= (int) model.links.size()) return;
    pushUndo();
    model.links[(size_t) index].amount = juce::jlimit (0.0f, 1.0f, amount);
    rebuildRuntime();
}

void RandomizerProcessor::doAvoid (int target, int source)
{
    if (! validTrack (target) || ! validTrack (source) || target == source) return;
    pushUndo();
    Generator::avoidTrack (model, target, source);
    rebuildRuntime();
}
