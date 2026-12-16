// RANDOMIZER X - ANKS Labs
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "Engines/Engines.h"

#include <BinaryData.h>

using namespace rr;

static juce::String U8 (const char* t) { return juce::String::fromUTF8 (t); }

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

// ====================================================================== Arrange (1.0.0)
void RandomizerProcessor::publishSongPlan()
{
    auto np = std::make_unique<SongPlan> (SongPlan::build (model));
    songPlan.store (np.get(), std::memory_order_release);
    // l'ancien plan peut encore être lu par le tampon audio en cours : on le garde jusqu'au suivant
    if (songPlanOwned) songPlansRetired.push_back ({ audioBlocks.load() + 1, std::move (songPlanOwned) });
    songPlanOwned = std::move (np);
    const auto now = audioBlocks.load();
    songPlansRetired.erase (std::remove_if (songPlansRetired.begin(), songPlansRetired.end(), [now] (const auto& e) { return e.first <= now; }),
                            songPlansRetired.end());
    ++songVersion;
}

RandomizerProcessor::SongMemo RandomizerProcessor::memoSong() const
{
    SongMemo s;
    s.song = model.song;
    for (auto& p : model.parts) s.parts.push_back ({ p.role, p.blocks });
    return s;
}

void RandomizerProcessor::restoreSong (const SongMemo& memo)
{
    model.song = memo.song;
    for (size_t i = 0; i < model.parts.size(); ++i)
    {
        if (i < memo.parts.size() && memo.parts[i].first == model.parts[i].role) model.parts[i].blocks = memo.parts[i].second;
        else if (! model.song.sections.empty()) SongGen::fillTrack (model, (int) i, (uint32_t) random.nextInt());
        else model.parts[i].blocks.clear();
    }
}

void RandomizerProcessor::songUndoPoint() { pushUndo(); }

void RandomizerProcessor::setSongOn (bool on)
{
    if (model.song.on == on) return;
    model.song.on = on;
    publishSongPlan();
}

void RandomizerProcessor::clearArrangement()
{
    pushUndo();
    const int length = model.song.length;
    model.song = {};
    model.song.length = length;
    for (auto& part : model.parts) part.blocks.clear();
    publishSongPlan();
}

void RandomizerProcessor::setSongLength (int bars)
{
    bars = juce::jlimit (4, 512, bars);
    if (bars == model.song.length) return;
    pushUndo();
    model.song.length = bars;
    // les blocs et les sections au-delà de la fin sont coupés
    for (auto& pt : model.parts)
    {
        std::vector<SongBlock> kept;
        for (auto b : pt.blocks)
        {
            if (b.start >= bars) continue;
            b.len = juce::jmin (b.len, bars - b.start);
            kept.push_back (b);
        }
        pt.blocks = std::move (kept);
    }
    std::vector<SongSection> secs;
    for (auto sec : model.song.sections)
    {
        if (sec.start >= bars) continue;
        sec.len = juce::jmin (sec.len, bars - sec.start);
        secs.push_back (sec);
    }
    model.song.sections = std::move (secs);
    if (model.song.loopEnd > bars) model.song.loopEnd = bars;
    if (model.song.loopStart >= model.song.loopEnd) model.song.loopStart = model.song.loopEnd = 0;
    publishSongPlan();
}

void RandomizerProcessor::setSongLoop (int start, int end)
{
    start = juce::jlimit (0, model.song.length, start);
    end = juce::jlimit (0, model.song.length, end);
    if (end <= start) start = end = 0;
    model.song.loopStart = start;
    model.song.loopEnd = end;
    publishSongPlan();
}

void RandomizerProcessor::setBlocks (int track, const std::vector<SongBlock>& blocks)
{
    if (! validTrack (track)) return;
    auto& v = model.parts[(size_t) track].blocks;
    v.clear();
    for (auto b : blocks)
    {
        b.start = juce::jmax (0, b.start);
        if (b.start >= model.song.length) continue;
        b.len = juce::jlimit (1, model.song.length - b.start, b.len);
        b.slot = juce::jlimit (0, kNumSlots - 1, b.slot);
        v.push_back (b);
    }
    std::sort (v.begin(), v.end(), [] (const SongBlock& a, const SongBlock& b) { return a.start < b.start; });
    publishSongPlan();
}

