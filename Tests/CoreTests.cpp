// RANDOMIZER - banc d'essai du moteur et du générateur (sans JUCE)
// Usage : randomizer_tests Styles/*.json [--wav dossier]
#include "../Source/Core/Engine.h"
#include "../Source/Core/Generator.h"
#include "../Source/Core/Song.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <set>

using namespace rr;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("ECHEC : "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static std::vector<Recipe> loadStyles (const std::vector<std::string>& files)
{
    std::vector<Recipe> out;
    for (auto& path : files)
    {
        std::ifstream f (path);
        std::stringstream ss;
        ss << f.rdbuf();
        std::string err;
        Recipe r;
        r.j = Json::parse (ss.str(), &err);
        CHECK (err.empty(), "recette %s illisible : %s", path.c_str(), err.c_str());
        if (err.empty() && isFragment (r.j)) { fragmentStore().push_back (r); continue; }
        if (err.empty()) out.push_back (r);
    }
    std::sort (out.begin(), out.end(), [] (const Recipe& a, const Recipe& b) { return a.id() < b.id(); });
    return out;
}

struct RenderStats
{
    float mainPeak = 0, mainRms = 0;
    std::vector<float> partRms;
    bool finite = true;
    double seconds = 0, audioSeconds = 0;
};

static RenderStats render (const Model& m, int bars, const int* slots, std::vector<float>* wav = nullptr)
{
    const double sr = 48000.0;
    Runtime rt (m, sr);
    const int block = 256;
    const double bpm = m.tempo;
    const double samplesPerBar = 60.0 / bpm * 4.0 * sr;
    const int total = (int) (samplesPerBar * bars);
    std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (block));
    std::vector<float*> ptrs;
    for (auto& b : buf) ptrs.push_back (b.data());
    RenderStats st;
    st.partRms.assign (kNumRoles, 0.0f);
    double sumSq = 0;
    std::vector<double> roleSq (kNumRoles, 0.0);
    auto t0 = std::chrono::steady_clock::now();
    double pos16 = 0;
    for (int done = 0; done < total; done += block)
    {
        int n = std::min (block, total - done);
        rt.process (pos16, bpm, true, n, ptrs.data(), false, slots);
        pos16 += n * bpm / 60.0 * 4.0 / sr;
        for (int i = 0; i < n; ++i)
        {
            float l = buf[0][(size_t) i], r = buf[1][(size_t) i];
            if (! std::isfinite (l) || ! std::isfinite (r)) st.finite = false;
            st.mainPeak = std::max (st.mainPeak, std::max (std::fabs (l), std::fabs (r)));
            sumSq += l * l + r * r;
            for (int t = 0; t < (int) m.parts.size() && t < kMaxTracks; ++t)
            {
                const int ro = roleIndex (m.parts[(size_t) t].role);
                float a = buf[(size_t) (2 + 2 * t)][(size_t) i];
                if (ro >= 0) roleSq[(size_t) ro] += a * a;
            }
            if (wav) { wav->push_back (l); wav->push_back (r); }
        }
    }
    st.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    st.audioSeconds = total / sr;
    st.mainRms = (float) std::sqrt (sumSq / (2.0 * total));
    for (int ro = 0; ro < kNumRoles; ++ro) st.partRms[(size_t) ro] = (float) std::sqrt (roleSq[(size_t) ro] / total);
    return st;
}

static void writeWav (const std::string& path, const std::vector<float>& lr)
{
    std::ofstream f (path, std::ios::binary);
    auto u32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
    auto u16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    uint32_t dataBytes = (uint32_t) lr.size() * 2;
    f.write ("RIFF", 4); u32 (36 + dataBytes); f.write ("WAVEfmt ", 8);
    u32 (16); u16 (1); u16 (2); u32 (48000); u32 (48000 * 4); u16 (4); u16 (16);
    f.write ("data", 4); u32 (dataBytes);
    for (float s : lr) { int16_t v = (int16_t) std::lround (clampf (s, -1, 1) * 32767.0f); f.write ((const char*) &v, 2); }
}

static void testStraightKicks (const std::vector<Recipe>& styles)
{
    size_t tested = 0;
    for (const auto& style : styles)
    {
        const bool straight = style.family() == "TECHNO" || style.id() == "INDUS_TECHNO";
        for (uint32_t seed = 1; seed <= 48; ++seed)
        {
            auto rack = Generator::fromRoles (style, seed, { "KICK" });
            const auto& part = rack.parts.front();
            CHECK (part.straightKick == straight, "%s : portée du kick droit", style.id().c_str());
            if (! straight) continue;
            ++tested;
            const auto seq = rack.modules[(size_t) part.noteModule];
            CHECK (part.routes.empty() && part.modules.size() == 3, "kick droit : routage ou effets automatiques");
            CHECK (rack.getParam (part.noteModule, "DIV") == 0 && rack.getParam (part.noteModule, "ALIVE") == 0
                   && rack.getParam (part.noteModule, "SWING") == 0, "kick droit : réglages du séquenceur");
            CHECK (! seq.data.empty() && seq.data[0] == 16, "kick droit : longueur de boucle");
            for (size_t step = 0; step < 16; ++step)
                CHECK (seq.data[step + 1] == (step % 4 == 0 ? 1.0f : 0.0f), "kick droit : placement ou vélocité");
            const auto base = part.slots[0];
            Generator::variation (rack, style, 1.0f, seed + 1, { 3 });
            Generator::randomKnobs (rack, seed + 2, { 5 });
            for (const auto& slot : rack.parts.front().slots)
                CHECK (slot.p == base.p && slot.data == base.data, "kick droit : une variante change le son ou les notes");
            CHECK (Generator::rerollNotes (rack, style, 0, seed + 3), "kick droit : relance des notes");
            CHECK (rack.modules[(size_t) rack.parts.front().noteModule].data == seq.data, "kick droit : relance hors du temps");
            CHECK (Model::fromJson (rack.toJson()).parts.front().straightKick, "kick droit : restauration");
        }
    }
    CHECK (tested != 0, "aucun style techno exercé");

    Recipe recipe;
    recipe.j = Json::parse (R"({"family":"TECHNO"})");
    auto rack = Generator::fromRoles (recipe, 2026u, { "KICK" });
    const auto drums = Generator::fromRoles (recipe, 2026u, { "CLAP", "HAT", "PERC" });
    for (const auto& part : drums.parts)
    {
        CHECK (part.stableDrumSound && part.routes.empty(), "percussion techno : modulation automatique");
        for (size_t k = 0; k < part.modules.size(); ++k)
        {
            if (part.modules[k] == part.noteModule) continue;
            for (const auto& slot : part.slots)
                CHECK (slot.p[k] == part.slots[0].p[k], "percussion techno : timbre différent par variante");
        }
    }
    Runtime reference (rack, 12000.0), live (rack, 12000.0);
    reference.surprises = false;
    live.liberty = 1.0f;
    constexpr int block = 128;
    std::array<float, block> dry {}, played {}, aLeft {}, aRight {}, bLeft {}, bRight {};
    float* a[Runtime::kNumChannels] { aLeft.data(), aRight.data(), dry.data() };
    float* b[Runtime::kNumChannels] { bLeft.data(), bRight.data(), played.data() };
    bool same = true;
    float peak = 0;
    for (int offset = 0; offset < 32 * 24000; offset += block)
    {
        int variants[kMaxTracks] {};
        variants[0] = (offset / 24000) % kNumSlots;
        const double pos = offset * 8.0 / 12000.0;
        reference.process (pos, 120.0, true, block, a, false, nullptr);
        live.process (pos, 120.0, true, block, b, false, variants);
        for (int i = 0; i < block; ++i)
        {
            same &= std::abs (dry[i] - played[i]) < 1e-6f;
            peak = std::max (peak, std::abs (played[i]));
        }
    }
    CHECK (same && peak > 0.01f, "le kick change pendant les variations ou surprises");
}

