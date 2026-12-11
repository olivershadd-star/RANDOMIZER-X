#include "Project.h"
#include "Presets.h"
#include "Engine/Mfx.h"

namespace mcr7
{
    // ================================================================ Clip
    void Clip::clear()
    {
        settings.reset (clipDefs);
        loop.store (nullptr);
        for (auto& l : motion) l.clear();
        for (auto& s : tone) s.clear();
        for (auto& row : drum)
            for (auto& c : row)
                c.clear();
    }

    bool Clip::hasContent() const noexcept
    {
        if (loop.load (std::memory_order_relaxed) != nullptr)
            return true;
        for (auto& s : tone)
            if (! s.isEmpty())
                return true;
        for (auto& row : drum)
            for (auto& c : row)
                if (c.vel.load (std::memory_order_relaxed) > 0)
                    return true;
        return false;
    }

    bool Clip::hasMotion() const noexcept
    {
        for (auto& l : motion)
            if (l.kind.load() != Motion::None)
                return true;
        return false;
    }

    MotionLane* Clip::findOrCreateLane (int kind, int param, int inst) noexcept
    {
        for (auto& l : motion)
            if (l.kind.load() == kind && l.param.load() == param && (kind != Motion::DrumInst || l.inst.load() == inst))
                return &l;
        for (auto& l : motion)
            if (l.kind.load() == Motion::None)
            {
                for (auto& x : l.v) x.store (Motion::kEmpty);
                l.param.store (param);
                l.inst.store (inst);
                l.kind.store (kind);
                return &l;
            }
        return nullptr;
    }

    void Clip::copyFrom (const Clip& o) noexcept
    {
        for (size_t l = 0; l < motion.size(); ++l)
        {
            motion[l].kind.store (o.motion[l].kind.load());
            motion[l].param.store (o.motion[l].param.load());
            motion[l].inst.store (o.motion[l].inst.load());
            for (size_t k = 0; k < (size_t) kMaxSteps; ++k)
                motion[l].v[k].store (o.motion[l].v[k].load());
        }
        for (int i = 0; i < ClipP::Count; ++i)
            settings.v[(size_t) i].store (o.settings.get (i), std::memory_order_relaxed);
        loop.store (o.loop.load());

        for (size_t s = 0; s < tone.size(); ++s)
        {
            for (size_t n = 0; n < (size_t) kNotesPerStep; ++n)
            {
                tone[s].note[n].store (o.tone[s].note[n].load());
                tone[s].vel [n].store (o.tone[s].vel [n].load());
                tone[s].len [n].store (o.tone[s].len [n].load());
            }
            tone[s].sta.store (o.tone[s].sta.load());

            for (size_t i = 0; i < (size_t) kDrumInsts; ++i)
            {
                drum[s][i].vel.store (o.drum[s][i].vel.load());
                drum[s][i].mte.store (o.drum[s][i].mte.load());
                drum[s][i].sub.store (o.drum[s][i].sub.load());
                drum[s][i].sta.store (o.drum[s][i].sta.load());
            }
        }
    }

    // ================================================================ Instruments et Tones
    void DrumInst::reset()
    {
        p.reset (drumDefs);
        for (auto& l : layers)
        {
            l.p.reset (layerDefs);
            l.sample.store (nullptr);
        }
    }

    bool DrumInst::hasSound() const noexcept { return firstSample() != nullptr; }

    const SampleData* DrumInst::firstSample() const noexcept
    {
        for (auto& l : layers)
            if (auto* s = l.sample.load (std::memory_order_relaxed))
                return s;
        return nullptr;
    }

    void ToneData::reset()
    {
        common.reset (toneDefs);
        for (int i = 0; i < kNumPartials; ++i)
        {
            partials[(size_t) i].reset (partialDefs);
            pcm[(size_t) i].store (nullptr);
        }
        partials[0].set (partialDefs, PartialP::Switch, 1);
        Mfx::setType (mfx, Mfx::Thru);
        name = "INIT TONE";
    }

    // ================================================================ Track
    void Track::resetSound()
    {
        mix.reset (trackDefs);
        tone.reset();
        for (auto& inst : insts)
            inst.reset();
        Mfx::setType (kitMfx, Mfx::Thru);
        kitName = "KIT";
    }

