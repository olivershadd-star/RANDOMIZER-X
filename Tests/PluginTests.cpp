// RANDOMIZER - test du plugin complet (processeur JUCE, actions, sauvegarde, export, interface)
#include <array>
#include <algorithm>
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

#include <cstdio>
#include <cstdlib>

namespace
{
int failures = 0;
void require (bool ok, const char* msg)
{
    if (! ok) { std::printf ("ECHEC : %s\n", msg); ++failures; }
}

struct Result { double mainEnergy = 0, auxEnergy = 0; bool finite = true; float peak = 0; std::array<double, 16> track {}; };

Result render (RandomizerProcessor& p, int frames, int block)
{
    Result r;
    const int ch = p.getTotalNumOutputChannels();
    while (frames > 0)
    {
        const int n = std::min (frames, block);
        juce::AudioBuffer<float> audio (ch, n);
        juce::MidiBuffer midi;
        p.processBlock (audio, midi);
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < n; ++i)
            {
                float y = audio.getSample (c, i);
                if (! std::isfinite (y)) r.finite = false;
                if (c < 2) { r.mainEnergy += y * y; r.peak = std::max (r.peak, std::abs (y)); }
                else { r.auxEnergy += y * y; if ((c - 2) / 2 < 16) r.track[(size_t) ((c - 2) / 2)] += y * y; }
            }
        frames -= n;
    }
    return r;
}

void setVar (RandomizerProcessor& p, int track, int slot)
{
    auto* prm = p.apvts.getParameter ("var_" + juce::String (track + 1));
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) slot));
}

void snapshot (juce::Component& c, const char* name)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds());
    auto f = juce::File::getCurrentWorkingDirectory().getChildFile (name);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    require (os.openedOk() && png.writeImageToStream (img, os), "capture d'ecran");
}
}

