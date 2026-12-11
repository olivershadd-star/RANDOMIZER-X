#include "Presets.h"
#include <vector>
#include "Engine/Mfx.h"

namespace mcr7
{
    namespace
    {
        using namespace PartialP;
        using namespace Choices;

        // Petit outil d'ecriture des sons
        struct Ed
        {
            ToneData& t;

            Ed& c (int param, int v) { t.set (param, v); return *this; }
            Ed& p (int partial, int param, int v) { t.setP (partial, param, v); return *this; }
            Ed& on (int partial) { return p (partial, Switch, 1); }

            Ed& va (int partial, int wave, int pw = 0)
            {
                on (partial);
                p (partial, OscType, OscVA); p (partial, VaWave, wave); p (partial, PulseWidth, pw);
                return *this;
            }

            Ed& amp (int partial, int a, int d, int s, int r)
            {
                p (partial, AenvT1, a); p (partial, AenvL1, 1023);
                p (partial, AenvT2, d); p (partial, AenvL2, s);
                p (partial, AenvT3, 0); p (partial, AenvL3, s);
                p (partial, AenvT4, r);
                return *this;
            }

            Ed& flt (int partial, int type, int cutoff, int reso, int slope = Slope12)
            {
                p (partial, FltModel, ModelTVF); p (partial, TvfType, type);
                p (partial, Cutoff, cutoff); p (partial, Reso, reso); p (partial, FltSlope, slope);
                return *this;
            }

            Ed& vcf (int partial, int type, int cutoff, int reso, int slope = Slope24)
            {
                p (partial, FltModel, ModelVCF); p (partial, VcfType, type);
                p (partial, Cutoff, cutoff); p (partial, Reso, reso); p (partial, FltSlope, slope);
                return *this;
            }

            Ed& fenv (int partial, int depth, int a, int d, int s, int r)
            {
                p (partial, FenvDepth, depth);
                p (partial, FenvL0, 0);   p (partial, FenvT1, a); p (partial, FenvL1, 1023);
                p (partial, FenvT2, d);   p (partial, FenvL2, s);
                p (partial, FenvT3, 0);   p (partial, FenvL3, s);
                p (partial, FenvT4, r);   p (partial, FenvL4, 0);
                return *this;
            }

            Ed& lfo1 (int partial, int wave, int rate, int pitch, int filter, int amp = 0)
            {
                p (partial, L1Wave, wave); p (partial, L1Rate, rate);
                p (partial, L1Pitch, pitch); p (partial, L1Filter, filter); p (partial, L1Amp, amp);
                return *this;
            }

            Ed& lfo1Sync (int partial, int wave, int note, int pitch, int filter, int amp = 0)
            {
                p (partial, L1Wave, wave); p (partial, L1Sync, 1); p (partial, L1Note, note);
                p (partial, L1Pitch, pitch); p (partial, L1Filter, filter); p (partial, L1Amp, amp);
                return *this;
            }

            Ed& mfx (int type, std::initializer_list<std::pair<int, int>> values = {})
            {
                Mfx::setType (t.mfx, type);
                for (auto& [i, v] : values) Mfx::setParam (t.mfx, i, v);
                return *this;
            }

            Ed& steps (int partial, int note, int filter, int amp, std::initializer_list<int> values, int curve = 0)
            {
                p (partial, S1Len, (int) values.size()); p (partial, S1Note, note);
                p (partial, S1Filter, filter); p (partial, S1Amp, amp); p (partial, S1Curve, curve);
                int i = 0;
                for (int v : values) p (partial, S1V0 + i++, v);
                return *this;
            }
        };

        struct Preset
        {
            const char* name;
            const char* category;
            void (*build) (Ed&);
        };

        // note : index des valeurs de note (noteValueNames) : 2 = 1/16, 5 = 1/8, 8 = 1/4, 11 = 1/2

