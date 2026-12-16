// RANDOMIZER X - ANKS Labs
// Processeur : bus, paramètres, styles, mauvais tirages, moteur audio, sauvegarde.
// Le reste est rangé dans Source/Processor/ (actions, notes, arrange, rack, mixeur, export).
#include "Processor/ProcCommon.h"

// ====================================================================== bus
juce::AudioProcessor::BusesProperties RandomizerProcessor::makeBuses()
{
    BusesProperties b;
    b = b.withOutput ("Principal", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < kMaxTracks; ++i)
        b = b.withOutput ("Piste " + juce::String (i + 1), juce::AudioChannelSet::stereo(), true);
    return b;
}

bool RandomizerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        auto set = layouts.outputBuses[i];
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo()) return false;
    }
    return layouts.inputBuses.isEmpty() || layouts.getMainInputChannelSet().isDisabled();
}

juce::AudioProcessorValueTreeState::ParameterLayout RandomizerProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::StringArray slots { "A", "B", "C", "D", "E", "F", "G", "H" };
    for (int i = 0; i < kMaxTracks; ++i)
    {
        juce::String id = "var_" + juce::String (i + 1);
        juce::String name = "Piste " + juce::String (i + 1) + " - variante";
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, slots, 0));
    }
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "evolve", 1 }, "Evolution automatique", false));
    // faders de la table de mixage (0.8.0) : 0 dB vers les trois quarts de la course
    for (int i = 0; i < kMaxTracks; ++i)
    {
        juce::NormalisableRange<float> rg (-60.0f, 6.0f, 0.1f);
        rg.setSkewForCentre (-12.0f);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "vol_" + juce::String (i + 1), 1 }, "Piste " + juce::String (i + 1) + " - volume", rg, 0.0f,
                                                                 juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "master", 1 }, "Volume general",
                                                             juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f));
    // MOUVEMENT : profondeur de toutes les modulations (0 = rack figé, 1 = tel que tiré, 2 = double)
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "movement", 1 }, "Mouvement",
                                                             juce::NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f));
    // LIBERTÉ (1.1.0) : les motifs vivent (retouches à chaque tour) et les phrases réservent des surprises
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "liberty", 1 }, juce::String::fromUTF8 ("Libert\xc3\xa9"),
                                                             juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.3f));
    return layout;
}

static int registerEnginesOnce() { rr::engines::registerAll(); return 0; }

RandomizerProcessor::RandomizerProcessor()
    : AudioProcessor ((registerEnginesOnce(), makeBuses())), apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < kMaxTracks; ++i)
        varParams[(size_t) i] = apvts.getRawParameterValue ("var_" + juce::String (i + 1));
    masterParam = apvts.getRawParameterValue ("master");
    evolveParam = apvts.getRawParameterValue ("evolve");
    movementParam = apvts.getRawParameterValue ("movement");
    libertyParam = apvts.getRawParameterValue ("liberty");
    for (int i = 0; i < kMaxTracks; ++i) volParams[(size_t) i] = apvts.getRawParameterValue ("vol_" + juce::String (i + 1));
    for (auto& m : uiMeter) m.store (0.0f);
    for (auto& s : uiSlot) s.store (0);
    for (auto& p : uiPeak) p.store (0.0f);
    random.setSeedRandomly();
    reloadStyles();
    if (! styles.empty())
    {
        // premier style techno par défaut
        for (size_t i = 0; i < styles.size(); ++i) if (styles[i].id() == "TECHNO_CARREE") styleIndex = (int) i;
        model = Generator::random (styles[(size_t) styleIndex], (uint32_t) random.nextInt());
    }
    scratch.assign (Runtime::kNumChannels, std::vector<float> (512, 0.0f));
    rebuildRuntime();
    startTimer (100);
}

RandomizerProcessor::~RandomizerProcessor()
{
    stopTimer();
    levelPool.removeAllJobs (true, 4000);
    exportPool.removeAllJobs (true, 10000);
    songPlan.store (nullptr);
    // modules de remplacement jamais arrivés au fil audio
    int s1, n1, s2, n2;
    fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) delete cmds[(size_t) (s1 + i)].ptr;
    for (int i = 0; i < n2; ++i) delete cmds[(size_t) (s2 + i)].ptr;
    fifo.finishedRead (n1 + n2);
    delete active;
    delete pending;
}