void RandomizerProcessor::setSections (const std::vector<SongSection>& sections)
{
    model.song.sections = sections;
    std::sort (model.song.sections.begin(), model.song.sections.end(), [] (const SongSection& a, const SongSection& b) { return a.start < b.start; });
    publishSongPlan();
}

void RandomizerProcessor::setMovementCurve (const std::vector<std::pair<float, float>>& points)
{
    model.song.movement = points;
    for (auto& [b, v] : model.song.movement) { b = juce::jlimit (0.0f, (float) model.song.length, b); v = juce::jlimit (0.0f, 2.0f, v); }
    std::sort (model.song.movement.begin(), model.song.movement.end());
    publishSongPlan();
}

void RandomizerProcessor::doStructureAuto()
{
    pushUndo();
    SongGen::structureAuto (model, (uint32_t) random.nextInt(),
                           styles.empty() ? std::string() : styles[(size_t) styleIndex].family());
    publishSongPlan();
    ++modelVersion;
}

void RandomizerProcessor::doFillTrack (int track)
{
    if (! validTrack (track)) return;
    pushUndo();
    if (model.song.sections.empty()) model.song.sections = SongGen::sections (model.song.length);
    SongGen::fillTrack (model, track, (uint32_t) random.nextInt());
    publishSongPlan();
}

void RandomizerProcessor::doSongSections()
{
    pushUndo();
    model.song.sections = SongGen::sections (model.song.length);
    publishSongPlan();
}

void RandomizerProcessor::doSongMovement()
{
    pushUndo();
    if (model.song.sections.empty()) model.song.sections = SongGen::sections (model.song.length);
    Rng r ((uint32_t) random.nextInt());
    model.song.movement = SongGen::movement (model.song, r);
    publishSongPlan();
}

int RandomizerProcessor::doVaryBlock (int track, int block, float amount)
{
    if (styles.empty() || ! validTrack (track)) return -1;
    auto& pt = model.parts[(size_t) track];
    if (block < 0 || block >= (int) pt.blocks.size()) return -1;
    const int src = pt.blocks[(size_t) block].slot;
    // une variante libre de préférence (aucun autre bloc ne s'en sert), sinon la moins utilisée
    int uses[kNumSlots] {};
    for (size_t i = 0; i < pt.blocks.size(); ++i) if ((int) i != block) uses[pt.blocks[i].slot] += pt.blocks[i].len;
    int dst = -1;
    for (int s = 1; s < kNumSlots && dst < 0; ++s) if (s != src && uses[s] == 0) dst = s;
    for (int s = 1; s < kNumSlots; ++s) if (s != src && (dst < 0 || uses[s] < uses[dst])) dst = s;
    if (dst < 0) return -1;
    pushUndo();
    Generator::varySlot (model, styles[(size_t) styleIndex], track, src, dst, amount, (uint32_t) random.nextInt());
    auto& b = model.parts[(size_t) track].blocks[(size_t) block];
    b.slot = dst;
    b.note = amount < 0.35f ? "vari\xc3\xa9 l\xc3\xa9ger" : (amount < 0.7f ? "vari\xc3\xa9 moyen" : "vari\xc3\xa9 fort");
    rebuildRuntime();
    return dst;
}

void RandomizerProcessor::setPreviewBar (double bar) { previewJump.store (juce::jmax (0.0, bar)); }

bool RandomizerProcessor::songPlaying() const { return songActive.load(); }

// Export du morceau : rendu hors temps réel de toutes les mesures, une piste WAV + MIDI par piste, les bus, le mix
struct SongExportJob : public juce::ThreadPoolJob
{
    SongExportJob (RandomizerProcessor& p, Model m, double b, std::array<float, kMaxTracks> g, float mg, float mvKnob, float lib)
        : juce::ThreadPoolJob ("export du morceau"), proc (p), model (std::move (m)), bpm (b), gains (g), masterGain (mg), movementKnob (mvKnob), liberty (lib) {}