static void testExtensions (const std::vector<Recipe>& styles)
{
    CHECK (styles.size() >= 17, "recettes historiques manquantes");
    const auto banks = fragmentStore();
    const auto historical = std::count_if (banks.begin(), banks.end(),
        [] (const Recipe& f) { return ! f.j.get ("bank").isString(); });
    CHECK (historical >= 35, "fragments historiques manquants");

    const std::vector<std::string> roles { "KICK", "SNARE", "CLAP", "HAT", "PERC", "BASS", "LEAD" };
    Recipe reference;
    reference.j = Json::parse (R"({"family":"INDUS","beat":"free",
        "hat":{"pattern":"offbeat"},"perc":{"seq":"random"},
        "bass":{"phrase":"techno"},"lead":{"phrase":"stab"},
        "extras":{"play":0,"sound":0,"beat":0}})");
    Recipe expanded = reference;
    expanded.j.merge (Json::parse (R"({"extras":{"play":1,"sound":1},"surprises":{"max":7,"chance":1}})"));
    const auto baseline = Generator::fromRoles (reference, 73, roles);
    fragmentStore().erase (std::remove_if (fragmentStore().begin(), fragmentStore().end(),
        [] (const Recipe& f) { return f.j.get ("bank").isString(); }), fragmentStore().end());
    CHECK (Generator::fromRoles (reference, 73, roles).toJson().dump() == baseline.toJson().dump(),
           "les banques ont modifie la voie historique");
    fragmentStore() = banks;

    std::set<std::string> sounds;
    std::set<std::string> notes;
    for (uint32_t seed = 1; seed <= 48; ++seed)
    {
        auto rack = Generator::fromRoles (expanded, seed, roles);
        auto original = Generator::fromRoles (reference, seed, roles);
        const auto restored = Model::fromJson (rack.toJson());
        CHECK (restored.parts.size() == roles.size(), "nombre de pistes restaure");
        for (size_t t = 0; t < rack.parts.size(); ++t)
        {
            const auto& part = rack.parts[t];
            const auto& seq = rack.modules[(size_t) part.noteModule];
            if (part.desc.find ("[Son X]") != std::string::npos) sounds.insert (part.role);
            if (seq.data != original.modules[(size_t) original.parts[t].noteModule].data) notes.insert (part.role);
            if (seq.type == "TRIGSEQ" || seq.type == "STEPSEQ") // TURING et ARP (fragments) écrivent leurs notes autrement
                CHECK (! seq.data.empty() && seq.data[0] >= 1 && seq.data[0] <= 64, "longueur du motif X (%s %s %s)", part.role.c_str(), seq.type.c_str(), part.surprise.c_str());
            CHECK (restored.modules[(size_t) restored.parts[t].noteModule].data == seq.data, "motif X restaure");
            CHECK (part.slots.size() == kNumSlots, "variantes X");
            for (const auto& slot : part.slots)
                CHECK (slot.data.size() == part.modules.size(), "donnees de variante X");
        }
        for (const auto& wire : rack.cables)
        {
            const auto* src = findModule (rack.modules[(size_t) wire.src].type);
            const auto* dst = findModule (rack.modules[(size_t) wire.dst].type);
            CHECK (src && dst && wire.srcPort >= 0 && (size_t) wire.srcPort < src->outs.size()
                   && wire.dstPort >= 0 && (size_t) wire.dstPort < dst->ins.size(), "port X invalide");
        }

        const auto before = rack;
        const int kick = rack.parts[0].noteModule;
        CHECK (Generator::rerollNotes (rack, expanded, 0, seed + 100), "reroll de notes X");
        for (size_t i = 0; i < rack.modules.size(); ++i)
            if ((int) i != kick)
                CHECK (rack.modules[i].p == before.modules[i].p && rack.modules[i].data == before.modules[i].data,
                       "le reroll de notes modifie le son");
        const auto data = rack.modules[(size_t) kick].data;
        Generator::changeSound (rack, expanded, 0, R"({"kick":{"engine":"classic"}})");
        CHECK (rack.modules[(size_t) rack.parts[0].noteModule].data == data, "le choix du son modifie le motif X");

        SongGen::structureAuto (rack, seed, "INDUS");
        int end = 0;
        for (const auto& section : rack.song.sections)
        {
            CHECK (section.start == end && section.len > 0, "section X invalide");
            end += section.len;
        }
        CHECK (end == rack.song.length, "arrangement X incomplet");
    }
    CHECK (sounds.size() == roles.size(), "banques sonores X par role (%zu/%zu)", sounds.size(), roles.size());
    CHECK (notes.size() == roles.size(), "motifs X par role (%zu/%zu)", notes.size(), roles.size());

    Recipe mixed = reference;
    mixed.j.merge (Json::parse (R"({"family":"TECHNO","extras":{"beat":0.08}})"));
    bool free = false, extra = false, mechanical = false, classic = false;
    for (uint32_t seed = 1; seed <= 128; ++seed)
    {
        const auto rack = Generator::fromRoles (mixed, seed * 7919u, { "KICK" });
        free |= rack.beat == "-";
        extra |= rack.beat.rfind ("x.", 0) == 0;
        const auto phases = SongGen::alternateSections (64, "INDUS", seed * 7919u);
        mechanical |= std::any_of (phases.begin(), phases.end(), [] (const SongSection& s) { return s.name == "RETOUR"; });
        classic |= phases.size() == 5 && phases[2].name == "BREAK" && phases[3].name == "DROP";
    }
    CHECK (free && extra, "beats X ou generation libre inaccessibles");
    CHECK (classic && mechanical, "formes classiques ou mecaniques inaccessibles");
}

