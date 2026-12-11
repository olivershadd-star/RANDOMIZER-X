// RANDOMIZER - ANKS Labs
// PLAITS : la voix macro-oscillateur de Mutable Instruments (Émilie Gillet, licence MIT), 24 moteurs.
// Plaits calcule à 48 kHz par blocs de 12 échantillons ; on rééchantillonne vers la fréquence de l'hôte.
#include "Engines.h"

#include "../Core/Modules.h"

#include "plaits/dsp/voice.h"

#include <mutex>

namespace rr::engines
{
namespace
{
const std::vector<const char*>& engineNames()
{
    static const std::vector<const char*> n {
        "VA + filtre", "Distorsion de phase", "FM 6 op. (banque A)", "FM 6 op. (banque B)", "FM 6 op. (banque C)", "Terrain d'onde",
        "String machine", "Chiptune", "Analogique virtuel", "Waveshaping", "FM 2 op.", "Formants (grain)", "Additif", "Table d'onde",
        "Accords", "Voix parlee", "Essaim de scies", "Bruit filtre", "Particules", "Corde inharmonique", "Modal (resonateur)",
        "Grosse caisse", "Caisse claire", "Charleston" };
    return n;
}

struct PlaitsModule : Module
{
    enum { ENGINE, MODE, TUNE, HARMO, TIMBRE, MORPH, DECAY, COLOR, AUXMIX, LEVEL };
    static constexpr int kBlock = 12;
    static constexpr size_t kMem = 16384;

    std::unique_ptr<plaits::Voice> voice;
    std::vector<char> mem;
    std::unique_ptr<stmlib::BufferAllocator> alloc;
    plaits::Voice::Frame frames[kBlock] {};
    int idx = kBlock;
    double ratio = 1.0, t = 0.0;
    float curO = 0, nextO = 0, curA = 0, nextA = 0;
    float levelSm = 0.0f;
    // entrées échantillonnées au moment du calcul du bloc suivant
    float inPitch = 0.0f, inTrig = 0.0f, trigLatch = 0.0f; // les déclenchements courts sont retenus jusqu'au bloc suivant
    bool pitchOn = false, trigOn = false;

    void prepare (double s) override
    {
        Module::prepare (s);
        mem.assign (kMem, 0);
        alloc = std::make_unique<stmlib::BufferAllocator> (mem.data(), kMem);
        voice = std::make_unique<plaits::Voice>();
        voice->Init (alloc.get());
        ratio = 48000.0 / s;
        idx = kBlock;
        t = 0.0;
        curO = nextO = curA = nextA = 0.0f;
    }

    void renderBlock()
    {
        plaits::Patch pt {};
        plaits::Modulations md {};
        const float note = (pitchOn ? inPitch * 12.0f : 48.0f) + P (TUNE);
        pt.note = clampf (note, 0.0f, 127.0f);
        pt.harmonics = clampf (P (HARMO), 0.0f, 1.0f);
        pt.timbre = clampf (P (TIMBRE), 0.0f, 1.0f);
        pt.morph = clampf (P (MORPH), 0.0f, 1.0f);
        pt.engine = std::max (0, std::min (23, I (ENGINE)));
        pt.decay = clampf (P (DECAY), 0.0f, 1.0f);
        pt.lpg_colour = clampf (P (COLOR), 0.0f, 1.0f);
        md.engine = 0.0f;
        md.trigger = std::max (inTrig, trigLatch) > 0.5f ? 1.0f : 0.0f;
        trigLatch = 0.0f;
        md.trigger_patched = trigOn;
        // mode Tenu : la porte ouvre la LPG tant qu'elle est haute (nappes, leads, drones)
        const bool held = I (MODE) == 1;
        md.level_patched = trigOn && held;
        md.level = md.trigger;
        voice->Render (pt, md, frames, kBlock);
        idx = 0;
    }

    void pull (float& o, float& a)
    {
        if (idx >= kBlock) renderBlock();
        o = frames[idx].out * (1.0f / 32768.0f);
        a = frames[idx].aux * (1.0f / 32768.0f);
        ++idx;
    }

    void process (const Ctx&, int n) override
    {
        if (! voice) return;
        const int pPort = desc->in ("PITCH"), tPort = desc->in ("TRIG");
        pitchOn = pPort >= 0 && connected[pPort];
        trigOn = tPort >= 0 && connected[tPort];
        const float gain = dbToGain (P (LEVEL));
        const float auxMix = clampf (P (AUXMIX), 0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            inPitch = pitchOn ? in[pPort][i] : 0.0f;
            inTrig = trigOn ? in[tPort][i] : 0.0f;
            trigLatch = std::max (trigLatch, inTrig);
            t += ratio;
            while (t >= 1.0)
            {
                t -= 1.0;
                curO = nextO; curA = nextA;
                pull (nextO, nextA);
            }
            const float fr = (float) t;
            float o = curO + (nextO - curO) * fr, a = curA + (nextA - curA) * fr;
            if (! std::isfinite (o) || ! std::isfinite (a)) { o = a = 0.0f; prepare (sr); }
            out[0][i] = (o + (a - o) * auxMix) * gain;
            out[1][i] = a * gain;
        }
    }
};
} // namespace

void registerPlaits()
{
    static std::once_flag once;
    std::call_once (once, []
    {
        static const std::vector<const char*> modes { "Percu", "Tenu" };
        registerModule ({ "PLAITS", "Sources",
            "Plaits de Mutable Instruments : 24 moteurs (analogique, FM 6 op., accords, voix, particules, modal, batteries...). HARMO / TIMBRE / MORPH changent tout le caractere.",
            { "PITCH", "TRIG" }, { "OUT", "AUX" },
            { { "ENGINE", 0, 23, 8, 24, false, "", engineNames(), "Moteur" },
              { "MODE", 0, 1, 0, 2, false, "", modes, "Porte" },
              { "TUNE", -24, 24, 0, 49, true, "demi-t." },
              { "HARMO", 0, 1, 0.5f, 0, true, "", {}, "Harmonics" },
              { "TIMBRE", 0, 1, 0.5f, 0, true, "", {}, "Timbre" },
              { "MORPH", 0, 1, 0.5f, 0, true, "", {}, "Morph" },
              { "DECAY", 0, 1, 0.5f, 0, true, "", {}, "Declin" },
              { "COLOR", 0, 1, 0.5f, 0, true, "", {}, "Couleur LPG" },
              { "AUXMIX", 0, 1, 0, 0, true, "", {}, "Sortie aux" },
              { "LEVEL", -24, 12, 0, 0, false, "dB" } },
            [] { return std::make_unique<PlaitsModule>(); } });
    });
}
} // namespace rr::engines