    JobStatus runJob() override
    {
        juce::String msg;
        juce::File folder;
        try { folder = render (msg); }
        catch (...) { msg = "Export interrompu"; }
        {
            const juce::ScopedLock sl (proc.exportLock);
            proc.exportMessage = msg;
            proc.exportFolder = folder;
            proc.exportReady = true;
        }
        proc.songExporting.store (false);
        return jobHasFinished;
    }

    juce::File render (juce::String& message)
    {
        const double esr = 48000.0;
        const SongPlan plan = SongPlan::build (model);
        const int bars = plan.length, tailBars = 2;
        const double samplesPerBar = 60.0 / bpm * 4.0 * esr;
        const int songSamples = (int) std::lround (samplesPerBar * bars);
        const int total = (int) std::lround (samplesPerBar * (bars + tailBars));
        Runtime rt (model, esr);
        rt.setTrackGains (gains.data());
        rt.masterGain = masterGain;
        rt.liberty = liberty;
        rt.recordNotes = true;
        std::vector<juce::AudioBuffer<float>> outBufs ((size_t) kMaxTracks + 3, juce::AudioBuffer<float> (2, total));
        for (auto& b : outBufs) b.clear();
        std::vector<std::vector<float>> tmp (Runtime::kNumChannels, std::vector<float> (512));
        float* ptrs[Runtime::kNumChannels];
        for (int c = 0; c < Runtime::kNumChannels; ++c) ptrs[c] = tmp[(size_t) c].data();
        const double inc16 = bpm / 60.0 * 4.0 / esr;
        double pos16 = 0.0;
        int desired[kMaxTracks] {}, last[kMaxTracks] {};
        float g[kMaxTracks], gl[kMaxTracks];
        for (int done = 0; done < total; done += 512)
        {
            if (shouldExit()) { message = "Export interrompu"; return {}; }
            const int n = std::min (512, total - done);
            float mv = 1.0f;
            plan.controls (pos16, pos16 + n * inc16, rt.numParts(), desired, g, gl, mv, movementKnob, last);
            rt.setSong (g, gl);
            rt.movement = mv;
            rt.process (pos16, bpm, true, n, ptrs, false, desired);
            pos16 += n * inc16;
            for (int ch = 0; ch < 2; ++ch) outBufs[0].copyFrom (ch, done, tmp[(size_t) ch].data(), n);
            for (int t = 0; t < kMaxTracks; ++t)
                for (int ch = 0; ch < 2; ++ch) outBufs[(size_t) t + 1].copyFrom (ch, done, tmp[(size_t) (2 + 2 * t + ch)].data(), n);
            for (int b = 0; b < 2; ++b)
                for (int ch = 0; ch < 2; ++ch) outBufs[(size_t) kMaxTracks + 1 + (size_t) b].copyFrom (ch, done, tmp[(size_t) (Runtime::kBusChannels + 2 * b + ch)].data(), n);
            proc.songExportProg.store (0.9f * (float) (done + n) / (float) total);
        }
        juce::ignoreUnused (songSamples);

        auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S");
        auto styleName = juce::File::createLegalFileName (juce::String (model.styleName.empty() ? "morceau" : model.styleName));
        auto folder = proc.getUserFolder().getChildFile ("Exports").getChildFile (styleName + "_morceau_" + juce::String ((int) std::lround (bpm)) + "bpm_" + stamp);
        folder.createDirectory();
        juce::WavAudioFormat wav;
        auto writeWav = [&] (const juce::File& f, const juce::AudioBuffer<float>& b)
        {
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (! os) return false;
            auto options = juce::AudioFormatWriterOptions().withSampleRate (esr).withNumChannels (2).withBitsPerSample (24);
            auto writer = wav.createWriterFor (os, options);
            if (! writer) return false;
            return writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        };
        int files = 0;
        if (writeWav (folder.getChildFile ("00_Morceau.wav"), outBufs[0])) ++files;
        if (outBufs[(size_t) kMaxTracks + 1].getMagnitude (0, total) > 1e-5f && writeWav (folder.getChildFile ("99_Bus_A_reverbe.wav"), outBufs[(size_t) kMaxTracks + 1])) ++files;
        if (outBufs[(size_t) kMaxTracks + 2].getMagnitude (0, total) > 1e-5f && writeWav (folder.getChildFile ("99_Bus_B_delay.wav"), outBufs[(size_t) kMaxTracks + 2])) ++files;
        for (int t = 0; t < (int) model.parts.size() && t < kMaxTracks; ++t)
        {
            const int ro = roleIndex (model.parts[(size_t) t].role);
            if (ro < 0 || model.parts[(size_t) t].blocks.empty()) continue;
            const juce::String base = juce::String (t + 1).paddedLeft ('0', 2) + "_" + juce::String::fromUTF8 (kRoleNames[(size_t) ro]);
            if (writeWav (folder.getChildFile (base + ".wav"), outBufs[(size_t) t + 1])) ++files;
            // MIDI : seulement les notes jouées dans un bloc
            juce::MidiMessageSequence seq;
            std::array<bool, 128> kept {};
            if ((size_t) t < rt.capture.size())
                for (auto& e : rt.capture[(size_t) t])
                {
                    const long long bar = (long long) std::floor (e.pos16 / 16.0);
                    const bool inBlock = bar >= 0 && bar < plan.length && plan.slot[(size_t) t][(size_t) bar] >= 0;
                    const int note = juce::jlimit (0, 127, e.note);
                    if (e.on) { kept[(size_t) note] = inBlock; if (! inBlock) continue; }
                    else if (! kept[(size_t) note]) continue;
                    const double ticks = juce::jlimit (0.0, (bars + tailBars) * 4.0 * 960.0, e.pos16 / 4.0 * 960.0);
                    auto mm = e.on ? juce::MidiMessage::noteOn (1, note, juce::jlimit (0.05f, 1.0f, e.vel)) : juce::MidiMessage::noteOff (1, note);
                    mm.setTimeStamp (ticks);
                    seq.addEvent (mm);
                }
            if (seq.getNumEvents() > 0)
            {
                seq.sort();
                seq.updateMatchedPairs();
                juce::MidiMessageSequence withTempo;
                auto tempo = juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm));
                tempo.setTimeStamp (0);
                withTempo.addEvent (tempo);
                withTempo.addSequence (seq, 0);
                juce::MidiFile mf;
                mf.setTicksPerQuarterNote (960);
                mf.addTrack (withTempo);
                auto f = folder.getChildFile (base + ".mid");
                f.deleteFile();
                juce::FileOutputStream fos (f);
                if (fos.openedOk() && mf.writeTo (fos)) ++files;
            }
        }
        proc.songExportProg.store (1.0f);
        const int secs = (int) std::lround (bars * 4.0 * 60.0 / bpm);
        message = juce::String (files) + " fichiers exportes (" + juce::String (bars) + " mesures, " + juce::String (secs / 60) + ":"
                  + juce::String (secs % 60).paddedLeft ('0', 2) + " a " + juce::String ((int) std::lround (bpm)) + " BPM)";
        return folder;
    }

    RandomizerProcessor& proc;
    Model model;
    double bpm;
    std::array<float, kMaxTracks> gains;
    float masterGain, movementKnob, liberty;
};