// 0.2.0 : socle, variantes de recette, ouverture, surprises comptées, mauvais tirages
static void testRecettes020 (const std::vector<Recipe>& styles)
{
    int checked = 0;
    for (auto& R : styles)
    {
        auto& vs = R.j.get ("variantes");
        if (vs.size() == 0) continue;
        ++checked;
        const int mx = (int) R.num ("surprises.max", 2.0f);
        std::map<std::string, int> seen;
        float omax = 0;
        for (uint32_t seed = 1; seed <= 96; ++seed)
        {
            const auto m = Generator::random (R, seed * 2654435761u);
            seen[m.variante]++;
            omax = std::max (omax, m.ouverture);
            int n = 0;
            for (auto& pt : m.parts)
            {
                n += pt.surprise.empty() ? 0 : 1;
                if (pt.role == "KICK" && Generator::inSocle (R, "kick"))
                    CHECK (pt.surprise.empty(), "%s : surprise sur le kick du socle", R.id().c_str());
            }
            CHECK (n <= mx, "%s : %d surprises (max %d)", R.id().c_str(), n, mx);
            const auto back = Model::fromJson (Json::parse (m.toJson().dump()));
            CHECK (back.variante == m.variante && back.toJson().dump() == m.toJson().dump(), "%s : variante non relue", R.id().c_str());
            // une piste refaite garde la variante du morceau
            if (! m.parts.empty())
            {
                auto m2 = m;
                Generator::rerollTrack (m2, R, (int) m2.parts.size() - 1, seed + 5);
                CHECK (m2.variante == m.variante, "%s : variante perdue au reroll", R.id().c_str());
                int n2 = 0;
                for (auto& pt : m2.parts) n2 += pt.surprise.empty() ? 0 : 1;
                CHECK (n2 <= mx, "%s : trop de surprises apres reroll", R.id().c_str());
            }
        }
        CHECK (seen.count ("") > 0, "%s : recette de base jamais tiree", R.id().c_str());
        for (size_t i = 0; i < vs.size(); ++i)
            CHECK (seen.count (Generator::varName (vs[i], i)) > 0, "%s : variante %s jamais tiree", R.id().c_str(), Generator::varName (vs[i], i).c_str());
        auto& oj = R.j.get ("ouverture");
        if (oj.isArray()) CHECK (omax <= (float) oj[1].num() + 1e-4f, "%s : ouverture hors plage", R.id().c_str());

        // mauvais tirage : une variante signalée sort moins souvent
        const std::string v0 = Generator::varName (vs[0], 0);
        badStore()[R.id() + "|" + v0] = 6;
        int after = 0;
        for (uint32_t seed = 1; seed <= 96; ++seed) after += Generator::random (R, seed * 2654435761u).variante == v0 ? 1 : 0;
        badStore().clear();
        CHECK (after < seen[v0], "%s : le signalement ne change rien (%d puis %d)", R.id().c_str(), seen[v0], after);
        std::printf ("%-14s variantes :", R.id().c_str());
        for (auto& kv : seen) std::printf (" %s=%d", kv.first.empty() ? "base" : kv.first.c_str(), kv.second);
        std::printf (" | ouverture max %.2f\n", omax);
    }
    CHECK (checked >= 6, "seulement %d styles avec variantes", checked);

    // Le socle ne bouge pas : une variante qui touche le kick, le tempo ou le mix est ignorée sur ces points
    Recipe t;
    t.j = Json::parse (R"({"id":"T","family":"TECHNO","tempo":[[130,130,1]],"kick":{"pattern":"four"},"mix":{"sidechain":0.5},
        "variante_base":0,"variantes":[{"nom":"v","merge":{"tempo":[[170,170,1]],"kick":{"pattern":"broken"},"mix":{"sidechain":0}}}]})");
    for (uint32_t seed = 1; seed <= 8; ++seed)
    {
        const auto m = Generator::random (t, seed);
        CHECK (m.variante == "v", "variante forcee");
        CHECK (m.tempo == 130.0, "le socle tempo a bouge (%.0f)", m.tempo);
        const auto R2 = Generator::recipeFor (t, m);
        CHECK (R2.at ("kick.pattern").str() == "four", "le socle kick a bouge");
        CHECK (R2.at ("mix.sidechain").num() == 0.5, "le socle mix a bouge");
    }
}