    void Track::reset()
    {
        resetSound();
        for (auto& c : clips) c.clear();
        currentClip.store (0);
        queuedClip.store (-1);
        running.store (true);
    }

    // ================================================================ Project
    Project::Project()
    {
        formatManager.registerBasicFormats();
        reset();
    }

    void Project::reset()
    {
        global.reset (globalDefs);
        Mfx::setType (globalMfx, Mfx::SuperFilter);
        globalMfxOn.store (false);
        name = "INIT PROJECT";
        for (auto& sc : scenes) sc.clear();
        currentScene.store (-1);

        for (int t = 0; t < kNumTracks; ++t)
        {
            tracks[(size_t) t].reset();
            // Repartition par defaut : piste 1 = batterie, les autres = synthe
            tracks[(size_t) t].type.store (t == 0 ? Choices::TrackDrum : Choices::TrackTone);
        }

        loadDefaultKit (0);

        // Sons de depart pris dans la banque ANKS
        applyTonePreset (tracks[1].tone, findTonePreset ("ACID BASS"));
        applyTonePreset (tracks[2].tone, findTonePreset ("SQUARE LEAD"));
        applyTonePreset (tracks[3].tone, findTonePreset ("WARM PAD"));
        tracks[2].mix.set (trackDefs, TrackP::DlySend, 40);
        tracks[3].mix.set (trackDefs, TrackP::RevSend, 60);
    }

    SampleData* Project::storeSample (std::unique_ptr<SampleData> s)
    {
        auto* raw = s.get();
        sampleStore.push_back (std::move (s));
        return raw;
    }