// ====================================================================== styles
juce::File RandomizerProcessor::getUserFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ANKS Labs").getChildFile ("RANDOMIZER X");
}

void RandomizerProcessor::reloadStyles()
{
    styles.clear();
    styleErrors.clear();
    fragmentStore().clear();
    juce::String currentId = model.styleId;

    auto addStyle = [this] (const std::string& text, const juce::String& origin)
    {
        std::string err;
        Recipe r;
        r.j = Json::parse (text, &err);
        if (! err.empty() || ! r.j.isObject()) { styleErrors << origin << " : " << err << "\n"; return; }
        r.file = origin.toStdString();
        if (isFragment (r.j))
        {
            // fragment de recette : un fragment perso remplace le fragment intégré de même nom
            auto& fs = fragmentStore();
            for (auto& f : fs)
                if (f.j.get ("fragment").str() == r.j.get ("fragment").str()) { f = r; return; }
            fs.push_back (r);
            return;
        }
        for (auto& s : styles)
            if (s.id() == r.id()) { s = r; return; } // un style perso remplace le style intégré de même id
        styles.push_back (r);
    };

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        int size = 0;
        const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        if (data && size > 0) addStyle (std::string (data, (size_t) size), {});
    }

    // dossier perso : Documents/ANKS Labs/RANDOMIZER X/Styles
    auto folder = getUserFolder().getChildFile ("Styles");
    folder.createDirectory();
    auto examples = folder.getChildFile ("Exemples (styles integres)");
    if (! examples.isDirectory() && examples.createDirectory())
    {
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            juce::String fn = BinaryData::getNamedResourceOriginalFilename (BinaryData::namedResourceList[i]);
            if (data && fn.isNotEmpty()) examples.getChildFile (fn).replaceWithData (data, (size_t) size);
        }
    }
    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.json;*.style"))
        addStyle (f.loadFileAsString().toStdString(), f.getFileName());
    // fragments perso : Documents/ANKS Labs/RANDOMIZER X/Styles/Fragments
    auto frag = folder.getChildFile ("Fragments");
    frag.createDirectory();
    for (auto& f : frag.findChildFiles (juce::File::findFiles, false, "*.json"))
        addStyle (f.loadFileAsString().toStdString(), "Fragments/" + f.getFileName());

    static const std::vector<std::string> order { "TECHNO", "ELECTRO", "INDUS", "HARDCORE", "IDM / AMBIENT" };
    auto rank = [] (const std::string& fam) { for (size_t i = 0; i < order.size(); ++i) if (order[i] == fam) return (int) i; return 99; };
    std::stable_sort (styles.begin(), styles.end(), [&] (const Recipe& a, const Recipe& b)
    {
        int ra = rank (a.family()), rb = rank (b.family());
        if (ra != rb) return ra < rb;
        return a.name() < b.name();
    });
    styleIndex = 0;
    for (size_t i = 0; i < styles.size(); ++i) if (juce::String (styles[i].id()) == currentId) styleIndex = (int) i;
    loadBadDraws();
}

// ====================================================================== mauvais tirages (0.2.0)
// Documents/ANKS Labs/RANDOMIZER X/MauvaisTirages.json : la liste de tes signalements.
// Chaque signalement garde le style, la variante, les surprises et la graine ; le générateur en tire des poids.
juce::File RandomizerProcessor::badDrawsFile() const
{
    return getUserFolder().getChildFile ("MauvaisTirages.json");
}

void RandomizerProcessor::loadBadDraws()
{
    auto& b = badStore();
    b.clear();
    const auto f = badDrawsFile();
    if (! f.existsAsFile()) return;
    std::string err;
    const Json j = Json::parse (f.loadFileAsString().toStdString(), &err);
    if (! err.empty()) return;
    const auto& list = j.get ("tirages");
    for (size_t i = 0; i < list.size(); ++i)
    {
        const auto& keys = list[i].get ("cles");
        for (size_t k = 0; k < keys.size(); ++k) if (keys[k].isString()) b[keys[k].str()]++;
    }
}

