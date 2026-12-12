// RANDOMIZER - ANKS Labs
// Moteur audio : instancie les modules d'un Model, fait circuler le signal dans
// les câbles, gère les variantes (avec transition glissée), le sidechain du kick,
// les 13 sorties de parties et la sortie principale.
#pragma once

#include "RackModel.h"

#include <atomic>
#include <memory>
#include <limits>

namespace rr
{
struct NoteEvent
{
    double pos16;
    int note;
    bool on;
    float vel;
};

class Runtime
{
public:
    // Canaux de sortie : 0-1 = principale, puis 2 canaux par piste (16 pistes), puis les bus A et B (export)
    static constexpr int kBusChannels = 2 + 2 * kMaxTracks;
    static constexpr int kNumChannels = kBusChannels + 4;

    Runtime (const Model& model, double sampleRate) : sr (sampleRate), root (model.root), scale (Scale::byIndex (model.scale)), glue (model.glue)
    {
        const int nm = (int) model.modules.size();
        mods.reserve ((size_t) nm);
        for (auto& ms : model.modules) mods.push_back (makeModule (ms, ms.p, sampleRate));
        retired.reserve (64);
        inputs.resize ((size_t) nm);
        for (auto& c : model.cables)
        {
            if (c.src < 0 || c.src >= nm || c.dst < 0 || c.dst >= nm) continue;
            if (c.srcPort < 0 || c.srcPort >= kMaxOut || c.dstPort < 0 || c.dstPort >= kMaxIn) continue;
            inputs[(size_t) c.dst].push_back ({ mods[(size_t) c.src].get(), c.srcPort, c.dstPort, c.amt });
            mods[(size_t) c.dst]->connected[c.dstPort] = true;
        }
        bool anySolo = false;
        for (auto& pt : model.parts) anySolo |= pt.solo;
        for (auto& pt : model.parts)
        {
            RPart rp;
            rp.role = roleIndex (pt.role);
            rp.track = (int) parts.size();
            if (rp.role < 0) continue;
            rp.mods = pt.modules;
            rp.outMod = pt.outModule;
            rp.noteMod = pt.noteModule;
            rp.notePitch = pt.notePitchPort;
            rp.noteGate = pt.noteGatePort;
            rp.chordMod = pt.chordModule >= 0 && pt.chordModule < nm ? pt.chordModule : -1;
            rp.mute = pt.mute || (anySolo && ! pt.solo);
            rp.glide = pt.glide;
            rp.straightKick = pt.straightKick;
            rp.stableDrumSound = pt.stableDrumSound;
            if (rp.straightKick && rp.noteMod >= 0 && rp.noteMod < nm)
            {
                if (straightKickSequencers.empty()) straightKickSequencers.resize ((size_t) nm, false);
                straightKickSequencers[(size_t) rp.noteMod] = true;
            }
            rp.slots = pt.slots;
            // jouée par Ableton (1.3.0) : les sorties du séquenceur sont remplacées par le MIDI du canal de la piste
            if (pt.midiIn && rp.noteMod >= 0 && rp.noteMod < nm && mods[(size_t) rp.noteMod]->desc)
            {
                const auto* d = mods[(size_t) rp.noteMod]->desc;
                rp.midiIn = true;
                rp.mPitch = d->out ("PITCH"); rp.mGate = d->out ("GATE"); rp.mTrig = d->out ("TRIG");
                rp.mAcc = d->out ("ACC"); rp.mVel = d->out ("VEL"); rp.mSlide = d->out ("SLIDE"); rp.mSmooth = d->out ("SMTH");
                rp.trigIsVel = d->type == "TRIGSEQ";
                if (midiOfMod.size() != (size_t) nm) midiOfMod.assign ((size_t) nm, -1);
                midiOfMod[(size_t) rp.noteMod] = (int) parts.size();
            }
            rp.from.resize (pt.modules.size());
            for (size_t k = 0; k < pt.modules.size(); ++k)
                if (pt.modules[k] >= 0 && pt.modules[k] < nm) rp.from[k].resize (mods[(size_t) pt.modules[k]]->p.size());
            if (rp.role == 0 && kickTrig < 0 && rp.noteMod >= 0 && rp.noteMod < nm) kickTrig = rp.noteMod;
            // liaisons de modulation
            // (une liaison invalide reste en place, inactive : les index suivent ceux du modèle)
            for (auto& r : pt.routes)
            {
                RRoute rr;
                rr.dstParam = r.dstParam;
                rr.depth = r.depth;
                rr.isMeta = r.dst < 0;
                if (r.src < 0 || r.src >= nm || r.dst >= nm) { rp.routes.push_back (rr); continue; }
                rr.src = mods[(size_t) r.src].get();
                rr.srcPort = std::max (0, std::min (r.srcPort, kMaxOut - 1));
                if (r.dst >= 0)
                {
                    Module* dm = mods[(size_t) r.dst].get();
                    if (! dm->desc || r.dstParam < 0 || r.dstParam >= (int) dm->desc->params.size()
                        || ! modulatable (dm->desc->params[(size_t) r.dstParam])) { rr.src = nullptr; rp.routes.push_back (rr); continue; }
                    rr.dst = dm;
                    if (dm->mo.size() != dm->p.size()) dm->mo.assign (dm->p.size(), 0.0f);
                    int t = -1;
                    for (size_t q = 0; q < rp.targets.size(); ++q) if (rp.targets[q].m == dm && rp.targets[q].k == r.dstParam) t = (int) q;
                    if (t < 0)
                    {
                        const auto& pd = dm->desc->params[(size_t) r.dstParam];
                        rp.targets.push_back ({ dm, r.dst, r.dstParam, pd.min, pd.max, logScaled (pd), 0.0f,
                                                std::make_unique<std::atomic<float>> (dm->p[(size_t) r.dstParam]) });
                        t = (int) rp.targets.size() - 1;
                    }
                    rr.target = t;
                }
                rp.routes.push_back (rr);
            }
            if (rp.outMod >= 0 && rp.outMod < nm && mods[(size_t) rp.outMod]->desc)
            {
                rp.sendA = mods[(size_t) rp.outMod]->desc->param ("SENDA");
                rp.sendB = mods[(size_t) rp.outMod]->desc->param ("SENDB");
            }
            parts.push_back (std::move (rp));
        }
        partPeaks.assign (parts.size(), 0.0f);
        partPk.assign (parts.size() * 2, 0.0f);
        capture.resize (parts.size());
        // bus d'envoi partagés (réverbe, delay) : toujours 100 % mouillés
        for (size_t b = 0; b < busMods.size(); ++b)
        {
            const auto& bs = model.buses[b];
            if (bs.type.empty() || ! findModule (bs.type)) continue;
            busMods[b] = makeModule (bs, bs.p, sampleRate);
            auto* d = busMods[b]->desc;
            busStereo[b] = d->in ("L") >= 0 && d->in ("R") >= 0;
            for (int k = 0; k < (int) d->ins.size() && k < kMaxIn; ++k) busMods[b]->connected[k] = true;
            busGain[b] = busGainCur[b] = dbToGain (model.busDb[b]);
        }
        for (auto& g : trackGain) g = 1.0f;
        for (auto& g : songGain) g = 1.0f;
        songCoef = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
        // pistes liées
        for (auto& l : model.links)
            if (l.from >= 0 && l.to >= 0 && l.from < (int) parts.size() && l.to < (int) parts.size() && l.from != l.to)
                links.push_back ({ l.from, l.to, l.kind, clampf (l.amount, 0.0f, 1.0f), 0.0f, 0 });
        linkAtk = 1.0f - std::exp (-1.0f / (0.0015f * (float) sampleRate));
        linkRel = std::exp (-1.0f / (0.15f * (float) sampleRate));
        linkGateCoef = 1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate));
        linkPeakRel = std::exp (-1.0f / (3.0f * (float) sampleRate));
        pumpHold = (int) (0.02 * sampleRate);
        gapCoef = 1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate));
        surpriseRng.seed ((uint32_t) (model.seed * 2654435761u) ^ 0x5u);
        setCeiling (model.ceiling);
        for (int ch = 0; ch < 2; ++ch) { kw[ch][0].highShelf (1500.0f, 4.0f, (float) sampleRate); kw[ch][1].highPass (38.0f, 0.5f, (float) sampleRate); }
    }

    // ------------------------------------------------------------ table de mixage (0.8.0)
    void setTrackGains (const float* g) { for (int t = 0; t < kMaxTracks; ++t) trackGain[(size_t) t] = g[t]; }
    float masterGain = 1.0f;
    void setBusParam (int b, int k, float v)
    {
        if (b < 0 || b >= (int) busMods.size() || ! busMods[(size_t) b]) return;
        auto& m = *busMods[(size_t) b];
        if (k >= 0 && k < (int) m.p.size()) m.p[(size_t) k] = v;
    }
    void setBusLevel (int b, float db) { if (b >= 0 && b < (int) busGain.size()) busGain[(size_t) b] = dbToGain (db); }
    void setCeiling (float db) { ceilingLin = dbToGain (std::min (0.0f, std::max (-12.0f, db))); }
    float partPeakCh (int part, int ch) const { const size_t k = (size_t) part * 2 + (size_t) (ch & 1); return k < partPk.size() ? partPk[k] : 0.0f; }
    float busPeak (int b) const { return b >= 0 && b < 2 ? busPk[(size_t) b] : 0.0f; }
    float masterPeak (int ch) const { return masterPk[(size_t) (ch & 1)]; }
    float gainReductionDb() const { return grDb; }
    float loudness() const { return lufs; }

    // Construit un module prêt à jouer (réglages p) ; sert aussi au remplacement à chaud
    static std::unique_ptr<Module> makeModule (const ModuleState& ms, const std::vector<float>& p, double sampleRate)
    {
        const ModuleDesc* d = findModule (ms.type);
        std::unique_ptr<Module> m = d ? d->make() : nullptr;
        if (! m) { m = std::make_unique<Vca>(); m->desc = findModule ("VCA"); m->p = { 0, 0 }; }
        else
        {
            m->desc = d;
            m->p = p;
            m->p.resize (d->params.size());
            m->data = ms.data;
        }
        m->prepare (sampleRate);
        return m;
    }

    int buildId = 0; // numéro du modèle dont ce moteur est la copie
    float movement = 1.0f; // bouton MOUVEMENT : 0 = modulations coupées
    float liberty = 0.3f;  // bouton LIBERTÉ (1.1.0) : motifs vivants et surprises
    bool surprises = true; // coupé pour l'export des boucles (une boucle doit se raccorder)
    void dispose (Module* m) { if (m) retired.emplace_back (m); }

    // Remplace un module pendant que ça joue (fil audio, sans allocation tant que 'retired' a de la place).
    // L'ancien est gardé jusqu'à la destruction du moteur (sur le fil de l'interface).
    void replaceModule (int idx, Module* fresh)
    {
        if (! fresh) return;
        if (idx < 0 || idx >= (int) mods.size() || mods[(size_t) idx]->desc != fresh->desc) { retired.emplace_back (fresh); return; }
        Module* old = mods[(size_t) idx].release();
        for (int k = 0; k < kMaxIn; ++k) fresh->connected[k] = old->connected[k];
        mods[(size_t) idx].reset (fresh);
        for (auto& ins : inputs) for (auto& c : ins) if (c.src == old) c.src = fresh;
        if (! old->mo.empty()) fresh->mo.assign (fresh->p.size(), 0.0f);
        for (auto& rp : parts)
        {
            for (auto& r : rp.routes) { if (r.src == old) r.src = fresh; if (r.dst == old) r.dst = fresh; }
            for (auto& t : rp.targets) if (t.m == old) t.m = fresh;
        }
        retired.emplace_back (old);
    }

    // ------------------------------------------------------------ commandes
    void setParam (int module, int param, float value, bool writeCurrentSlot)
    {
        if (module < 0 || module >= (int) mods.size()) return;
        auto& m = *mods[(size_t) module];
        if (param < 0 || param >= (int) m.p.size()) return;
        m.p[(size_t) param] = value;
        if (! writeCurrentSlot) return;
        for (auto& rp : parts)
            for (size_t k = 0; k < rp.mods.size(); ++k)
                if (rp.mods[k] == module)
                {
                    // réglage commun à toutes les variantes : écrit partout, même avant la première variante jouée
                    bool varies = m.desc && m.desc->params[(size_t) param].varies;
                    for (int s = 0; s < kNumSlots; ++s)
                        if (! varies || (rp.cur >= 0 && s == rp.cur))
                        {
                            auto& sp = rp.slots[(size_t) s].p;
                            if (k < sp.size() && (size_t) param < sp[k].size()) sp[k][(size_t) param] = value;
                        }
                }
    }

    // profondeur d'une liaison pour une variante (réglage à la main, sans reconstruire)
    void setRouteDepth (int part, int route, int slot, float d)
    {
        if (part < 0 || part >= (int) parts.size() || slot < 0 || slot >= kNumSlots) return;
        auto& rs = parts[(size_t) part].routes;
        if (route >= 0 && route < (int) rs.size()) rs[(size_t) route].depth[(size_t) slot] = d;
    }
    void setMute (int part, bool m) { if (part >= 0 && part < (int) parts.size()) parts[(size_t) part].mute = m; }
    void offsetParam (int module, int param, float offset)
    {
        if (module < 0 || module >= (int) mods.size()) return;
        auto& m = *mods[(size_t) module];
        if (! m.desc || param < 0 || param >= (int) m.p.size()) return;
        const auto shift = [&] (float& base) { base = offsetKnob (m.desc->params[(size_t) param], base, offset); };
        shift (m.p[(size_t) param]);
        for (auto& part : parts)
            for (size_t k = 0; k < part.mods.size(); ++k)
                if (part.mods[k] == module)
                {
                    if (k < part.from.size() && (size_t) param < part.from[k].size()) shift (part.from[k][(size_t) param]);
                    for (auto& slot : part.slots)
                        if (k < slot.p.size() && (size_t) param < slot.p[k].size()) shift (slot.p[k][(size_t) param]);
                    return;
                }
    }

    float modulatedParam (int module, int param) const
    {
        for (const auto& part : parts)
            for (const auto& target : part.targets)
                if (target.module == module && target.k == param) return target.live->load (std::memory_order_relaxed);
        return std::numeric_limits<float>::quiet_NaN();
    }

    // arrange (1.0.0) : 0 = la piste se tait (fondu de 5 ms), glideBars > 0 = la prochaine variante glisse sur ce nombre de mesures
    void setSong (const float* gains, const float* glideBars)
    {
        if (songControlsActive && ! gains)
            for (auto& part : parts) { part.cur = -1; part.glideLen = 0.0; }
        songControlsActive = gains != nullptr;
        for (int t = 0; t < kMaxTracks; ++t)
        {
            songGain[(size_t) t] = gains ? gains[t] : 1.0f;
            songGlide[(size_t) t] = glideBars ? glideBars[t] : 0.0f;
        }
    }
    void setGlide (int part, bool g) { if (part >= 0 && part < (int) parts.size()) parts[(size_t) part].glide = g; }
    void setGlue (float g) { glue = g; }
    int numParts() const { return (int) parts.size(); }
    int currentSlot (int part) const { return part >= 0 && part < (int) parts.size() ? parts[(size_t) part].cur : 0; }
    float peak (int part) const { return part >= 0 && part < (int) partPeaks.size() ? partPeaks[(size_t) part] : 0.0f; }
    void decayPeaks()
    {
        for (auto& p : partPeaks) p *= 0.85f;
        for (auto& p : partPk) p *= 0.85f;
        for (auto& p : busPk) p *= 0.85f;
        for (auto& p : masterPk) p *= 0.85f;
    }

    // Éditeur de notes (1.3.0) : une case de motif change sans reconstruire le rack
    void setData (int module, int slot, int index, float value)
    {
        if (module < 0 || module >= (int) mods.size() || index < 0) return;
        auto& m = *mods[(size_t) module];
        for (auto& rp : parts)
            for (size_t k = 0; k < rp.mods.size(); ++k)
            {
                if (rp.mods[k] != module) continue;
                if (slot >= 0 && slot < kNumSlots)
                {
                    auto& sd = rp.slots[(size_t) slot].data;
                    if (k < sd.size() && (size_t) index < sd[k].size()) sd[k][(size_t) index] = value;
                }
                if (slot == (rp.cur < 0 ? 0 : rp.cur) && (size_t) index < m.data.size()) m.data[(size_t) index] = value;
            }
    }

    // MIDI d'Ableton (1.3.0) : le processeur dépose les notes du bloc avant process() ; canal 1 = piste 1
    struct MidiEv { int sample = 0, ch = 0, note = 0; float vel = 0.0f; bool on = false; };
    void addMidi (int sample, int channel, int note, float vel, bool on)
    {
        if (numMidi < (int) midiEvs.size()) midiEvs[(size_t) numMidi++] = { sample, channel, note, vel, on };
    }
    bool hasMidiTracks() const { for (auto& rp : parts) if (rp.midiIn) return true; return false; }

    // Enregistrement des notes (pour l'export MIDI)
    bool recordNotes = false;
    std::vector<std::vector<NoteEvent>> capture;

    // ------------------------------------------------------------ rendu
    // desiredSlot : variante voulue par piste (bouton automatisable d'Ableton)
    // soloPart : -1 = toutes les parties ; sinon seule cette partie sonne (export)
    void process (double pos16, double bpm, bool playing, int numSamples, float* const* outs,
                  bool multiOut, const int* desiredSlot, int soloPart = -1)
    {
        for (int c = 0; c < kNumChannels; ++c)
            if (outs[c]) std::fill (outs[c], outs[c] + numSamples, 0.0f);

        Ctx ctx;
        ctx.sr = sr;
        ctx.bpm = bpm;
        ctx.playing = playing;
        ctx.inc16 = playing ? bpm / 60.0 * 4.0 / sr : 0.0;
        ctx.root = root;
        ctx.scale = scale;
        ctx.duck = duckBuf;

        // changements de variante
        for (size_t pi = 0; pi < parts.size(); ++pi)
        {
            auto& rp = parts[pi];
            int want = desiredSlot && rp.track < kMaxTracks ? desiredSlot[rp.track] : 0;
            want = want < 0 ? 0 : (want >= kNumSlots ? kNumSlots - 1 : want);
            if (want != rp.cur) switchSlot (rp, want, bpm, rp.track < kMaxTracks ? songGlide[(size_t) rp.track] : 0.0f);
        }

        const float duckRel = std::exp (-1.0f / (0.12f * (float) sr));
        ctx.liberty = liberty;
        for (int off = 0; off < numSamples; off += kBlock)
        {
            const int n = std::min (kBlock, numSamples - off);
            ctx.pos16 = pos16 + off * ctx.inc16;
            const Surprise sp = surpriseAt (ctx.pos16, playing);
            ctx.fill = sp.fill;
            ctx.fillProg = sp.fillProg;
            float gapEnv[kBlock];
            for (int i = 0; i < n; ++i) { gapGain += ((sp.gap ? 0.0f : 1.0f) - gapGain) * gapCoef; gapEnv[i] = gapGain; }

            for (auto& rp : parts) { advanceGlide (rp, n); applyModulation (rp); }

            for (size_t mi = 0; mi < mods.size(); ++mi)
            {
                auto& m = *mods[mi];
                auto& ins = inputs[mi];
                if (! ins.empty())
                {
                    for (auto& c : ins) std::fill (m.in[c.dstPort], m.in[c.dstPort] + n, 0.0f);
                    for (auto& c : ins)
                    {
                        const float* src = c.src->out[c.srcPort];
                        float* dst = m.in[c.dstPort];
                        for (int i = 0; i < n; ++i) dst[i] += src[i] * c.amt;
                    }
                }
                if (ctx.fill && ! straightKickSequencers.empty() && straightKickSequencers[mi])
                {
                    Ctx straight = ctx;
                    straight.fill = false;
                    m.process (straight, n);
                }
                else m.process (ctx, n);
                if (mi < midiOfMod.size() && midiOfMod[mi] >= 0) applyMidi (parts[(size_t) midiOfMod[mi]], m, off, n);
                if ((int) mi == kickTrig)
                    for (int i = 0; i < n; ++i)
                    {
                        if (m.out[0][i] > 0.05f) duckEnv = 1.0f;
                        else duckEnv *= duckRel;
                        duckBuf[i] = duckEnv;
                    }
            }

            // à l'arrêt du transport, le rack s'éteint en douceur (drones compris)
            const float gStart = runGain;
            bool midiOn = false;
            if (! midiOfMod.empty()) for (auto& rp : parts) midiOn |= rp.midiIn && rp.mGateOn;
            const bool alive = playing || midiOn;
            const float rate = (float) n / (float) (sr * (alive ? 0.005 : 0.6));
            runGain = alive ? std::min (1.0f, runGain + rate) : std::max (0.0f, runGain - rate);
            const float gStep = (runGain - gStart) / (float) n;

            // pistes liées : gain par piste et par échantillon
            computeLinks (n, ctx);

            // parties → sorties (fader de la table de mixage, envois vers les bus après le fader)
            float busInL[2][kBlock] {}, busInR[2][kBlock] {};
            for (size_t pi = 0; pi < parts.size(); ++pi)
            {
                auto& rp = parts[pi];
                if (rp.outMod < 0 || rp.outMod >= (int) mods.size()) continue;
                if (recordNotes) captureNotes (pi, ctx, n);
                const bool audible = ! rp.mute && (soloPart < 0 || soloPart == (int) pi);
                auto& om = *mods[(size_t) rp.outMod];
                float pk = partPeaks[pi], pkl = partPk[pi * 2], pkr = partPk[pi * 2 + 1];
                float* bl = rp.track < kMaxTracks ? outs[2 + 2 * rp.track] : nullptr;
                float* br = rp.track < kMaxTracks ? outs[3 + 2 * rp.track] : nullptr;
                const float fTarget = rp.track < kMaxTracks ? trackGain[(size_t) rp.track] : 1.0f;
                const float f0 = rp.fader, fStep = (fTarget - f0) / (float) n;
                rp.fader = fTarget;
                const float sTarget = rp.track < kMaxTracks ? songGain[(size_t) rp.track] : 1.0f;
                const float sa = rp.sendA >= 0 && rp.sendA < (int) om.p.size() ? om.P (rp.sendA) : 0.0f;
                float sb = rp.sendB >= 0 && rp.sendB < (int) om.p.size() ? om.P (rp.sendB) : 0.0f;
                if (sp.echo && (int) pi == echoPart) sb = std::max (sb, 0.85f);   // surprise : écho jeté dans le delay
                for (int i = 0; i < n; ++i)
                {
                    rp.song += (sTarget - rp.song) * songCoef;
                    float rg = (gStart + gStep * (float) (i + 1)) * (f0 + fStep * (float) (i + 1)) * rp.song * (rp.straightKick ? 1.0f : gapEnv[i]);
                    if (linked[pi]) rg *= linkMul[pi][i];
                    float l = om.out[0][i] * rg, r = om.out[1][i] * rg;
                    if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; }
                    if (! audible) { l = r = 0.0f; }
                    pk = std::max (pk, std::max (std::fabs (l), std::fabs (r)));
                    pkl = std::max (pkl, std::fabs (l));
                    pkr = std::max (pkr, std::fabs (r));
                    if (bl) bl[off + i] += l;
                    if (br) br[off + i] += r;
                    if (! multiOut) { outs[0][off + i] += l; outs[1][off + i] += r; }
                    busInL[0][i] += l * sa; busInR[0][i] += r * sa;
                    busInL[1][i] += l * sb; busInR[1][i] += r * sb;
                }
                partPeaks[pi] = pk;
                partPk[pi * 2] = pkl;
                partPk[pi * 2 + 1] = pkr;
            }
            // bus A et B → sortie principale
            for (size_t b = 0; b < busMods.size(); ++b)
            {
                if (! busMods[b]) continue;
                auto& bm = *busMods[b];
                if (busStereo[b])
                {
                    const int pl = bm.desc->in ("L"), pr = bm.desc->in ("R");
                    for (int i = 0; i < n; ++i) { bm.in[pl][i] = busInL[b][i]; bm.in[pr][i] = busInR[b][i]; }
                }
                else
                    for (int i = 0; i < n; ++i) bm.in[0][i] = (busInL[b][i] + busInR[b][i]) * 0.5f;
                bm.process (ctx, n);
                const int ol = bm.desc->out ("L") >= 0 ? bm.desc->out ("L") : 0, orr = bm.desc->out ("R") >= 0 ? bm.desc->out ("R") : ol;
                const float g0 = busGainCur[b], gs = (busGain[b] - g0) / (float) n;
                busGainCur[b] = busGain[b];
                float bp = busPk[b];
                for (int i = 0; i < n; ++i)
                {
                    const float g = g0 + gs * (float) (i + 1);
                    float l = bm.out[ol][i] * g, r = bm.out[orr][i] * g;
                    if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0.0f; busMods[b]->prepare (sr); }
                    bp = std::max (bp, std::max (std::fabs (l), std::fabs (r)));
                    outs[0][off + i] += l;
                    outs[1][off + i] += r;
                    if (outs[kBusChannels + 2 * (int) b]) { outs[kBusChannels + 2 * (int) b][off + i] += l; outs[kBusChannels + 2 * (int) b + 1][off + i] += r; }
                }
                busPk[b] = bp;
            }
        }

        // bus maître : volume, compression « glue », saturation douce, plafond, mesure LUFS
        const float att = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
        const float rel = 1.0f - std::exp (-1.0f / (0.15f * (float) sr));
        const float limRel = 1.0f - std::exp (-1.0f / (0.08f * (float) sr));
        const float lufsA = 1.0f - std::exp (-1.0f / (0.4f * (float) sr));
        const float thr = dbToGain (-6.0f - glue * 10.0f), ratio = 1.0f + glue * 3.0f, makeup = 1.0f + glue * 0.6f;
        float minGain = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float l = outs[0][i] * masterGain, r = outs[1][i] * masterGain;
            float lvl = std::max (std::fabs (l), std::fabs (r));
            glueEnv += (lvl > glueEnv ? att : rel) * (lvl - glueEnv);
            float gr = glueEnv > thr ? std::pow (glueEnv / thr, 1.0f / ratio - 1.0f) : 1.0f;
            l = softClip (l * gr * makeup * 0.9f);
            r = softClip (r * gr * makeup * 0.9f);
            const float pk = std::max (std::fabs (l), std::fabs (r));
            if (pk * limGain > ceilingLin) limGain = ceilingLin / std::max (pk, 1e-9f);
            else limGain += limRel * (1.0f - limGain);
            l = clampf (l * limGain, -ceilingLin, ceilingLin);
            r = clampf (r * limGain, -ceilingLin, ceilingLin);
            minGain = std::min (minGain, gr * limGain);
            outs[0][i] = l;
            outs[1][i] = r;
            masterPk[0] = std::max (masterPk[0], std::fabs (l));
            masterPk[1] = std::max (masterPk[1], std::fabs (r));
            const float kl = kw[0][1].process (kw[0][0].process (l)), kr = kw[1][1].process (kw[1][0].process (r));
            lufsMs += lufsA * (kl * kl + kr * kr - lufsMs);
        }
        if (! std::isfinite (lufsMs)) { lufsMs = 0.0f; for (auto& c : kw) for (auto& f : c) f.reset(); }
        lufs = lufsMs > 1e-10f ? -0.691f + 10.0f * std::log10 (lufsMs) : -70.0f;
        grDb = grDb * 0.9f + 0.1f * (20.0f * std::log10 (std::max (minGain, 1e-4f)));
        numMidi = 0;
    }