    SampleData* Project::loadSample (const juce::File& file, juce::String& error)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr)
        {
            error = "Format non lu";
            return nullptr;
        }

        const auto maxLen = (juce::int64) (reader->sampleRate * 120.0); // 2 min max (boucles longues)
        const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
        if (len <= 0)
        {
            error = "Fichier vide";
            return nullptr;
        }

        auto s = std::make_unique<SampleData>();
        const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
        s->buffer.setSize (ch, len + 1);
        s->buffer.clear();
        reader->read (&s->buffer, 0, len, 0, true, ch > 1);
        s->buffer.setSize (ch, len, true);
        s->sampleRate = reader->sampleRate;
        s->name = file.getFileNameWithoutExtension().toUpperCase().substring (0, 12);
        s->path = file.getFullPathName();
        return storeSample (std::move (s));
    }

    SampleData* Project::sampleFromPath (const juce::String& path)
    {
        if (path.startsWith ("synth:"))
        {
            auto s = makeSynthDrum (path.fromFirstOccurrenceOf ("synth:", false, false).getIntValue(), 48000.0);
            return s != nullptr ? storeSample (std::move (s)) : nullptr;
        }
        if (path.isEmpty())
            return nullptr;

        juce::File f (path);
        if (! f.existsAsFile())
            return nullptr;
        juce::String err;
        return loadSample (f, err);
    }

    bool Project::loadDrumSample (int t, int inst, const juce::File& file, juce::String& error, int layer)
    {
        auto* s = loadSample (file, error);
        if (s == nullptr) return false;
        auto& in = tracks[(size_t) t].insts[(size_t) inst];
        in.layers[(size_t) juce::jlimit (0, kNumLayers - 1, layer)].sample.store (s);
        return true;
    }

    void Project::clearDrumSample (int t, int inst, int layer)
    {
        auto& in = tracks[(size_t) t].insts[(size_t) inst];
        for (int l = 0; l < kNumLayers; ++l)
            if (layer < 0 || l == layer)
                in.layers[(size_t) l].sample.store (nullptr);
    }

    bool Project::loadPcmSample (int t, int partial, const juce::File& file, juce::String& error)
    {
        auto* s = loadSample (file, error);
        if (s == nullptr) return false;
        auto& tone = tracks[(size_t) t].tone;
        tone.pcm[(size_t) partial].store (s);
        tone.setP (partial, PartialP::OscType, Choices::OscPCM);
        return true;
    }

    void Project::setSynthDrum (int t, int inst, int synthIndex)
    {
        auto& in = tracks[(size_t) t].insts[(size_t) inst];
        in.reset();
        auto s = makeSynthDrum (synthIndex, 48000.0);
        in.layers[0].sample.store (s != nullptr ? storeSample (std::move (s)) : nullptr);
    }

    bool Project::loadLoop (int t, int c, const juce::File& file, juce::String& error)
    {
        auto* s = loadSample (file, error);
        if (s == nullptr) return false;
        auto& clip = tracks[(size_t) t].clips[(size_t) c];
        clip.loop.store (s);

        // nombre de mesures devine a partir de la duree et du tempo (1, 2, 4, 8 ou 16)
        const double seconds = s->buffer.getNumSamples() / s->sampleRate;
        const double bars = seconds * global.get (GlobalP::Bpm) / 60.0 / 4.0;
        int best = 1;
        for (int b : { 1, 2, 4, 8, 16 })
            if (std::abs (std::log2 (bars / b)) < std::abs (std::log2 (bars / best))) best = b;
        clip.settings.set (clipDefs, ClipP::LoopBars, best);
        return true;
    }

    void Project::storeScene (int sc)
    {
        if (! juce::isPositiveAndBelow (sc, kNumScenes)) return;
        auto& scene = scenes[(size_t) sc];
        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& tr = tracks[(size_t) t];
            const int q = tr.queuedClip.load();
            int c = tr.running.load() ? tr.currentClip.load() : -1;
            if (q >= 0) c = q;
            if (q == -2) c = -1;
            scene.clip[(size_t) t].store ((int8_t) c);
        }
        scene.bpm.store ((int16_t) global.get (GlobalP::Bpm));
        scene.used.store (true);
        currentScene.store (sc);
    }

    void Project::loadDefaultKit (int t)
    {
        applyKitPreset (*this, t, 0);
    }

    // ================================================================ Sauvegarde
    namespace
    {
        void writeParams (juce::ValueTree& vt, const ParamDef* defs, int n, const std::atomic<int>* values)
        {
            for (int i = 0; i < n; ++i)
                vt.setProperty (defs[i].id, values[i].load(), nullptr);
        }

        template <int N>
        void readParams (const juce::ValueTree& vt, const ParamDef* defs, ParamBlock<N>& block)
        {
            block.reset (defs);
            for (int i = 0; i < N; ++i)
                block.set (defs, i, (int) vt.getProperty (defs[i].id, defs[i].def));
        }

        void writeMfx (juce::ValueTree& vt, const MfxSlot& m)
        {
            vt.setProperty ("mfxType", m.type.load(), nullptr);
            for (int i = 0; i < kMfxParams; ++i)
                vt.setProperty ("mfxP" + juce::String (i), m.get (i), nullptr);
        }

        void readMfx (const juce::ValueTree& vt, MfxSlot& m, int defaultType = 0)
        {
            Mfx::setType (m, (int) vt.getProperty ("mfxType", defaultType));
            for (int i = 0; i < kMfxParams; ++i)
                if (vt.hasProperty ("mfxP" + juce::String (i)))
                    Mfx::setParam (m, i, (int) vt.getProperty ("mfxP" + juce::String (i)));
        }

        void writeMotion (juce::ValueTree& cv, const Clip& c)
        {
            for (int l = 0; l < kMotionLanes; ++l)
            {
                const auto& lane = c.motion[(size_t) l];
                if (lane.kind.load() == Motion::None) continue;
                juce::MemoryOutputStream out;
                for (auto& x : lane.v) out.writeShort (x.load());
                juce::ValueTree mv ("MOTION");
                mv.setProperty ("kind", lane.kind.load(), nullptr);
                mv.setProperty ("param", lane.param.load(), nullptr);
                mv.setProperty ("inst", lane.inst.load(), nullptr);
                mv.setProperty ("data", out.getMemoryBlock().toBase64Encoding(), nullptr);
                cv.appendChild (mv, nullptr);
            }
        }

        void readMotion (const juce::ValueTree& cv, Clip& c)
        {
            int l = 0;
            for (auto mv : cv)
            {
                if (! mv.hasType ("MOTION") || l >= kMotionLanes) continue;
                auto& lane = c.motion[(size_t) l++];
                lane.clear();
                juce::MemoryBlock mb;
                if (! mb.fromBase64Encoding (mv.getProperty ("data").toString())) continue;
                juce::MemoryInputStream in (mb, false);
                for (auto& x : lane.v) x.store (in.isExhausted() ? Motion::kEmpty : in.readShort());
                lane.param.store ((int) mv.getProperty ("param", 0));
                lane.inst.store ((int) mv.getProperty ("inst", 0));
                lane.kind.store (juce::jlimit (0, (int) Motion::KitMfx, (int) mv.getProperty ("kind", 0)));
            }
        }

        juce::String packClip (const Clip& c, bool drum)
        {
            juce::MemoryOutputStream out;
            for (int s = 0; s < kMaxSteps; ++s)
            {
                if (drum)
                {
                    for (int i = 0; i < kDrumInsts; ++i)
                    {
                        auto& d = c.drum[(size_t) s][(size_t) i];
                        out.writeByte ((char) d.vel.load());
                        out.writeByte ((char) d.mte.load());
                        out.writeByte ((char) d.sub.load());
                        out.writeByte ((char) d.sta.load());
                    }
                }
                else
                {
                    auto& t = c.tone[(size_t) s];
                    for (int n = 0; n < kNotesPerStep; ++n)
                    {
                        out.writeByte ((char) t.note[(size_t) n].load());
                        out.writeByte ((char) t.vel [(size_t) n].load());
                        out.writeByte ((char) t.len [(size_t) n].load());
                    }
                    out.writeByte ((char) t.sta.load());
                }
            }
            return out.getMemoryBlock().toBase64Encoding();
        }

        void unpackClip (Clip& c, const juce::String& data, bool drum)
        {
            juce::MemoryBlock mb;
            if (! mb.fromBase64Encoding (data))
                return;

            const auto* p = static_cast<const uint8_t*> (mb.getData());
            const size_t size = mb.getSize();
            size_t pos = 0;
            auto next = [&]() -> uint8_t { return pos < size ? p[pos++] : (uint8_t) 0; };

            for (int s = 0; s < kMaxSteps; ++s)
            {
                if (drum)
                {
                    for (int i = 0; i < kDrumInsts; ++i)
                    {
                        auto& d = c.drum[(size_t) s][(size_t) i];
                        d.vel.store (juce::jmin<uint8_t> (127, next()));
                        d.mte.store (juce::jmin<uint8_t> (100, next()));
                        d.sub.store (juce::jlimit<uint8_t> (1, 3, next()));
                        d.sta.store ((int8_t) juce::jlimit (-50, 50, (int) (int8_t) next()));
                    }
                }
                else
                {
                    auto& t = c.tone[(size_t) s];
                    for (int n = 0; n < kNotesPerStep; ++n)
                    {
                        const auto note = (int8_t) next();
                        t.note[(size_t) n].store (note < 0 ? (int8_t) -1 : note);
                        t.vel [(size_t) n].store (juce::jlimit<uint8_t> (1, 127, next()));
                        t.len [(size_t) n].store (juce::jlimit<uint8_t> (1, 128, next()));
                    }
                    t.sta.store ((int8_t) juce::jlimit (-50, 50, (int) (int8_t) next()));
                }
            }
        }
    }

    juce::ValueTree Project::toneToValueTree (int t) const
    {
        const auto& tone = tracks[(size_t) t].tone;
        juce::ValueTree sv ("TONE");
        sv.setProperty ("name", tone.name, nullptr);
        writeParams (sv, toneDefs, ToneP::Count, tone.common.v.data());
        writeMfx (sv, tone.mfx);
        for (int p = 0; p < kNumPartials; ++p)
        {
            juce::ValueTree pv ("PARTIAL");
            pv.setProperty ("index", p, nullptr);
            writeParams (pv, partialDefs, PartialP::Count, tone.partials[(size_t) p].v.data());
            if (auto* s = tone.pcm[(size_t) p].load())
                pv.setProperty ("pcm", s->path, nullptr);
            sv.appendChild (pv, nullptr);
        }
        return sv;
    }

    void Project::toneFromValueTree (int t, const juce::ValueTree& sv)
    {
        auto& tone = tracks[(size_t) t].tone;
        tone.reset();
        if (! sv.isValid()) return;

        tone.name = sv.getProperty ("name", "INIT TONE").toString();
        readParams (sv, toneDefs, tone.common);
        readMfx (sv, tone.mfx);
        for (auto pv : sv)
        {
            if (! pv.hasType ("PARTIAL")) continue;
            const int p = (int) pv.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (p, kNumPartials)) continue;
            readParams (pv, partialDefs, tone.partials[(size_t) p]);
            tone.pcm[(size_t) p].store (sampleFromPath (pv.getProperty ("pcm", "").toString()));
        }
    }

    juce::ValueTree Project::kitToValueTree (int t) const
    {
        const auto& tr = tracks[(size_t) t];
        juce::ValueTree kv ("KIT");
        kv.setProperty ("name", tr.kitName, nullptr);
        writeMfx (kv, tr.kitMfx);
        for (int i = 0; i < kDrumInsts; ++i)
        {
            auto& inst = tr.insts[(size_t) i];
            juce::ValueTree iv ("INST");
            iv.setProperty ("index", i, nullptr);
            writeParams (iv, drumDefs, DrumP::Count, inst.p.v.data());
            for (int l = 0; l < kNumLayers; ++l)
            {
                juce::ValueTree lv ("WAVE");
                lv.setProperty ("index", l, nullptr);
                writeParams (lv, layerDefs, LayerP::Count, inst.layers[(size_t) l].p.v.data());
                if (auto* s = inst.layers[(size_t) l].sample.load())
                    lv.setProperty ("sample", s->path, nullptr);
                iv.appendChild (lv, nullptr);
            }
            kv.appendChild (iv, nullptr);
        }
        return kv;
    }

    void Project::kitFromValueTree (int t, const juce::ValueTree& kv)
    {
        auto& tr = tracks[(size_t) t];
        for (auto& inst : tr.insts) inst.reset();
        if (! kv.isValid()) return;

        tr.kitName = kv.getProperty ("name", "KIT").toString();
        readMfx (kv, tr.kitMfx);
        for (auto iv : kv)
        {
            if (! iv.hasType ("INST")) continue;
            const int i = (int) iv.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (i, kDrumInsts)) continue;

            auto& inst = tr.insts[(size_t) i];
            readParams (iv, drumDefs, inst.p);
            for (auto lv : iv)
            {
                if (! lv.hasType ("WAVE")) continue;
                const int l = (int) lv.getProperty ("index", -1);
                if (! juce::isPositiveAndBelow (l, kNumLayers)) continue;
                readParams (lv, layerDefs, inst.layers[(size_t) l].p);
                inst.layers[(size_t) l].sample.store (sampleFromPath (lv.getProperty ("sample", "").toString()));
            }
        }
    }

    juce::ValueTree Project::toValueTree() const
    {
        juce::ValueTree root ("MCR7");
        root.setProperty ("version", versionString(), nullptr);
        root.setProperty ("name", name, nullptr);

        juce::ValueTree g ("GLOBAL");
        writeParams (g, globalDefs, GlobalP::Count, global.v.data());
        writeMfx (g, globalMfx);
        g.setProperty ("mfxOn", globalMfxOn.load(), nullptr);
        root.appendChild (g, nullptr);

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& tr = tracks[(size_t) t];
            juce::ValueTree tv ("TRACK");
            tv.setProperty ("index", t, nullptr);
            tv.setProperty ("type", tr.type.load(), nullptr);
            tv.setProperty ("running", tr.running.load(), nullptr);
            tv.setProperty ("clip", tr.currentClip.load(), nullptr);

            juce::ValueTree mv ("MIX");
            writeParams (mv, trackDefs, TrackP::Count, tr.mix.v.data());
            tv.appendChild (mv, nullptr);
            tv.appendChild (toneToValueTree (t), nullptr);
            tv.appendChild (kitToValueTree (t), nullptr);

            for (int c = 0; c < kClipsPerTrack; ++c)
            {
                auto& clip = tr.clips[(size_t) c];
                juce::ValueTree cv ("CLIP");
                cv.setProperty ("index", c, nullptr);
                writeParams (cv, clipDefs, ClipP::Count, clip.settings.v.data());
                if (clip.hasContent())
                {
                    cv.setProperty ("tone", packClip (clip, false), nullptr);
                    cv.setProperty ("drum", packClip (clip, true), nullptr);
                }
                writeMotion (cv, clip);
                if (auto* lp = clip.loop.load()) cv.setProperty ("loop", lp->path, nullptr);
                tv.appendChild (cv, nullptr);
            }

            root.appendChild (tv, nullptr);
        }

        juce::ValueTree sv ("SCENES");
        for (int i = 0; i < kNumScenes; ++i)
        {
            const auto& sc = scenes[(size_t) i];
            if (! sc.used.load()) continue;
            juce::ValueTree one ("SCENE");
            one.setProperty ("index", i, nullptr);
            one.setProperty ("bpm", (int) sc.bpm.load(), nullptr);
            one.setProperty ("bars", (int) sc.bars.load(), nullptr);
            juce::String clips;
            for (int t = 0; t < kNumTracks; ++t) clips << (int) sc.clip[(size_t) t].load() << (t < kNumTracks - 1 ? "," : "");
            one.setProperty ("clips", clips, nullptr);
            sv.appendChild (one, nullptr);
        }
        root.appendChild (sv, nullptr);
        return root;
    }

    void Project::fromValueTree (const juce::ValueTree& root)
    {
        if (! root.hasType ("MCR7"))
            return;

        global.reset (globalDefs);
        for (auto& tr : tracks)
            tr.reset();
        for (auto& sc : scenes) sc.clear();
        currentScene.store (-1);
        for (auto one : root.getChildWithName ("SCENES"))
        {
            const int i = (int) one.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (i, kNumScenes)) continue;
            auto& sc = scenes[(size_t) i];
            sc.used.store (true);
            sc.bpm.store ((int16_t) (int) one.getProperty ("bpm", 120));
            sc.bars.store ((int8_t) juce::jlimit (1, 64, (int) one.getProperty ("bars", 4)));
            auto parts = juce::StringArray::fromTokens (one.getProperty ("clips").toString(), ",", "");
            for (int t = 0; t < kNumTracks && t < parts.size(); ++t)
                sc.clip[(size_t) t].store ((int8_t) juce::jlimit (-1, kClipsPerTrack - 1, parts[t].getIntValue()));
        }

        name = root.getProperty ("name", "INIT PROJECT").toString();
        readParams (root.getChildWithName ("GLOBAL"), globalDefs, global);
        readMfx (root.getChildWithName ("GLOBAL"), globalMfx, Mfx::SuperFilter);
        globalMfxOn.store ((bool) root.getChildWithName ("GLOBAL").getProperty ("mfxOn", false));

        for (auto tv : root)
        {
            if (! tv.hasType ("TRACK"))
                continue;

            const int t = (int) tv.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (t, kNumTracks))
                continue;

            auto& tr = tracks[(size_t) t];
            tr.type.store (juce::jlimit (0, 2, (int) tv.getProperty ("type", 0)));
            tr.running.store ((bool) tv.getProperty ("running", true));
            tr.currentClip.store (juce::jlimit (0, kClipsPerTrack - 1, (int) tv.getProperty ("clip", 0)));
            readParams (tv.getChildWithName ("MIX"), trackDefs, tr.mix);
            toneFromValueTree (t, tv.getChildWithName ("TONE"));
            kitFromValueTree (t, tv.getChildWithName ("KIT"));

            for (auto child : tv)
            {
                if (! child.hasType ("CLIP"))
                    continue;
                const int c = (int) child.getProperty ("index", -1);
                if (! juce::isPositiveAndBelow (c, kClipsPerTrack))
                    continue;

                auto& clip = tr.clips[(size_t) c];
                readParams (child, clipDefs, clip.settings);
                if (child.hasProperty ("tone")) unpackClip (clip, child.getProperty ("tone").toString(), false);
                if (child.hasProperty ("drum")) unpackClip (clip, child.getProperty ("drum").toString(), true);
                readMotion (child, clip);
                if (child.hasProperty ("loop"))
                    clip.loop.store (sampleFromPath (child.getProperty ("loop").toString()));
            }
        }
    }

    namespace
    {
        bool writeTree (const juce::ValueTree& vt, const juce::File& f)
        {
            if (auto xml = vt.createXml())
                return xml->writeTo (f);
            return false;
        }

        juce::ValueTree readTree (const juce::File& f)
        {
            if (auto xml = juce::XmlDocument::parse (f))
                return juce::ValueTree::fromXml (*xml);
            return {};
        }
    }

    bool Project::saveToFile (const juce::File& f) const   { return writeTree (toValueTree(), f); }
    bool Project::saveTone (int t, const juce::File& f) const { return writeTree (toneToValueTree (t), f); }
    bool Project::saveKit (int t, const juce::File& f) const  { return writeTree (kitToValueTree (t), f); }

    bool Project::loadFromFile (const juce::File& f)
    {
        auto vt = readTree (f);
        if (! vt.hasType ("MCR7")) return false;
        fromValueTree (vt);
        return true;
    }

    bool Project::loadTone (int t, const juce::File& f)
    {
        auto vt = readTree (f);
        if (! vt.hasType ("TONE")) return false;
        toneFromValueTree (t, vt);
        return true;
    }

    bool Project::loadKit (int t, const juce::File& f)
    {
        auto vt = readTree (f);
        if (! vt.hasType ("KIT")) return false;
        kitFromValueTree (t, vt);
        return true;
    }

    // ================================================================ Kit de synthese
    const char* synthDrumName (int i)
    {
        static const char* names[] = { "KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "LO TOM", "HI TOM", "RIM",
                                       "COWBELL", "ZAP", "NOISE", "BLIP", "CRASH", "SHAKER", "CONGA", "SUB 808" };
        return juce::isPositiveAndBelow (i, kNumSynthDrums) ? names[i] : "";
    }

    std::unique_ptr<SampleData> makeSynthDrum (int index, double sr)
    {
        if (! juce::isPositiveAndBelow (index, kNumSynthDrums))
            return nullptr;

        const double lens[] = { 0.6, 0.35, 0.4, 0.08, 0.5, 0.5, 0.4, 0.06, 0.35, 0.3, 0.6, 0.12, 1.6, 0.18, 0.4, 1.5 };
        const int n = (int) (lens[index] * sr);

        auto s = std::make_unique<SampleData>();
        s->buffer.setSize (1, n);
        s->sampleRate = sr;
        s->name = synthDrumName (index);
        s->path = "synth:" + juce::String (index);

        auto* d = s->buffer.getWritePointer (0);
        juce::Random rng (1234 + index);
        double phase = 0.0, phase2 = 0.0;
        float bp1 = 0.0f, bp2 = 0.0f, hp = 0.0f, lastNoise = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const float noise = rng.nextFloat() * 2.0f - 1.0f;
            float v = 0.0f;

            switch (index)
            {
                case 0: // kick
                {
                    const double f = 45.0 + 110.0 * std::exp (-t * 28.0);
                    phase += f / sr;
                    v = (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 6.5));
                    v += (float) (0.3 * std::exp (-t * 300.0)) * noise;
                    v = std::tanh (1.6f * v);
                    break;
                }
                case 1: // snare
                {
                    const double f = 185.0 + 40.0 * std::exp (-t * 40.0);
                    phase += f / sr;
                    hp = 0.6f * (hp + noise - lastNoise);
                    lastNoise = noise;
                    v = (float) (0.55 * std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 22.0))
                      + (float) (0.7 * std::exp (-t * 14.0)) * hp;
                    break;
                }
                case 2: // clap
                {
                    double env = 0.0;
                    for (int k = 0; k < 4; ++k)
                    {
                        const double tt = t - k * 0.011;
                        if (tt >= 0.0) env = std::max (env, std::exp (-tt * (k == 3 ? 16.0 : 140.0)));
                    }
                    bp1 += 0.35f * (noise - bp1);
                    bp2 += 0.35f * (bp1 - bp2);
                    v = (float) env * (bp1 - bp2) * 2.5f;
                    break;
                }
                case 3: // closed hat
                case 4: // open hat
                {
                    hp = 0.92f * (hp + noise - lastNoise);
                    lastNoise = noise;
                    v = hp * (float) std::exp (-t * (index == 3 ? 60.0 : 7.0)) * 0.6f;
                    break;
                }
                case 5: // low tom
                case 6: // hi tom
                {
                    const double base = index == 5 ? 95.0 : 160.0;
                    const double f = base + base * 0.6 * std::exp (-t * 18.0);
                    phase += f / sr;
                    v = (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 9.0)) * 0.9f;
                    break;
                }
                case 7: // rim
                {
                    phase += 1700.0 / sr;
                    v = (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 90.0)) * 0.8f
                      + noise * (float) std::exp (-t * 300.0) * 0.3f;
                    break;
                }
                case 8: // cowbell
                {
                    phase += 540.0 / sr;
                    phase2 += 800.0 / sr;
                    const float sq1 = std::fmod (phase, 1.0) < 0.5 ? 1.0f : -1.0f;
                    const float sq2 = std::fmod (phase2, 1.0) < 0.5 ? 1.0f : -1.0f;
                    bp1 += 0.25f * ((sq1 + sq2) * 0.5f - bp1);
                    v = bp1 * (float) (std::exp (-t * 9.0)) * 0.8f;
                    break;
                }
                case 9: // zap
                {
                    const double f = 60.0 + 2400.0 * std::exp (-t * 40.0);
                    phase += f / sr;
                    v = (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 10.0)) * 0.8f;
                    break;
                }
                case 10: // noise sweep
                {
                    const float k = (float) (0.02 + 0.6 * t / lens[10]);
                    bp1 += k * (noise - bp1);
                    v = bp1 * (float) std::sin (juce::MathConstants<double>::pi * t / lens[10]) * 0.7f;
                    break;
                }
                case 12: // crash : bruit metallique (6 carres inharmoniques + bruit)
                {
                    static const double fr[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
                    float metal = 0.0f;
                    for (int k = 0; k < 6; ++k)
                        metal += std::fmod (t * fr[k] * 2.7, 1.0) < 0.5 ? 1.0f : -1.0f;
                    const float mix = metal * 0.12f + noise * 0.5f;
                    hp = 0.85f * (hp + mix - lastNoise);
                    lastNoise = mix;
                    v = hp * (float) std::exp (-t * 2.4) * 0.55f;
                    break;
                }
                case 13: // shaker
                {
                    hp = 0.95f * (hp + noise - lastNoise);
                    lastNoise = noise;
                    const double env = std::min (1.0, t / 0.03) * std::exp (-t * 22.0);
                    v = hp * (float) env * 0.5f;
                    break;
                }
                case 14: // conga
                {
                    const double f = 330.0 + 90.0 * std::exp (-t * 60.0);
                    phase += f / sr;
                    v = (float) (std::sin (juce::MathConstants<double>::twoPi * phase) * std::exp (-t * 11.0)) * 0.85f
                      + noise * (float) std::exp (-t * 250.0) * 0.15f;
                    break;
                }
                case 15: // sub 808
                {
                    const double f = 49.0 + 40.0 * std::exp (-t * 30.0);
                    phase += f / sr;
                    v = (float) std::tanh (1.4 * std::sin (juce::MathConstants<double>::twoPi * phase)) * (float) std::exp (-t * 1.6) * 0.9f;
                    break;
                }
                case 11: // blip
                default:
                {
                    phase += 1200.0 / sr;
                    v = (std::fmod (phase, 1.0) < 0.5 ? 0.5f : -0.5f) * (float) std::exp (-t * 30.0);
                    break;
                }
            }

            // petits fondus pour eviter les clics
            const int fadeOut = (int) (0.004 * sr);
            if (i > n - fadeOut) v *= (float) (n - i) / (float) fadeOut;
            d[i] = v;
        }
        return s;
    }
}