        const Preset presets[] =
        {
            // ------------------------------------------------------------ BASS
            { "ACID BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1).c (ToneP::PortaSw, 1).c (ToneP::PortaTime, 180);
                e.va (0, WSaw).vcf (0, VcfM, 380, 760).fenv (0, 42, 0, 330, 0, 200).amp (0, 0, 420, 820, 120);
                e.mfx (Mfx::Overdrive, { { 0, 45 }, { 1, 80 } });
            } },
            { "SUB BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1);
                e.va (0, WSin).flt (0, FLpf, 700, 0).amp (0, 0, 600, 1023, 160);
                e.va (1, WTri).p (1, Coarse, 12).p (1, AmpLevel, 40).flt (1, FLpf, 600, 0).amp (1, 0, 600, 1023, 160);
            } },
            { "REESE BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1).c (ToneP::UnisonSw, 1).c (ToneP::UnisonSize, 3).c (ToneP::UnisonDetune, 14);
                e.va (0, WSaw).p (0, Fine, -9).vcf (0, VcfJP, 560, 200).amp (0, 0, 500, 1023, 200);
                e.va (1, WSaw).p (1, Fine, 9).vcf (1, VcfJP, 560, 200).amp (1, 0, 500, 1023, 200);
            } },
            { "SYNC BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1).c (ToneP::Struct12, StructSync);
                e.va (0, WSaw).p (0, AmpLevel, 0).amp (0, 0, 500, 1023, 150);
                e.va (1, WSaw).p (1, Coarse, 7).p (1, PenvDepth, 12).p (1, PenvT2, 350).p (1, PenvL2, 0)
                 .flt (1, FLpf, 760, 260).fenv (1, 20, 0, 300, 200, 150).amp (1, 0, 500, 900, 150);
            } },
            { "FM BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1).c (ToneP::Struct12, StructXmod).c (ToneP::Xmod12, 70);
                e.va (0, WSin).p (0, Coarse, 12).p (0, AmpLevel, 0).amp (0, 0, 280, 300, 120);
                e.va (1, WSin).flt (1, FLpf, 900, 0).amp (1, 0, 500, 900, 140);
            } },
            { "PLUCK BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::Octave, -1);
                e.va (0, WSqr, 30).vcf (0, VcfP, 300, 400).fenv (0, 50, 0, 220, 0, 120).amp (0, 0, 380, 0, 140);
            } },
            { "WOBBLE BASS", "BASS", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Octave, -1);
                e.va (0, WSaw).vcf (0, VcfM, 360, 620).lfo1Sync (0, LTri, 5, 0, 45).amp (0, 0, 500, 1023, 140);
                e.va (1, WSqr).p (1, Coarse, -12).p (1, AmpLevel, 70).flt (1, FLpf, 520, 0).amp (1, 0, 500, 1023, 140);
                e.mfx (Mfx::Saturator, { { 0, 50 } });
            } },

            // ------------------------------------------------------------ LEAD
            { "SQUARE LEAD", "LEAD", [] (Ed& e) {
                e.va (0, WSqr, 40).p (0, PwmDepth, 40).p (0, L1Rate, 380).flt (0, FLpf, 760, 120).amp (0, 0, 500, 1023, 320);
            } },
            { "SAW LEAD", "LEAD", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::PortaSw, 1).c (ToneP::PortaTime, 220);
                e.va (0, WSaw).p (0, L1Delay, 500).lfo1 (0, LSin, 560, 6, 0).vcf (0, VcfJP, 740, 300).amp (0, 0, 500, 1023, 300);
                e.va (1, WSaw).p (1, Fine, 7).vcf (1, VcfJP, 740, 300).p (1, L1Delay, 500).lfo1 (1, LSin, 560, 6, 0).amp (1, 0, 500, 1023, 300);
            } },
            { "SYNC LEAD", "LEAD", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::Struct12, StructSync);
                e.va (0, WSaw).p (0, AmpLevel, 0).amp (0, 0, 500, 1023, 280);
                e.va (1, WSaw).p (1, Coarse, 12).p (1, PenvDepth, 12).p (1, PenvL1, 300).p (1, PenvT2, 600).p (1, PenvL2, -100)
                 .p (1, PenvL3, -100).flt (1, FLpf, 820, 200).amp (1, 0, 500, 1023, 280);
                e.mfx (Mfx::Distortion, { { 0, 40 }, { 1, 70 } });
            } },
            { "RING LEAD", "LEAD", [] (Ed& e) {
                e.c (ToneP::Struct12, StructRing).c (ToneP::Ring12, 110);
                e.va (0, WSqr).amp (0, 0, 500, 1023, 280);
                e.va (1, WSaw).p (1, Coarse, 19).p (1, Fine, 8).flt (1, FLpf, 780, 150).amp (1, 0, 500, 1023, 280);
            } },
            { "SUPERSAW LEAD", "LEAD", [] (Ed& e) {
                e.on (0).p (0, OscType, OscSuperSaw).p (0, SsawDetune, 70).flt (0, FLpf, 820, 160).amp (0, 0, 500, 1023, 340);
            } },
            { "WHISTLE", "LEAD", [] (Ed& e) {
                e.c (ToneP::MonoPoly, 0).c (ToneP::PortaSw, 1).c (ToneP::PortaTime, 300).c (ToneP::Octave, 1);
                e.va (0, WSin).p (0, L1Delay, 400).lfo1 (0, LSin, 600, 8, 0).flt (0, FOff, 1023, 0).amp (0, 120, 500, 1023, 360);
            } },
            { "CHIP LEAD", "LEAD", [] (Ed& e) {
                e.va (0, WSqr, 90).flt (0, FOff, 1023, 0).amp (0, 0, 250, 800, 120);
                e.steps (0, 2, 0, 0, { 0, 12, 21, 36 });   // petit arpege : 0, +4, +7, +12 demi-tons
                e.p (0, S1Pitch, 63);
                e.mfx (Mfx::BitCrusher, { { 0, 40 }, { 1, 10 } });
            } },

            // ------------------------------------------------------------ PAD
            { "WARM PAD", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 85);
                e.va (0, WSaw).vcf (0, VcfJP, 600, 120).lfo1 (0, LTri, 300, 0, 6).amp (0, 560, 600, 900, 640);
                e.va (1, WSqr, 50).p (1, PwmDepth, 60).p (1, Fine, 6).p (1, AmpLevel, 80).vcf (1, VcfJP, 600, 120).amp (1, 560, 600, 900, 640);
            } },
            { "SUPERSAW PAD", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 80);
                e.on (0).p (0, OscType, OscSuperSaw).p (0, SsawDetune, 90).flt (0, FLpf, 640, 100).amp (0, 600, 600, 1000, 700);
            } },
            { "PWM STRINGS", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 85);
                e.va (0, WSqr, 30).p (0, PwmDepth, 90).p (0, L1Rate, 420).flt (0, FLpf, 700, 60).amp (0, 480, 600, 1000, 560);
                e.va (1, WSqr, 30).p (1, PwmDepth, 90).p (1, L1Rate, 460).p (1, Fine, -7).flt (1, FLpf, 700, 60).amp (1, 480, 600, 1000, 560);
            } },
            { "NOISE PAD", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 80);
                e.on (0).p (0, OscType, OscNoise).flt (0, FBpf, 560, 600).lfo1 (0, LRnd, 260, 0, 20).amp (0, 700, 600, 1000, 700);
                e.va (1, WSin).p (1, AmpLevel, 70).amp (1, 600, 600, 1000, 700);
            } },
            { "STEP PAD", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 85);
                e.va (0, WSaw).vcf (0, VcfM, 420, 520).amp (0, 300, 600, 1000, 500);
                e.steps (0, 2, 50, 0, { 60, 10, 40, -20, 72, 0, 30, -40 });
            } },
            { "DARK DRONE", "PAD", [] (Ed& e) {
                e.c (ToneP::Level, 85).c (ToneP::AnalogFeel, 80);
                e.va (0, WSaw).p (0, Coarse, -12).vcf (0, VcfM, 380, 500).lfo1 (0, LSin, 120, 0, 18).amp (0, 700, 600, 1023, 800);
                e.va (1, WSaw).p (1, Fine, 11).vcf (1, VcfM, 380, 500).lfo1 (1, LSin, 140, 0, 18).amp (1, 700, 600, 1023, 800);
                e.va (2, WSqr).p (2, Coarse, 7).p (2, AmpLevel, 50).flt (2, FLpf, 500, 0).amp (2, 800, 600, 1023, 800);
                e.mfx (Mfx::TapeEcho, { { 5, 45 } });
            } },

            // ------------------------------------------------------------ KEYS / PLUCK
            { "PLUCK", "KEYS", [] (Ed& e) {
                e.va (0, WSaw).flt (0, FLpf, 400, 300, Slope24).fenv (0, 48, 0, 260, 0, 160).amp (0, 0, 420, 0, 300);
                e.va (1, WSqr, 20).p (1, Coarse, 12).p (1, AmpLevel, 50).flt (1, FLpf, 400, 300).fenv (1, 40, 0, 200, 0, 160).amp (1, 0, 300, 0, 260);
            } },
            { "JUNO KEYS", "KEYS", [] (Ed& e) {
                e.va (0, WJuno, 40).p (0, PwmDepth, 30).vcf (0, VcfJP, 560, 160).fenv (0, 26, 0, 420, 300, 300).amp (0, 0, 500, 700, 360);
            } },
            { "BELL", "KEYS", [] (Ed& e) {
                e.c (ToneP::Struct12, StructRing).c (ToneP::Ring12, 100);
                e.va (0, WSin).amp (0, 0, 700, 0, 600);
                e.va (1, WSin).p (1, Coarse, 26).p (1, Fine, 10).flt (1, FOff, 1023, 0).amp (1, 0, 700, 0, 600);
                e.va (2, WSin).p (2, Coarse, 12).p (2, AmpLevel, 60).amp (2, 0, 800, 0, 700);
            } },
            { "ORGAN", "KEYS", [] (Ed& e) {
                e.va (0, WSin2).flt (0, FOff, 1023, 0).amp (0, 0, 300, 1023, 120);
                e.va (1, WSin).p (1, Coarse, 12).p (1, AmpLevel, 80).flt (1, FOff, 1023, 0).amp (1, 0, 300, 1023, 120);
                e.va (2, WSin).p (2, Coarse, 19).p (2, AmpLevel, 50).flt (2, FOff, 1023, 0).amp (2, 0, 300, 1023, 120);
                e.p (0, L1Rate, 640).p (0, L1Amp, 8);
            } },
            { "MARIMBA", "KEYS", [] (Ed& e) {
                e.va (0, WSin).flt (0, FOff, 1023, 0).amp (0, 0, 360, 0, 280);
                e.va (1, WTri).p (1, Coarse, 24).p (1, AmpLevel, 45).flt (1, FOff, 1023, 0).amp (1, 0, 160, 0, 120);
            } },

            // ------------------------------------------------------------ FX
            { "ZAP", "FX", [] (Ed& e) {
                e.va (0, WSqr).p (0, PenvDepth, 12).p (0, PenvL0, 511).p (0, PenvT1, 0).p (0, PenvL1, 511)
                 .p (0, PenvT2, 160).p (0, PenvL2, -511).p (0, PenvL3, -511).flt (0, FLpf, 900, 200).amp (0, 0, 250, 0, 100);
            } },
            { "LASER", "FX", [] (Ed& e) {
                e.c (ToneP::Struct12, StructXmod).c (ToneP::Xmod12, 90);
                e.va (0, WSin).p (0, AmpLevel, 0).p (0, PenvDepth, 12).p (0, PenvL0, 511).p (0, PenvL1, 511).p (0, PenvT2, 300)
                 .p (0, PenvL2, -400).p (0, PenvL3, -400).amp (0, 0, 400, 0, 150);
                e.va (1, WSaw).flt (1, FLpf, 860, 400).amp (1, 0, 400, 0, 150);
                e.mfx (Mfx::Delay, { { 3, 55 }, { 5, 40 } });
            } },
            { "RISER", "FX", [] (Ed& e) {
                e.on (0).p (0, OscType, OscNoise).flt (0, FBpf, 300, 500).fenv (0, 63, 760, 0, 1023, 300).amp (0, 700, 0, 1023, 300);
                e.va (1, WSaw).p (1, PenvDepth, 12).p (1, PenvL0, -511).p (1, PenvT1, 760).p (1, PenvL1, 300).p (1, PenvL2, 300)
                 .p (1, PenvL3, 300).p (1, AmpLevel, 60).flt (1, FLpf, 500, 200).fenv (1, 40, 760, 0, 1023, 300).amp (1, 700, 0, 1023, 300);
            } },
            { "GATED CHORD", "FX", [] (Ed& e) {
                e.on (0).p (0, OscType, OscSuperSaw).p (0, SsawDetune, 60).flt (0, FLpf, 700, 150).amp (0, 0, 500, 1023, 200);
                e.steps (0, 2, 0, 63, { 72, -72, 72, 72, -72, 72, -72, 72 });
            } },
            { "INIT TONE", "INIT", [] (Ed&) {} },
        };


        // ------------------------------------------------------------------ banque etendue
        // Sons simples decrits par une ligne : oscillateurs, filtre, enveloppes, LFO, effet.
        //  w : forme (0 SAW 1 SQR 2 TRI 3 SIN 4 RAMP 5 JUNO 6 TRI2 7 TRI3 8 SIN2, 10 SUPERSAW, 11 NOISE), -1 = aucun
        //  f : filtre  L/B/H = TVF LPF/BPF/HPF, J/M/P = VCF JP/M/P, - = sans
        struct Recipe
        {
            const char* name; const char* cat;
            int w1, w2, c2, f2;
            char f; int cut, res, fenv, fdec;
            int a, d, s, r;
            int mono, oct;
            int lfoRate, lfoPitch, lfoFilter, lfoAmp;
            int uni, mfx, m0;
        };

        const Recipe recipes[] =
        {
            // name              cat        w1  w2  c2   f2  f    cut  res fenv fdec   A    D     S    R   mono oct  lfoR lP lF lA  uni mfx                   m0
            { "DEEP SUB",       "BASS",     3, -1,   0,  0, 'L', 500,   0,  0,   0,   0,  600, 1023, 150, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "808 BASS",       "BASS",     3,  2,  12,  0, 'L', 600,   0,  0,   0,   0,  760,    0, 500, 1, -1,   0, 0, 0, 0,  0, Mfx::Saturator,       40 },
            { "MOOG BASS",      "BASS",     0,  1, -12,  0, 'M', 420, 500, 40, 300,   0,  450,  800, 120, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "DIRTY BASS",     "BASS",     0,  0,   0,  8, 'J', 520, 300, 30, 350,   0,  500, 1023, 150, 1, -1,   0, 0, 0, 0,  0, Mfx::Distortion,      50 },
            { "SQUARE BASS",    "BASS",     1, -1,   0,  0, 'P', 480, 300, 30, 280,   0,  500,  900, 120, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "BUZZ BASS",      "BASS",     4, -1,   0,  0, 'M', 350, 700, 45, 250,   0,  500,  900, 120, 1, -1,   0, 0, 0, 0,  0, Mfx::Fuzz,            60 },
            { "HOLLOW BASS",    "BASS",     2,  1,  12,  0, 'L', 600, 200, 20, 300,   0,  500,  900, 150, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "RUBBER BASS",    "BASS",     0, -1,   0,  0, 'M', 300, 600, 55, 180,   0,  300,  600, 100, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "DUB BASS",       "BASS",     3,  2,  12,  0, 'L', 450, 100, 10, 300,   0,  600,  900, 200, 1, -1,   0, 0, 0, 0,  0, Mfx::TapeEcho,        35 },
            { "INDUS BASS",     "BASS",     0,  0, -12, 15, 'J', 500, 600, 40, 300,   0,  500, 1023, 150, 1, -1,   0, 0, 0, 0,  0, Mfx::HmsDistortion,   80 },
            { "TECHNO BASS",    "BASS",     1, -1,   0,  0, 'M', 380, 650, 50, 220,   0,  350,  500, 100, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "GROWL BASS",     "BASS",     0,  1,   0,  6, 'M', 400, 750, 20, 300,   0,  500, 1023, 150, 1, -1, 600, 0,30, 0,  0, Mfx::Saturator,       70 },
            { "ACID SQUARE",    "BASS",     1, -1,   0,  0, 'M', 330, 800, 50, 300,   0,  420,  800, 120, 1, -1,   0, 0, 0, 0,  0, Mfx::Overdrive,       60 },
            { "SOFT BASS",      "BASS",     2, -1,   0,  0, 'L', 500,   0, 10, 400,  20,  600,  900, 150, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },
            { "FAT BASS",       "BASS",     0, -1,   0,  0, 'J', 600, 200, 25, 300,   0,  500, 1023, 160, 1, -1,   0, 0, 0, 0,  3, -1,                    0 },
            { "PULSE BASS",     "BASS",     1,  2, -12,  0, 'P', 450, 400, 35, 200,   0,  400,  700, 120, 1, -1,   0, 0, 0, 0,  0, -1,                    0 },

            { "MONO LEAD",      "LEAD",     0, -1,   0,  0, 'M', 650, 300, 20, 400,   0,  500, 1023, 250, 1,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SOFT LEAD",      "LEAD",     2,  3,  12,  0, 'L', 700, 100,  0,   0,  80,  500, 1023, 350, 1,  0, 560, 5, 0, 0,  0, Mfx::Delay,            30 },
            { "SCREAM LEAD",    "LEAD",     0,  1,   0, 10, 'J', 760, 500, 20, 400,   0,  500, 1023, 250, 1,  0, 600, 4, 0, 0,  0, Mfx::Distortion,      70 },
            { "FIFTH LEAD",     "LEAD",     0,  0,   7,  0, 'J', 700, 250, 20, 400,   0,  500, 1023, 280, 1,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "OCTAVE LEAD",    "LEAD",     1,  0,  12,  0, 'L', 720, 200, 15, 400,   0,  500, 1023, 280, 1,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "VIBRATO LEAD",   "LEAD",     1, -1,   0,  0, 'L', 750, 150,  0,   0,   0,  500, 1023, 300, 1,  0, 580,10, 0, 0,  0, -1,                    0 },
            { "BRIGHT SAW",     "LEAD",     0,  0,   0,  7, '-',1023,   0,  0,   0,   0,  500, 1023, 280, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SINE LEAD",      "LEAD",     3, -1,   0,  0, '-',1023,   0,  0,   0,  40,  500, 1023, 300, 1,  1, 560, 6, 0, 0,  0, Mfx::TapeEcho,        30 },
            { "TRI LEAD",       "LEAD",     2, -1,   0,  0, 'L', 800,   0,  0,   0,   0,  500, 1023, 280, 1,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "HOOVER",         "LEAD",    10,  0, -12,  0, 'L', 760, 200, 30, 500, 120,  500, 1023, 300, 1,  0, 300,12, 0, 0,  0, Mfx::Saturator,       50 },
            { "BUZZ LEAD",      "LEAD",     4,  4,   0, 12, 'M', 620, 400, 30, 400,   0,  500, 1023, 250, 1,  0,   0, 0, 0, 0,  0, Mfx::Fuzz,            50 },
            { "DETUNE LEAD",    "LEAD",     0,  0,   0, 14, 'J', 700, 200,  0,   0,   0,  500, 1023, 300, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "NASAL LEAD",     "LEAD",     0, -1,   0,  0, 'B', 620, 600,  0,   0,   0,  500, 1023, 280, 1,  0, 400, 0,10, 0,  0, -1,                    0 },
            { "CRUSH LEAD",     "LEAD",     1, -1,   0,  0, 'L', 800, 200,  0,   0,   0,  500, 1023, 250, 1,  0,   0, 0, 0, 0,  0, Mfx::BitCrusher,      70 },
            { "ECHO LEAD",      "LEAD",     5, -1,   0,  0, 'J', 680, 200, 15, 400,   0,  500, 1023, 300, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            55 },
            { "JUNO LEAD",      "LEAD",     5,  1,  12,  0, 'J', 650, 300, 20, 450,   0,  500, 1023, 300, 1,  0, 540, 5, 0, 0,  0, -1,                    0 },

            { "SOFT PAD",       "PAD",      2,  3,  12,  0, 'L', 600,  60,  0,   0, 600,  600, 1000, 650, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "DARK PAD",       "PAD",      0,  0,   0,  9, 'M', 360, 300, 10, 700, 650,  600, 1000, 700, 0, -1, 140, 0,10, 0,  0, -1,                    0 },
            { "GLASS PAD",      "PAD",      3,  2,  19,  0, '-',1023,   0,  0,   0, 500,  600, 1000, 650, 0,  0, 300, 0, 0, 6,  0, Mfx::Delay,            35 },
            { "SWEEP PAD",      "PAD",      0,  0,   0,  8, 'J', 380, 500,  0,   0, 600,  600, 1000, 650, 0,  0, 120, 0,40, 0,  0, -1,                    0 },
            { "AIR PAD",        "PAD",     11,  3,   0,  0, 'B', 700, 300,  0,   0, 700,  600, 1000, 700, 0,  0, 200, 0,15, 0,  0, -1,                    0 },
            { "STRING PAD",     "PAD",      0,  0,   0,  8, 'L', 620, 100,  0,   0, 500,  600, 1000, 600, 0,  0, 500, 3, 0, 0,  0, -1,                    0 },
            { "CHOIR PAD",      "PAD",      0,  2,  12,  0, 'B', 560, 400,  0,   0, 600,  600, 1000, 650, 0,  0, 480, 3, 0, 0,  0, -1,                    0 },
            { "LO-FI PAD",      "PAD",      5, -1,   0,  0, 'J', 560, 150,  0,   0, 550,  600, 1000, 600, 0,  0, 260, 2, 0, 0,  0, Mfx::BitCrusher,      40 },
            { "WIDE PAD",       "PAD",      0, -1,   0,  0, 'J', 600, 120,  0,   0, 600,  600, 1000, 650, 0,  0,   0, 0, 0, 0,  4, -1,                    0 },
            { "HALO PAD",       "PAD",     10, -1,   0,  0, 'L', 700, 100,  0,   0, 650,  600, 1000, 750, 0,  0,   0, 0, 0, 0,  0, Mfx::TapeEcho,        45 },
            { "TREMOLO PAD",    "PAD",      1,  0,   0,  7, 'L', 620, 100,  0,   0, 400,  600, 1000, 600, 0,  0, 560, 0, 0,25,  0, -1,                    0 },
            { "SLOW PAD",       "PAD",      0,  2,  -12, 0, 'J', 560, 200,  0,   0, 700,  600, 1000, 800, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "EVOLVE PAD",     "PAD",      4,  1,   7,  0, 'M', 420, 450, 20, 900, 700,  800, 1000, 750, 0,  0,  90, 0,25, 0,  0, Mfx::Delay,            30 },
            { "COLD PAD",       "PAD",      2,  2,  12,  9, 'H', 300, 200,  0,   0, 600,  600, 1000, 650, 0,  0, 200, 0, 0, 0,  0, -1,                    0 },
            { "SPACE PAD",      "PAD",     10,  3, -12,  0, 'L', 640, 150,  0,   0, 700,  600, 1000, 750, 0,  0, 150, 0,12, 0,  0, Mfx::Delay,            50 },
            { "DUST PAD",       "PAD",     11,  0,   0,  0, 'L', 520, 250,  0,   0, 650,  600, 1000, 700, 0,  0, 200, 0, 0, 0,  0, Mfx::LofiCompress,      0 },

            { "E-PIANO",        "KEYS",     3,  3,  12,  4, '-',1023,   0,  0,   0,   0,  650,    0, 450, 0,  0, 560, 0, 0, 8,  0, -1,                    0 },
            { "CLAV",           "KEYS",     1, -1,   0,  0, 'H', 400, 300,  0,   0,   0,  380,    0, 120, 0,  0,   0, 0, 0, 0,  0, Mfx::Overdrive,       30 },
            { "HARPSI",         "KEYS",     0,  1,  12,  0, 'H', 350, 100,  0,   0,   0,  500,    0, 250, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "VIBES",          "KEYS",     3,  3,  24,  0, '-',1023,   0,  0,   0,   0,  700,    0, 600, 0,  0, 520, 0, 0,15,  0, -1,                    0 },
            { "TOY PIANO",      "KEYS",     2,  3,  24,  3, '-',1023,   0,  0,   0,   0,  420,    0, 300, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SOFT KEYS",      "KEYS",     2,  0,  12,  0, 'L', 480, 100, 20, 400,   0,  600,  300, 400, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "STAB",           "KEYS",     0,  0,   0,  7, 'J', 500, 300, 40, 250,   0,  300,    0, 200, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            30 },
            { "HOUSE ORGAN",    "KEYS",     1,  1,  12,  0, 'L', 700, 100,  0,   0,   0,  300, 1023, 120, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "PERC ORGAN",     "KEYS",     8,  3,  19,  0, '-',1023,   0,  0,   0,   0,  400,  700, 120, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "DIGI KEYS",      "KEYS",     7,  6,  12,  0, 'L', 760, 100, 15, 300,   0,  500,  400, 300, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "MUTED KEYS",     "KEYS",     1,  2,  12,  0, 'L', 380, 100, 25, 200,   0,  250,    0, 150, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "CHORD STAB",     "KEYS",    10, -1,   0,  0, 'L', 560, 200, 35, 280,   0,  320,    0, 220, 0,  0,   0, 0, 0, 0,  0, Mfx::TapeEcho,        35 },

            { "SAW PLUCK",      "PLUCK",    0, -1,   0,  0, 'L', 380, 250, 50, 220,   0,  380,    0, 260, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SQUARE PLUCK",   "PLUCK",    1, -1,   0,  0, 'P', 360, 300, 45, 200,   0,  360,    0, 240, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SINE PLUCK",     "PLUCK",    3,  3,  12,  0, '-',1023,   0,  0,   0,   0,  320,    0, 260, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            35 },
            { "KALIMBA",        "PLUCK",    3,  2,  28,  0, '-',1023,   0,  0,   0,   0,  420,    0, 360, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "HARP PLUCK",     "PLUCK",    2,  0,  12,  0, 'L', 520, 100, 30, 400,   0,  600,    0, 500, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "PIZZ",           "PLUCK",    0,  0,   0,  6, 'L', 420, 100, 30, 160,   0,  260,    0, 180, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "DIGI PLUCK",     "PLUCK",    7, -1,   0,  0, 'M', 400, 500, 50, 180,   0,  300,    0, 200, 0,  0,   0, 0, 0, 0,  0, Mfx::BitCrusher,      30 },
            { "RESO PLUCK",     "PLUCK",    0, -1,   0,  0, 'M', 320, 850, 55, 240,   0,  360,    0, 240, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "DUB PLUCK",      "PLUCK",    1,  2,  12,  0, 'L', 420, 200, 40, 220,   0,  300,    0, 220, 0,  0,   0, 0, 0, 0,  0, Mfx::TapeEcho,        50 },
            { "WOOD PLUCK",     "PLUCK",    2,  3,  19,  0, 'L', 720, 300, 20, 250,   0,  320,    0, 220, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },

            { "STRINGS",        "STRINGS",  0,  0,   0,  9, 'L', 640,  80,  0,   0, 420,  600, 1000, 550, 0,  0, 520, 3, 0, 0,  0, -1,                    0 },
            { "SLOW STRINGS",   "STRINGS",  0,  0,  12,  6, 'L', 560,  80,  0,   0, 750,  600, 1000, 700, 0,  0, 500, 3, 0, 0,  0, -1,                    0 },
            { "BRASS",          "STRINGS",  0,  0,   0,  7, 'J', 420, 200, 35, 450, 120,  600,  900, 300, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SOFT BRASS",     "STRINGS",  0,  1,   0,  0, 'L', 450, 100, 25, 500, 200,  600,  900, 350, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SYNTH BRASS",    "STRINGS",  5,  0,   0,  8, 'J', 400, 300, 45, 400,  60,  600,  850, 300, 0,  0,   0, 0, 0, 0,  2, -1,                    0 },
            { "ORCH HIT",       "STRINGS", 10,  0, -12,  0, 'L', 700, 100, 30, 200,   0,  300,    0, 250, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },

            { "SINE BELL",      "BELL",     3,  3,  24,  7, '-',1023,   0,  0,   0,   0,  750,    0, 700, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            30 },
            { "CRYSTAL",        "BELL",     3,  2,  31,  0, '-',1023,   0,  0,   0,   0,  700,    0, 650, 0,  1,   0, 0, 0, 0,  0, Mfx::TapeEcho,        40 },
            { "GAMELAN",        "BELL",     2,  3,  15,  0, 'B', 700, 200,  0,   0,   0,  600,    0, 550, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "CHIME",          "BELL",     3,  3,  19, 10, '-',1023,   0,  0,   0,   0,  800,    0, 800, 0,  1,   0, 0, 0, 0,  0, -1,                    0 },
            { "GLOCK",          "BELL",     2,  3,  24,  0, '-',1023,   0,  0,   0,   0,  500,    0, 400, 0,  1,   0, 0, 0, 0,  0, -1,                    0 },
            { "METAL BELL",     "BELL",     1,  1,  18, 20, 'B', 640, 400,  0,   0,   0,  650,    0, 600, 0,  0,   0, 0, 0, 0,  0, Mfx::RingMod,         40 },

            { "SEQ SAW",        "SEQ",      0, -1,   0,  0, 'J', 420, 400, 45, 180,   0,  220,    0, 150, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            30 },
            { "SEQ SQUARE",     "SEQ",      1, -1,   0,  0, 'P', 400, 400, 45, 160,   0,  200,    0, 140, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SEQ ACID",       "SEQ",      0, -1,   0,  0, 'M', 300, 850, 55, 200,   0,  300,  400, 100, 1, -1,   0, 0, 0, 0,  0, Mfx::Overdrive,       50 },
            { "SEQ BLIP",       "SEQ",      3, -1,   0,  0, '-',1023,   0,  0,   0,   0,  120,    0, 100, 0,  1,   0, 0, 0, 0,  0, -1,                    0 },
            { "SEQ PERC",       "SEQ",     11,  3,   0,  0, 'B', 600, 500, 40, 100,   0,  150,    0, 100, 0,  0,   0, 0, 0, 0,  0, -1,                    0 },
            { "SEQ CRUSH",      "SEQ",      1,  0,  12,  0, 'L', 600, 300, 30, 180,   0,  220,    0, 150, 0,  0,   0, 0, 0, 0,  0, Mfx::BitCrusher,      60 },
            { "SEQ DELAY",      "SEQ",      0, -1,   0,  0, 'L', 640, 300, 40, 300,   0,  380,    0, 260, 0,  0,   0, 0, 0, 0,  0, Mfx::Delay,            60 },
            { "SEQ GATE",       "SEQ",     10, -1,   0,  0, 'L', 620, 200,  0,   0,   0,  500, 1023, 200, 0,  0, 760, 0, 0,60,  0, -1,                    0 },

            { "NOISE SWEEP",    "FX",      11, -1,   0,  0, 'B', 300, 700,  0,   0, 300,  600, 1023, 500, 0,  0,  90, 0,60, 0,  0, -1,                    0 },
            { "WIND",           "FX",      11, -1,   0,  0, 'L', 500, 500,  0,   0, 600,  600, 1023, 700, 0,  0, 120, 0,35,10,  0, -1,                    0 },
            { "DRONE NOISE",    "FX",      11,  0, -24,  0, 'M', 400, 600,  0,   0, 500,  600, 1023, 700, 0,  0, 100, 0,20, 0,  0, Mfx::TapeEcho,        40 },
            { "SIREN",          "FX",       1, -1,   0,  0, 'L', 800, 100,  0,   0,   0,  500, 1023, 300, 1,  0, 380,63, 0, 0,  0, -1,                    0 },
            { "SCI-FI",         "FX",       3,  1,  13,  0, 'B', 650, 600,  0,   0,   0,  500, 1023, 400, 0,  0, 700,30,30, 0,  0, Mfx::Delay,            45 },
            { "BLEEPS",         "FX",       1,  3,  31,  0, '-',1023,   0,  0,   0,   0,  100,    0,  80, 0,  1, 820,40, 0, 0,  0, Mfx::BitCrusher,      50 },
            { "STATIC",         "FX",      11, -1,   0,  0, 'H', 600, 200,  0,   0,   0,  500, 1023, 200, 0,  0,   0, 0, 0, 0,  0, Mfx::BitCrusher,      90 },
            { "DARK HIT",       "FX",       0, 11, -12,  0, 'M', 500, 400, 40, 400,   0,  700,    0, 600, 0, -1,   0, 0, 0, 0,  0, Mfx::HmsDistortion,   60 },
        };

        void buildRecipe (Ed& e, const Recipe& r)
        {
            e.c (ToneP::Octave, r.oct);
            if (r.mono) e.c (ToneP::MonoPoly, 0);
            if (r.uni > 0) e.c (ToneP::UnisonSw, 1).c (ToneP::UnisonSize, r.uni).c (ToneP::UnisonDetune, 12);

            auto osc = [&] (int p, int w)
            {
                if (w == 10)      e.on (p).p (p, OscType, OscSuperSaw).p (p, SsawDetune, 70);
                else if (w == 11) e.on (p).p (p, OscType, OscNoise);
                else              e.va (p, w);
                switch (r.f)
                {
                    case 'L': e.flt (p, FLpf, r.cut, r.res); break;
                    case 'B': e.flt (p, FBpf, r.cut, r.res); break;
                    case 'H': e.flt (p, FHpf, r.cut, r.res); break;
                    case 'J': e.vcf (p, VcfJP, r.cut, r.res); break;
                    case 'M': e.vcf (p, VcfM, r.cut, r.res); break;
                    case 'P': e.vcf (p, VcfP, r.cut, r.res); break;
                    default:  e.flt (p, FOff, 1023, 0); break;
                }
                if (r.fenv != 0) e.fenv (p, r.fenv, 0, r.fdec, 0, juce::jmax (100, r.r));
                e.amp (p, r.a, r.d, r.s, r.r);
                if (r.lfoRate > 0) e.lfo1 (p, LTri, r.lfoRate, r.lfoPitch, r.lfoFilter, r.lfoAmp);
            };

            osc (0, r.w1);
            if (r.w2 >= 0)
            {
                osc (1, r.w2);
                e.p (1, Coarse, r.c2).p (1, Fine, r.f2).p (1, AmpLevel, 80);
            }

            if (r.mfx >= 0)
            {
                if (r.mfx == Mfx::Delay)         e.mfx (r.mfx, { { 3, 35 }, { 5, r.m0 } });
                else if (r.mfx == Mfx::TapeEcho) e.mfx (r.mfx, { { 5, r.m0 } });
                else if (r.mfx == Mfx::LofiCompress) e.mfx (r.mfx);
                else                             e.mfx (r.mfx, { { 0, r.m0 } });
            }
        }

        // banque complete, rangee par categorie (SHIFT + VALUE saute d'une categorie a l'autre)
        struct Entry { const char* name; const char* cat; const Preset* preset; const Recipe* recipe; };

        const std::vector<Entry>& bank()
        {
            static const std::vector<Entry> b = []
            {
                std::vector<Entry> v;
                const char* order[] = { "BASS", "LEAD", "PAD", "KEYS", "PLUCK", "STRINGS", "BELL", "SEQ", "FX", "INIT" };
                for (const char* cat : order)
                {
                    const juce::String c (cat);
                    for (const auto& p : presets) if (c == p.category) v.push_back ({ p.name, p.category, &p, nullptr });
                    for (const auto& r : recipes) if (c == r.cat)      v.push_back ({ r.name, r.cat, nullptr, &r });
                }
                return v;
            }();
            return b;
        }
    }

    int numTonePresets() { return (int) bank().size(); }

    const char* tonePresetName (int i)     { return juce::isPositiveAndBelow (i, numTonePresets()) ? bank()[(size_t) i].name : ""; }
    const char* tonePresetCategory (int i) { return juce::isPositiveAndBelow (i, numTonePresets()) ? bank()[(size_t) i].cat : ""; }

    void applyTonePreset (ToneData& tone, int i)
    {
        tone.reset();
        if (! juce::isPositiveAndBelow (i, numTonePresets()))
            return;
        const auto& en = bank()[(size_t) i];
        Ed e { tone };
        if (en.preset != nullptr) en.preset->build (e);
        else                      buildRecipe (e, *en.recipe);
        tone.name = en.name;
    }

    // ================================================================== KITS
    namespace
    {
        // un pad : son du generateur + quelques reglages
        struct Pad { int synth; int coarse = 0; int decay = 1023; int cutoff = 1023; int reso = 0; int level = 100; int pan = 0; int grp = 0; bool reverse = false; };

        struct Kit
        {
            const char* name;
            std::array<Pad, 16> pads;
            int mfx = Mfx::Thru;
            std::vector<std::pair<int, int>> mfxParams;
        };

        // 0 KICK 1 SNARE 2 CLAP 3 CL HAT 4 OP HAT 5 LO TOM 6 HI TOM 7 RIM 8 COWBELL 9 ZAP 10 NOISE 11 BLIP
        // 12 CRASH 13 SHAKER 14 CONGA 15 SUB 808
        const std::vector<Kit>& kits()
        {
            static const std::vector<Kit> k = {
                { "ANKS KIT", {{ {0}, {1}, {2}, {3, 0, 1023, 1023, 0, 100, 12, 1}, {4, 0, 1023, 1023, 0, 100, 12, 1}, {5}, {6}, {7},
                                 {8}, {9}, {10}, {11}, {12, 0, 1023, 1023, 0, 100, -14}, {13, 0, 1023, 1023, 0, 100, 20}, {14}, {15} }} },
                { "808 STYLE", {{ {15, 0, 1023}, {1, 2, 700}, {2, 0, 1023, 900}, {3, -2, 1023, 1023, 0, 90, 10, 1}, {4, -2, 1023, 1023, 0, 90, 10, 1},
                                  {5, -5}, {6, -3}, {7, 0}, {8, 0}, {15, 5, 600}, {14, -3}, {13}, {12, -2, 900}, {0, -4, 500}, {11, -12}, {9, -5} }} },
                { "909 STYLE", {{ {0, 3, 620}, {1, 3, 1023, 1023, 0, 110}, {2, 1}, {3, 1, 1023, 1023, 0, 95, 14, 1}, {4, 1, 1023, 1023, 0, 95, 14, 1},
                                  {5, -2}, {6, 0}, {7, 2}, {12, 0}, {12, 4, 700, 800}, {10, 0, 600}, {8, 2}, {13, 3}, {14, 0}, {0, 0, 1023, 700}, {2, -3, 800} }},
                  Mfx::Saturator, { { 0, 30 } } },
                { "ELECTRO", {{ {0, -2, 700}, {9, 0, 500}, {2, 3}, {3, 4, 1023, 1023, 0, 90, 0, 1}, {4, 4, 1023, 1023, 0, 90, 0, 1}, {9, -7},
                                {9, 5}, {11, 0}, {11, 7}, {11, 12}, {10, 5, 500}, {8, 5}, {15, 7, 700}, {13, 5}, {7, 7}, {12, 7, 500} }},
                  Mfx::Delay, { { 3, 25 }, { 5, 25 } } },
                { "INDUS", {{ {0, -6, 800, 900, 300}, {1, -4, 1023, 800}, {10, -5, 700}, {3, -6, 1023, 1023, 0, 100, 0, 1}, {4, -6, 1023, 1023, 0, 100, 0, 1},
                              {5, -9}, {6, -7}, {7, -5}, {12, -8}, {9, -12}, {10, -10}, {8, -7}, {15, -3}, {13, -8}, {14, -9}, {2, -6} }},
                  Mfx::HmsDistortion, { { 0, 70 }, { 3, 120 } } },
                { "LO-FI", {{ {0, -1, 1023, 700}, {1, -1, 1023, 650}, {2, 0, 1023, 650}, {3, -3, 1023, 600, 0, 100, 0, 1}, {4, -3, 1023, 600, 0, 100, 0, 1},
                              {5, 0, 1023, 650}, {6, 0, 1023, 650}, {7, 0, 1023, 650}, {8, -2, 1023, 600}, {14, 0, 1023, 650}, {13, 0, 1023, 600},
                              {12, -4, 800, 600}, {15, 0, 1023, 650}, {11, -5}, {10, -3, 700, 600}, {9, -9} }},
                  Mfx::BitCrusher, { { 0, 45 }, { 1, 10 } } },
                { "PERCUSSION", {{ {14, -5}, {14, 0}, {14, 5}, {14, 7}, {5, 0}, {6, 0}, {6, 5}, {7, 0}, {8, 0}, {8, 7}, {13, 0}, {13, 5},
                                   {2, 0}, {11, -7}, {0, 2, 500}, {12, 5, 500} }} },
                { "GLITCH", {{ {11, -12}, {11, 0}, {11, 12}, {9, 0}, {9, 12}, {9, -12, 1023, 1023, 0, 100, 0, 0, true}, {10, 0, 300},
                               {10, 12, 200, 1023, 0, 100, 0, 0, true}, {3, 12, 1023, 1023, 0, 100, -30}, {3, 12, 1023, 1023, 0, 100, 30},
                               {7, 12}, {8, 12}, {2, 7, 1023, 1023, 0, 100, 0, 0, true}, {0, 12, 300}, {1, 12, 400}, {4, 7, 1023, 1023, 0, 100, 0, 0, true} }},
                  Mfx::RingMod, { { 0, 80 }, { 1, 40 } } },
                { "MINIMAL", {{ {0, 0, 450}, {7, 0}, {11, -5, 300}, {3, 2, 200, 1023, 0, 90, 0, 1}, {4, 2, 500, 1023, 0, 90, 0, 1}, {7, -5},
                                {7, 5}, {8, -5, 300}, {13, 7, 300}, {10, 10, 150}, {14, 3, 400}, {2, 4, 400}, {11, 5, 200}, {9, 0, 250},
                                {12, 0, 300}, {15, 0, 500} }},
                  Mfx::TapeEcho, { { 5, 30 } } },
            };
            return k;
        }
    }

    int numKitPresets() { return (int) kits().size(); }
    const char* kitPresetName (int i) { return juce::isPositiveAndBelow (i, numKitPresets()) ? kits()[(size_t) i].name : ""; }

    void applyKitPreset (Project& project, int t, int i)
    {
        if (! juce::isPositiveAndBelow (i, numKitPresets())) return;
        const auto& kit = kits()[(size_t) i];
        auto& tr = project.tracks[(size_t) t];
        for (int p = 0; p < kDrumInsts; ++p)
        {
            const auto& pd = kit.pads[(size_t) p];
            project.setSynthDrum (t, p, pd.synth);
            auto& in = tr.insts[(size_t) p];
            in.p.set (drumDefs, DrumP::Coarse, pd.coarse);
            in.p.set (drumDefs, DrumP::AenvD, pd.decay);
            in.p.set (drumDefs, DrumP::Cutoff, pd.cutoff);
            in.p.set (drumDefs, DrumP::Reso, pd.reso);
            in.p.set (drumDefs, DrumP::Level, pd.level);
            in.p.set (drumDefs, DrumP::Pan, pd.pan);
            in.p.set (drumDefs, DrumP::MuteGrp, pd.grp);
            in.layers[0].p.set (layerDefs, LayerP::Reverse, pd.reverse ? 1 : 0);
        }
        Mfx::setType (tr.kitMfx, kit.mfx);
        for (auto& [k, v] : kit.mfxParams) Mfx::setParam (tr.kitMfx, k, v);
        tr.kitName = kit.name;
    }

    int findTonePreset (const juce::String& name)
    {
        for (int i = 0; i < numTonePresets(); ++i)
            if (name == bank()[(size_t) i].name)
                return i;
        return -1;
    }
}