void RandomizerProcessor::startSongExport()
{
    if (songExporting.load()) return;
    songExporting.store (true);
    songExportProg.store (0.0f);
    {
        const juce::ScopedLock sl (exportLock);
        exportReady = false;
    }
    std::array<float, kMaxTracks> gains {};
    for (int i = 0; i < kMaxTracks; ++i)
    {
        const float db = volParams[(size_t) i] ? volParams[(size_t) i]->load() : 0.0f;
        gains[(size_t) i] = db <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (db);
    }
    const double bpm = hostHasTempo.load() && hostBpm.load() > 20.0 ? hostBpm.load() : model.tempo;
    const float mg = juce::Decibels::decibelsToGain (masterParam ? masterParam->load() : 0.0f, -60.0f);
    exportPool.addJob (new SongExportJob (*this, model, bpm, gains, mg, movementParam ? movementParam->load() : 1.0f, libertyParam ? libertyParam->load() : 0.3f), true);
}

bool RandomizerProcessor::takeSongExportResult (juce::String& message, juce::File& folder)
{
    const juce::ScopedLock sl (exportLock);
    if (! exportReady) return false;
    exportReady = false;
    message = exportMessage;
    folder = exportFolder;
    return true;
}

void RandomizerProcessor::waitForSongExport()
{
    for (int i = 0; i < 6000 && songExporting.load(); ++i) juce::Thread::sleep (50);
}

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