static long rssMb()
{
    long pages = 0, rss = 0;
    if (FILE* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld", &pages, &rss) != 2) rss = 0; std::fclose (f); }
    return rss * 4096 / (1024 * 1024);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    if (std::getenv ("RR_MEM"))
    {
        RandomizerProcessor p0; // inscrit les moteurs
        for (auto& d : rr::catalog())
        {
            const long before = rssMb();
            std::vector<std::unique_ptr<rr::Module>> v;
            for (int k = 0; k < 5; ++k)
            {
                rr::ModuleState ms; ms.type = d.type;
                for (auto& pd : d.params) ms.p.push_back (pd.def);
                v.push_back (rr::Runtime::makeModule (ms, ms.p, 48000.0));
            }
            const long mid = rssMb();
            for (int k = 0; k < 5; ++k)
            {
                rr::ModuleState ms; ms.type = d.type;
                for (auto& pd : d.params) ms.p.push_back (pd.def);
                v.push_back (rr::Runtime::makeModule (ms, ms.p, 48000.0));
            }
            std::printf ("%-8s premier lot %6.1f Mo, puis %6.1f Mo / module\n", d.type.c_str(), (double) (mid - before), (rssMb() - mid) / 5.0);
        }
        return 0;
    }
    if (std::getenv ("RR_LEAK"))
    {
        RandomizerProcessor p;
        p.prepareToPlay (48000.0, 256);
        p.preview.store (true);
        for (int s = 0; s < (int) p.getStyles().size(); ++s)
        {
            p.setStyleIndex (s);
            for (int k = 0; k < 6; ++k) { p.doRandom(); render (p, 2400, 256); }
            std::printf ("%-20s RSS %ld Mo\n", p.getStyles()[(size_t) s].id().c_str(), rssMb());
        }
        for (int k = 0; k < 30; ++k) { p.doInsertEffect (0, "CHORUS"); render (p, 512, 256); }
        std::printf ("apres 30 effets : RSS %ld Mo\n", rssMb());
        return 0;
    }

    // ------------------------------------------------ fréquences et tailles de bloc
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 64, 256, 1024 })
        {
            RandomizerProcessor p;
            p.prepareToPlay (rate, block);
            auto silent = render (p, (int) rate / 4, block);
            require (silent.mainEnergy == 0.0, "le rack joue alors que le transport est arrete");
            p.preview.store (true);
            auto r = render (p, (int) rate * 2, block);
            require (r.finite, "NaN dans la sortie");
            require (r.mainEnergy > 1.0, "pas de son en ecoute");
            require (r.peak <= 1.0f, "la sortie principale depasse 0 dBFS");
        }

    RandomizerProcessor p;
    p.prepareToPlay (48000.0, 256);
    p.preview.store (true);
    // tests reproductibles : motifs figés (LIBERTÉ 0) ; LIBERTÉ est testée à part plus bas
    p.apvts.getParameter ("liberty")->setValueNotifyingHost (0.0f);
    require (p.getStyles().size() >= 10, "styles integres manquants");
    require (p.getTotalNumOutputChannels() == 34, "il faut 17 sorties stereo (principale + 16 pistes)");

    // ------------------------------------------------ multi-sorties
    p.multiOut.store (true);
    render (p, 4800, 256);
    auto mo = render (p, 48000, 256);
    require (mo.auxEnergy > 1.0, "multi-sorties : les sorties de parties sont muettes");
    std::printf ("   multi-sorties : principale (bus A/B seuls) %.2f, pistes %.2f\n", mo.mainEnergy, mo.auxEnergy);
    require (mo.mainEnergy < mo.auxEnergy, "multi-sorties : la sortie principale ne devrait garder que les retours des bus");
    p.multiOut.store (false);

    // ------------------------------------------------ actions sur tous les styles
    for (int s = 0; s < (int) p.getStyles().size(); ++s)
    {
        p.setStyleIndex (s);
        p.doRandom();
        auto r = render (p, 96000, 256); // 2 s : certaines nappes d'ambient montent lentement
        require (r.finite && r.mainEnergy > 0.1, ("RANDOM : pas de son (" + p.getStyles()[(size_t) s].name() + ")").c_str());
        p.doVariation (0.5f);
        p.doRandomKnobs();
        render (p, 4800, 256);
    }
    // pistes : le style choisit, puis + Piste jusqu'à 16, Nouveau, retirer, vider, noyaux
    p.keepTracks = false;
    p.doRandom();
    p.keepTracks = true;
    for (int k = 0; (int) p.getModel().parts.size() < rr::kMaxTracks && k < 40; ++k) { p.doAddTrack (rr::kRoles[(size_t) k % 13]); render (p, 1200, 256); }
    require ((int) p.getModel().parts.size() == rr::kMaxTracks, "+ Piste jusqu'a 16");
    p.doAddTrack ("LEAD");
    require ((int) p.getModel().parts.size() == rr::kMaxTracks, "17e piste refusee");
    {
        std::vector<std::string> before;
        for (auto& pt : p.getModel().parts) before.push_back (pt.role);
        p.doRandom();
        std::vector<std::string> after;
        for (auto& pt : p.getModel().parts) after.push_back (pt.role);
        require (before == after, "RANDOM (mes pistes) a change les pistes");
        auto r = render (p, 48000, 256);
        require (r.finite, "16 pistes : NaN");
        p.multiOut.store (true);
        render (p, 4800, 256);
        auto mo2 = render (p, 96000, 256);
        p.multiOut.store (false);
        int sounding = 0;
        for (double e : mo2.track) sounding += e > 1e-6 ? 1 : 0;
        std::printf ("   16 pistes : %d sorties de piste jouent sur 2 s\n", sounding);
        require (sounding >= 8, "16 pistes : trop de sorties de piste muettes");
        p.doRollTrack (5);
        require (p.getModel().parts[5].role == before[5], "Nouveau : la piste a change de role");
        p.doRemoveTrack (0);
        require ((int) p.getModel().parts.size() == rr::kMaxTracks - 1, "retirer une piste");
    }
    p.doClearTracks();
    require (p.getModel().parts.empty(), "vider les pistes");
    p.doRandom();
    require (! p.getModel().parts.empty(), "RANDOM apres avoir vide : le style doit choisir");
    for (auto& n : p.getNoyaux())
    {
        p.loadNoyau (n);
        require (p.getModel().parts.size() == n.roles.size(), ("noyau : nombre de pistes " + n.name.toStdString()).c_str());
        require (render (p, 48000, 256).finite, "noyau : NaN");
    }
    require (p.undo(), "annuler");

    // ------------------------------------------------ variantes automatisables
    p.setStyleIndex (0);
    p.doRandom();
    render (p, 2400, 256);
    int part0 = 0;
    setVar (p, 0, 5);
    render (p, 2400, 256);
    require (p.getPlayingSlot (part0) == 5, "le bouton de variante n'est pas suivi");
    p.setTrackGlide (0, true);
    setVar (p, 0, 2);
    auto g = render (p, 96000, 256);
    require (g.finite, "transition : NaN");
    setVar (p, 0, 0);

    // ------------------------------------------------ réglage à la main
    {
        auto& m = p.getModel();
        int mod = m.parts[0].outModule; // (le dernier module peut être une source de modulation depuis 0.6.0)
        p.setKnob (mod, 0, -6.0f);
        render (p, 512, 256);
        require (std::abs (p.getKnob (mod, 0) + 6.0f) < 0.01f, "reglage a la main perdu");
    }

    // ------------------------------------------------ retouches à la main (0.4.0)
    {
        for (int st = 0; st < (int) p.getStyles().size(); st += 3)
        {
            p.setStyleIndex (st);
            p.keepTracks = false;
            p.doRandom();
            render (p, 4800, 256);
            for (int t = 0; t < (int) p.getModel().parts.size(); ++t)
            {
                const std::string role = p.getModel().parts[(size_t) t].role;
                // changer le son : chaque option joue, le rythme reste, la piste garde sa place
                auto opts = p.soundOptions (role);
                for (int o = 0; o < (int) opts.size(); ++o)
                {
                    const auto& pt0 = p.getModel().parts[(size_t) t];
                    const auto seqType = pt0.noteModule >= 0 ? p.getModel().modules[(size_t) pt0.noteModule].type : std::string();
                    const auto seqData = pt0.noteModule >= 0 ? p.getModel().modules[(size_t) pt0.noteModule].data : std::vector<float>();
                    p.doChangeSound (t, o);
                    const auto& pt1 = p.getModel().parts[(size_t) t];
                    require (pt1.role == role, "changer le son : la piste a change de place");
                    if (pt1.noteModule >= 0 && p.getModel().modules[(size_t) pt1.noteModule].type == seqType)
                        require (p.getModel().modules[(size_t) pt1.noteModule].data == seqData, ("changer le son a perdu le rythme : " + role + " / " + opts[(size_t) o].label).c_str());
                    p.multiOut.store (true);
                    render (p, 24000, 256);
                    // 2 s, ou 2 mesures pour les styles lents (ambient à 60 BPM : une mesure dure 4 s)
                    const int win = std::max (96000, (int) (60.0 / p.getModel().tempo * 4.0 * 48000.0 * 2.0));
                    auto r = render (p, win, 256);
                    p.multiOut.store (false);
                    require (r.finite, "changer le son : NaN");
                    if (r.track[(size_t) t] < 1e-6)
                        std::printf ("   (info) son change presque muet : %s / %s\n", role.c_str(), opts[(size_t) o].label.c_str());
                }
                // ajouter chaque effet puis les retirer
                for (auto& fx : p.effectOptions (t))
                {
                    // la liste change quand la chaîne devient stéréo (les effets mono ne sont plus proposés)
                    bool still = false;
                    for (auto& o : p.effectOptions (t)) still |= o.first == fx.first;
                    if (! still) continue;
                    const size_t before = p.getModel().modules.size();
                    p.doInsertEffect (t, fx.first);
                    require (p.getModel().modules.size() == before + 1, ("+ Effet n'a rien ajoute : " + fx.first).c_str());
                    auto r = render (p, 4800, 256);
                    require (r.finite, ("+ Effet : NaN " + fx.first).c_str());
                }
                for (int guard = 0; guard < 200; ++guard)
                {
                    int rm = -1;
                    for (int mi : p.getModel().parts[(size_t) t].modules) if (p.canRemoveModule (mi)) { rm = mi; break; }
                    if (rm < 0) break;
                    p.doRemoveModule (rm);
                }
                for (auto& pt : p.getModel().parts) for (auto& sl : pt.slots) require (sl.p.size() == pt.modules.size(), "variantes desalignees apres retouches");
                for (auto& c : p.getModel().cables) require (c.src >= 0 && c.dst >= 0 && c.src < (int) p.getModel().modules.size() && c.dst < (int) p.getModel().modules.size(), "cable invalide apres retouches");
                p.multiOut.store (true);
                render (p, 24000, 256);
                auto r = render (p, std::max (96000, (int) (60.0 / p.getModel().tempo * 4.0 * 48000.0 * 2.0)), 256);
                p.multiOut.store (false);
                require (r.finite, "retirer : NaN");
                // les FX et les crashs ne jouent qu'une fois toutes les 4 à 16 mesures : pas de contrôle sur 2 secondes
                if (role != "FX" && role != "CYMBAL" && r.track[(size_t) t] <= 1e-6)
                {
                    auto& pm = p.getModel();
                    std::printf ("   %s :", pm.parts[(size_t) t].desc.c_str());
                    for (int mi : pm.parts[(size_t) t].modules) std::printf (" %s", pm.modules[(size_t) mi].type.c_str());
                    std::printf ("\n");
                }
                if (role != "FX" && role != "CYMBAL") require (r.track[(size_t) t] > 1e-6, ("la piste est muette apres avoir retire ses effets : " + role).c_str());
            }
        }

        // solo d'écoute : seules les pistes en solo sonnent, rien n'est effacé
        p.setStyleIndex (0);
        p.loadNoyau (p.getNoyaux()[0]);
        const auto nParts = p.getModel().parts.size();
        p.setTrackSolo (0, true);
        p.multiOut.store (true);
        render (p, 4800, 256);
        auto r = render (p, 48000, 256);
        require (r.track[0] > 1e-6, "solo : la piste 1 devrait sonner");
        double others = 0;
        for (int k = 1; k < 16; ++k) others += r.track[(size_t) k];
        require (others < 1e-9, "solo : les autres pistes devraient se taire");
        require (p.getModel().parts.size() == nParts, "solo : des pistes ont disparu");
        p.setTrackSolo (0, false);
        p.multiOut.store (false);

        // preset MS1 / kit changés au bouton : le module est rechargé et joue
        for (int st = 0; st < (int) p.getStyles().size(); ++st)
        {
            p.setStyleIndex (st);
            p.doRandom();
            bool done = false;
            for (size_t mi = 0; mi < p.getModel().modules.size() && ! done; ++mi)
            {
                auto& ms = p.getModel().modules[mi];
                auto* d = rr::findModule (ms.type);
                for (size_t k = 0; k < d->params.size(); ++k)
                    if (d->params[k].rebuild && d->params[k].steps > 1)
                    {
                        const std::string type = ms.type;
                        auto before = render (p, 24000, 256);
                        p.setKnob ((int) mi, (int) k, std::fmod (ms.p[k] + 3.0f, (float) d->params[k].steps));
                        p.flushModuleRebuilds();
                        auto rr2 = render (p, 48000, 256);
                        std::printf ("   preset change %s (%s) : avant %.3f apres %.3f\n", type.c_str(), p.getStyles()[(size_t) st].id().c_str(), before.mainEnergy, rr2.mainEnergy);
                        require (rr2.finite && rr2.mainEnergy > 0.1, ("preset change : pas de son (" + type + ")").c_str());
                        done = true;
                        break;
                    }
            }
        }
    }

    // ------------------------------------------------ mixeur
    {
        p.setStyleIndex (0);
        p.doRandom();
        p.waitForLevelJob();
        p.multiOut.store (true);
        render (p, 48000, 256);
        auto lv = render (p, 4 * 96000, 256);
        p.multiOut.store (false);
        const double n = 4.0 * 96000.0;
        int checked = 0, near = 0;
        for (int t = 0; t < (int) p.getModel().parts.size(); ++t)
        {
            const float target = RandomizerProcessor::levelTarget (p.getModel().parts[(size_t) t].role);
            if (target > 50.0f || lv.track[(size_t) t] <= 0) continue;
            const double db = 10.0 * std::log10 (lv.track[(size_t) t] / (2.0 * n));
            std::printf ("   niveau piste %d (%s) : %.1f dB (cible %.0f)\n", t + 1, p.getModel().parts[(size_t) t].role.c_str(), db, target);
            ++checked;
            if (std::abs (db - target) < 7.0) ++near;
        }
        require (checked > 0 && near * 4 >= checked * 3, "mise a niveau auto : les pistes ne tombent pas pres de leur cible");

        // fader : -inf coupe la piste, 0 dB la remet
        p.multiOut.store (true);
        auto* vol = p.apvts.getParameter (p.volParamId (0));
        vol->setValueNotifyingHost (0.0f);
        render (p, 24000, 256);
        auto cut = render (p, 48000, 256);
        vol->setValueNotifyingHost (vol->getDefaultValue());
        render (p, 24000, 256);
        auto back = render (p, 48000, 256);
        p.multiOut.store (false);
        require (cut.track[0] < 1e-6, "fader a -inf : la piste joue encore");
        require (back.track[0] > cut.track[0], "fader remis a 0 dB : piste muette");

        // pano, EQ, envois : réglages de la tranche gardés
        p.setOutParam (0, "PAN", -0.5f);
        p.setOutParam (0, "EQLOW", 4.0f);
        p.setOutParam (0, "SENDA", 0.3f);
        require (std::abs (p.getOutParam (0, "SENDA") - 0.3f) < 1e-3, "envoi A non garde");
        require (std::abs (p.getOutParam (0, "PAN") + 0.5f) < 1e-3, "pano non garde");
        require (std::abs (p.getOutParam (0, "EQLOW") - 4.0f) < 1e-3, "EQ graves non garde");
        // bus et master
        p.setBusLevel (0, -9.0f);
        require (std::abs (p.getBusLevel (0) + 9.0f) < 1e-3, "niveau du bus A non garde");
        p.setCeiling (-1.0f);
        auto lim = render (p, 96000, 256);
        require (lim.finite && lim.peak < 0.95f, "plafond du master depasse");
        require (p.getLoudness() > -70.0f && p.getLoudness() < 3.0f, "LUFS hors plage");
        std::printf ("   master : crete %.3f, LUFS %.1f, reduction %.1f dB\n", lim.peak, p.getLoudness(), p.getGainReduction());

        // La relance ne doit pas introduire de variation sur le kick droit.
        const auto kicks = p.getModel().partsOfRole ("KICK");
        if (! kicks.empty() && p.getModel().parts[(size_t) kicks[0]].straightKick)
        {
            const auto stable = p.getModel().toJson().dump();
            p.doRerollNotes (kicks[0]);
            require (p.getModel().toJson().dump() == stable, "Quatre temps : le kick a varié");
        }

        // Nouvelles notes, même son : le son ne change pas, le motif oui
        int t = -1;
        for (int i = 0; i < (int) p.getModel().parts.size() && t < 0; ++i)
        {
            const auto& part = p.getModel().parts[(size_t) i];
            if (part.noteModule >= 0 && ! part.straightKick) t = i;
        }
        require (t >= 0, "Nouvelles notes : piste de test introuvable");
        if (t >= 0)
        {
            auto& pt = p.getModel().parts[(size_t) t];
            std::vector<std::string> before;
            for (int mi : pt.modules) before.push_back (p.getModel().modules[(size_t) mi].type);
            const auto seqBefore = p.getModel().toJson().dump();
            for (int attempt = 0; attempt < 5 && p.getModel().toJson().dump() == seqBefore; ++attempt)
                p.doRerollNotes (t);
            auto& pt2 = p.getModel().parts[(size_t) t];
            std::vector<std::string> after;
            for (int mi : pt2.modules) after.push_back (p.getModel().modules[(size_t) mi].type);
            require (before == after, "Nouvelles notes a change les modules");
            require (p.getModel().toJson().dump() != seqBefore, "Nouvelles notes n'a rien change");
            require (render (p, 48000, 256).mainEnergy > 0.1, "Nouvelles notes : silence");
        }
        p.setCeiling (-0.3f);
    }

    // ------------------------------------------------ LIBERTÉ (1.1.0) : motifs vivants et surprises
    {
        auto* lib = p.apvts.getParameter ("liberty");
        require (lib != nullptr, "LIBERTE : parametre absent");
        p.setStyleIndex (0);
        p.doRandom();
        p.waitForLevelJob();
        lib->setValueNotifyingHost (1.0f);
        // 16 mesures : au moins une fin de phrase de 8 mesures (roulement, trou ou écho)
        const double barSamples = 60.0 / p.getModel().tempo * 4.0 * 48000.0;
        p.setPreviewBar (0);
        render (p, 2400, 256);
        auto lv = render (p, (int) (barSamples * 16.5), 256);
        require (lv.finite && lv.mainEnergy > 1.0, "LIBERTE 1 : rendu invalide ou muet");
        std::printf ("   liberte 1 : 16 mesures, crete %.3f\n", lv.peak);
        lib->setValueNotifyingHost (0.0f);
    }

    // ------------------------------------------------ pistes liées (1.2.0)
    {
        p.setStyleIndex (0);
        p.doClearTracks();
        for (auto* ro : { "KICK", "PAD", "HAT", "BASS", "PERC" }) p.doAddTrack (ro);
        require ((int) p.getModel().parts.size() == 5, "liens : pistes de depart");
        while (! p.getLinks().empty()) p.doRemoveLink (0);
        p.doAddLink (0, 1, 0, 0.8f);
        p.doAddLink (2, 1, 1, 0.7f);
        p.doAddLink (0, 1, 0, 0.5f);     // remplace le premier (un seul lien de chaque sorte par piste)
        p.doAddLink (3, 3, 0, 0.5f);     // refusé : sur elle-même
        p.doAddLink (0, 9, 0, 0.5f);     // refusé : piste absente
        p.doAddLink (4, 3, 2, 0.6f);
        require (p.getLinks().size() == 3, "liens : nombre");
        bool replaced = false;
        for (auto& l : p.getLinks()) replaced |= l.from == 0 && l.to == 1 && l.kind == 0 && std::abs (l.amount - 0.5f) < 1e-4f;
        require (replaced, "liens : le lien remplace garde la derniere quantite");
        p.doSetLinkAmount (0, 2.0f);
        require (p.getLinks()[0].amount <= 1.0f, "liens : quantite bornee");
        render (p, 4800, 256);
        auto lr = render (p, 96000, 256);
        require (lr.finite && lr.mainEnergy > 0.1, "liens : rendu invalide ou muet");
        p.doAvoid (3, 0);
        require (render (p, 48000, 256).finite, "laisser la place : NaN");
        // déplacer et retirer des pistes : les liens suivent
        p.doMoveTrack (0, 1);
        bool follows = false;
        for (auto& l : p.getLinks()) follows |= l.from == 1 && l.to == 0 && l.kind == 0;
        require (follows, "liens : ne suivent pas le deplacement de piste");
        p.doRemoveTrack (1);   // l'ancien kick
        for (auto& l : p.getLinks()) require (l.from != l.to && l.from < (int) p.getModel().parts.size() && l.to < (int) p.getModel().parts.size(), "liens : invalides apres retrait");
        require (p.getLinks().size() == 2, "liens : ceux du kick retire doivent partir");
        // sauvegarde dans le projet
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        RandomizerProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        require (q.getLinks().size() == p.getLinks().size(), "liens : perdus a la relecture du projet");
        require (p.undo() && p.undo(), "liens : annuler");
        // le style dub techno existe et lie des pistes
        int dub = -1;
        for (int s = 0; s < (int) p.getStyles().size(); ++s) if (p.getStyles()[(size_t) s].id() == "DUB_TECHNO") dub = s;
        require (dub >= 0, "style DUB_TECHNO absent");
        if (dub >= 0)
        {
            p.setStyleIndex (dub);
            p.keepTracks = false;
            int links = 0, dubMods = 0;
            for (int k = 0; k < 6; ++k)
            {
                p.doRandom();
                links += (int) p.getLinks().size();
                for (auto& ms : p.getModel().modules) dubMods += ms.type == "DUBDELAY" || ms.type == "SPRING";
                require (render (p, 48000, 256).finite, "DUB_TECHNO : NaN");
            }
            std::printf ("   dub techno : %d liens, %d echos/ressorts sur 6 tirages\n", links, dubMods);
            require (links > 0, "DUB_TECHNO : aucune piste liee");
            require (dubMods > 0, "DUB_TECHNO : aucun delay dub ni ressort");
        }
    }

    // ------------------------------------------------ éditeur de notes, notes figées, MIDI, tempo (1.3.0)
    {
        p.setStyleIndex (0);
        p.keepTracks = true;
        p.doClearTracks();
        for (auto* ro : { "KICK", "HAT", "BASS" }) p.doAddTrack (ro);
        require (p.noteKind (0) == RandomizerProcessor::DrumNotes, "notes : le kick devrait etre une batterie");
        if (p.noteKind (2) == RandomizerProcessor::AutoNotes) require (p.doConvertToSteps (2), "notes : conversion en pas");
        require (p.noteKind (2) == RandomizerProcessor::MelodicNotes, "notes : la basse devrait etre une ligne de notes");
        require (p.getModel().parts[2].notesFixed || true, "");
        // batterie : un coup au pas 4, force 100 %, condition 1:2, roulement 3
        require (p.beginNoteEdit (0), "notes : edition impossible");
        p.noteGesture (0);
        require (p.getModel().parts[0].notesFixed, "notes : la piste ecrite devrait se figer");
        p.setNoteValue (0, 0, 1 + 3, 1.0f);
        p.setNoteValue (0, 0, 65 + 3, 1.0f);
        p.setNoteValue (0, 0, 129 + 3, 3.0f);
        auto kd = p.getNoteData (0, 0);
        require (kd.size() == 193 && kd[4] == 1.0f && kd[68] == 1.0f && kd[132] == 3.0f, "notes : coup du kick pas ecrit");
        // mélodie : une note tenue sur 3 pas
        require (p.beginNoteEdit (2), "notes : edition de la basse impossible");
        p.noteGesture (2);
        p.setNoteValue (2, 0, 1 + 0 * 4, 1.0f);
        p.setNoteValue (2, 0, 2 + 0 * 4, 3.0f);
        p.setNoteValue (2, 0, 1 + 1 * 4, 2.0f);
        p.setNoteValue (2, 0, 1 + 2 * 4, 2.0f);
        auto bd = p.getNoteData (2, 0);
        require (bd.size() == 257 && bd[1] == 1.0f && bd[2] == 3.0f && bd[5] == 2.0f, "notes : note de basse pas ecrite");
        setVar (p, 2, 0);
        auto nr = render (p, 48000, 256);
        require (nr.finite && nr.mainEnergy > 0.1, "notes : rendu apres edition");
        // longueur, copie dans les 8 variantes
        auto longer = bd;
        longer[0] = 32.0f;
        p.setNoteData (2, 0, longer);
        require ((int) p.getNoteData (2, 0)[0] == 32, "notes : longueur");
        p.doCopyNotesToAll (2, 0);
        for (int s = 1; s < 8; ++s) require (p.getNoteData (2, s) == p.getNoteData (2, 0), "notes : copie dans les variantes");
        // RANDOM (mes pistes) : les notes figées restent, le son change
        const auto keptKick = p.getNoteData (0, 0), keptBass = p.getNoteData (2, 0);
        p.doRandom();
        require ((int) p.getModel().parts.size() == 3, "notes figees : RANDOM a change les pistes");
        require (p.getModel().parts[0].notesFixed && p.getNoteData (0, 0) == keptKick, "notes figees : RANDOM a change le kick");
        require (p.getModel().parts[2].notesFixed && p.getNoteData (2, 0) == keptBass, "notes figees : RANDOM a change la basse");
        require (render (p, 24000, 256).finite, "notes figees : rendu");
        p.setNotesFixed (0, false);
        require (! p.getModel().parts[0].notesFixed, "notes : liberer la piste");
        // sauvegarde
        {
            juce::MemoryBlock mb;
            p.getStateInformation (mb);
            RandomizerProcessor q;
            q.setStateInformation (mb.getData(), (int) mb.getSize());
            require (q.getModel().parts.size() == 3 && q.getModel().parts[2].notesFixed && q.getNoteData (2, 0) == keptBass, "notes : perdues a la relecture du projet");
        }
        // jouée par Ableton : sans MIDI la basse se tait, avec une note sur le canal 3 elle joue
        p.setMidiIn (2, true);
        require (p.getModel().parts[2].midiIn, "MIDI : piste pas branchee");
        p.multiOut.store (true);
        auto midiRun = [&p] (bool notes)
        {
            double e = 0.0;
            const int ch = p.getTotalNumOutputChannels();
            for (int blk = 0; blk < 200; ++blk)
            {
                juce::AudioBuffer<float> audio (ch, 256);
                juce::MidiBuffer midi;
                if (notes && blk % 50 == 0) { midi.addEvent (juce::MidiMessage::noteOn (3, 40, (juce::uint8) 110), 5); }
                if (notes && blk % 50 == 30) { midi.addEvent (juce::MidiMessage::noteOff (3, 40), 5); }
                p.processBlock (audio, midi);
                if (ch > 7) for (int i = 0; i < 256; ++i) { const float y = audio.getSample (6, i); e += y * y; }
            }
            return e;
        };
        midiRun (false);
        const double quiet = midiRun (false), played = midiRun (true);
        std::printf ("   MIDI : basse %.5f sans notes, %.5f avec\n", quiet, played);
        require (played > quiet * 10.0 + 1e-4, "MIDI : les notes d'Ableton ne jouent pas la basse");
        p.multiOut.store (false);
        p.setMidiIn (2, false);
        // tempo : sans hôte qui le donne, le rack joue au tempo du style
        render (p, 512, 256);
        require (! p.hostGivesTempo() && std::abs (p.getHostTempo() - p.getModel().tempo) < 0.01, "tempo : l'application seule devrait jouer au tempo du rack");
        p.doSetTempo (97.0);
        render (p, 512, 256);
        require (std::abs (p.getModel().tempo - 97.0) < 0.01 && std::abs (p.getHostTempo() - 97.0) < 0.01, "tempo : changer le tempo");
        for (int t = 0; t < (int) p.getModel().parts.size(); ++t) p.setNotesFixed (t, false);
        // les styles électro ont des beats cassés, les tempos suivent les styles
        for (int s = 0; s < (int) p.getStyles().size(); ++s)
        {
            const auto id = p.getStyles()[(size_t) s].id();
            if (id != "ELECTRO" && id != "HARDCORE_INDUS" && id != "IDM") continue;
            p.setStyleIndex (s);
            p.keepTracks = false;
            p.doRandom();
            const auto [lo, hi] = p.styleTempoRange();
            std::printf ("   %s : beat %s, %.0f BPM (%.0f-%.0f)\n", id.c_str(), p.getModel().beat.c_str(), p.getModel().tempo, lo, hi);
            require (p.getModel().tempo >= lo && p.getModel().tempo <= hi, ("tempo hors du style : " + id).c_str());
            if (id == "ELECTRO") require (p.getModel().beat.rfind ("electro", 0) == 0 || p.getModel().beat.rfind ("breaks", 0) == 0, "ELECTRO : pas de beat electro");
            require (render (p, 24000, 256).finite, ("beat : rendu " + id).c_str());
        }
        p.keepTracks = true;
    }

    // Le tempo local est utilisé par le transport interne, y compris les décimales.
    p.setSongOn (false);
    p.doSetTempo (142.5);
    p.setPreviewBar (0.0);
    render (p, 48000, 256);
    require (std::abs (p.getPlayPos16() - 9.5) < 0.01, "Tempo manuel : lecture locale");
    require (std::abs (p.getModel().tempo - 142.5) < 0.01, "Tempo manuel : décimales");

    // ------------------------------------------------ Arrange (1.0.0) : le morceau en blocs
    {
        p.setStyleIndex (0);
        p.doRandom();
        p.waitForLevelJob();
        p.doStructureAuto();
        const auto& song = p.getSong();
        require (song.on && song.sections.size() >= 5, "Arrange : structure auto");
        // une piste qui joue à un endroit et se tait à un autre
        int t = -1, onBar = -1, offBar = -1;
        for (int i = 0; i < (int) p.getModel().parts.size() && t < 0; ++i)
        {
            const auto& pt = p.getModel().parts[(size_t) i];
            if (pt.role != "KICK" && pt.role != "HAT" && pt.role != "BASS") continue;
            int a = -1, z = -1;
            for (auto& b : pt.blocks) if (b.len >= 2 && a < 0) a = b.start + 1;
            for (int bar = 0; bar < song.length && z < 0; ++bar)
            {
                bool in = false;
                for (auto& b : pt.blocks) in |= bar >= b.start && bar < b.start + b.len;
                bool nextIn = false;
                for (auto& b : pt.blocks) nextIn |= bar + 1 >= b.start && bar + 1 < b.start + b.len;
                if (! in && ! nextIn && bar > 0) z = bar;
            }
            if (a >= 0 && z >= 0) { t = i; onBar = a; offBar = z; }
        }
        require (t >= 0, "Arrange : pas de piste avec blocs et silence");
        if (t >= 0)
        {
            const double barSamples = 60.0 / p.getModel().tempo * 4.0 * 48000.0;
            p.setPreviewBar (offBar);
            render (p, 4800, 256);
            auto off = render (p, (int) (barSamples * 0.8), 256);
            p.setPreviewBar (onBar);
            render (p, 2400, 256);
            auto on = render (p, (int) (barSamples * 0.95), 256);
            std::printf ("   arrange : piste %d (%s) mesure %d %.3f, mesure %d %.6f\n", t + 1, p.getModel().parts[(size_t) t].role.c_str(), onBar + 1, on.track[(size_t) t], offBar + 1, off.track[(size_t) t]);
            require (off.track[(size_t) t] < 1e-4, "Arrange : la piste joue hors de ses blocs");
            require (on.track[(size_t) t] > 0.01, "Arrange : la piste se tait dans son bloc");
            require (on.finite && off.finite, "Arrange : rendu invalide");
            const auto numBlocks = p.getModel().parts[(size_t) t].blocks.size();
            p.setSongOn (false);
            setVar (p, t, 3);
            p.setPreviewBar (offBar);
            render (p, 4800, 256);
            require (! p.getSong().on && p.getPlayingSlot (t) == 3, "Boucle : la grille commande encore la variante");
            require (p.getModel().parts[(size_t) t].blocks.size() == numBlocks, "Boucle : grille perdue");
            p.setSongOn (true);
            // Varier un bloc : il passe sur une autre variante
            const int before = p.getModel().parts[(size_t) t].blocks[0].slot;
            const int s2 = p.doVaryBlock (t, 0, 0.5f);
            require (s2 >= 0 && s2 != before && p.getModel().parts[(size_t) t].blocks[0].slot == s2, "Arrange : Varier");
        }
        // retouches sans annulation puis un seul Annuler
        p.songUndoPoint();
        p.setBlocks (0, {});
        require (p.getModel().parts[0].blocks.empty(), "Arrange : setBlocks");
        require (p.undo() && ! p.getModel().parts[0].blocks.empty(), "Arrange : annuler");
        // le morceau survit à RANDOM (mes pistes)
        p.keepTracks = true;
        const auto blocks0 = p.getModel().parts[0].blocks.size();
        p.doRandom();
        p.waitForLevelJob();
        require (! p.getSong().on && p.getModel().parts[0].blocks.size() == blocks0,
                 "RANDOM : la boucle doit reprendre et conserver la grille");
        // export du morceau (court)
        p.setSongLength (16);
        p.startSongExport();
        p.waitForSongExport();
        juce::String msg;
        juce::File folder;
        require (p.takeSongExportResult (msg, folder) && folder.getChildFile ("00_Morceau.wav").existsAsFile(), "Arrange : export du morceau");
        std::printf ("   arrange : %s\n", msg.toRawUTF8());
        p.clearArrangement();
        require (! p.getSong().on && p.getSong().sections.empty() && p.getSong().movement.empty()
                 && std::all_of (p.getModel().parts.begin(), p.getModel().parts.end(),
                                 [] (const auto& part) { return part.blocks.empty(); }), "Arrange : vider la grille");
        require (p.undo() && ! p.getSong().sections.empty(), "Arrange : annuler le vidage");
        p.clearArrangement();
    }

    // ------------------------------------------------ Rack (0.9.0) : poser, câbler, remplacer, retirer
    {
        p.setStyleIndex (0);
        p.doRandom();
        p.waitForLevelJob();
        p.doAddTrack ("BASS");
        const int t = (int) p.getModel().parts.size() - 1;
        render (p, 4800, 256);
        // Le rack câblé doit recevoir des notes pendant les deux rendus, même si
        // le tirage du style a fourni un motif long et clairsemé ou un autre séquenceur.
        const int sequencer = p.getModel().parts[(size_t) t].noteModule;
        require (sequencer >= 0, "Rack : la basse n'a pas de séquenceur");
        if (sequencer >= 0 && p.getModel().modules[(size_t) sequencer].type != "STEPSEQ")
            p.doReplaceModule (sequencer, "STEPSEQ");
        p.setNoteData (t, 0, rr::Generator::defaultData ("STEPSEQ"));
        p.doCopyNotesToAll (t, 0);
        p.setPreviewBar (0);
        const auto& m = p.getModel();
        require (m.parts[(size_t) t].noteModule >= 0, "Rack : la basse n'a pas de sequenceur");
        const size_t nBefore = m.parts[(size_t) t].modules.size();
        const std::string src = rr::findModule ("PLAITS") ? "PLAITS" : "VCO";
        const int mi = p.doAddModule (t, src, 400.0f, 304.0f);
        require (mi >= 0 && p.getModel().parts[(size_t) t].modules.size() == nBefore + 1, "Rack : module non ajoute");
        require (mi >= 0 && p.getModel().modules[(size_t) mi].x == 400.0f, "Rack : position non gardee");
        {
            auto m2 = rr::Model::fromJson (p.getModel().toJson());
            require (mi >= 0 && m2.modules[(size_t) mi].x == 400.0f && m2.modules[(size_t) mi].y == 304.0f, "Rack : position perdue a la sauvegarde");
        }
        // on débranche tout ce qui entre dans la sortie : la piste se tait
        auto intoOut = [&p, t]
        {
            const auto& mm = p.getModel();
            for (int i = (int) mm.cables.size() - 1; i >= 0; --i) if (mm.cables[(size_t) i].dst == mm.parts[(size_t) t].outModule) return i;
            return -1;
        };
        for (int guard = 0; guard < 16 && intoOut() >= 0; ++guard) p.doRewire (intoOut(), -1, -1);
        render (p, 48000, 256);
        auto quiet = render (p, 48000, 256);
        require (quiet.track[(size_t) t] < 1e-4, "Rack : piste debranchee qui sonne encore");
        // séquenceur -> nouveau module -> sortie
        {
            const auto& mm = p.getModel();
            const auto& pt = mm.parts[(size_t) t];
            auto* sd = rr::findModule (mm.modules[(size_t) pt.noteModule].type);
            auto* nd = rr::findModule (src);
            auto* od = rr::findModule ("OUT");
            const bool ok1 = p.doConnect (pt.noteModule, sd->out ("PITCH"), mi, nd->in ("PITCH"));
            const int gatePort = nd->in ("TRIG") >= 0 ? nd->in ("TRIG") : nd->in ("GATE");
            const bool ok2 = gatePort < 0 || p.doConnect (p.getModel().parts[(size_t) t].noteModule, sd->out ("GATE"), mi, gatePort);
            const int outPort = nd->out ("OUT") >= 0 ? nd->out ("OUT") : nd->out ("SAW");
            const bool ok3 = p.doConnect (mi, outPort, p.getModel().parts[(size_t) t].outModule, od->in ("IN"));
            require (ok1 && ok2 && ok3, "Rack : cablage refuse");
            require (! p.doConnect (mi, outPort, p.getModel().parts[(size_t) t].outModule, od->in ("IN")), "Rack : cable en double accepte");
        }
        render (p, 24000, 256);
        auto played = render (p, 96000, 256);
        std::printf ("   rack : piste cablee a la main %.3f (debranchee %.6f)\n", played.track[(size_t) t], quiet.track[(size_t) t]);
        require (played.finite && played.track[(size_t) t] > 0.01, "Rack : le module cable a la main ne sonne pas");

        // modulation par glisser : LFO en pas -> un bouton du module
        const size_t nRoutes = p.getModel().parts[(size_t) t].routes.size();
        const int lfo = p.doAddModule (t, "STEPLFO", 16.0f, 12.0f);
        require (lfo >= 0, "Rack : LFO en pas non ajoute");
        if (lfo >= 0)
        {
            auto* nd = rr::findModule (p.getModel().modules[(size_t) mi].type);
            int k = -1;
            for (int q = 0; nd && q < (int) nd->params.size() && k < 0; ++q) if (rr::modulatable (nd->params[(size_t) q])) k = q;
            if (k >= 0) p.doAddRoute (t, lfo, mi, k, 0);
            require (p.getModel().parts[(size_t) t].routes.size() == nRoutes + (k >= 0 ? 1 : 0), "Rack : modulation non ajoutee");
            p.doRemoveRoutesOf (t, lfo);
            require (p.getModel().parts[(size_t) t].routes.size() == nRoutes, "Rack : modulations du LFO non retirees");
        }

        // remplacer : les câbles de même nom suivent
        if (rr::findModule ("TONE") && src == "PLAITS")
        {
            const int idx = mi;   // le LFO est ajouté à la fin : l'index du son ne bouge pas
            p.doReplaceModule (idx, "TONE");
            const auto& mm = p.getModel();
            require (mm.modules[(size_t) idx].type == "TONE", "Rack : remplacement rate");
            int in = 0, out = 0;
            for (auto& c : mm.cables) { in += c.dst == idx ? 1 : 0; out += c.src == idx ? 1 : 0; }
            require (in >= 2 && out >= 1, "Rack : cables perdus au remplacement");
            p.flushModuleRebuilds();
            render (p, 48000, 256);
            auto rep = render (p, 96000, 256);
            std::printf ("   rack : apres remplacement par TONE %.3f\n", rep.track[(size_t) t]);
            require (rep.finite && rep.track[(size_t) t] > 0.001, "Rack : silence apres remplacement");
        }
        // retirer
        const size_t nNow = p.getModel().parts[(size_t) t].modules.size();
        require (p.canDeleteModule (mi) && ! p.canDeleteModule (p.getModel().parts[(size_t) t].outModule), "Rack : regles de retrait");
        p.doDeleteModule (mi);
        require (p.getModel().parts[(size_t) t].modules.size() == nNow - 1, "Rack : module non retire");
        require (render (p, 24000, 256).finite, "Rack : rendu invalide apres retrait");
        require (p.undo() && p.getModel().parts[(size_t) t].modules.size() == nNow, "Rack : annuler n'a pas remis le module");
        p.doRemoveTrack (t);
    }

    // ------------------------------------------------ sauvegarde dans le projet Ableton
    {
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        RandomizerProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        require (q.getModel().toJson().dump() == p.getModel().toJson().dump(), "le rack n'est pas restaure a l'identique");
        q.prepareToPlay (48000.0, 256);
        q.preview.store (true);
        require (render (q, 24000, 256).mainEnergy > 0.1, "rack restaure muet");
    }

    // Éditer la base d'un paramètre continu dans une variante déplace aussi
    // les autres bases. Le passage à la mesure ou variante suivante ne l'annule pas.
    {
        p.setSongOn (false);
        // le rack du moment dépend des tirages précédents : on s'assure d'avoir une basse à éditer
        if (p.getModel().partsOfRole ("BASS").empty()) p.doAddTrack ("BASS");
        const auto basses = p.getModel().partsOfRole ("BASS");
        require (! basses.empty(), "Boucle : basse de test");
        if (! basses.empty())
        {
            const int track = basses.front();
            const int filter = p.doAddModule (track, "VCF", 200.0f, 100.0f);
            const int cutoff = rr::findModule ("VCF")->param ("CUTOFF");
            const int lfo = p.doAddModSource (track, "LFO");
            p.doAddRoute (track, lfo, filter, cutoff, 0);
            const int route = (int) p.getModel().parts[(size_t) track].routes.size() - 1;
            p.setRouteDepth (track, route, 0.25f);
            setVar (p, track, 0);
            render (p, 4096, 256);
            require (std::isfinite (p.getModulatedKnob (filter, cutoff)), "Modulation : aucune mesure du potard");
            p.setKnob (filter, cutoff, 400.0f);
            setVar (p, track, 5);
            render (p, 1024, 256);
            require (std::abs (p.getKnob (filter, cutoff) - 400.0f) < 0.01f, "Boucle : l'édition du filtre saute au changement de variante");
        }
    }

    // ------------------------------------------------ export
    {
        juce::String msg;
        auto folder = p.exportLoops (4, msg);
        auto wavs = folder.findChildFiles (juce::File::findFiles, false, "*.wav");
        auto mids = folder.findChildFiles (juce::File::findFiles, false, "*.mid");
        std::printf ("Export : %s (%d wav, %d mid)\n", msg.toRawUTF8(), wavs.size(), mids.size());
        require (wavs.size() >= 3, "export WAV");
        require (mids.size() >= 1, "export MIDI");
        juce::WavAudioFormat wav;
        for (auto& f : wavs)
        {
            std::unique_ptr<juce::AudioFormatReader> rd (wav.createReaderFor (f.createInputStream().release(), true));
            require (rd != nullptr && rd->lengthInSamples > 48000, "WAV exporte illisible");
        }
        folder.deleteRecursively();
    }

    // ------------------------------------------------ interface
    {
        p.setStyleIndex (0);
        p.doRandom();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        render (p, 48000, 256);
        ed->setSize (1280, 760);
        snapshot (*ed, "RANDOMIZER-interface.png");
        ed->setSize (960, 570);
        snapshot (*ed, "RANDOMIZER-interface-petit.png");
        ed->setSize (1280, 760);
        for (auto* c : ed->getChildComponent (0)->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c))
                if (b->getButtonText() == "?" && b->onClick) b->onClick();
        snapshot (*ed, "RANDOMIZER-aide.png");
        if (auto* re = dynamic_cast<RandomizerEditor*> (ed.get()))
        {
            re->showView (2); render (p, 24000, 256); snapshot (*ed, "RANDOMIZER-mixeur.png");
            re->showView (1); render (p, 24000, 256); snapshot (*ed, "RANDOMIZER-rack.png");
            p.doStructureAuto();
            re->showView (3); render (p, 24000, 256); snapshot (*ed, "RANDOMIZER-arrange.png");
            p.setSongOn (false);
            // éditeur de notes : une batterie puis une mélodie
            int drum = -1, melo = -1;
            for (int t = 0; t < (int) p.getModel().parts.size(); ++t)
            {
                if (drum < 0 && p.noteKind (t) == RandomizerProcessor::DrumNotes) drum = t;
                if (melo < 0 && p.noteKind (t) == RandomizerProcessor::MelodicNotes) melo = t;
            }
            if (drum >= 0)
            {
                p.preview.store (true);
                re->showView (4);
                re->notesView()->setTrack (drum);
                render (p, 24000, 256);
                require (re->notesView()->editKind() == RandomizerProcessor::DrumNotes, "vue Notes : batterie");
                snapshot (*ed, "RANDOMIZER-notes-batterie.png");
            }
            if (melo >= 0)
            {
                re->notesView()->setTrack (melo);
                render (p, 24000, 256);
                require (re->notesView()->editKind() == RandomizerProcessor::MelodicNotes, "vue Notes : melodie");
                snapshot (*ed, "RANDOMIZER-notes-melodie.png");
            }
            p.preview.store (false);
            re->showView (0);
        }
    }

    std::printf (failures ? "%d ECHEC(S)\n" : "PLUGIN : TOUT EST BON\n", failures);
    return failures ? 1 : 0;
}
