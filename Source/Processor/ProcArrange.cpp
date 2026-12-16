// RANDOMIZER X - ANKS Labs
// Processeur : Arrange et export du morceau
#include "ProcCommon.h"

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