juce::String RandomizerProcessor::reportBadDraw()
{
    if (model.parts.empty() || model.styleId.empty()) return U8 ("Rien à signaler : appuie d'abord sur RANDOM.");
    const std::string pre = model.styleId + "|" + model.variante;
    Json keys = Json::array();
    Json surprises = Json::array();
    keys.push (Json (pre));
    for (auto& pt : model.parts)
        if (! pt.surprise.empty())
        {
            keys.push (Json (pre + "|" + pt.surprise));
            surprises.push (Json (pt.role + " : " + pt.surprise));
        }
    const auto f = badDrawsFile();
    f.getParentDirectory().createDirectory();
    Json root = Json::object();
    if (f.existsAsFile())
    {
        std::string err;
        Json old = Json::parse (f.loadFileAsString().toStdString(), &err);
        if (err.empty() && old.isObject()) root = old;
    }
    Json list = root.get ("tirages").isArray() ? root.get ("tirages") : Json::array();
    Json e = Json::object();
    e.set ("date", juce::Time::getCurrentTime().toString (true, true).toStdString());
    e.set ("style", model.styleId);
    e.set ("variante", model.variante.empty() ? std::string ("base") : model.variante);
    e.set ("ouverture", (double) model.ouverture);
    e.set ("graine", (double) model.seed);
    e.set ("surprises", surprises);
    e.set ("cles", keys);
    list.push (e);
    root.set ("tirages", list);
    f.replaceWithText (juce::String::fromUTF8 (root.dump (true).c_str()));
    loadBadDraws();
    return U8 ("Noté : ce mélange (") + juce::String::fromUTF8 (model.styleName.c_str())
         + (model.variante.empty() ? juce::String() : U8 (", ") + juce::String::fromUTF8 (model.variante.c_str()))
         + U8 (") sortira moins souvent. Signalements gardés dans Documents / ANKS Labs / RANDOMIZER X / MauvaisTirages.json");
}

// ====================================================================== moteur
void RandomizerProcessor::rebuildRuntime()
{
    for (int t = 0; t < kMaxTracks; ++t)
        trackIsDrum[(size_t) t].store (t < (int) model.parts.size() && roleIndex (model.parts[(size_t) t].role) <= 5);
    moduleRebuilds.clear();
    auto* rt = new Runtime (model, sr);
    rt->buildId = ++builtId;
    {
        std::lock_guard<std::mutex> lock (swapMutex);
        delete pending;
        pending = rt;
        pendingFresh = true;
    }
    ++modelVersion;
    styleTempo.store (model.tempo);
    publishSongPlan();
}

void RandomizerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = samplesPerBlock;
    scratch.assign (Runtime::kNumChannels, std::vector<float> (512, 0.0f));
    auto* rt = new Runtime (model, sr);
    rt->buildId = ++builtId;
    moduleRebuilds.clear();
    std::lock_guard<std::mutex> lock (swapMutex);
    delete active;
    active = rt;
    delete pending;
    pending = nullptr;
    pendingFresh = false;
    fifo.reset();
}

void RandomizerProcessor::post (Cmd c)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) cmds[(size_t) s1] = c;
    else if (n2 > 0) cmds[(size_t) s2] = c;
    else delete c.ptr; // file pleine : le module de remplacement n'ira pas au fil audio
    fifo.finishedWrite (n1 + n2);
}

void RandomizerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audioBlocks.fetch_add (1);
    const SongPlan* plan = songPlan.load (std::memory_order_acquire);

    // nouveau rack prêt ? (jamais bloquant)
    const bool engineAvailable = swapMutex.try_lock();
    if (engineAvailable)
    {
        if (pendingFresh) { std::swap (active, pending); pendingFresh = false; }
        swapMutex.unlock();
    }

    // commandes de l'interface
    if (engineAvailable)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        auto apply = [this] (const Cmd& c)
        {
            if (! active) return;
            switch (c.type)
            {
                case SetParam: active->setParam (c.a, c.b, c.v, true); break;
                case OffsetParam: if (active->buildId == c.build) active->offsetParam (c.a, c.b, c.v); break;
                case SetMute: active->setMute (c.a, c.v > 0.5f); break;
                case SetGlide: active->setGlide (c.a, c.v > 0.5f); break;
                case SetGlue: active->setGlue (c.v); break;
                case SetRouteDepth: active->setRouteDepth (c.a, c.b / kNumSlots, c.b % kNumSlots, c.v); break;
                case SetBusParam: active->setBusParam (c.a, c.b, c.v); break;
                case SetBusLevel: active->setBusLevel (c.a, c.v); break;
                case SetCeiling: active->setCeiling (c.v); break;
                case SetData: active->setData (c.a, c.b / 1024, c.b % 1024, c.v); break;
                case ReplaceModule:
                    if (active->buildId == c.b) active->replaceModule (c.a, c.ptr);
                    else active->dispose (c.ptr); // moteur déjà remplacé : on le jettera avec lui
                    break;
                default: break;
            }
        };
        for (int i = 0; i < n1; ++i) apply (cmds[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) apply (cmds[(size_t) (s2 + i)]);
        fifo.finishedRead (n1 + n2);
    }

    const int numSamples = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, numSamples);
    if (! active) return;
    active->movement = movementParam ? movementParam->load() : 1.0f;
    active->liberty = libertyParam ? libertyParam->load() : 0.3f;
    {
        float gains[kMaxTracks];
        for (int i = 0; i < kMaxTracks; ++i)
        {
            const float db = volParams[(size_t) i] ? volParams[(size_t) i]->load() : 0.0f;
            gains[i] = db <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (db);
        }
        active->setTrackGains (gains);
        active->masterGain = juce::Decibels::decibelsToGain (masterParam ? masterParam->load() : 0.0f, -60.0f);
    }

    // transport d'Ableton
    // tempo : celui d'Ableton ; sans hôte qui le donne (application seule), celui du style (1.3.0)
    double bpm = styleTempo.load(), ppq = 0.0;
    bool playing = false, hasBpm = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; hasBpm = true; }
            if (auto p = pos->getPpqPosition()) ppq = *p;
            playing = pos->getIsPlaying();
        }
    hostBpm.store (bpm);
    hostHasTempo.store (hasBpm);
    hostPlaying.store (playing);
    const bool songMode = plan && plan->on;
    if (songMode && ! songWasActive)
        std::fill_n (songLastSlot, kMaxTracks, 0);
    songWasActive = songMode;
    if (! playing && preview.load()) bpm = styleTempo.load();
    if (! playing)
    {
        const double jump = previewJump.exchange (-1.0);
        if (jump >= 0.0) internalPos16 = jump * 16.0;
    }
    double pos16;
    if (playing) { pos16 = ppq * 4.0; internalPos16 = pos16; }
    else if (preview.load()) { playing = true; pos16 = songMode ? plan->wrapPreview (internalPos16) : internalPos16; }
    else pos16 = internalPos16;
    songActive.store (songMode && playing);
    const double inc16 = bpm / 60.0 * 4.0 / sr;

    int desired[kMaxTracks];
    for (int i = 0; i < kMaxTracks; ++i) desired[i] = varParams[(size_t) i] ? (int) std::lround (varParams[(size_t) i]->load()) : 0;

    // Évolution automatique : chaque partie passe d'elle-même d'une variante à l'autre,
    // par phrases (4 mesures pour les batteries, 8 pour le reste), décalées d'une partie à l'autre
    if (playing && ! songMode && evolveParam && evolveParam->load() > 0.5f)
    {
        static const int pattern[16] = { 0, 0, 1, 0, 2, 0, 3, 7, 0, 4, 1, 0, 5, 2, 6, 7 };
        const long long bar = (long long) std::floor (pos16 / 16.0);
        for (int i = 0; i < kMaxTracks; ++i)
        {
            const int phrase = trackIsDrum[(size_t) i].load() ? 4 : 8;
            const long long k = bar / phrase + i * 3;
            desired[i] = pattern[(size_t) (k % 16)];
        }
    }

    // pointeurs de sortie : bus principal + un bus par rôle (ou tampon de secours)
    const int numBuses = getBusCount (false);
    const bool multi = multiOut.load();
    for (int off = 0; off < numSamples; off += 512)
    {
        const int n = std::min (512, numSamples - off);
        float* outs[Runtime::kNumChannels];
        for (int c = 0; c < Runtime::kNumChannels; ++c) outs[c] = scratch[(size_t) c].data();
        int ch = 0;
        for (int bIdx = 0; bIdx < numBuses && bIdx <= kMaxTracks; ++bIdx)
        {
            auto* bus = getBus (false, bIdx);
            const int nch = bus && bus->isEnabled() ? bus->getNumberOfChannels() : 0;
            if (nch >= 2 && ch + 1 < buffer.getNumChannels())
            {
                outs[bIdx * 2] = buffer.getWritePointer (ch, off);
                outs[bIdx * 2 + 1] = buffer.getWritePointer (ch + 1, off);
            }
            ch += nch;
        }
        if (songMode)
        {
            float gains[kMaxTracks], glideBars[kMaxTracks], mv = 1.0f;
            plan->controls (pos16, pos16 + n * inc16, active->numParts(), desired, gains, glideBars, mv,
                            movementParam ? movementParam->load() : 1.0f, songLastSlot);
            active->setSong (gains, glideBars);
            active->movement = mv;
        }
        else active->setSong (nullptr, nullptr);
        // notes MIDI d'Ableton pour les pistes qui en jouent (canal = numéro de piste)
        if (! midi.isEmpty() && active->hasMidiTracks())
            for (const auto meta : midi)
            {
                if (meta.samplePosition < off || meta.samplePosition >= off + n) continue;
                const auto msg = meta.getMessage();
                if (msg.isNoteOn()) active->addMidi (meta.samplePosition - off, msg.getChannel(), msg.getNoteNumber(), msg.getFloatVelocity(), true);
                else if (msg.isNoteOff()) active->addMidi (meta.samplePosition - off, msg.getChannel(), msg.getNoteNumber(), 0.0f, false);
                else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                    for (int nn = 0; nn < 128; ++nn) active->addMidi (meta.samplePosition - off, msg.getChannel(), nn, 0.0f, false);
            }
        active->process (pos16, bpm, playing, n, outs, multi, desired);
        if (playing) pos16 += n * inc16;
        if (playing && songMode && ! hostPlaying.load()) pos16 = plan->wrapPreview (pos16);
        // les tampons de secours ont été remplis puis ignorés
    }
    if (playing && ! hostPlaying.load()) internalPos16 = pos16;
    uiPos16.store (pos16);

    for (int p = 0; p < std::min (active->numParts(), kMaxParts); ++p)
    {
        uiSlot[(size_t) p].store (active->currentSlot (p));
        uiPeak[(size_t) p].store (std::max (uiPeak[(size_t) p].load() * 0.9f, active->peak (p)));
        for (int ch = 0; ch < 2; ++ch)
            uiMeter[(size_t) (p * 2 + ch)].store (std::max (uiMeter[(size_t) (p * 2 + ch)].load() * 0.9f, active->partPeakCh (p, ch)));
    }
    for (int b = 0; b < 2; ++b) uiBusMeter[(size_t) b].store (std::max (uiBusMeter[(size_t) b].load() * 0.9f, active->busPeak (b)));
    for (int ch = 0; ch < 2; ++ch) uiMaster[(size_t) ch].store (std::max (uiMaster[(size_t) ch].load() * 0.9f, active->masterPeak (ch)));
    uiGr.store (active->gainReductionDb());
    uiLufs.store (active->loudness());
    active->decayPeaks();
    midi.clear();
}


