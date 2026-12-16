// RANDOMIZER X - ANKS Labs
// Processeur : Export des boucles
#include "ProcCommon.h"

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
