#include "Sequencer.h"

namespace mcr7
{
    MachineEngine::MachineEngine (Project& p) : project (p)
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            playStep[(size_t) t].store (-1);
            lastNote[(size_t) t].store (60);
            selectedInst[(size_t) t].store (0);
            meter[(size_t) t].store (0.0f);
        }
        events.reserve (4096);
        for (auto& tm : chordMap) for (auto& c : tm) c.fill (-1);
    }

    void MachineEngine::prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        maxBlockSize = juce::jmax (32, maxBlock);

        for (int t = 0; t < kNumTracks; ++t)
        {
            tones[(size_t) t].prepare (sr);
            drums[(size_t) t].prepare (sr);
            busL[(size_t) t].assign ((size_t) maxBlockSize, 0.0f);
            busR[(size_t) t].assign ((size_t) maxBlockSize, 0.0f);
        }
        for (auto* v : { &revL, &revR, &dlyL, &dlyR, &mixL, &mixR })
            v->assign ((size_t) maxBlockSize, 0.0f);

        fx.prepare (sr, maxBlockSize);
        for (auto& m : trackMfx) m.prepare (sr);
        masterMfx.prepare (sr);
        scratchL.assign ((size_t) maxBlockSize, 0.0f);
        sctL.assign ((size_t) maxBlockSize, 0.0f);
        sctR.assign ((size_t) maxBlockSize, 0.0f);
        scatter.prepare (sr);
        const size_t cap = (size_t) (sr * 64.0);   // 64 s : 16 mesures a 60 BPM
        if (recL.size() != cap && loopState.load() != LoopRecording && loopState.load() != LoopDone)
        {
            recL.assign (cap, 0.0f);
            recR.assign (cap, 0.0f);
        }
        inL.assign ((size_t) maxBlockSize, 0.0f);
        inR.assign ((size_t) maxBlockSize, 0.0f);
        tapL.assign ((size_t) maxBlockSize, 0.0f);
        tapR.assign ((size_t) maxBlockSize, 0.0f);
        scratchR.assign ((size_t) maxBlockSize, 0.0f);
        for (auto& pe : pending) pe.used = false;
    }

    void MachineEngine::push (const UiEvent& e)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) fifoData[(size_t) s1] = e;
        else if (n2 > 0) fifoData[(size_t) s2] = e;
        fifo.finishedWrite (n1 + n2);
    }

    void MachineEngine::captureInput (const float* l, const float* r, int n)
    {
        if ((int) inL.size() < n) { inL.resize ((size_t) n); inR.resize ((size_t) n); }
        inN = n;
        for (int i = 0; i < n; ++i)
        {
            inL[(size_t) i] = l != nullptr ? l[i] : 0.0f;
            inR[(size_t) i] = r != nullptr ? r[i] : (l != nullptr ? l[i] : 0.0f);
        }
    }

    // ------------------------------------------------------------------ scenes
    void MachineEngine::recallScene (int sc)
    {
        if (! juce::isPositiveAndBelow (sc, kNumScenes)) return;
        const auto& scene = project.scenes[(size_t) sc];
        if (! scene.used.load()) return;

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& tr = project.tracks[(size_t) t];
            const int c = scene.clip[(size_t) t].load();
            if (running)
            {
                if (c >= 0) tr.queuedClip.store (c);
                else tr.queuedClip.store (tr.running.load() ? -2 : -1);
            }
            else
            {
                if (c >= 0) { tr.currentClip.store (c); tr.running.store (true); }
                else tr.running.store (false);
                tr.queuedClip.store (-1);
            }
        }
        project.global.set (globalDefs, GlobalP::Bpm, scene.bpm.load());
        project.currentScene.store (sc);
        sceneBarsLeft = juce::jmax (1, (int) scene.bars.load());
    }

    int MachineEngine::nextChainScene()
    {
        int a = project.global.get (GlobalP::ChainStart) - 1;
        int b = project.global.get (GlobalP::ChainEnd) - 1;
        if (b < a) std::swap (a, b);
        const int cur = project.currentScene.load();
        int from = (chainFromStart || cur < a || cur > b) ? a : cur + 1;
        chainFromStart = false;
        const int span = b - a + 1;
        for (int i = 0; i < span; ++i)
        {
            const int sc = a + ((from - a + i) % span + span) % span;
            if (project.scenes[(size_t) sc].used.load()) return sc;
        }
        return -1;
    }

    // ------------------------------------------------------------------ LOOPER
    void MachineEngine::renderLoopers (double p0, double spq, int n)
    {
        tapValid = false;
        if (! running) return;
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& tr = project.tracks[(size_t) t];
            if (tr.type.load() != Choices::TrackLooper || ! tr.running.load()) continue;
            const int c = tr.currentClip.load();
            const auto& clip = tr.clips[(size_t) c];
            const auto* smp = clip.loop.load();
            const bool recHere = loopState.load() == LoopRecording && loopTrack.load() == t && loopClip.load() == c;
            // en REPLACE, la boucle se tait pendant l'enregistrement ; en OVERDUB elle continue
            if (smp == nullptr || (recHere && tr.mix.get (TrackP::LoopRecMode) == Choices::LoopReplace)) continue;

            const int N = smp->buffer.getNumSamples();
            if (N < 2) continue;
            const float* sL = smp->buffer.getReadPointer (0);
            const float* sR = smp->buffer.getReadPointer (smp->buffer.getNumChannels() > 1 ? 1 : 0);
            // la boucle est calee sur le tempo : sa longueur (en mesures) suit la position du morceau
            const double lenQ = 4.0 * juce::jmax (1, clip.settings.get (ClipP::LoopBars));
            float* bL = busL[(size_t) t].data();
            float* bR = busR[(size_t) t].data();
            auto srcPos = [&] (int i)
            {
                const double ppq = p0 + i / spq;
                const double ph = ppq - std::floor (ppq / lenQ) * lenQ;
                return ph / lenQ * N;
            };
            auto readAt = [&] (double pos, float& l, float& r)
            {
                pos = pos - std::floor (pos / N) * N;
                const int i0 = juce::jlimit (0, N - 1, (int) pos);
                const int i1 = (i0 + 1) % N;
                const float fr = (float) (pos - i0);
                l = sL[i0] + fr * (sL[i1] - sL[i0]);
                r = sR[i0] + fr * (sR[i1] - sR[i0]);
            };

            if (clip.settings.get (ClipP::LoopPlay) == Choices::LoopTape)
            {
                // TAPE : la vitesse suit le tempo (la hauteur aussi)
                for (int i = 0; i < n; ++i)
                {
                    float l, r;
                    readAt (srcPos (i), l, r);
                    bL[i] += l; bR[i] += r;
                }
            }
            else
            {
                // STRETCH : grains qui se chevauchent ; la position suit le tempo,
                // la vitesse de lecture des grains garde la hauteur d'origine (+ PITCH)
                auto& st = stretch[(size_t) t];
                const int G = juce::jmax (256, (int) (0.046 * sr));
                const int H = G / 2;
                const double rate = smp->sampleRate / sr * std::pow (2.0, clip.settings.get (ClipP::LoopPitch) / 12.0);
                for (int i = 0; i < n; ++i)
                {
                    if (st.counter <= 0)
                    {
                        // WSOLA : le nouveau grain part pres de la position voulue, decale pour
                        // ressembler au mieux a la suite du grain en cours (pas de dephasage)
                        auto& g = st.g[(size_t) st.next];
                        const auto& old = st.g[(size_t) (st.next ^ 1)];
                        double target = srcPos (i);
                        if (old.active)
                        {
                            const int W = juce::jmin (N / 4, (int) (0.010 * sr));
                            const int L = 192;
                            auto mono = [&] (double pos)
                            {
                                pos = pos - std::floor (pos / N) * N;
                                const int k = juce::jlimit (0, N - 1, (int) pos);
                                return sL[k] + sR[k];
                            };
                            double best = -1.0e30, bestD = 0.0;
                            for (int d = -W; d <= W; d += 3)
                            {
                                double acc = 0.0;
                                for (int k = 0; k < L; k += 2)
                                    acc += (double) mono (old.pos + k * rate) * (double) mono (target + d + k * rate);
                                if (acc > best) { best = acc; bestD = d; }
                            }
                            target += bestD;
                        }
                        g.pos = target;
                        g.age = 0;
                        g.active = true;
                        st.next ^= 1;
                        st.counter = H;
                    }
                    --st.counter;
                    float l = 0.0f, r = 0.0f;
                    for (auto& g : st.g)
                    {
                        if (! g.active) continue;
                        const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) g.age / (float) G);
                        float gl, gr;
                        readAt (g.pos, gl, gr);
                        l += w * gl; r += w * gr;
                        g.pos += rate;
                        if (++g.age >= G) g.active = false;
                    }
                    bL[i] += l; bR[i] += r;
                }
            }

            if (recHere)
            {
                // copie de la boucle qui joue : l'overdub sur l'entree audio l'ajoute a l'enregistrement
                if ((int) tapL.size() < n) { tapL.resize ((size_t) n); tapR.resize ((size_t) n); }
                std::copy_n (bL, n, tapL.begin());
                std::copy_n (bR, n, tapR.begin());
                tapValid = true;
            }
        }
    }

    // ------------------------------------------------------------------ transport
    void MachineEngine::startPlayback (double ppq)
    {
        sceneBarsLeft = 0;
        chainFromStart = true;
        for (int t = 0; t < kNumTracks; ++t) arpRelease (t, ppq, 0);
        running = true;
        applyQueued();
        for (auto& pe : pending) pe.used = false;
        for (auto& r : recNotes) r.used = false;
        for (auto& ps : playStep) ps.store (-1);
        position.store (ppq);
    }

    void MachineEngine::stopPlayback()
    {
        for (int t = 0; t < kNumTracks; ++t) arpRelease (t, 0.0, 0);
        running = false;
        for (auto& tn : tones) tn.allNotesOff();
        for (auto& pe : pending) pe.used = false;
        for (auto& r : recNotes) r.used = false;
        for (auto& ps : playStep) ps.store (-1);
    }

    void MachineEngine::applyQueued()
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& tr = project.tracks[(size_t) t];
            const int q = tr.queuedClip.exchange (-1);
            if (q >= 0)
            {
                tr.currentClip.store (q);
                tr.running.store (true);
            }
            else if (q == -2)
            {
                tr.running.store (false);
                tones[(size_t) t].allNotesOff();
            }
        }
    }

    // ------------------------------------------------------------------ evenements de l'interface
    void MachineEngine::handleUiEvents (double ppqNow)
    {
        int s1, n1, s2, n2;
        const int ready = fifo.getNumReady();
        if (ready == 0)
            return;

        fifo.prepareToRead (ready, s1, n1, s2, n2);
        auto handle = [&] (const UiEvent& e)
        {
            const int t = juce::jlimit (0, kNumTracks - 1, (int) e.track);
            auto& tr = project.tracks[(size_t) t];

            switch (e.kind)
            {
                case UiEvent::NoteOn:   liveNoteOn  (t, e.a, e.b, ppqNow, 0); break;
                case UiEvent::NoteOff:  liveNoteOff (t, e.a, ppqNow, 0); break;

                case UiEvent::Play:
                    if (! hostWasPlaying && ! internalPlay)
                    {
                        internalPlay = true;
                        internalPpq = 0.0;
                        startPlayback (0.0);
                    }
                    break;

                case UiEvent::Stop:
                    if (internalPlay)
                    {
                        internalPlay = false;
                        stopPlayback();
                    }
                    else if (! hostWasPlaying)
                    {
                        // deuxieme STOP a l'arret : coupe tout le son
                        for (auto& tn : tones) tn.kill();
                        for (auto& d : drums) d.kill();
                    }
                    break;

                case UiEvent::TogglePlay:
                    if (internalPlay) { internalPlay = false; stopPlayback(); }
                    else if (! hostWasPlaying) { internalPlay = true; internalPpq = 0.0; startPlayback (0.0); }
                    break;

                case UiEvent::QueueClip:
                    if (running) tr.queuedClip.store (juce::jlimit (0, kClipsPerTrack - 1, (int) e.a));
                    else
                    {
                        tr.currentClip.store (juce::jlimit (0, kClipsPerTrack - 1, (int) e.a));
                        tr.running.store (true);
                        tr.queuedClip.store (-1);
                    }
                    break;

                case UiEvent::ToggleTrack:
                    if (running)
                        tr.queuedClip.store (tr.running.load() ? -2 : tr.currentClip.load());
                    else
                        tr.running.store (! tr.running.load());
                    break;

                case UiEvent::LoopRec:
                    if (loopState.load() == LoopIdle)
                    {
                        loopTrack.store (t);
                        loopClip.store (juce::jlimit (0, kClipsPerTrack - 1, (int) e.a));
                        loopProgress.store (0.0f);
                        loopState.store (LoopArmed);
                    }
                    break;

                case UiEvent::LoopCancel:
                    if (loopState.load() == LoopArmed || loopState.load() == LoopRecording)
                        loopState.store (LoopIdle);
                    break;

                case UiEvent::SceneRecall:
                    recallScene (e.a);
                    break;

                case UiEvent::Panic:
                default:
                    for (auto& tn : tones) tn.kill();
                    for (auto& d : drums) d.kill();
                    for (auto& pe : pending) pe.used = false;
                    break;
            }
        };

        for (int i = 0; i < n1; ++i) handle (fifoData[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) handle (fifoData[(size_t) (s2 + i)]);
        fifo.finishedRead (n1 + n2);
    }

    // ------------------------------------------------------------------ jeu en direct + enregistrement
    void MachineEngine::liveNoteOn (int t, int note, int vel, double ppq, int sample)
    {
        if (project.tracks[(size_t) t].type.load() == Choices::TrackLooper) return;
        const bool drum = project.tracks[(size_t) t].type.load() == Choices::TrackDrum;
        if (drum)
        {
            if (! juce::isPositiveAndBelow (note, kDrumInsts)) return;
            selectedInst[(size_t) t].store (note);
            events.push_back ({ sample, 1, (int8_t) t, (int16_t) note, (int16_t) vel, true });
            if (recArmed.load() && running) recordNoteOn (t, note, vel, ppq);
            return;
        }

        note = juce::jlimit (0, 127, note);
        lastNote[(size_t) t].store (note);

        // CHORD : une touche joue plusieurs notes
        int notes[4];
        const int nn = chordFor (t, note, notes);
        auto& map = chordMap[(size_t) t][(size_t) note];
        map.fill (-1);
        for (int i = 0; i < nn; ++i) map[(size_t) i] = (int8_t) notes[i];

        const auto& mx = project.tracks[(size_t) t].mix;
        if (mx.get (TrackP::ArpSw) == 1)
        {
            // ARPEGGIO : les notes tenues sont jouees une par une par l'arpegiateur
            auto& a = arp[(size_t) t];
            if (a.nHeld == 0)
            {
                a.pos = 0;
                a.lastTick = -1;
                if (! running) a.freePpq = 0.0;   // a l'arret : demarre tout de suite
            }
            a.vel = vel;
            for (int i = 0; i < nn; ++i)
            {
                bool found = false;
                for (int h = 0; h < a.nHeld; ++h) if (a.held[(size_t) h] == notes[i]) found = true;
                if (! found && a.nHeld < (int) a.held.size()) a.held[(size_t) a.nHeld++] = (int8_t) notes[i];
            }
            return;
        }

        for (int i = 0; i < nn; ++i)
            soundNoteOn (t, notes[i], vel, ppq, sample);
    }

    void MachineEngine::liveNoteOff (int t, int note, double ppq, int sample)
    {
        const bool drum = project.tracks[(size_t) t].type.load() == Choices::TrackDrum;
        if (drum)
        {
            if (juce::isPositiveAndBelow (note, kDrumInsts))
                events.push_back ({ sample, 0, (int8_t) t, (int16_t) note, 0, true });
            if (running) recordNoteOff (t, note, ppq);
            return;
        }

        note = juce::jlimit (0, 127, note);
        auto& map = chordMap[(size_t) t][(size_t) note];
        int notes[4];
        int nn = 0;
        for (auto v : map) if (v >= 0) notes[nn++] = v;
        if (nn == 0) notes[nn++] = note;
        map.fill (-1);

        auto& a = arp[(size_t) t];
        if (a.nHeld > 0)
        {
            for (int i = 0; i < nn; ++i)
                for (int h = 0; h < a.nHeld; ++h)
                    if (a.held[(size_t) h] == notes[i])
                    {
                        for (int k = h; k < a.nHeld - 1; ++k) a.held[(size_t) k] = a.held[(size_t) (k + 1)];
                        --a.nHeld;
                        break;
                    }
            if (a.nHeld == 0) arpRelease (t, ppq, sample);
            if (project.tracks[(size_t) t].mix.get (TrackP::ArpSw) == 1)
                return;
        }

        for (int i = 0; i < nn; ++i)
            soundNoteOff (t, notes[i], ppq, sample);
    }

    void MachineEngine::soundNoteOn (int t, int note, int vel, double ppq, int sample)
    {
        events.push_back ({ sample, 1, (int8_t) t, (int16_t) note, (int16_t) vel, false });
        if (recArmed.load() && running)
            recordNoteOn (t, note, vel, ppq);
    }

    void MachineEngine::soundNoteOff (int t, int note, double ppq, int sample)
    {
        events.push_back ({ sample, 0, (int8_t) t, (int16_t) note, 0, false });
        if (running)
            recordNoteOff (t, note, ppq);
    }

    int MachineEngine::chordFor (int t, int root, int* out) const
    {
        const auto& mx = project.tracks[(size_t) t].mix;
        if (mx.get (TrackP::ChordSw) != 1) { out[0] = root; return 1; }

        int iv[4];
        const int n = chordIntervals (mx.get (TrackP::ChordType), iv);
        const int inv = juce::jmin (n - 1, mx.get (TrackP::ChordInv));
        for (int i = 0; i < n; ++i) out[i] = iv[i];
        for (int i = 0; i < inv; ++i) out[i] += 12;   // renversement : les notes du bas montent d'une octave
        std::sort (out, out + n);
        for (int i = 0; i < n; ++i) out[i] = juce::jlimit (0, 127, root + out[i] - (inv > 0 ? 12 : 0));
        return n;
    }

    void MachineEngine::arpRelease (int t, double ppq, int sample)
    {
        auto& a = arp[(size_t) t];
        if (a.cur < 0) return;
        soundNoteOff (t, a.cur, ppq, sample);
        a.cur = -1;
    }

    void MachineEngine::arpRange (int t, double r0, double r1, double spq, int base)
    {
        auto& a = arp[(size_t) t];
        const auto& mx = project.tracks[(size_t) t].mix;
        auto toSample = [&] (double ppq) { return base + juce::jmax (0, (int) ((ppq - r0) * spq)); };

        if (a.cur >= 0 && a.offPpq < r1)
        {
            const double at = juce::jmax (a.offPpq, r0);
            soundNoteOff (t, a.cur, at, toSample (at));
            a.cur = -1;
        }
        if (mx.get (TrackP::ArpSw) != 1 || a.nHeld == 0 || project.tracks[(size_t) t].type.load() == Choices::TrackDrum)
            return;

        const double rate = noteValueToQuarters (mx.get (TrackP::ArpRate));
        const int oct = juce::jlimit (1, 4, mx.get (TrackP::ArpOct));
        const int style = mx.get (TrackP::ArpStyle);
        const double gate = mx.get (TrackP::ArpGate) / 100.0;

        for (long long k = (long long) std::ceil (r0 / rate - 1.0e-9); (double) k * rate < r1; ++k)
        {
            if (k == a.lastTick) continue;
            a.lastTick = k;
            const double tick = (double) k * rate;

            // liste des notes : tenues (triees ou dans l'ordre de jeu) sur N octaves
            int list[64];
            int cnt = 0;
            int sorted[16];
            for (int h = 0; h < a.nHeld; ++h) sorted[h] = a.held[(size_t) h];
            if (style != Choices::ArpPlayed) std::sort (sorted, sorted + a.nHeld);
            for (int o = 0; o < oct; ++o)
                for (int h = 0; h < a.nHeld; ++h)
                    list[cnt++] = juce::jlimit (0, 127, sorted[h] + 12 * o);

            int idx = 0;
            switch (style)
            {
                case Choices::ArpDown:   idx = cnt - 1 - a.pos % cnt; break;
                case Choices::ArpUpDown:
                {
                    const int period = juce::jmax (1, 2 * cnt - 2);
                    const int i = a.pos % period;
                    idx = cnt < 2 ? 0 : (i < cnt ? i : period - i);
                    break;
                }
                case Choices::ArpRandom: idx = rng.nextInt (cnt); break;
                default:                 idx = a.pos % cnt; break;
            }
            ++a.pos;

            if (a.cur >= 0) soundNoteOff (t, a.cur, tick, toSample (tick));
            a.cur = list[idx];
            a.offPpq = tick + rate * gate;
            soundNoteOn (t, a.cur, a.vel, tick, toSample (tick));
            lastNote[(size_t) t].store (a.cur);

            if (a.offPpq < r1)
            {
                soundNoteOff (t, a.cur, a.offPpq, toSample (a.offPpq));
                a.cur = -1;
            }
        }
    }

    void MachineEngine::recordNoteOn (int t, int note, int vel, double ppq)
    {
        auto& tr = project.tracks[(size_t) t];
        auto& clip = tr.clips[(size_t) tr.currentClip.load()];
        const double dur = scaleToQuarters (clip.settings.get (ClipP::Scale));
        const int L = clip.settings.get (ClipP::StepLen);
        const bool qtz = project.global.get (GlobalP::InputQtz) == 1;

        long long k;
        int sta = 0;
        if (qtz)
            k = (long long) std::llround (ppq / dur);
        else
        {
            k = (long long) std::floor (ppq / dur);
            sta = (int) std::lround ((ppq - (double) k * dur) / dur * 100.0);
            if (sta > 50) { ++k; sta -= 100; }
        }
        if (k < 0) k = 0;
        juce::ignoreUnused (L);
        const int idx = stepIndex (clip, k);

        // note a venir dans ce meme passage : ne pas la rejouer
        if ((double) k * dur > ppq - 1.0e-9)
        {
            auto& r = recent[(size_t) t][(size_t) recentPos[(size_t) t]];
            r.k = k; r.value = note;
            recentPos[(size_t) t] = (recentPos[(size_t) t] + 1) % (int) recent[(size_t) t].size();
        }

        if (tr.type.load() == Choices::TrackDrum)
        {
            auto& c = clip.drum[(size_t) idx][(size_t) note];
            c.vel.store ((uint8_t) juce::jlimit (1, 127, vel));
            c.sta.store ((int8_t) sta);
            return;
        }

        auto& step = clip.tone[(size_t) idx];
        int slot = -1;
        for (int i = 0; i < kNotesPerStep; ++i)
            if (step.note[(size_t) i].load() == note) { slot = i; break; }
        if (slot < 0)
            for (int i = 0; i < kNotesPerStep; ++i)
                if (step.note[(size_t) i].load() < 0) { slot = i; break; }
        if (slot < 0) slot = kNotesPerStep - 1;

        step.note[(size_t) slot].store ((int8_t) note);
        step.vel [(size_t) slot].store ((uint8_t) juce::jlimit (1, 127, vel));
        step.len [(size_t) slot].store (4);
        step.sta.store ((int8_t) sta);

        for (auto& rn : recNotes)
            if (! rn.used)
            {
                rn = { true, (int8_t) t, (int8_t) note, (int16_t) idx, (int8_t) slot, ppq, dur };
                break;
            }
    }

    void MachineEngine::recordNoteOff (int t, int note, double ppq)
    {
        for (auto& rn : recNotes)
            if (rn.used && rn.track == t && rn.note == note)
            {
                rn.used = false;
                auto& tr = project.tracks[(size_t) t];
                auto& clip = tr.clips[(size_t) tr.currentClip.load()];
                const int len = juce::jlimit (1, 128, (int) std::lround ((ppq - rn.ppqOn) / rn.stepDur * 4.0));
                auto& step = clip.tone[(size_t) rn.step];
                if (step.note[(size_t) rn.slot].load() == note)
                    step.len[(size_t) rn.slot].store ((uint8_t) len);
            }
    }

    bool MachineEngine::wasJustRecorded (int t, long long k, int value)
    {
        for (auto& r : recent[(size_t) t])
            if (r.k == k && r.value == value)
            {
                r.k = -1;
                return true;
            }
        return false;
    }

    // ------------------------------------------------------------------ sequenceur
    int MachineEngine::stepIndex (const Clip& clip, long long k) const
    {
        const int L = juce::jmax (1, clip.settings.get (ClipP::StepLen));
        const int F = juce::jlimit (1, L, clip.settings.get (ClipP::FirstStep));
        return F - 1 + (int) (k % (L - F + 1));
    }

    int MachineEngine::mapStep (int, const Clip& clip, long long k)
    {
        // FIRST STEP .. STEP LENGTH (= LAST STEP) : la partie du clip qui est jouee
        const int Lc = juce::jmax (1, clip.settings.get (ClipP::StepLen));
        const int F = juce::jlimit (1, Lc, clip.settings.get (ClipP::FirstStep));
        const int L = Lc - F + 1;
        const int o = F - 1;
        switch (clip.settings.get (ClipP::Mode))
        {
            case Choices::MRev:     return o + L - 1 - (int) (k % L);
            case Choices::MFwdRev:
            {
                if (L < 2) return o;
                const int period = 2 * L - 2;
                const int i = (int) (k % period);
                return o + (i < L ? i : period - i);
            }
            case Choices::MInv:
            {
                const int i = (int) (k % L);
                return o + ((i % 2 == 0) ? i / 2 : L - 1 - i / 2);
            }
            case Choices::MRnd:     return o + rng.nextInt (L);
            case Choices::MFwd:
            default:                return o + (int) (k % L);
        }
    }

    void MachineEngine::schedule (bool off, int t, int a, int b, double ppq, bool drum)
    {
        for (auto& pe : pending)
            if (! pe.used)
            {
                pe.used = true; pe.off = off; pe.drum = drum; pe.track = (int8_t) t;
                pe.a = (int16_t) a; pe.b = (int16_t) b; pe.ppq = ppq;
                return;
            }
    }

    void MachineEngine::sequenceRange (double r0, double r1, double spq, int base)
    {
        if (r1 <= r0)
            return;

        auto toSample = [&] (double ppq)
        {
            return base + juce::jlimit (0, (int) ((r1 - r0) * spq + 0.5), (int) ((ppq - r0) * spq));
        };

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& tr = project.tracks[(size_t) t];
            if (! tr.running.load() || tr.type.load() == Choices::TrackLooper)
                continue;

            auto& clip = tr.clips[(size_t) tr.currentClip.load()];
            const double dur = scaleToQuarters (clip.settings.get (ClipP::Scale));
            const double shuffle = clip.settings.get (ClipP::Shuffle) / 100.0;
            const bool isRnd = clip.settings.get (ClipP::Mode) == Choices::MRnd;
            const bool drum = tr.type.load() == Choices::TrackDrum;
            const int transpose = clip.settings.get (ClipP::Transpose);

            const long long kStart = juce::jmax (0LL, (long long) std::floor (r0 / dur) - 1);
            const long long kEnd   = (long long) std::floor (r1 / dur) + 1;

            for (long long k = kStart; k <= kEnd; ++k)
            {
                double baseT = (double) k * dur;
                if (k & 1) baseT += shuffle * dur * 0.5;

                const bool baseInRange = baseT >= r0 && baseT < r1;
                if (isRnd && ! baseInRange) continue;
                if (baseT + 0.5 * dur < r0 || baseT - 0.5 * dur >= r1) continue;

                const int idx = mapStep (t, clip, k);
                if (baseInRange)
                {
                    playStep[(size_t) t].store (idx);
                    if (clip.settings.get (ClipP::Motion) == 1)
                        applyMotion (t, clip, idx);
                }

                if (! drum)
                {
                    auto& st = clip.tone[(size_t) idx];
                    const double tt = isRnd ? baseT : baseT + st.sta.load() / 100.0 * dur;
                    if (tt < r0 || tt >= r1) continue;

                    for (int nI = 0; nI < kNotesPerStep; ++nI)
                    {
                        const int raw = st.note[(size_t) nI].load();
                        if (raw < 0) continue;
                        if (wasJustRecorded (t, k, raw)) continue;

                        const int note = juce::jlimit (0, 127, raw + transpose);
                        const int vel = st.vel[(size_t) nI].load();
                        events.push_back ({ toSample (tt), 1, (int8_t) t, (int16_t) note, (int16_t) vel, false });
                        schedule (true, t, note, 0, tt + st.len[(size_t) nI].load() / 4.0 * dur);
                        lastNote[(size_t) t].store (note);
                    }
                }
                else
                {
                    for (int i = 0; i < kDrumInsts; ++i)
                    {
                        auto& c = clip.drum[(size_t) idx][(size_t) i];
                        const int vel = c.vel.load();
                        if (vel == 0) continue;

                        const double tt = isRnd ? baseT : baseT + c.sta.load() / 100.0 * dur;
                        if (tt < r0 || tt >= r1) continue;
                        if (wasJustRecorded (t, k, i)) continue;

                        const int mte = c.mte.load();
                        if (mte > 0 && rng.nextInt (100) < mte) continue;

                        const int sub = juce::jlimit (1, 3, (int) c.sub.load());
                        events.push_back ({ toSample (tt), 1, (int8_t) t, (int16_t) i, (int16_t) vel, true });
                        for (int j = 1; j < sub; ++j)
                            schedule (false, t, i, vel, tt + j * dur / sub, true);
                        // fin de note (utile en Env Mode SUSTAIN) : un pas plus tard
                        schedule (true, t, i, 0, tt + dur * 0.98, true);
                    }
                }
            }
        }

        // evenements programmes (fins de notes, sous-pas)
        for (auto& pe : pending)
        {
            if (! pe.used || pe.ppq >= r1)
                continue;

            pe.used = false;
            const int s = pe.ppq < r0 ? base : toSample (pe.ppq);
            if (pe.off) events.push_back ({ s, 0, pe.track, pe.a, 0, pe.drum });
            else        events.push_back ({ s, 1, pe.track, pe.a, pe.b, true });
        }
    }

    void MachineEngine::applyMotion (int t, const Clip& clip, int step)
    {
        auto& tr = project.tracks[(size_t) t];
        for (const auto& lane : clip.motion)
        {
            const int kind = lane.kind.load (std::memory_order_relaxed);
            if (kind == Motion::None) continue;
            const int v = lane.v[(size_t) step].load (std::memory_order_relaxed);
            if (v == Motion::kEmpty) continue;
            const int prm = lane.param.load (std::memory_order_relaxed);

            switch (kind)
            {
                case Motion::ToneCommon:
                    if (juce::isPositiveAndBelow (prm, (int) ToneP::Count)) tr.tone.set (prm, v);
                    break;
                case Motion::TrackMix:
                    if (juce::isPositiveAndBelow (prm, (int) TrackP::Count)) tr.mix.set (trackDefs, prm, v);
                    break;
                case Motion::DrumInst:
                {
                    const int inst = lane.inst.load (std::memory_order_relaxed);
                    if (juce::isPositiveAndBelow (prm, (int) DrumP::Count) && juce::isPositiveAndBelow (inst, kDrumInsts))
                        tr.insts[(size_t) inst].p.set (drumDefs, prm, v);
                    break;
                }
                case Motion::ToneMfx: Mfx::setParam (tr.tone.mfx, prm, v); break;
                case Motion::KitMfx:  Mfx::setParam (tr.kitMfx, prm, v); break;
                default: break;
            }
        }
    }

    void MachineEngine::dispatch (const Ev& e)
    {
        const auto t = (size_t) e.track;
        if (e.order == 1)
        {
            if (e.isDrum) drums[t].trigger (e.a, e.b);
            else          tones[t].noteOn (e.a, e.b);
        }
        else if (e.isDrum)
            drums[t].release (e.a);
        else
            tones[t].noteOff (e.a);
    }

    // ------------------------------------------------------------------ bloc audio
    void MachineEngine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, const HostTransport& host)
    {
        const int n = out.getNumSamples();
        if (n <= 0) return;

        if (n > maxBlockSize)
            prepare (sr, n);   // cas rare : l'hote depasse la taille annoncee

        events.clear();

        // ---- tempo
        bpm = (host.valid && host.bpm > 0.0) ? host.bpm : (double) project.global.get (GlobalP::Bpm);
        currentBpm.store (bpm);
        const double spq = sr * 60.0 / bpm;

        // ---- transport de l'hote
        const bool hostPlaying = host.valid && host.playing;
        if (hostPlaying && ! hostWasPlaying)
        {
            internalPlay = false;
            startPlayback (host.ppq);
        }
        else if (! hostPlaying && hostWasPlaying)
        {
            stopPlayback();
        }
        hostWasPlaying = hostPlaying;

        double p0 = hostPlaying ? host.ppq : internalPpq;
        handleUiEvents (p0);
        p0 = hostPlaying ? host.ppq : internalPpq;   // Play a pu remettre a zero
        const double p1 = p0 + n / spq;

        // ---- mise a jour des moteurs
        for (int t = 0; t < kNumTracks; ++t)
        {
            tones[(size_t) t].update (project.tracks[(size_t) t], bpm);
            drums[(size_t) t].update (project.tracks[(size_t) t]);
        }
        fx.update (project, bpm);

        // ---- MIDI de l'hote -> piste selectionnee
        const int sel = juce::jlimit (0, kNumTracks - 1, selectedTrack.load());
        const bool selDrum = project.tracks[(size_t) sel].type.load() == Choices::TrackDrum;
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            const int s = juce::jlimit (0, n - 1, meta.samplePosition);
            const double ppqAt = p0 + s / spq;

            if (m.isNoteOn())
            {
                const int note = selDrum ? m.getNoteNumber() - 36 : m.getNoteNumber();
                liveNoteOn (sel, note, m.getVelocity(), ppqAt, s);
            }
            else if (m.isNoteOff())
            {
                const int note = selDrum ? m.getNoteNumber() - 36 : m.getNoteNumber();
                if (! selDrum || juce::isPositiveAndBelow (note, kDrumInsts))
                    liveNoteOff (sel, note, ppqAt, s);
            }
            else if (m.isPitchWheel())
                tones[(size_t) sel].pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f);
            else if (m.isControllerOfType (1))
                tones[(size_t) sel].modWheel ((float) m.getControllerValue() / 127.0f);
            else if (m.isControllerOfType (74))
                tones[(size_t) sel].cc74 ((float) m.getControllerValue() / 127.0f);
            else if (m.isChannelPressure())
                tones[(size_t) sel].aftertouch ((float) m.getChannelPressureValue() / 127.0f);
            else if (m.isAftertouch())
                tones[(size_t) sel].aftertouch ((float) m.getAfterTouchValue() / 127.0f);
            else if (m.isAllNotesOff() || m.isAllSoundOff())
                for (auto& tn : tones) tn.allNotesOff();
        }

        // ---- SCENE CHAIN : a chaque mesure, passe a la scene suivante quand la duree est ecoulee
        {
            const double bar = std::ceil (p0 / 4.0 - 1.0e-9) * 4.0;
            const bool barHere = running && bar < p1;
            if (barHere && project.global.get (GlobalP::ChainSw) == 1)
            {
                if (sceneBarsLeft <= 0)
                {
                    const int next = nextChainScene();
                    if (next >= 0) recallScene (next);
                }
                --sceneBarsLeft;
            }

            // ---- LOOPER : l'enregistrement commence sur une mesure
            if (loopState.load() == LoopArmed && barHere)
            {
                const auto& lt = project.tracks[(size_t) loopTrack.load()];
                const int bars = juce::jmax (1, lt.clips[(size_t) loopClip.load()].settings.get (ClipP::LoopBars));
                recLen = juce::jlimit (1, (int) recL.size(), (int) std::lround (bars * 4.0 * spq));
                recPos = -juce::jlimit (0, n, (int) ((bar - p0) * spq));   // negatif : debut plus loin dans ce bloc
                const double lenQ = 4.0 * bars;
                recPhase = (bar - std::floor (bar / lenQ) * lenQ) / lenQ;   // ou commence la boucle dans son cycle
                loopState.store (LoopRecording);
            }
            if (loopState.load() == LoopRecording && ! running)
                loopState.store (LoopIdle);   // arret pendant l'enregistrement : annule
        }

        // ---- sequenceur (lancement des clips a la mesure)
        if (running)
        {
            bool anyQueued = false;
            for (auto& tr : project.tracks)
                if (tr.queuedClip.load() != -1) anyQueued = true;

            const double bar = std::ceil (p0 / 4.0 - 1.0e-9) * 4.0;
            if (anyQueued && bar < p1)
            {
                const int split = juce::jlimit (0, n, (int) ((bar - p0) * spq));
                sequenceRange (p0, bar, spq, 0);
                applyQueued();
                sequenceRange (bar, p1, spq, split);
            }
            else
                sequenceRange (p0, p1, spq, 0);

            if (internalPlay)
                internalPpq = p1;
            position.store (p1);
        }
        else
            position.store (p0);

        playing.store (running);

        // ---- arpegiateurs (sur le tempo du morceau, ou sur leur propre horloge a l'arret)
        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& a = arp[(size_t) t];
            if (running) arpRange (t, p0, p1, spq, 0);
            else
            {
                arpRange (t, a.freePpq, a.freePpq + n / spq, spq, 0);
                a.freePpq += n / spq;
            }
        }
        const double clock0 = running ? p0 : freeClock;
        if (! running) freeClock += n / spq;

        // ---- rendu avec decoupage aux evenements
        std::stable_sort (events.begin(), events.end(), [] (const Ev& a, const Ev& b)
        {
            return a.sample != b.sample ? a.sample < b.sample : a.order < b.order;
        });

        for (int t = 0; t < kNumTracks; ++t)
        {
            std::fill_n (busL[(size_t) t].begin(), n, 0.0f);
            std::fill_n (busR[(size_t) t].begin(), n, 0.0f);
        }

        auto renderAll = [&] (int start, int len)
        {
            if (len <= 0) return;
            for (int t = 0; t < kNumTracks; ++t)
            {
                tones[(size_t) t].render (busL[(size_t) t].data(), busR[(size_t) t].data(), start, len);
                drums[(size_t) t].render (busL[(size_t) t].data(), busR[(size_t) t].data(), start, len);
            }
        };

        int cursor = 0;
        for (const auto& e : events)
        {
            const int s = juce::jlimit (0, n, e.sample);
            if (s > cursor) { renderAll (cursor, s - cursor); cursor = s; }
            dispatch (e);
        }
        renderAll (cursor, n - cursor);

        renderLoopers (p0, spq, n);

        // ---- MFX de chaque piste (celui du son ou celui du kit)
        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& tr = project.tracks[(size_t) t];
            const auto& slot = tr.type.load() == Choices::TrackDrum ? tr.kitMfx : tr.tone.mfx;
            trackMfx[(size_t) t].process (busL[(size_t) t].data(), busR[(size_t) t].data(), n, slot, bpm, p0, spq);
        }

        // ---- mixage des pistes
        for (auto* v : { &revL, &revR, &dlyL, &dlyR, &mixL, &mixR })
            std::fill_n (v->begin(), n, 0.0f);
        if ((int) sctL.size() < n) { sctL.resize ((size_t) n); sctR.resize ((size_t) n); }
        std::fill_n (sctL.begin(), n, 0.0f);
        std::fill_n (sctR.begin(), n, 0.0f);

        for (int t = 0; t < kNumTracks; ++t)
        {
            // les pistes qui passent dans le SCATTER sont mixees a part
            float* dL = project.tracks[(size_t) t].mix.get (TrackP::ScatterSw) == 1 ? sctL.data() : mixL.data();
            float* dR = dL == sctL.data() ? sctR.data() : mixR.data();
            const auto& mx = project.tracks[(size_t) t].mix;
            const float lvl = (float) mx.get (TrackP::Level) / 100.0f;
            const float g = lvl * lvl;
            const float pan = juce::jlimit (-1.0f, 1.0f, (float) mx.get (TrackP::Pan) / 64.0f);
            const float gl = g * juce::jmin (1.0f, 1.0f - pan);
            const float gr = g * juce::jmin (1.0f, 1.0f + pan);
            const float rs = (float) mx.get (TrackP::RevSend) / 127.0f;
            const float ds = (float) mx.get (TrackP::DlySend) / 127.0f;

            const float* l = busL[(size_t) t].data();
            const float* r = busR[(size_t) t].data();
            float peak = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float a = l[i] * gl, b = r[i] * gr;
                dL[i] += a; dR[i] += b;
                revL[(size_t) i] += a * rs; revR[(size_t) i] += b * rs;
                dlyL[(size_t) i] += a * ds; dlyR[(size_t) i] += b * ds;
                peak = juce::jmax (peak, std::abs (a), std::abs (b));
            }
            const float old = meter[(size_t) t].load();
            meter[(size_t) t].store (juce::jmax (peak, old * 0.85f));
        }

        // ---- SCATTER (bouton SCATTER), puis retour dans le mix
        scatter.process (sctL.data(), sctR.data(), n, clock0, spq,
                         project.global.get (GlobalP::ScatterType), project.global.get (GlobalP::ScatterDepth),
                         project.scatterOn.load());
        for (int i = 0; i < n; ++i) { mixL[(size_t) i] += sctL[(size_t) i]; mixR[(size_t) i] += sctR[(size_t) i]; }

        fx.process (revL.data(), revR.data(), dlyL.data(), dlyR.data(), mixL.data(), mixR.data(), n);

        // ---- MULTI FX global (bouton MULTI FX), sur toute la sortie
        if (project.globalMfxOn.load())
            masterMfx.process (mixL.data(), mixR.data(), n, project.globalMfx, bpm, p0, spq);
        else
        {
            // eteint : les loopers continuent d'ecouter pour repartir de ce qui vient de passer
            const int gt = project.globalMfx.type.load();
            if (gt == Mfx::DjfxLooper || gt == Mfx::BpmLooper)
            {
                if ((int) scratchL.size() < n) { scratchL.resize ((size_t) n); scratchR.resize ((size_t) n); }
                std::copy_n (mixL.begin(), n, scratchL.begin());
                std::copy_n (mixR.begin(), n, scratchR.begin());
                MfxSlot off;
                off.copyFrom (project.globalMfx);
                off.p[(size_t) (gt == Mfx::DjfxLooper ? 2 : 1)].store (0);   // Loop OFF
                masterMfx.process (scratchL.data(), scratchR.data(), n, off, bpm, p0, spq);
            }
        }

        // ---- sortie
        const float pl = (float) project.global.get (GlobalP::ProjLevel) / 100.0f;
        const float master = pl * pl;

        // ---- LOOPER : enregistre la sortie (RESAMPLE) ou l'entree audio (INPUT)
        if (loopState.load() == LoopRecording)
        {
            const bool input = project.tracks[(size_t) loopTrack.load()].mix.get (TrackP::LoopSrc) == Choices::LoopInput;
            const bool haveIn = input && inN >= n;
            const bool addTap = input && tapValid;   // OVERDUB sur l'entree : garde la boucle existante
            for (int i = 0; i < n && recPos < recLen; ++i, ++recPos)
            {
                if (recPos < 0) continue;
                float l = input ? (haveIn ? inL[(size_t) i] : 0.0f) : mixL[(size_t) i] * master;
                float r = input ? (haveIn ? inR[(size_t) i] : 0.0f) : mixR[(size_t) i] * master;
                if (addTap) { l += tapL[(size_t) i]; r += tapR[(size_t) i]; }
                recL[(size_t) recPos] = l;
                recR[(size_t) recPos] = r;
            }
            loopProgress.store ((float) juce::jmax (0, recPos) / (float) juce::jmax (1, recLen));
            if (recPos >= recLen)
                loopState.store (LoopDone);
        }
        inN = 0;
        auto safety = [] (float x)
        {
            // limiteur doux au-dela de 0 dBFS pour proteger les oreilles
            const float a = std::abs (x);
            return a <= 0.9f ? x : std::copysign (0.9f + 0.1f * std::tanh ((a - 0.9f) * 10.0f), x);
        };

        if (out.getNumChannels() >= 2)
        {
            auto* oL = out.getWritePointer (0);
            auto* oR = out.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                oL[i] = safety (mixL[(size_t) i] * master);
                oR[i] = safety (mixR[(size_t) i] * master);
            }
            for (int c = 2; c < out.getNumChannels(); ++c)
                out.clear (c, 0, n);
        }
        else if (out.getNumChannels() == 1)
        {
            auto* o = out.getWritePointer (0);
            for (int i = 0; i < n; ++i)
                o[i] = safety (0.5f * (mixL[(size_t) i] + mixR[(size_t) i]) * master);
        }
    }
}
