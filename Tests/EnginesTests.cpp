// RANDOMIZER - test des moteurs importés (MS1, RMC7, MODULAR, Surge) : son, niveau, CPU
#include "../Source/Core/Engine.h"
#include "../Source/Core/Generator.h"
#include "../Source/Engines/Engines.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <chrono>
#include <cstdio>

using namespace rr;

static int failures = 0;

// Un rack minimal : séquenceur → module testé → sortie
static Model rackFor (const std::string& type, const std::vector<std::pair<std::string, float>>& params, bool melodic, bool effect)
{
    Model m;
    m.root = 9;
    m.tempo = 130;
    Part pt;
    pt.role = melodic ? "BASS" : "PERC";
    m.parts.push_back (pt);
    int seq;
    if (melodic)
    {
        seq = m.addModule ("STEPSEQ", 0, "seq");
        std::vector<float> d (1 + 64 * 4, 0.0f);
        d[0] = 16;
        for (int i = 0; i < 16; i += 2) { d[(size_t) (1 + i * 4)] = 1; d[(size_t) (2 + i * 4)] = (float) ((i * 5) % 12); }
        m.modules[(size_t) seq].data = d;
        m.setParam (seq, "OCT", -1);
    }
    else
    {
        seq = m.addModule ("TRIGSEQ", 0, "seq");
        std::vector<float> d (65, 0.0f);
        d[0] = 16;
        for (int i = 0; i < 16; i += 2) d[(size_t) i + 1] = 1.0f;
        m.modules[(size_t) seq].data = d;
    }
    int src;
    if (effect)
    {
        src = m.addModule ("VCO", 0, "vco");
        m.setParam (src, "WAVE", 2);
        m.connect (seq, "PITCH", src, "PITCH");
    }
    int mod = m.addModule (type, 0, type);
    for (auto& kv : params) m.setParam (mod, kv.first, kv.second);
    if (effect) { m.connect (src, "MIX", mod, "L"); m.connect (src, "MIX", mod, "R"); }
    else if (melodic) { m.connect (seq, "PITCH", mod, "PITCH"); m.connect (seq, "GATE", mod, "GATE"); }
    else
    {
        auto* d = findModule (type);
        m.connect (seq, d->in ("TRIG") >= 0 ? "TRIG" : "GATE", mod, d->in ("TRIG") >= 0 ? "TRIG" : "GATE");
    }
    int out = m.addModule ("OUT", 0, "out");
    m.connect (mod, "L", out, "L");
    m.connect (mod, "R", out, "R");
    m.parts[0].outModule = out;
    m.parts[0].noteModule = seq;
    m.captureSlot (0, 0);
    for (int s = 1; s < kNumSlots; ++s) m.captureSlot (0, s);
    return m;
}