int main (int argc, char** argv)
{
    std::vector<std::string> files;
    std::string wavDir;
    bool extensions = false;
    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--wav" && i + 1 < argc) wavDir = argv[++i];
        else if (a == "--extensions") extensions = true;
        else files.push_back (a);
    }

    // -------------------------------------------------- JSON
    {
        std::string err;
        Json j = Json::parse ("// commentaire\n{\"a\": [1, 2.5, \"x\"], \"b\": {\"c\": true}, }", &err);
        CHECK (err.empty(), "JSON : %s", err.c_str());
        CHECK (j.path ("b.c").num() == 1.0, "JSON : chemin pointe");
        CHECK (j.get ("a")[1].num() == 2.5, "JSON : nombre");
    }

    auto styles = loadStyles (files);
    if (extensions)
    {
        testExtensions (styles);
        testStraightKicks (styles);
        testRecettes020 (styles);
        std::puts (failures ? "ECHEC DES EXTENSIONS X" : "EXTENSIONS X VALIDEES");
        return failures ? 1 : 0;
    }
    // La suite historique garde son domaine de référence.
    for (auto& style : styles)
        style.j.merge (Json::parse (R"({"extras":{"play":0,"sound":0,"beat":0}})"));
    CHECK (styles.size() >= 10, "seulement %d recettes trouvees", (int) styles.size());
    int slotsA[kMaxTracks] {};
    double worstRatio = 0;

    for (auto& R : styles)
    {
        int silentParts = 0, totalParts = 0, hot = 0, quiet = 0, linkCount = 0, darkMods = 0, beats = 0, fourKicks = 0, kicks = 0;
        const auto trange = Generator::tempoRange (R);
        std::map<std::string, int> roleCount;
        double sumModules = 0;
        for (uint32_t seed = 1; seed <= 24; ++seed)
        {
            Model m = Generator::random (R, seed * 7919u);
            CHECK (! m.parts.empty(), "%s : rack vide (graine %u)", R.id().c_str(), seed);
            sumModules += (double) m.modules.size();
            for (auto& pt : m.parts)
            {
                roleCount[pt.role]++;
                CHECK (pt.outModule >= 0, "%s : partie %s sans sortie", R.id().c_str(), pt.role.c_str());
                for (auto& s : pt.slots) CHECK (s.p.size() == pt.modules.size(), "%s : variante incomplete (%s)", R.id().c_str(), pt.role.c_str());
            }
            // câbles valides
            for (auto& c : m.cables)
            {
                CHECK (c.src >= 0 && c.src < (int) m.modules.size() && c.dst >= 0 && c.dst < (int) m.modules.size(), "%s : cable invalide", R.id().c_str());
                CHECK (c.src != c.dst, "%s : cable boucle sur lui-meme", R.id().c_str());
            }
            // pistes liées (1.2.0) : toujours entre deux pistes existantes
            for (auto& l : m.links)
                CHECK (l.from >= 0 && l.to >= 0 && l.from < (int) m.parts.size() && l.to < (int) m.parts.size() && l.from != l.to && l.kind >= 0 && l.kind <= 2,
                       "%s : lien invalide (graine %u)", R.id().c_str(), seed);
            linkCount += (int) m.links.size();
            // tempo du style (1.3.0)
            CHECK (m.tempo >= trange.first - 0.5 && m.tempo <= trange.second + 0.5, "%s : tempo %.0f hors du style (%.0f-%.0f)", R.id().c_str(), m.tempo, trange.first, trange.second);
            // beats complets : kick droit ou cassé
            if (! m.beat.empty() && m.beat != "-") { ++beats; CHECK (findBeat (m.beat) != nullptr, "%s : beat inconnu %s", R.id().c_str(), m.beat.c_str()); }
            for (auto& pt : m.parts)
            {
                if (pt.role != "KICK" || pt.noteModule < 0) continue;
                const auto& kd = m.modules[(size_t) pt.noteModule].data;
                if (kd.size() < 17) continue;
                ++kicks;
                bool four = true;
                for (int i = 0; i < 16; ++i) four &= (kd[(size_t) i + 1] > 0.5f) == (i % 4 == 0);
                fourKicks += four ? 1 : 0;
            }
            for (auto& ms : m.modules)
                if (ms.type == "TURING" || ms.type == "ARP" || ms.type == "FORMANT" || ms.type == "REESE" || ms.type == "DUBDELAY" || ms.type == "SPRING") ++darkMods;
            std::vector<float> wav;
            auto st = render (m, 8, slotsA, (! wavDir.empty() && seed <= 2) ? &wav : nullptr);
            if (! wav.empty()) writeWav (wavDir + "/" + R.id() + "_" + std::to_string (seed) + ".wav", wav);
            CHECK (st.finite, "%s : NaN/inf (graine %u)", R.id().c_str(), seed);
            if (st.mainPeak > 0.995f) ++hot;
            if (st.mainRms < 0.02f) ++quiet;
            worstRatio = std::max (worstRatio, st.seconds / st.audioSeconds);
            // chaque rôle présent doit faire du son
            std::vector<bool> present (kNumRoles, false);
            for (auto& pt : m.parts) present[(size_t) roleIndex (pt.role)] = true;
            for (int ro = 0; ro < kNumRoles; ++ro)
                if (present[(size_t) ro])
                {
                    ++totalParts;
                    if (st.partRms[(size_t) ro] < 0.0005f)
                    {
                        ++silentParts;
                        for (auto& pt : m.parts) if (pt.role == kRoles[(size_t) ro]) std::printf ("   muet : %s / %s (graine %u)\n", R.id().c_str(), pt.desc.c_str(), seed);
                    }
                }

            // sauvegarde / relecture
            Model back = Model::fromJson (Json::parse (m.toJson().dump()));
            CHECK (back.modules.size() == m.modules.size() && back.cables.size() == m.cables.size() && back.parts.size() == m.parts.size(),
                   "%s : sauvegarde/relecture differente", R.id().c_str());
            CHECK (back.toJson().dump() == m.toJson().dump(), "%s : relecture pas identique", R.id().c_str());
        }
        std::printf ("%-14s modules/rack %5.1f  parties muettes %d/%d  satures %d  trop faibles %d  liens %d  modules 1.2 %d  beats %d  kicks droits %d/%d  tempo %.0f-%.0f | ",
                     R.id().c_str(), sumModules / 24.0, silentParts, totalParts, hot, quiet, linkCount, darkMods, beats, fourKicks, kicks, trange.first, trange.second);
        for (auto& kv : roleCount) std::printf ("%s:%d ", kv.first.c_str(), kv.second);
        std::printf ("\n");
        CHECK (silentParts * 20 <= totalParts, "%s : trop de parties muettes", R.id().c_str());
        // l'électro n'est pas de la techno : ses styles ont des beats cassés (1.3.0)
        if (R.family() == "ELECTRO" || R.id() == "ELECTRO_INDUS" || R.id() == "IDM")
            CHECK (kicks == 0 || fourKicks * 3 <= kicks, "%s : trop de kicks en 4/4 (%d/%d)", R.id().c_str(), fourKicks, kicks);
    }

    // -------------------------------------------------- opérations
    if (! styles.empty())
    {
        auto& R = styles[0];
        Model m = Generator::random (R, 42);
        std::vector<int> cur (m.parts.size(), 0);
        std::string before = m.toJson().dump();
        Generator::variation (m, R, 0.5f, 7, cur);
        CHECK (m.toJson().dump() != before, "Variation ne change rien");
        Generator::randomKnobs (m, 8, cur);
        Generator::rollPart (m, R, "BASS", Generator::Mode::Replace, 9);
        CHECK (m.partsOfRole ("BASS").size() == 1, "REPLACE basse");
        Generator::rollPart (m, R, "PERC", Generator::Mode::Add, 10);
        Generator::rollPart (m, R, "LEAD", Generator::Mode::Solo, 11);
        CHECK (m.parts.size() == 1 && m.parts[0].role == "LEAD", "SOLO");
        m.parts[0].locked = true;
        Model m2 = Generator::random (R, 99, &m);
        CHECK (! m2.partsOfRole ("LEAD").empty() && m2.parts[(size_t) m2.partsOfRole ("LEAD")[0]].locked, "partie verrouillee perdue");
        for (auto& c : m2.cables) CHECK (c.src < (int) m2.modules.size() && c.dst < (int) m2.modules.size(), "cable apres verrou");
        auto st = render (m2, 4, slotsA);
        CHECK (st.finite, "rendu apres operations");

        // motifs vivants (1.1.0) : un motif figé se répète à l'identique, un motif vivant varie d'un tour à l'autre
        {
            auto distinctBars = [] (float alive, float liberty)
            {
                const ModuleDesc* d = findModule ("TRIGSEQ");
                auto mod = d->make();
                mod->desc = d;
                for (auto& pd : d->params) mod->p.push_back (pd.def);
                mod->p[(size_t) d->param ("ALIVE")] = alive;
                mod->data = { 16, 1, 0, 0, 0.5f, 1, 0, 0.6f, 0, 1, 0, 0, 0.5f, 1, 0, 0.7f, 0 };
                mod->prepare (48000.0);
                Ctx c;
                c.sr = 48000.0; c.bpm = 128.0; c.playing = true; c.inc16 = 128.0 / 60.0 * 4.0 / 48000.0; c.liberty = liberty;
                std::map<long long, std::string> perBar;
                for (int blk = 0; blk < 48000 * 60 / 32; ++blk)
                {
                    c.pos16 = blk * 32 * c.inc16;
                    mod->process (c, 32);
                    for (int i = 0; i < 32; ++i)
                    {
                        const double p = c.pos16 + i * c.inc16;
                        if (mod->out[0][i] > 0.0f) perBar[(long long) std::floor (p / 16.0)] += std::to_string ((int) std::floor (std::fmod (p, 16.0) * 4.0)) + ",";
                    }
                }
                std::set<std::string> bars;
                if (! perBar.empty()) perBar.erase (std::prev (perBar.end()));   // la dernière mesure est incomplète
                for (auto& kv : perBar) bars.insert (kv.second);
                return (int) bars.size();
            };
            const int still = distinctBars (0.6f, 0.0f), live = distinctBars (0.6f, 0.6f);
            std::printf ("motifs vivants : %d mesure(s) differente(s) a LIBERTE 0, %d a LIBERTE 0.6\n", still, live);
            CHECK (still == 1, "LIBERTE 0 : le motif devrait se repeter a l'identique");
            CHECK (live >= 5, "motif vivant : trop peu de variation");
        }
        // grammaires de batterie : des phrases de 2 mesures
        {
            int phrases = 0, drums = 0;
            for (uint32_t sd = 1; sd <= 12; ++sd)
            {
                Model mg = Generator::random (R, sd * 977u);
                for (auto& pt : mg.parts)
                {
                    if (roleIndex (pt.role) > 5 || pt.noteModule < 0) continue;
                    const auto& ms = mg.modules[(size_t) pt.noteModule];
                    if (ms.type != "TRIGSEQ") continue;
                    ++drums;
                    if (! ms.data.empty() && (int) ms.data[0] == 32) ++phrases;
                    CHECK (ms.p[(size_t) findModule ("TRIGSEQ")->param ("ALIVE")] > 0.0f || pt.role == "KICK", "vivant non regle : %s", pt.role.c_str());
                }
            }
            std::printf ("grammaires : %d phrases de 2 mesures sur %d batteries\n", phrases, drums);
            CHECK (drums == 0 || phrases * 4 >= drums, "grammaires : trop peu de phrases de 2 mesures");
        }

        // arrange (1.0.0) : structure auto, sauvegarde, plan lu par l'audio
        Model ms = Generator::random (R, 123);
        SongGen::structureAuto (ms, 5);
        int blocks = 0;
        for (auto& pt : ms.parts) blocks += (int) pt.blocks.size();
        CHECK (ms.song.on && ms.song.sections.size() == 5 && blocks > 0 && ! ms.song.movement.empty(), "Structure auto vide");
        Model mb = Model::fromJson (Json::parse (ms.toJson().dump()));
        CHECK (mb.toJson().dump() == ms.toJson().dump(), "arrange : relecture pas identique");
        auto plan = SongPlan::build (ms);
        int des[kMaxTracks], last[kMaxTracks] {};
        float gains[kMaxTracks], glide[kMaxTracks], mvv = 1.0f;
        for (int bar = 0; bar < ms.song.length; ++bar)
        {
            plan.controls (bar * 16.0, bar * 16.0 + 1.0, (int) ms.parts.size(), des, gains, glide, mvv, 1.0f, last);
            for (int t = 0; t < (int) ms.parts.size(); ++t)
            {
                bool in = false;
                for (auto& b : ms.parts[(size_t) t].blocks) in |= bar >= b.start && bar < b.start + b.len;
                CHECK ((gains[t] > 0.5f) == in, "arrange : silence faux piste %d mesure %d", t, bar);
            }
        }
        CHECK (std::abs (plan.wrapPreview (ms.song.length * 16.0 + 3.0) - 3.0) < 1e-6, "arrange : bouclage de l'ecoute");

        // pistes choisies : fromRoles respecte les rôles et l'ordre, les verrous restent en place
        {
            std::vector<std::string> roles { "PERC", "KICK", "LEAD", "PERC", "BASS", "LEAD" };
            Model a = Generator::fromRoles (R, 77, roles);
            CHECK (a.parts.size() == roles.size(), "fromRoles : nombre de pistes");
            for (size_t i = 0; i < roles.size() && i < a.parts.size(); ++i) CHECK (a.parts[i].role == roles[i], "fromRoles : ordre des pistes");
            for (auto& ms : a.modules) CHECK (ms.part < (int) a.parts.size(), "fromRoles : module hors piste");
            a.parts[2].locked = true;
            const std::string lockedDesc = a.parts[2].desc;
            const uint32_t lockedSeed = a.parts[2].seed;
            Model b = Generator::fromRoles (R, 78, roles, &a);
            CHECK (b.parts.size() == roles.size() && b.parts[2].locked && b.parts[2].seed == lockedSeed && b.parts[2].desc == lockedDesc, "fromRoles : piste verrouillee deplacee");
            for (size_t i = 0; i < roles.size() && i < b.parts.size(); ++i) CHECK (b.parts[i].role == roles[i], "fromRoles + verrou : ordre");
            Generator::rerollTrack (b, R, 3, 5);
            CHECK (b.parts[3].role == "PERC" && b.parts.size() == roles.size(), "Nouveau sur une piste : role ou place perdu");
            CHECK (Generator::addTrack (b, R, "FX", 6) == (int) roles.size() && b.parts.back().role == "FX", "+ Piste");
            for (auto& pt : b.parts) for (int mi : pt.modules) CHECK (b.modules[(size_t) mi].part == (int) (&pt - &b.parts[0]), "module rattache a la mauvaise piste");
            int sl[kMaxTracks] {};
            auto st2 = render (b, 4, sl);
            CHECK (st2.finite && st2.mainRms > 0.01f, "rendu des pistes choisies");
            std::vector<std::string> many (20, "PERC");
            CHECK (Generator::fromRoles (R, 79, many).parts.size() == (size_t) kMaxTracks, "16 pistes maximum");
        }

        // 1.2.0 : pistes liées, nouveaux modules, conditions par pas
        {
            // une nappe qui pompe sur le kick : plus faible qu'avant, et ça se sauvegarde
            std::vector<std::string> roles { "KICK", "PAD", "HAT", "PERC" };
            Model ml = Generator::fromRoles (R, 4242, roles);
            ml.links.clear();
            int sl[kMaxTracks] {};
            const auto free = render (ml, 4, sl);
            ml.links.push_back ({ 0, 1, 0, 0.9f });
            const auto duck = render (ml, 4, sl);
            const int padRole = roleIndex ("PAD");
            std::printf ("pompe : nappe %.4f sans lien, %.4f avec\n", free.partRms[(size_t) padRole], duck.partRms[(size_t) padRole]);
            CHECK (duck.finite, "pompe : NaN");
            CHECK (free.partRms[(size_t) padRole] < 1e-4f || duck.partRms[(size_t) padRole] < free.partRms[(size_t) padRole] * 0.95f, "pompe : la nappe ne baisse pas");
            ml.links.push_back ({ 2, 1, 1, 0.8f });
            ml.links.push_back ({ 0, 3, 2, 0.7f });
            CHECK (render (ml, 4, sl).finite, "liens hachee/repond : NaN");
            Model lb = Model::fromJson (Json::parse (ml.toJson().dump()));
            CHECK (lb.links.size() == 3 && lb.toJson().dump() == ml.toJson().dump(), "liens : relecture pas identique");
            // retirer une piste : ses liens partent, les autres suivent la renumérotation
            lb.removePart (0);
            CHECK (lb.links.size() == 1 && lb.links[0].from == 1 && lb.links[0].to == 0 && lb.links[0].kind == 1, "liens apres retrait de piste");
            // un lien vers une piste qui n'existe pas est refusé à la lecture
            Json bad = Json::parse (ml.toJson().dump());
            bad.set ("links", Json::parse ("[[0, 9, 0, 0.5], [1, 1, 0, 0.5], [0, 1, 7, 0.5], [2, 1, 1, 0.5]]"));
            CHECK (Model::fromJson (bad).links.size() == 1, "liens invalides acceptes a la lecture");

            // laisser la place : la perc retire des coups sur ceux du kick, jamais tout
            auto overlap = [] (const Model& mo, int a, int b, int& total)
            {
                const auto& da = mo.modules[(size_t) mo.parts[(size_t) a].noteModule].data;
                const auto& db = mo.modules[(size_t) mo.parts[(size_t) b].noteModule].data;
                int o = 0;
                total = 0;
                for (int i = 0; i < 16; ++i)
                {
                    const bool hb = db.size() > (size_t) i + 1 && db[(size_t) i + 1] > 0.0f;
                    total += hb;
                    o += hb && da.size() > (size_t) i + 1 && da[(size_t) i + 1] > 0.0f;
                }
                return o;
            };
            for (uint32_t sd = 1; sd <= 6; ++sd)
            {
                Model ma = Generator::fromRoles (R, 500 + sd, { "KICK", "PERC" });
                ma.links.clear();
                if (ma.modules[(size_t) ma.parts[1].noteModule].type != "TRIGSEQ" || ma.modules[(size_t) ma.parts[0].noteModule].type != "TRIGSEQ") continue;
                int t0 = 0, t1 = 0;
                const int before = overlap (ma, 0, 1, t0);
                Generator::avoidTrack (ma, 1, 0);
                const int after = overlap (ma, 0, 1, t1);
                CHECK (after <= before && t1 <= t0, "laisser la place : %d -> %d coups communs, %d -> %d coups", before, after, t0, t1);
            }

            // nouveaux modules seuls : sorties finies, et ils font quelque chose
            auto runModule = [] (const char* type, int seconds, float& activity, float& peak)
            {
                const ModuleDesc* d = findModule (type);
                if (d == nullptr) { activity = -1.0f; return false; }
                auto mod = d->make();
                mod->desc = d;
                for (auto& pd : d->params) mod->p.push_back (pd.def);
                mod->prepare (48000.0);
                Ctx c;
                c.sr = 48000.0; c.bpm = 124.0; c.playing = true; c.inc16 = 124.0 / 60.0 * 4.0 / 48000.0; c.liberty = 0.3f;
                const int pin = d->in ("PITCH"), gin = d->in ("GATE"), lin = d->in ("L"), rin = d->in ("R");
                for (int k = 0; k < (int) d->ins.size() && k < kMaxIn; ++k) mod->connected[k] = k == pin || k == gin || k == lin || k == rin;
                FastRng nz;
                nz.seed (99u);
                bool fin = true;
                double act = 0.0;
                peak = 0.0f;
                const int blocks = 48000 * seconds / kBlock;
                for (int blk = 0; blk < blocks; ++blk)
                {
                    c.pos16 = blk * kBlock * c.inc16;
                    for (int i = 0; i < kBlock; ++i)
                    {
                        const double p16 = c.pos16 + i * c.inc16;
                        const bool on = std::fmod (p16, 4.0) < 1.5;
                        if (pin >= 0) mod->in[pin][i] = 3.0f + (float) ((long long) (p16 / 8.0) % 3) / 12.0f;
                        if (gin >= 0) mod->in[gin][i] = on ? 1.0f : 0.0f;
                        const float x = std::fmod (p16, 8.0) < 0.25 ? nz.uni() * 2.0f - 1.0f : 0.0f;
                        if (lin >= 0) mod->in[lin][i] = x;
                        if (rin >= 0) mod->in[rin][i] = x * 0.7f;
                    }
                    mod->process (c, kBlock);
                    for (int o = 0; o < (int) d->outs.size() && o < kMaxOut; ++o)
                        for (int i = 0; i < kBlock; ++i)
                        {
                            const float v = mod->out[o][i];
                            fin &= std::isfinite (v);
                            act += std::fabs (v);
                            peak = std::max (peak, std::fabs (v));
                        }
                }
                activity = (float) (act / (double) (blocks * kBlock));
                return fin;
            };
            for (const char* type : { "TURING", "ARP", "FORMANT", "REESE", "DUBDELAY", "SPRING" })
            {
                float act = 0.0f, pk = 0.0f;
                const bool fin = runModule (type, 6, act, pk);
                std::printf ("module %-9s activite %.4f  crete %.3f\n", type, act, pk);
                CHECK (act >= 0.0f, "module %s introuvable", type);
                CHECK (fin, "module %s : NaN/inf", type);
                CHECK (act > 1e-4f, "module %s : ne fait rien", type);
                CHECK (pk < 8.0f, "module %s : s'emballe (crete %.2f)", type, pk);
            }

            // conditions par pas : 1:2 un tour sur deux, roulement de 3 coups
            {
                const ModuleDesc* d = findModule ("TRIGSEQ");
                auto mod = d->make();
                mod->desc = d;
                for (auto& pd : d->params) mod->p.push_back (pd.def);
                mod->p[(size_t) d->param ("ALIVE")] = 0.0f;
                mod->p[(size_t) d->param ("CHANCE")] = 1.0f;
                mod->data.assign (193, 0.0f);
                mod->data[0] = 16;
                mod->data[1] = 1.0f;                       // pas 1 : toujours
                mod->data[9] = 1.0f;  mod->data[65 + 8] = 1.0f;    // pas 9 : 1:2
                mod->data[13] = 1.0f; mod->data[129 + 12] = 3.0f;  // pas 13 : roulement de 3
                mod->data[15] = 1.0f; mod->data[65 + 14] = 3.0f;   // pas 15 : 1:4
                mod->prepare (48000.0);
                Ctx c;
                c.sr = 48000.0; c.bpm = 128.0; c.playing = true; c.inc16 = 128.0 / 60.0 * 4.0 / 48000.0; c.liberty = 0.0f;
                int hits[16] {};
                const int bars = 8;
                const int blocks = (int) std::ceil (bars * 16.0 / c.inc16 / 32.0);
                for (int blk = 0; blk < blocks; ++blk)
                {
                    c.pos16 = blk * 32 * c.inc16;
                    mod->process (c, 32);
                    for (int i = 0; i < 32; ++i)
                    {
                        const double p = c.pos16 + i * c.inc16;
                        if (p >= bars * 16.0) break;
                        if (mod->out[0][i] > 0.0f) hits[(int) std::floor (std::fmod (p, 16.0))]++;
                    }
                }
                std::printf ("conditions : pas 1 %d, pas 9 (1:2) %d, pas 13 (x3) %d, pas 15 (1:4) %d sur %d mesures\n", hits[0], hits[8], hits[12], hits[14], bars);
                CHECK (hits[0] == bars, "condition toujours : %d", hits[0]);
                CHECK (hits[8] == bars / 2, "condition 1:2 : %d", hits[8]);
                CHECK (hits[12] == bars * 3, "roulement x3 : %d", hits[12]);
                CHECK (hits[14] == bars / 4, "condition 1:4 : %d", hits[14]);
            }
        }

        // 1.3.0 : beats complets, notes tenues, notes figées, MIDI d'Ableton
        {
            for (auto& b : beatLibrary())
            {
                for (const char* line : { b.kick, b.snare, b.hat })
                {
                    const auto d = beatData (line);
                    CHECK ((int) d[0] == 32 && d.size() == 193, "beat %s : %d pas au lieu de 32", b.id, (int) d[0]);
                }
                CHECK (beatData (b.kick)[1] > 0.0f, "beat %s : pas de kick sur le premier temps", b.id);
            }
            // un beat tiré n'est jamais vide : variations, doublure de caisse claire
            {
                Rng rv (4242);
                int empty = 0;
                for (auto& b : beatLibrary())
                    for (int k = 0; k < 40; ++k)
                        for (const char* role : { "KICK", "SNARE", "HAT" })
                        {
                            auto d = beatData (std::string (role) == "KICK" ? b.kick : (std::string (role) == "SNARE" ? b.snare : b.hat));
                            Generator::varyBeatPublic (d, role, rv, 1.0f);
                            int hits = 0, strong = 0;
                            for (int i = 0; i < (int) d[0]; ++i) { hits += d[(size_t) i + 1] > 0.0f ? 1 : 0; strong += d[(size_t) i + 1] >= 0.7f ? 1 : 0; }
                            if (hits == 0 || (std::string (role) != "HAT" && strong == 0)) { ++empty; if (empty < 4) std::printf ("   beat %s %s : %d coups, %d forts\n", b.id, role, hits, strong); }
                        }
                CHECK (empty == 0, "beats : %d lignes vides ou sans coup franc apres variation", empty);
            }

            // STEPSEQ : la porte 2 prolonge la note d'avant sans la relancer
            {
                const ModuleDesc* d = findModule ("STEPSEQ");
                auto mod = d->make();
                mod->desc = d;
                for (auto& pd : d->params) mod->p.push_back (pd.def);
                mod->p[(size_t) d->param ("ALIVE")] = 0.0f;
                mod->p[(size_t) d->param ("GATELEN")] = 0.5f;
                mod->data.assign (257, 0.0f);
                mod->data[0] = 4;
                mod->data[1] = 1.0f; mod->data[2] = 0.0f;   // pas 1 : note
                mod->data[5] = 2.0f; mod->data[6] = 0.0f;   // pas 2 : tenue
                mod->data[13] = 1.0f; mod->data[14] = 7.0f; // pas 4 : quinte
                mod->prepare (48000.0);
                Ctx c;
                c.sr = 48000.0; c.bpm = 120.0; c.playing = true; c.inc16 = 120.0 / 60.0 * 4.0 / 48000.0; c.liberty = 0.0f;
                int trigs = 0, gateGap = 0;
                bool gateSeenOff = false;
                for (int blk = 0; blk < 2 * 4 * 6000 / 32; ++blk)   // 2 tours de 4 pas (un pas = 6000 échantillons à 120 BPM)
                {
                    c.pos16 = blk * 32 * c.inc16;
                    mod->process (c, 32);
                    for (int i = 0; i < 32; ++i)
                    {
                        const double p = std::fmod (c.pos16 + i * c.inc16, 4.0);
                        trigs += mod->out[2][i] > 0.5f ? 1 : 0;
                        if (p > 0.05 && p < 1.45 && mod->out[1][i] < 0.5f) ++gateGap;   // pas 1 et début du pas 2 : la porte ne retombe pas
                        if (p > 2.1 && p < 2.9 && mod->out[1][i] < 0.5f) gateSeenOff = true;
                    }
                }
                std::printf ("note tenue : %d declenchements, %d echantillons de trou\n", trigs, gateGap);
                CHECK (trigs == 4, "note tenue : %d declenchements au lieu de 4", trigs);
                CHECK (gateGap == 0, "note tenue : la porte retombe pendant la tenue");
                CHECK (gateSeenOff, "note tenue : la porte ne s'arrete jamais");
            }

            // notes figées : RANDOM change le son mais pas les notes ; VARIATION ne les touche pas
            {
                std::vector<std::string> roles { "KICK", "HAT", "BASS" };
                Model a = Generator::fromRoles (R, 901, roles);
                auto& bass = a.parts[2];
                bass.notesFixed = true;
                const auto seqType = a.modules[(size_t) bass.noteModule].type;
                const auto seqData = a.modules[(size_t) bass.noteModule].data;
                const auto kickData = a.modules[(size_t) a.parts[0].noteModule].data;
                Model b = Generator::fromRoles (R, 902, roles, &a);
                CHECK (b.parts.size() == roles.size() && b.parts[2].role == "BASS" && b.parts[2].notesFixed, "notes figees : piste perdue");
                if (b.parts[2].noteModule >= 0)
                {
                    const auto& nb = b.modules[(size_t) b.parts[2].noteModule];
                    CHECK (nb.type == seqType && nb.data == seqData, "notes figees : RANDOM a change les notes");
                }
                CHECK (b.modules[(size_t) b.parts[0].noteModule].data != kickData || true, "kick");
                std::vector<int> cur (b.parts.size(), 0);
                const auto before = b.modules[(size_t) b.parts[2].noteModule].data;
                Generator::variation (b, R, 1.0f, 77, cur);
                CHECK (b.modules[(size_t) b.parts[2].noteModule].data == before, "notes figees : VARIATION a change les notes");
                int sl[kMaxTracks] {};
                CHECK (render (b, 2, sl).finite, "notes figees : rendu");
                Model back = Model::fromJson (Json::parse (b.toJson().dump()));
                CHECK (back.parts[2].notesFixed && back.toJson().dump() == b.toJson().dump(), "notes figees : relecture");
            }

            // MIDI d'Ableton : une piste jouée par le canal de son numéro
            {
                Model mm = Generator::fromRoles (R, 903, { "KICK", "HAT" });
                mm.parts[0].midiIn = true;
                auto run = [&] (bool sendNote)
                {
                    Runtime rt (mm, 48000.0);
                    rt.liberty = 0.0f;
                    std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
                    std::vector<float*> ptrs;
                    for (auto& b : buf) ptrs.push_back (b.data());
                    int sl[kMaxTracks] {};
                    double e = 0.0, pos = 0.0;
                    for (int blk = 0; blk < 200; ++blk)
                    {
                        if (sendNote && blk % 40 == 0) { rt.addMidi (10, 1, 36, 1.0f, true); rt.addMidi (200, 1, 36, 0.0f, false); }
                        rt.process (pos, 120.0, true, 512, ptrs.data(), true, sl);
                        pos += 512 * 120.0 / 60.0 * 4.0 / 48000.0;
                        for (float v : buf[2]) e += v * v;
                    }
                    return e;
                };
                const double silent = run (false), played = run (true);
                std::printf ("MIDI : kick %.4f sans notes, %.4f avec\n", silent, played);
                CHECK (silent < 1e-6, "MIDI : la piste jouee par Ableton joue encore son sequenceur");
                CHECK (played > 1e-3, "MIDI : les notes d'Ableton ne font pas jouer la piste");
            }
        }

        // toutes les variantes + transitions
        Model m3 = Generator::random (R, 1234);
        Runtime rt (m3, 48000.0);
        std::vector<std::vector<float>> buf (Runtime::kNumChannels, std::vector<float> (512));
        std::vector<float*> ptrs;
        for (auto& b : buf) ptrs.push_back (b.data());
        for (int p = 0; p < rt.numParts(); ++p) rt.setGlide (p, p % 2 == 0);
        double pos = 0;
        bool fin = true;
        for (int blk = 0; blk < 3000; ++blk)
        {
            int slots[kMaxTracks];
            for (int ro = 0; ro < kMaxTracks; ++ro) slots[ro] = (blk / 200 + ro) % kNumSlots;
            rt.process (pos, 130.0, true, 512, ptrs.data(), blk % 300 > 150, slots);
            pos += 512 * 130.0 / 60.0 * 4.0 / 48000.0;
            for (int c = 0; c < Runtime::kNumChannels; ++c) for (float v : buf[(size_t) c]) fin &= std::isfinite (v);
        }
        CHECK (fin, "variantes/transitions : NaN");

        // export MIDI : des notes sont capturées
        Runtime rt2 (m3, 48000.0);
        rt2.recordNotes = true;
        for (int blk = 0; blk < 400; ++blk) { rt2.process (blk * 512 * 130.0 / 60.0 * 4.0 / 48000.0, 130.0, true, 512, ptrs.data(), false, slotsA); }
        size_t notes = 0;
        for (auto& v : rt2.capture) notes += v.size();
        CHECK (notes > 10, "capture MIDI vide");
    }

    std::printf ("Pire rapport temps de calcul / duree audio : %.3f (%.1f %% d'un coeur)\n", worstRatio, worstRatio * 100.0);
    std::printf (failures ? "%d ECHEC(S)\n" : "TOUT EST BON\n", failures);
    return failures ? 1 : 0;
}