// ====================================================================== table de mixage
float RandomizerProcessor::getOutParam (int track, const char* name) const
{
    if (! validTrack (track)) return 0.0f;
    const int om = model.parts[(size_t) track].outModule;
    auto* d = om >= 0 ? findModule (model.modules[(size_t) om].type) : nullptr;
    const int k = d ? d->param (name) : -1;
    return k >= 0 ? getKnob (om, k) : 0.0f;
}

void RandomizerProcessor::setOutParam (int track, const char* name, float value)
{
    if (! validTrack (track)) return;
    const int om = model.parts[(size_t) track].outModule;
    auto* d = om >= 0 ? findModule (model.modules[(size_t) om].type) : nullptr;
    const int k = d ? d->param (name) : -1;
    if (k >= 0) setKnob (om, k, value);
}

float RandomizerProcessor::getBusParam (int bus, const char* name) const
{
    if (bus < 0 || bus > 1) return 0.0f;
    auto* d = findModule (model.buses[(size_t) bus].type);
    const int k = d ? d->param (name) : -1;
    return k >= 0 && k < (int) model.buses[(size_t) bus].p.size() ? model.buses[(size_t) bus].p[(size_t) k] : 0.0f;
}

void RandomizerProcessor::setBusParam (int bus, const char* name, float value)
{
    if (bus < 0 || bus > 1) return;
    auto* d = findModule (model.buses[(size_t) bus].type);
    const int k = d ? d->param (name) : -1;
    if (k < 0) return;
    model.setBusParam (bus, name, value);
    post ({ SetBusParam, bus, k, model.buses[(size_t) bus].p[(size_t) k] });
}

void RandomizerProcessor::setBusLevel (int bus, float db)
{
    if (bus < 0 || bus > 1) return;
    model.busDb[(size_t) bus] = db;
    post ({ SetBusLevel, bus, 0, db });
}

void RandomizerProcessor::setGlue (float g)
{
    model.glue = juce::jlimit (0.0f, 1.0f, g);
    post ({ SetGlue, 0, 0, model.glue });
}

void RandomizerProcessor::setCeiling (float db)
{
    model.ceiling = juce::jlimit (-12.0f, 0.0f, db);
    post ({ SetCeiling, 0, 0, model.ceiling });
}

void RandomizerProcessor::setAutoLevel (bool on)
{
    model.autoLevel = on;
    ++modelVersion;
    if (on) scheduleAutoLevel ({});
}

// ---------------------------------------------------------------- mise à niveau automatique
// Un moteur à part joue 4 mesures du rack (sur un autre fil) ; on mesure chaque piste et on cale son
// réglage TRIM pour qu'elle tombe au niveau de son rôle. Le fader de l'utilisateur n'est pas touché.
float RandomizerProcessor::levelTarget (const std::string& role)
{
    static const std::map<std::string, float> t { { "KICK", -11 }, { "SNARE", -18 }, { "CLAP", -18 }, { "HAT", -23 }, { "PERC", -20 }, { "BASS", -15 },
                                                  { "LEAD", -20 }, { "CHORD", -21 }, { "PAD", -21 }, { "ATMOS", -25 }, { "DRONE", -23 } };
    auto it = t.find (role);
    return it == t.end() ? 99.0f : it->second; // 99 : rôle trop rare pour être mesuré (cymbale, FX)
}