static void run (const char* label, const Model& m, float minDb = -70.0f)
{
    const double sr = 48000.0;
    auto t0 = std::chrono::steady_clock::now();
    Runtime rt (m, sr);
    double buildMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (256));
    std::vector<float*> ptrs;
    for (auto& b : buf) ptrs.push_back (b.data());
    int slots[kMaxTracks] {};
    double sq = 0, peak = 0, pos = 0;
    bool finite = true;
    const int total = (int) (sr * 4);
    auto t1 = std::chrono::steady_clock::now();
    for (int done = 0; done < total; done += 256)
    {
        rt.process (pos, 130.0, true, 256, ptrs.data(), false, slots);
        pos += 256 * 130.0 / 60.0 * 4.0 / sr;
        for (int i = 0; i < 256; ++i)
        {
            float l = buf[0][(size_t) i], r = buf[1][(size_t) i];
            if (! std::isfinite (l) || ! std::isfinite (r)) finite = false;
            sq += l * l + r * r;
            peak = std::max (peak, (double) std::max (std::abs (l), std::abs (r)));
        }
    }
    double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count();
    double rmsDb = 10.0 * std::log10 (sq / (2.0 * total) + 1e-12);
    std::printf ("%-28s RMS %6.1f dB  crete %5.2f  CPU %5.1f %%  construction %6.1f ms\n", label, rmsDb, peak, secs / 4.0 * 100.0, buildMs);
    if (! finite) { std::printf ("  ECHEC : NaN\n"); ++failures; }
    if (rmsDb < minDb) { std::printf ("  ECHEC : trop faible / muet\n"); ++failures; }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    engines::registerAll();

    if (std::getenv ("RR_CATALOG"))
    {
        for (auto& d : catalog())
        {
            std::printf ("%s [%s] in:", d.type.c_str(), d.category.c_str());
            for (auto& i : d.ins) std::printf (" %s", i.c_str());
            std::printf (" | out:");
            for (auto& o : d.outs) std::printf (" %s", o.c_str());
            std::printf ("\n   ");
            for (auto& p : d.params) std::printf (" %s(%g..%g=%g%s%s)", p.name, p.min, p.max, p.def, p.choices.empty() ? "" : " ch", p.hidden ? " hid" : "");
            std::printf ("\n");
        }
        return 0;
    }

    if (std::getenv ("RR_DEBUG3"))
    {
        for (float tune : { 0.0f, 2.0f })
            for (float cut : { 1.0f, 0.93f })
            {
                Model m = rackFor ("KIT", { { "KIT", 4 }, { "PAD", 2 }, { "TUNE", tune }, { "CUT", cut }, { "DECAY", 1.0f } }, false, false);
                auto& d = m.modules[0].data; std::fill (d.begin(), d.end(), 0.0f); d[0] = 16; d[5] = 1; d[13] = 1; d[16] = 0.7f;
                m.captureSlot (0, 0);
                run (("clap INDUS tune " + std::to_string (tune) + " cut " + std::to_string (cut)).c_str(), m, -200);
            }
        return 0;
    }
    if (std::getenv ("RR_DEBUG2"))
    {
        Recipe R;
        R.j = Json::parse (juce::File (RR_STYLES_DIR).getChildFile ("INDUS_TECHNO.json").loadFileAsString().toStdString());
        for (uint32_t seed = 1; seed <= 10; ++seed)
        {
            Model m = Generator::random (R, seed * 104729u);
            for (auto& pt : m.parts)
                if (pt.role == "CLAP")
                {
                    std::printf ("graine %u : %s\n", seed, pt.desc.c_str());
                    for (int mi : pt.modules)
                    {
                        auto& ms = m.modules[(size_t) mi];
                        std::printf ("   %s :", ms.type.c_str());
                        for (float v : ms.p) std::printf (" %.2f", v);
                        std::printf ("\n");
                    }
                    {
                        Model solo = m;
                        Runtime rt (solo, 48000.0);
                        std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
                        std::vector<float*> ptrs; for (auto& b : buf) ptrs.push_back (b.data());
                        int slots[kMaxTracks] {};
                        double sq = 0, pos = 0;
                        for (int blk = 0; blk < 700; ++blk)
                        {
                            rt.process (pos, m.tempo, true, 512, ptrs.data(), false, slots);
                            pos += 512 * m.tempo / 60.0 * 4.0 / 48000.0;
                            for (int i = 0; i < 512; ++i) sq += buf[2 + 2 * 2][(size_t) i] * buf[2 + 2 * 2][(size_t) i];
                        }
                        std::printf ("   RMS sortie clap : %.1f dB\n", 10 * std::log10 (sq / (700 * 512) + 1e-14));
                    }
                    for (auto& c : m.cables)
                        if (m.modules[(size_t) c.dst].part == m.modules[(size_t) pt.modules[0]].part)
                            std::printf ("   cable %s.%d -> %s.%d x%.2f\n", m.modules[(size_t) c.src].type.c_str(), c.srcPort, m.modules[(size_t) c.dst].type.c_str(), c.dstPort, c.amt);
                }
        }
        return 0;
    }
    if (std::getenv ("RR_DEBUG"))
    {
        // charlestons de kit à différentes vélocités
        for (int k = 0; k < (int) banks()["KIT"].size(); ++k)
            for (int pad : { 2, 3, 4 })
            {
                Model m = rackFor ("KIT", { { "KIT", (float) k }, { "PAD", (float) pad } }, false, false);
                for (int i = 0; i < 16; i += 2) m.modules[0].data[(size_t) i + 1] = 0.4f;
                m.captureSlot (0, 0);
                run (("vel 0.4 KIT " + banks()["KIT"][(size_t) k].name + " pad " + std::to_string (pad)).c_str(), m, -200);
            }
        // granulaire tenu
        for (int kind : { 2, 3 })
        {
            Model m = rackFor ("RESO", { { "KIND", (float) kind }, { "EXC", 24 } }, true, false);
            auto& d = m.modules[0].data;
            std::fill (d.begin(), d.end(), 0.0f);
            d[0] = 1; d[1] = 1; d[2] = 0;
            m.setParam (0, "DIV", 6); m.setParam (0, "GATELEN", 1.0f);
            m.captureSlot (0, 0);
            run (("tenu RESO kind " + std::to_string (kind)).c_str(), m, -200);
        }
        return 0;
    }
    auto& ms1 = banks()["MS1"];
    std::printf ("Banque MS1 : %d sons, TONE : %d, KIT : %d, RESO : %d excitations\n", (int) ms1.size(), (int) banks()["TONE"].size(), (int) banks()["KIT"].size(), (int) banks()["RESO"].size());
    for (int i = 0; i < (int) ms1.size(); i += 7)
        run (("MS1 " + ms1[(size_t) i].name).c_str(), rackFor ("MS1", { { "PRESET", (float) i }, { "MUTATE", 0.2f }, { "SEED", 7 } }, true, false));
    auto& tone = banks()["TONE"];
    for (int i = 1; i < (int) tone.size(); i += 16)
        run (("TONE " + tone[(size_t) i].name).c_str(), rackFor ("TONE", { { "PRESET", (float) i } }, true, false));
    for (int k = 0; k < (int) banks()["KIT"].size(); ++k)
        for (int pad : { 0, 1, 3, 9 })
            run (("KIT " + banks()["KIT"][(size_t) k].name + " pad " + std::to_string (pad)).c_str(), rackFor ("KIT", { { "KIT", (float) k }, { "PAD", (float) pad } }, false, false), -200.0f);
    for (int kind = 0; kind < 6; ++kind)
        for (int exc : { 0, 6, 18, 30 })
            run (("RESO kind " + std::to_string (kind) + " exc " + std::to_string (exc)).c_str(),
                 rackFor ("RESO", { { "KIND", (float) kind }, { "EXC", (float) exc }, { "DECAY", 1.0f } }, kind == 2 || kind == 3, false));
    for (int t = 1; t < 20; t += 3) run (("MFX type " + std::to_string (t)).c_str(), rackFor ("MFX", { { "TYPE", (float) t } }, true, true));
    for (int t = 1; t < 20; t += 3) run (("FXR type " + std::to_string (t)).c_str(), rackFor ("FXR", { { "TYPE", (float) t } }, true, true));
    for (int t = 0; t < 18; t += 2) run (("SHAPER " + std::to_string (t)).c_str(), rackFor ("SHAPER", { { "SHAPE", (float) t }, { "DRIVE", 18 } }, true, true));
    run ("SCATTER", rackFor ("SCATTER", { { "ON", 1 }, { "TYPE", 3 } }, true, true));

    // ------------------------------------------------ tous les styles, avec les moteurs
    {
        juce::File dir (RR_STYLES_DIR);
        auto files = dir.findChildFiles (juce::File::findFiles, false, "*.json");
        files.sort();
        std::map<std::string, std::vector<double>> roleDb;
        std::map<std::string, int> engineUse;
        double worst = 0, worstBuild = 0;
        for (auto& f : files)
        {
            Recipe R;
            std::string err;
            R.j = Json::parse (f.loadFileAsString().toStdString(), &err);
            if (! err.empty()) { std::printf ("ECHEC : %s : %s\n", f.getFileName().toRawUTF8(), err.c_str()); ++failures; continue; }
            int silent = 0, total = 0, hot = 0, nparts = 0;
            double cpuSum = 0;
            const int racks = 10;
            for (uint32_t seed = 1; seed <= (uint32_t) racks; ++seed)
            {
                Model m = Generator::random (R, seed * 104729u);
                for (auto& mod : m.modules)
                    if (mod.type == "MS1" || mod.type == "TONE" || mod.type == "KIT" || mod.type == "RESO" || mod.type == "SHAPER" || mod.type == "MFX" || mod.type == "FXR" || mod.type == "SCATTER")
                        engineUse[mod.type]++;
                nparts += (int) m.parts.size();
                const double sr = 48000.0;
                auto t0 = std::chrono::steady_clock::now();
                Runtime rt (m, sr);
                worstBuild = std::max (worstBuild, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
                std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
                std::vector<float*> ptrs;
                for (auto& b : buf) ptrs.push_back (b.data());
                int slots[kMaxTracks] {};
                std::vector<double> sq (kNumRoles, 0.0);
                double pk = 0, pos = 0;
                const double bpm = m.tempo;
                const int n = (int) (sr * 60.0 / bpm * 4.0 * 8.0); // 8 mesures
                auto t1 = std::chrono::steady_clock::now();
                for (int done = 0; done < n; done += 512)
                {
                    rt.process (pos, bpm, true, 512, ptrs.data(), false, slots);
                    pos += 512 * bpm / 60.0 * 4.0 / sr;
                    for (int i = 0; i < 512; ++i)
                    {
                        pk = std::max (pk, (double) std::max (std::abs (buf[0][(size_t) i]), std::abs (buf[1][(size_t) i])));
                        for (int t = 0; t < (int) m.parts.size() && t < kMaxTracks; ++t)
                        {
                            const int ro = roleIndex (m.parts[(size_t) t].role);
                            float a = buf[(size_t) (2 + 2 * t)][(size_t) i];
                            if (ro >= 0) sq[(size_t) ro] += a * a;
                        }
                    }
                }
                const double cpu = std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count() / (n / sr);
                cpuSum += cpu;
                worst = std::max (worst, cpu);
                if (pk > 0.995) ++hot;
                std::vector<bool> present (kNumRoles, false);
                for (auto& pt : m.parts) present[(size_t) roleIndex (pt.role)] = true;
                for (int ro = 0; ro < kNumRoles; ++ro)
                    if (present[(size_t) ro])
                    {
                        ++total;
                        const double db = 10.0 * std::log10 (sq[(size_t) ro] / n + 1e-14);
                        if (db > -60.0) roleDb[kRoles[(size_t) ro]].push_back (db);
                        if (db < -60.0)
                        {
                            ++silent;
                            for (auto& pt : m.parts) if (pt.role == kRoles[(size_t) ro]) std::printf ("   muet : %s / %s\n", R.id().c_str(), pt.desc.c_str());
                        }
                    }
            }
            std::printf ("%-16s parties/rack %4.1f  muettes %d/%d  saturees %d  CPU moyen %4.1f %%\n", R.id().c_str(), nparts / (double) racks, silent, total, hot, cpuSum / racks * 100.0);
            if (silent * 12 > total) { std::printf ("  ECHEC : trop de parties muettes\n"); ++failures; }
        }
        for (auto& kv : roleDb) { double s2 = 0; for (double v : kv.second) s2 += v; std::printf ("  niveau moyen %-7s %6.1f dB\n", kv.first.c_str(), s2 / kv.second.size()); }
        for (auto& kv : engineUse) std::printf ("  modules %-8s %d\n", kv.first.c_str(), kv.second);
        std::printf ("Pire CPU d'un rack : %.1f %% d'un coeur ; pire construction : %.0f ms\n", worst * 100.0, worstBuild);
    }

    std::printf (failures ? "%d ECHEC(S)\n" : "MOTEURS : TOUT EST BON\n", failures);
    return failures ? 1 : 0;
}