private:
    struct Conn { Module* src; int srcPort; int dstPort; float amt; };
    struct RRoute
    {
        Module* src = nullptr;
        int srcPort = 0;
        Module* dst = nullptr;     // nullptr : vise la profondeur de la liaison dstParam (isMeta)
        int dstParam = 0, target = -1;
        bool isMeta = false;
        std::array<float, kNumSlots> depth {};
        float cur = 0.0f, meta = 0.0f;
    };
    struct RTarget
    {
        Module* m;
        int module, k;
        float lo, hi;
        bool log;
        float acc;
        std::unique_ptr<std::atomic<float>> live;
    };
    struct RPart;

    // Modulation : chaque réglage visé = sa valeur + la somme des liaisons (profondeur de la variante en cours)
    void applyModulation (RPart& rp)
    {
        if (rp.routes.empty()) return;
        const int slot = rp.cur < 0 ? 0 : rp.cur;
        for (auto& r : rp.routes)
        {
            r.cur += 0.08f * (r.depth[(size_t) slot] - r.cur);
            r.meta = 0.0f;
        }
        for (auto& r : rp.routes)
            if (r.isMeta && r.src && r.dstParam >= 0 && r.dstParam < (int) rp.routes.size())
                rp.routes[(size_t) r.dstParam].meta += r.src->out[r.srcPort][0] * r.cur;
        for (auto& t : rp.targets) t.acc = 0.0f;
        for (auto& r : rp.routes)
            if (r.src && r.dst && r.target >= 0)
                rp.targets[(size_t) r.target].acc += r.src->out[r.srcPort][0] * r.cur * std::max (0.0f, 1.0f + r.meta) * movement;
        for (auto& t : rp.targets)
        {
            const float base = t.m->p[(size_t) t.k];
            float v = t.log ? base * std::exp2 (t.acc * 4.0f) : base + t.acc * (t.hi - t.lo) * 0.5f;
            v = v < t.lo ? t.lo : (v > t.hi ? t.hi : v);
            t.m->mo[(size_t) t.k] = v - base;
            t.live->store (v, std::memory_order_relaxed);
        }
    }

    struct RPart
    {
        std::vector<RRoute> routes;
        std::vector<RTarget> targets;
        int role = 0, track = 0;
        std::vector<int> mods;
        int outMod = -1, noteMod = -1, notePitch = -1, noteGate = 0, chordMod = -1;
        int chordHeld[4] { -1, -1, -1, -1 };
        int sendA = -1, sendB = -1;
        float fader = 1.0f, song = 1.0f;
        bool straightKick = false, stableDrumSound = false;
        bool mute = false, glide = false;
        int cur = -1;
        std::array<SlotState, kNumSlots> slots;
        // MIDI d'Ableton (1.3.0)
        bool midiIn = false, trigIsVel = false;
        int mPitch = -1, mGate = -1, mTrig = -1, mAcc = -1, mVel = -1, mSlide = -1, mSmooth = -1;
        int held[16] {};
        int nHeld = 0;
        float mPitchV = 5.0f, mVelV = 0.0f;
        bool mGateOn = false, mLegato = false;
        std::vector<std::vector<float>> from;
        double glidePos = 0, glideLen = 0;
        float lastGate = 0;
        int heldNote = -1;
    };

    double sr;
    int root;
    Scale scale;
    float glue;
    std::vector<std::unique_ptr<Module>> mods, retired;
    std::vector<std::vector<Conn>> inputs;
    std::vector<RPart> parts;
    std::vector<float> partPeaks, partPk;
    std::array<std::unique_ptr<Module>, 2> busMods;
    std::array<bool, 2> busStereo { { false, false } };
    std::array<float, 2> busGain { { 1.0f, 1.0f } }, busGainCur { { 1.0f, 1.0f } }, busPk { { 0.0f, 0.0f } };
    std::array<float, kMaxTracks> trackGain {};
    std::array<float, kMaxTracks> songGain {}, songGlide {};
    bool songControlsActive = false;
    float songCoef = 0.01f;

    // Pistes liées (1.2.0)
    struct RLink { int from, to, kind; float amount, env; int hold; float peak = 0.0f; bool wasOn = false; };
    std::vector<RLink> links;
    float linkMul[64][kBlock] {};
    bool linked[64] {};
    float linkAtk = 0.1f, linkRel = 0.999f, linkGateCoef = 0.1f, linkPeakRel = 0.99999f;
    int pumpHold = 960;

    void computeLinks (int n, const Ctx& ctx)
    {
        if (links.empty()) return;
        for (size_t t = 0; t < parts.size() && t < 64; ++t) linked[t] = false;
        for (auto& l : links)
        {
            if (l.to >= 64) continue;
            if (! linked[l.to]) { linked[l.to] = true; for (int i = 0; i < n; ++i) linkMul[l.to][i] = 1.0f; }
            const auto& src = parts[(size_t) l.from];
            const float active = src.mute ? 0.0f : src.song;
            const Module* om = src.outMod >= 0 && src.outMod < (int) mods.size() ? mods[(size_t) src.outMod].get() : nullptr;
            const Module* nm = src.noteMod >= 0 && src.noteMod < (int) mods.size() ? mods[(size_t) src.noteMod].get() : nullptr;
            const int gp = src.noteGate >= 0 && src.noteGate < kMaxOut ? src.noteGate : 0;
            const int holdLen = (int) (sr * 60.0 / std::max (40.0, ctx.bpm) * 0.5);   // une croche
            for (int i = 0; i < n; ++i)
            {
                float g = 1.0f;
                if (l.kind == 0 && nm != nullptr)
                {
                    // pompe : à chaque coup de la source, la piste plonge puis remonte (comme un sidechain réglé à l'oreille),
                    // sans dépendre de la queue du son (un kick qui gronde ne garde pas la nappe écrasée)
                    const bool on = nm->out[gp][i] > 0.5f;
                    if (on && ! l.wasOn) l.hold = pumpHold;
                    l.wasOn = on;
                    const float target = l.hold > 0 ? 1.0f : 0.0f;
                    if (l.hold > 0) --l.hold;
                    l.env = target > l.env ? l.env + (target - l.env) * linkAtk : l.env * linkRel;
                    g = 1.0f - l.amount * l.env * active;
                }
                else if (l.kind == 0)
                {
                    // pompe sans séquenceur : suiveur d'enveloppe sur le son de la source
                    const float x = om ? (std::fabs (om->out[0][i]) + std::fabs (om->out[1][i])) * active : 0.0f;
                    l.env = x > l.env ? l.env + (x - l.env) * linkAtk : l.env * linkRel;
                    // ramené au niveau de crête de la source : un kick discret pompe autant qu'un kick fort
                    l.peak = std::max (x, l.peak * linkPeakRel);
                    g = 1.0f - l.amount * clampf (l.env / std::max (0.02f, l.peak * 0.8f), 0.0f, 1.0f);
                }
                else
                {
                    const bool on = nm && nm->out[gp][i] > 0.5f;
                    // répond : se tait une croche après chaque note ; hachée : s'ouvre au moins 60 % d'une double croche
                    // à chaque note (un hat très court ne laisse pas passer qu'un clic)
                    if (on) l.hold = l.kind == 2 ? holdLen : std::max (l.hold, holdLen / 2 * 6 / 10);
                    else if (l.hold > 0) --l.hold;
                    const float target = (on || l.hold > 0) ? 1.0f : 0.0f;
                    l.env += (target - l.env) * linkGateCoef;
                    g = l.kind == 1 ? 1.0f - l.amount * (1.0f - l.env) * active : 1.0f - l.amount * l.env * active;
                }
                linkMul[l.to][i] *= g;
            }
        }
    }

    // Surprises (1.1.0) : à la fin de certaines phrases de 8 mesures, un roulement des batteries,
    // un trou d'une croche avant le premier temps, ou un écho jeté dans le delay
    struct Surprise { bool fill = false, gap = false, echo = false; float fillProg = 0.0f; };
    std::vector<bool> straightKickSequencers;
    long long surprisePhrase = LLONG_MIN;
    int surpriseKind = 0, echoPart = -1;
    FastRng surpriseRng;
    float gapGain = 1.0f, gapCoef = 0.01f;

    Surprise surpriseAt (double p, bool playing)
    {
        Surprise s;
        if (! playing || ! surprises) return s;
        const long long phrase = (long long) std::floor (p / 128.0);
        if (phrase != surprisePhrase)
        {
            surprisePhrase = phrase;
            surpriseKind = 0;
            echoPart = -1;
            if (surpriseRng.uni() < liberty * 0.9f)
            {
                const float x = surpriseRng.uni();
                surpriseKind = x < 0.45f ? 1 : (x < 0.7f ? 2 : 3);
                if (surpriseKind == 3)
                {
                    // une piste qui joue en ce moment et qui a de quoi rebondir dans le delay
                    std::vector<int> cand;
                    for (size_t pi = 0; pi < parts.size(); ++pi)
                    {
                        const int ro = parts[pi].role;
                        if ((ro == 1 || ro == 2 || ro == 5 || ro == 6 || ro == 7 || ro == 8 || ro == 12) && ! parts[pi].stableDrumSound && parts[pi].sendB >= 0 && partPeaks[pi] > 0.002f && ! parts[pi].mute)
                            cand.push_back ((int) pi);
                    }
                    if (cand.empty() || ! busMods[1]) surpriseKind = 1;
                    else echoPart = cand[(size_t) (surpriseRng.uni() * (float) cand.size()) % cand.size()];
                }
            }
        }
        const double end = (double) (phrase + 1) * 128.0;
        if (surpriseKind == 1 && p >= end - 4.0) { s.fill = true; s.fillProg = (float) ((p - (end - 4.0)) / 4.0); }
        s.gap = surpriseKind == 2 && p >= end - 2.0;
        s.echo = surpriseKind == 3 && p >= end - 4.0;
        return s;
    }
    std::array<float, 2> masterPk { { 0.0f, 0.0f } };
    Biquad kw[2][2];
    float ceilingLin = 1.0f, limGain = 1.0f, lufsMs = 0.0f, lufs = -70.0f, grDb = 0.0f;
    int kickTrig = -1;
    float duckEnv = 0.0f, glueEnv = 0.0f, runGain = 0.0f;
    float duckBuf[kBlock] {};
    std::vector<int> midiOfMod;               // module -> partie jouée par le MIDI d'Ableton
    std::array<MidiEv, 512> midiEvs {};
    int numMidi = 0;

    // Remplace les sorties du séquenceur d'une partie par les notes MIDI de son canal (après son calcul)
    void applyMidi (RPart& rp, Module& m, int off, int n)
    {
        const int ch = rp.track + 1;
        int e = 0;
        while (e < numMidi && midiEvs[(size_t) e].sample < off) ++e;
        for (int i = 0; i < n; ++i)
        {
            bool trig = false;
            for (; e < numMidi && midiEvs[(size_t) e].sample <= off + i; ++e)
            {
                const auto& ev = midiEvs[(size_t) e];
                if (ev.ch != ch) continue;
                int at = -1;
                for (int h = 0; h < rp.nHeld; ++h) if (rp.held[h] == ev.note) at = h;
                if (at >= 0) { for (int h = at; h + 1 < rp.nHeld; ++h) rp.held[h] = rp.held[h + 1]; --rp.nHeld; }
                if (ev.on)
                {
                    rp.mLegato = rp.nHeld > 0;
                    if (rp.nHeld < 16) rp.held[rp.nHeld++] = ev.note;
                    rp.mPitchV = (float) ev.note / 12.0f;
                    rp.mVelV = ev.vel;
                    rp.mGateOn = true;
                    trig = ! rp.mLegato || rp.trigIsVel;
                }
                else if (rp.nHeld > 0) rp.mPitchV = (float) rp.held[rp.nHeld - 1] / 12.0f;   // la note d'avant reprend, sans relance
                else { rp.mGateOn = false; rp.mLegato = false; }
            }
            const float g = rp.mGateOn ? 1.0f : 0.0f;
            if (rp.mPitch >= 0) m.out[rp.mPitch][i] = rp.mPitchV;
            if (rp.mSmooth >= 0) m.out[rp.mSmooth][i] = rp.mPitchV;
            if (rp.mGate >= 0) m.out[rp.mGate][i] = g;
            if (rp.mTrig >= 0) m.out[rp.mTrig][i] = trig ? (rp.trigIsVel ? std::max (0.05f, rp.mVelV) : 1.0f) : 0.0f;
            if (rp.mAcc >= 0) m.out[rp.mAcc][i] = rp.mGateOn && rp.mVelV > 0.85f ? 1.0f : 0.0f;
            if (rp.mVel >= 0) m.out[rp.mVel][i] = rp.mVelV;
            if (rp.mSlide >= 0) m.out[rp.mSlide][i] = rp.mGateOn && rp.mLegato ? 1.0f : 0.0f;
        }
    }

    void switchSlot (RPart& rp, int target, double bpm, float glideBars = 0.0f)
    {
        auto& s = rp.slots[(size_t) target];
        const bool doGlide = (rp.glide || glideBars > 0.0f) && rp.cur >= 0;
        for (size_t k = 0; k < rp.mods.size(); ++k)
        {
            int mi = rp.mods[k];
            if (mi < 0 || mi >= (int) mods.size()) continue;
            auto& m = *mods[(size_t) mi];
            if (k < s.data.size() && s.data[k].size() == m.data.size())
                std::copy (s.data[k].begin(), s.data[k].end(), m.data.begin());
            if (k >= s.p.size() || s.p[k].size() != m.p.size()) continue;
            if (doGlide && k < rp.from.size() && rp.from[k].size() == m.p.size())
            {
                std::copy (m.p.begin(), m.p.end(), rp.from[k].begin());
                // les réglages à choix changent tout de suite, les autres glissent
                for (size_t q = 0; q < m.p.size(); ++q)
                    if (m.desc && m.desc->params[q].steps > 0) m.p[q] = s.p[k][q];
            }
            else std::copy (s.p[k].begin(), s.p[k].end(), m.p.begin());
        }
        rp.glidePos = 0;
        rp.glideLen = doGlide ? (60.0 / std::max (40.0, bpm) * 4.0 * sr) * std::max (1.0, (double) glideBars) : 0.0; // une mesure, ou toute la transition
        rp.cur = target;
    }

    void advanceGlide (RPart& rp, int n)
    {
        if (rp.glideLen <= 0 || rp.cur < 0) return;
        rp.glidePos += n;
        float t = (float) std::min (1.0, rp.glidePos / rp.glideLen);
        auto& s = rp.slots[(size_t) rp.cur];
        for (size_t k = 0; k < rp.mods.size(); ++k)
        {
            int mi = rp.mods[k];
            if (mi < 0 || mi >= (int) mods.size() || k >= s.p.size() || k >= rp.from.size()) continue;
            auto& m = *mods[(size_t) mi];
            if (s.p[k].size() != m.p.size() || rp.from[k].size() != m.p.size()) continue;
            for (size_t q = 0; q < m.p.size(); ++q)
                if (! m.desc || m.desc->params[q].steps == 0) m.p[q] = lerpf (rp.from[k][q], s.p[k][q], t);
        }
        if (t >= 1.0f) rp.glideLen = 0;
    }

    void captureNotes (size_t pi, const Ctx& ctx, int n)
    {
        auto& rp = parts[pi];
        if (rp.noteMod < 0 || rp.noteMod >= (int) mods.size()) return;
        auto& m = *mods[(size_t) rp.noteMod];
        const int fixed = kRoleMidiNote[(size_t) rp.role];
        auto& ev = capture[pi];
        for (int i = 0; i < n; ++i)
        {
            double pos = ctx.pos16 + i * ctx.inc16;
            float g = m.out[rp.noteGate][i];
            if (rp.notePitch < 0 && rp.chordMod >= 0)
            {
                // accords : les 4 notes de l'harmonie tant que la porte est ouverte
                bool on = g > 0.5f, was = rp.lastGate > 0.5f;
                auto& h = *mods[(size_t) rp.chordMod];
                if (on && ! was)
                    for (int v = 0; v < 4; ++v)
                    {
                        int note = (int) std::lround (h.out[v][i] * 12.0f);
                        note = note < 0 ? 0 : (note > 127 ? 127 : note);
                        rp.chordHeld[v] = note;
                        ev.push_back ({ pos, note, true, 0.75f });
                    }
                else if (! on && was)
                    for (int v = 0; v < 4; ++v)
                        if (rp.chordHeld[v] >= 0) { ev.push_back ({ pos, rp.chordHeld[v], false, 0.0f }); rp.chordHeld[v] = -1; }
            }
            else if (rp.notePitch < 0)
            {
                if (g > 0.05f && rp.lastGate <= 0.05f)
                {
                    int note = fixed >= 0 ? fixed : 60;
                    ev.push_back ({ pos, note, true, clampf (g, 0.1f, 1.0f) });
                    ev.push_back ({ pos + 0.5, note, false, 0.0f });
                }
            }
            else
            {
                bool on = g > 0.5f, was = rp.lastGate > 0.5f;
                if (on && ! was)
                {
                    int note = (int) std::lround (m.out[rp.notePitch][i] * 12.0f);
                    note = note < 0 ? 0 : (note > 127 ? 127 : note);
                    rp.heldNote = note;
                    ev.push_back ({ pos, note, true, 0.8f });
                }
                else if (! on && was && rp.heldNote >= 0)
                {
                    ev.push_back ({ pos, rp.heldNote, false, 0.0f });
                    rp.heldNote = -1;
                }
                else if (on && was && rp.heldNote >= 0)
                {
                    // slide vers une autre note : on relance la note
                    int note = (int) std::lround (m.out[rp.notePitch][i] * 12.0f);
                    if (note != rp.heldNote && note >= 0 && note <= 127)
                    {
                        ev.push_back ({ pos, rp.heldNote, false, 0.0f });
                        ev.push_back ({ pos, note, true, 0.8f });
                        rp.heldNote = note;
                    }
                }
            }
            rp.lastGate = g;
        }
    }
};
} // namespace rr