struct LevelJob : juce::ThreadPoolJob
{
    LevelJob (RandomizerProcessor& p, std::string j, std::vector<std::pair<int, uint32_t>> t, int g, double b, const int* slots)
        : juce::ThreadPoolJob ("mise a niveau"), proc (p), json (std::move (j)), tracks (std::move (t)), gen (g), bpm (b)
    {
        std::copy (slots, slots + kMaxTracks, desired);
    }

    JobStatus runJob() override
    {
        Model m = Model::fromJson (Json::parse (json));
        for (auto& pt : m.parts) { pt.mute = false; pt.solo = false; }
        const double esr = 32000.0;
        std::vector<RandomizerProcessor::LevelResult> out;
        {
            Runtime rt (m, esr);
            rt.surprises = false;
            float gains[kMaxTracks];
            std::fill (gains, gains + kMaxTracks, 1.0f);
            rt.setTrackGains (gains);
            const double inc16 = bpm / 60.0 * 4.0 / esr;
            const int total = (int) (4.0 * 16.0 / inc16), skip = (int) (8.0 / inc16);
            std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
            float* ptrs[Runtime::kNumChannels];
            for (int c = 0; c < Runtime::kNumChannels; ++c) ptrs[c] = buf[(size_t) c].data();
            std::vector<double> sum ((size_t) kMaxTracks, 0.0);
            double pos16 = 0.0;
            long long counted = 0;
            for (int done = 0; done < total; done += 512)
            {
                if (shouldExit()) return jobHasFinished;
                const int n = std::min (512, total - done);
                rt.process (pos16, bpm, true, n, ptrs, true, desired);
                pos16 += n * inc16;
                if (done < skip) continue;
                for (int t = 0; t < kMaxTracks; ++t)
                {
                    const float* l = ptrs[2 + 2 * t];
                    const float* r = ptrs[3 + 2 * t];
                    double s = 0;
                    for (int i = 0; i < n; ++i) s += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
                    sum[(size_t) t] += s;
                }
                counted += n;
            }
            for (auto& [t, seed] : tracks)
            {
                if (t < 0 || t >= kMaxTracks || counted == 0) continue;
                const double ms = sum[(size_t) t] / (double) counted;
                out.push_back ({ t, seed, ms > 1e-12 ? (float) (10.0 * std::log10 (ms)) : -120.0f });
            }
        }
        {
            std::lock_guard<std::mutex> lock (proc.levelMutex);
            if (gen == proc.levelGen) { proc.levelResults = std::move (out); proc.levelDoneGen = gen; proc.levelBusy.store (false); }
        }
        return jobHasFinished;
    }

    RandomizerProcessor& proc;
    std::string json;
    std::vector<std::pair<int, uint32_t>> tracks;
    int gen;
    double bpm;
    int desired[kMaxTracks] {}; // on mesure la variante que la piste joue
};

void RandomizerProcessor::scheduleAutoLevel (std::vector<int> tracks)
{
    if (! model.autoLevel || model.parts.empty()) return;
    if (tracks.empty()) for (int t = 0; t < (int) model.parts.size(); ++t) if (! model.parts[(size_t) t].locked) tracks.push_back (t);
    std::vector<std::pair<int, uint32_t>> list;
    for (int t : tracks)
        if (validTrack (t) && levelTarget (model.parts[(size_t) t].role) < 50.0f) list.push_back ({ t, model.parts[(size_t) t].seed });
    if (list.empty()) return;
    int gen;
    {
        std::lock_guard<std::mutex> lock (levelMutex);
        gen = ++levelGen;
        levelResults.clear();
    }
    levelPool.removeAllJobs (true, 0);
    levelBusy.store (true);
    const double bpm = hostHasTempo.load() && hostBpm.load() > 20.0 ? hostBpm.load() : model.tempo;
    int slots[kMaxTracks];
    for (int i = 0; i < kMaxTracks; ++i) slots[i] = juce::jlimit (0, kNumSlots - 1, varParams[(size_t) i] ? (int) std::lround (varParams[(size_t) i]->load()) : 0);
    levelPool.addJob (new LevelJob (*this, model.toJson().dump(), std::move (list), gen, bpm, slots), true);
}

