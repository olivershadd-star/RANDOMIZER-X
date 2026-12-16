// RANDOMIZER X - ANKS Labs
// Processeur : Table de mixage et mise à niveau auto
#include "ProcCommon.h"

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