// ====================================================================== sauvegarde
void RandomizerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    auto* rack = xml->createNewChildElement ("RACK");
    rack->setAttribute ("json", juce::String (model.toJson().dump()));
    rack->setAttribute ("multiOut", multiOut.load());
    rack->setAttribute ("keepTracks", keepTracks ? 1 : 0);
    copyXmlToBinary (*xml, destData);
}

void RandomizerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (! xml) return;
    if (auto* rack = xml->getChildByName ("RACK"))
    {
        Model m = Model::fromJson (Json::parse (rack->getStringAttribute ("json").toStdString()));
        while ((int) m.parts.size() > kMaxTracks) m.removePart ((int) m.parts.size() - 1);
        if (! m.parts.empty() || ! m.modules.empty()) model = m;
        multiOut.store (rack->getBoolAttribute ("multiOut", false));
        keepTracks = rack->getIntAttribute ("keepTracks", 1) != 0;
        xml->removeChildElement (rack, true);
    }
    if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
    for (size_t i = 0; i < styles.size(); ++i) if (styles[i].id() == model.styleId) styleIndex = (int) i;
    undoStack.clear();
    rebuildRuntime();
}


juce::AudioProcessorEditor* RandomizerProcessor::createEditor() { return new RandomizerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RandomizerProcessor(); }