void RandomizerProcessor::applyLevelResults()
{
    std::vector<LevelResult> res;
    {
        std::lock_guard<std::mutex> lock (levelMutex);
        if (levelDoneGen != levelGen || levelResults.empty()) return;
        res = std::move (levelResults);
        levelResults.clear();
    }
    for (auto& r : res)
    {
        if (! validTrack (r.track) || model.parts[(size_t) r.track].seed != r.seed || r.measuredDb < -75.0f) continue;
        const auto& pt = model.parts[(size_t) r.track];
        const float target = levelTarget (pt.role);
        if (target > 50.0f) continue;
        const float level = getOutParam (r.track, "LEVEL"), trim = getOutParam (r.track, "TRIM");
        const float raw = r.measuredDb - level - trim;
        setOutParam (r.track, "TRIM", juce::jlimit (-30.0f, 30.0f, target - raw));
    }
}

void RandomizerProcessor::waitForLevelJob()
{
    for (int i = 0; i < 600 && levelBusy.load(); ++i) juce::Thread::sleep (50);
    applyLevelResults();
}

// ====================================================================== export
juce::File RandomizerProcessor::exportLoops (int bars, juce::String& message)
{
    const double esr = 48000.0;
    const double bpm = hostHasTempo.load() && hostBpm.load() > 20.0 ? hostBpm.load() : model.tempo;
    const double samplesPerBar = 60.0 / bpm * 4.0 * esr;
    const int total = (int) std::lround (samplesPerBar * bars);
    int desired[kMaxTracks];
    for (int i = 0; i < kMaxTracks; ++i) desired[i] = varParams[(size_t) i] ? (int) std::lround (varParams[(size_t) i]->load()) : 0;

    Runtime rt (model, esr);
    rt.movement = movementParam ? movementParam->load() : 1.0f;
    rt.liberty = libertyParam ? libertyParam->load() : 0.3f;
    rt.surprises = false;   // une boucle doit se raccorder
    {
        float gains[kMaxTracks];
        for (int i = 0; i < kMaxTracks; ++i)
        {
            const float db = volParams[(size_t) i] ? volParams[(size_t) i]->load() : 0.0f;
            gains[i] = db <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (db);
        }
        rt.setTrackGains (gains);
        rt.masterGain = juce::Decibels::decibelsToGain (masterParam ? masterParam->load() : 0.0f, -60.0f);
    }
    std::vector<juce::AudioBuffer<float>> outBufs ((size_t) kMaxTracks + 3, juce::AudioBuffer<float> (2, total));
    for (auto& b : outBufs) b.clear();
    std::vector<std::vector<float>> tmp (Runtime::kNumChannels, std::vector<float> (512));
    float* ptrs[Runtime::kNumChannels];
    for (int c = 0; c < Runtime::kNumChannels; ++c) ptrs[c] = tmp[(size_t) c].data();

    // un premier passage pour charger les queues d'effets, puis on enregistre :
    // la boucle exportée se raccorde sans trou
    double pos16 = 0.0;
    const double inc16 = bpm / 60.0 * 4.0 / esr;
    const double startRec = bars * 16.0;
    for (int pass = 0; pass < 2; ++pass)
    {
        rt.recordNotes = pass == 1;
        for (int done = 0; done < total; done += 512)
        {
            const int n = std::min (512, total - done);
            rt.process (pos16, bpm, true, n, ptrs, false, desired);
            pos16 += n * inc16;
            if (pass == 0) continue;
            for (int ch = 0; ch < 2; ++ch) outBufs[0].copyFrom (ch, done, tmp[(size_t) ch].data(), n);
            for (int t = 0; t < kMaxTracks; ++t)
                for (int ch = 0; ch < 2; ++ch) outBufs[(size_t) t + 1].copyFrom (ch, done, tmp[(size_t) (2 + 2 * t + ch)].data(), n);
            for (int b = 0; b < 2; ++b)
                for (int ch = 0; ch < 2; ++ch) outBufs[(size_t) kMaxTracks + 1 + (size_t) b].copyFrom (ch, done, tmp[(size_t) (Runtime::kBusChannels + 2 * b + ch)].data(), n);
        }
    }

    auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S");
    auto styleName = juce::File::createLegalFileName (juce::String (model.styleName.empty() ? "rack" : model.styleName));
    auto folder = getUserFolder().getChildFile ("Exports").getChildFile (styleName + "_" + juce::String ((int) std::lround (bpm)) + "bpm_" + stamp);
    folder.createDirectory();

    juce::WavAudioFormat wav;
    auto writeWav = [&] (const juce::File& f, const juce::AudioBuffer<float>& b)
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (! os) return false;
        auto options = juce::AudioFormatWriterOptions().withSampleRate (esr).withNumChannels (2).withBitsPerSample (24);
        auto writer = wav.createWriterFor (os, options);
        if (! writer) return false;
        return writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    };

    int files = 0;
    if (writeWav (folder.getChildFile ("00_Mix.wav"), outBufs[0])) ++files;
    // retours des bus (réverbe, delay) : à mettre sous les pistes dans Ableton
    if (outBufs[(size_t) kMaxTracks + 1].getMagnitude (0, total) > 1e-5f && writeWav (folder.getChildFile ("99_Bus_A_reverbe.wav"), outBufs[(size_t) kMaxTracks + 1])) ++files;
    if (outBufs[(size_t) kMaxTracks + 2].getMagnitude (0, total) > 1e-5f && writeWav (folder.getChildFile ("99_Bus_B_delay.wav"), outBufs[(size_t) kMaxTracks + 2])) ++files;
    for (int t = 0; t < (int) model.parts.size() && t < kMaxTracks; ++t)
    {
        const int ro = roleIndex (model.parts[(size_t) t].role);
        if (ro < 0) continue;
        juce::String base = juce::String (t + 1).paddedLeft ('0', 2) + "_" + juce::String::fromUTF8 (kRoleNames[(size_t) ro]);
        if (writeWav (folder.getChildFile (base + ".wav"), outBufs[(size_t) t + 1])) ++files;

        // MIDI de cette piste
        juce::MidiMessageSequence seq;
        for (size_t pi = (size_t) t; pi == (size_t) t && pi < rt.capture.size(); ++pi)
        {
            for (auto& e : rt.capture[pi])
            {
                double q = (e.pos16 - startRec) / 4.0;
                if (q < 0) continue;
                double ticks = q * 960.0;
                if (ticks > bars * 4.0 * 960.0) ticks = bars * 4.0 * 960.0;
                auto msg = e.on ? juce::MidiMessage::noteOn (1, e.note, juce::jlimit (0.05f, 1.0f, e.vel)) : juce::MidiMessage::noteOff (1, e.note);
                msg.setTimeStamp (ticks);
                seq.addEvent (msg);
            }
        }
        if (seq.getNumEvents() > 0)
        {
            seq.sort();
            seq.updateMatchedPairs();
            juce::MidiMessageSequence withTempo;
            auto tempo = juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm));
            tempo.setTimeStamp (0);
            withTempo.addEvent (tempo);
            withTempo.addSequence (seq, 0);
            juce::MidiFile mf;
            mf.setTicksPerQuarterNote (960);
            mf.addTrack (withTempo);
            auto f = folder.getChildFile (base + ".mid");
            f.deleteFile();
            juce::FileOutputStream fos (f);
            if (fos.openedOk() && mf.writeTo (fos)) ++files;
        }
    }
    message = juce::String (files) + " fichiers exportes (" + juce::String (bars) + " mesures a " + juce::String ((int) std::lround (bpm)) + " BPM)";
    return folder;
}

juce::AudioProcessorEditor* RandomizerProcessor::createEditor() { return new RandomizerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RandomizerProcessor(); }
