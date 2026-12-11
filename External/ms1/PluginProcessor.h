#pragma once
#include "TableLab.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "FxRack.h"
#include "Engine.h"
#include "Character.h"

// Déformation de la phase d'un oscillateur ("warp") :
// 0 OFF, 1 BEND+, 2 BEND-, 3 SYNC, 4 MIRROR, 5 ASYM, 6 FLIP, 7 QUANT, 8 PWM, 9 WOBBLE
inline double warpPhase (int mode, float amount, double p) noexcept
{
    if (mode <= 0 || amount <= 0.0001f)
        return p;

    const double w = (double) amount;

    switch (mode)
    {
        case 1:                                  // BEND+ : on s'attarde au début du cycle (courbe puissance, jusqu'à p^5)
            return std::pow (p, 1.0 + 4.0 * w);
        case 2:                                  // BEND- : on s'attarde à la fin du cycle
            return 1.0 - std::pow (1.0 - p, 1.0 + 4.0 * w);
        case 3:                                  // SYNC : le cycle se répète plus vite
        {
            const double t = p * (1.0 + 7.0 * w);
            return t - std::floor (t);
        }
        case 4:                                  // MIRROR : le cycle est replié en miroir
        {
            const double t = p * (1.0 + 3.0 * w);
            const double f = t - std::floor (t);
            return 1.0 - std::abs (2.0 * f - 1.0);
        }
        case 5:                                  // ASYM : la première moitié s'étire, la seconde se comprime
        {
            const double b = 0.5 + 0.45 * w;
            return p < 0.5 ? p * 2.0 * b : b + (p - 0.5) * 2.0 * (1.0 - b);
        }
        case 6:                                  // FLIP : la fin du cycle est lue à l'envers
        {
            const double t = 1.0 - 0.5 * w;
            return p < t ? p : 2.0 * t - p;
        }
        case 7:                                  // QUANT : la phase est quantifiée en marches (son crunchy)
        {
            const double n = 2.0 + 126.0 * (1.0 - w) * (1.0 - w);
            return std::floor (p * n) / n;
        }
        case 8:                                  // PWM : le point milieu du cycle se déplace (largeur d'impulsion)
        {
            const double d = 0.5 - 0.45 * w;
            return p < d ? p * 0.5 / d : 0.5 + (p - d) * 0.5 / (1.0 - d);
        }
        case 9:                                  // WOBBLE : la phase ondule (effet vocal / métallique)
        {
            const double t = p + 0.08 * w * std::sin (p * 4.0 * juce::MathConstants<double>::pi);
            return t - std::floor (t);
        }
        default:
            return p;
    }
}

// Niveau de mip supplémentaire selon le warp : le warp étire le spectre, on retire donc des harmoniques à la source
// pour que le contenu déformé ne dépasse pas Nyquist (réduit le repliement sans suréchantillonner davantage).
inline int warpMipExtra (int mode, float amount) noexcept
{
    if (mode <= 0 || amount <= 0.05f)
        return 0;
    // unites : demi-octaves ; la phase deformee accelere la lecture de la table de ce facteur
    switch (mode)
    {
        case 3:  return (int) std::ceil (2.0f * std::log2 (1.0f + 7.0f * amount));     // SYNC : x(1+7w)
        case 4:  return (int) std::ceil (2.0f * std::log2 (1.0f + 3.0f * amount));     // MIRROR : x(1+3w)
        case 7:  case 6:  return amount > 0.3f ? 2 : 0;                                // QUANT, FLIP : marches et cassures
        case 1:  case 2:  return (int) std::ceil (2.0f * std::log2 (1.0f + 4.0f * amount));   // BEND : pente raide
        default: return 0;
    }
}

// Courbes de réponse d'une route de la matrice : 0 LIN, 1 DOUX (plafond 80 %), 2 FIN DEBUT, 3 FIN MILIEU, 4 FIN FIN, 5-7 ETAGE 1/2/3
// ETAGE : 3 couches qui s'ouvrent à tour de rôle (1,2,3,1,2,3,1,2,3). La 1re moitié de la course n'ouvre que 30 % du total,
// les 15 derniers % sont réservés (plafond 85 %). Chaque marche est lissée pour éviter les craquements.
inline float shapeCurveUnit (int c, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);
    switch (c)
    {
        case 1:  return 0.8f * std::pow (x, 1.4f);
        case 2:  return x * x;
        case 3:  { const float u = 2.0f * x - 1.0f; return 0.5f + 0.5f * (u < 0.0f ? -1.0f : 1.0f) * std::pow (std::abs (u), 1.8f); }
        case 4:  return 1.0f - (1.0f - x) * (1.0f - x);
        case 5: case 6: case 7:
        {
            const float total = x <= 0.5f ? 0.6f * x : 0.3f + (x - 0.5f) * 1.1f;      // 0..0.85
            const float t = total * 9.0f;
            const int layer = c - 5;
            float sum = 0.0f;
            for (int r = 0; r < 3; ++r)
            {
                const float u = juce::jlimit (0.0f, 1.0f, t - (float) (3 * r + layer));
                sum += u * u * (3.0f - 2.0f * u);
            }
            return sum / 3.0f;
        }
        default: return x;
    }
}
inline float shapeCurve (int c, float v) noexcept
{
    if (c <= 0)
        return v;
    return v < 0.0f ? -shapeCurveUnit (c, -v) : shapeCurveUnit (c, v);
}

// Distorsion : 0 SOFT, 1 HARD, 2 FOLD, 3 CRUSH, 4 ASYM. amt : 0..1
inline float distShape (int type, float amt, float x) noexcept
{
    const float g = std::exp2 (amt * 5.0f);                       // gain de 1 à 32
    switch (type)
    {
        case 0:  return std::tanh (g * x) * 0.9f;                                         // saturation douce
        case 1:  return juce::jlimit (-1.0f, 1.0f, g * x) * 0.8f;                         // écrêtage dur
        case 2:  return std::sin (g * x * 1.5707963f) * 0.9f;                             // repli d'onde
        case 3:                                                                           // bitcrusher (la réduction de fréquence est faite par la voix)
        {
            const float levels = std::exp2 (14.0f - amt * 12.0f);
            return std::round (x * levels) / levels;
        }
        default:                                                                          // asymétrique : harmoniques paires
        {
            const float b = 0.6f * amt;
            return (std::tanh (g * x + b) - std::tanh (b)) * 0.9f;
        }
    }
}

// Primitive (antiderivee) de distShape pour l'antialiasing ADAA (types 0, 1, 2 et 4 ; le type 3 n'en a pas)
inline float distAntiderivative (int type, float amt, float x) noexcept
{
    const float g = std::exp2 (amt * 5.0f);
    switch (type)
    {
        case 0:  return 0.9f * ms::logCosh (g * x) / g;
        case 1:
        {
            const float ax = std::fabs (x);
            return 0.8f * (ax <= 1.0f / g ? 0.5f * g * x * x : ax - 0.5f / g);
        }
        case 2:  return -0.9f * std::cos (g * x * 1.5707963f) / (g * 1.5707963f);
        default:
        {
            const float b = 0.6f * amt;
            return 0.9f * (ms::logCosh (g * x + b) / g - std::tanh (b) * x);
        }
    }
}

// Coefficients d'une bande d'EQ : 0 COUPE-BAS, 1 SHELF GRAVE, 2 CLOCHE, 3 SHELF AIGU, 4 COUPE-HAUT
inline juce::dsp::IIR::Coefficients<float>::Ptr makeEqCoefficients (int type, double sampleRate, float freq, float gainDb, float q)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const double f = juce::jlimit (20.0, sampleRate * 0.45, (double) freq);
    const float qq = juce::jlimit (0.1f, 10.0f, q);
    const float g = juce::Decibels::decibelsToGain (gainDb);

    switch (type)
    {
        case 0:  return C::makeHighPass (sampleRate, f, qq);
        case 1:  return C::makeLowShelf (sampleRate, f, qq, g);
        case 3:  return C::makeHighShelf (sampleRate, f, qq, g);
        case 4:  return C::makeLowPass (sampleRate, f, qq);
        default: return C::makePeakFilter (sampleRate, f, qq, g);
    }
}

//==============================================================================
// Banque de wavetables : 8 formes d'onde ("frames"), chacune stockée en
// 10 versions limitées en bande (une par octave) pour éviter le repliement.
class WavetableBank
{
public:
    static constexpr int tableSize = 2048;
    static constexpr int numClassic = 41;        // 8 wavetables « classiques » calculées (8 formes d'onde chacune) ...
    static constexpr int numFrames = 32;
    static constexpr int numAkwf = 16;          // ... + 16 wavetables riches (jusqu'à 64 formes d'onde), dérivées d'AKWF (CC0)
    static constexpr int numTables = numClassic + numAkwf;
    static constexpr int numLevels = 20;      // une version limitee en bande par demi-octave
    static constexpr int numUserTables = 2;     // + 2 emplacements pour tes propres fichiers .wav
    static constexpr int totalTables = numTables + numUserTables;
    static constexpr int maxUserFrames = 64;

    WavetableBank();

    static int levelForFrequency (double hz) noexcept;
    static juce::StringArray tableNames();

    // tableIndex : 0..9, position : 0..1 (balaie les formes d'onde), phase : 0..1
    float getSample (int tableIndex, float position, int level, double phase) const noexcept;

    // Lecture en deux temps : la resolution de la table (adresse des deux formes voisines, fondu, taille de la version)
    // est faite UNE fois par echantillon, puis chaque voix d'unisson ne fait que lire sa phase. Resultat identique a getSample.
    struct Reader
    {
        const juce::int16* a = nullptr;      // forme d'onde n  (tables generees / AKWF, en entiers 16 bits)
        const juce::int16* b = nullptr;      // forme d'onde n+1
        const float* fa = nullptr;           // idem pour les tables utilisateur (flottants)
        const float* fb = nullptr;
        double n = 0.0;                      // taille de la version choisie
        int mask = 0;
        float fm = 0.0f;                     // fondu entre les deux formes
        float gain = 0.0f;
    };
    Reader reader (int tableIndex, float position, int level) const noexcept;
    static float read (const Reader& r, double phase) noexcept;

    // Construit une table utilisateur à partir de formes d'onde de 2048 échantillons (numUserFrames à la suite).
    // À appeler depuis le thread de l'interface : la table est préparée à part puis activée d'un coup.
    void setUserTable (int slot, const std::vector<float>& frames, int numUserFrames);

private:
    size_t offsetOf (int t, int frame, int level) const noexcept
    {
        return (size_t) ((t * numFrames + frame) * numLevels + level) * tableSize;
    }

    static float harmonicAmp (int tableIndex, int frame, int harmonic);

    std::shared_ptr<const struct tablelab::GenData> gen;   // 41 tables generees (partagees)
    std::shared_ptr<const struct AkwfData> ak;      // partagé entre toutes les instances du plugin (économie de mémoire)

    struct UserSlot
    {
        std::array<std::vector<float>, 2> buffers;     // double tampon : on prépare l'un pendant que l'autre joue
        std::array<int, 2> frames { 0, 0 };
        std::atomic<int> active { 0 };
    };
    std::array<UserSlot, numUserTables> userSlots;
};

//==============================================================================
// Données du séquenceur pas à pas : 4 lignes (mesures) de 16 pas.
// Lues par le thread audio, modifiées par l'interface -> atomiques.
struct StepSequencerData
{
    static constexpr int stepsPerBar = 16;
    static constexpr int maxBars = 4;
    static constexpr int maxSteps = stepsPerBar * maxBars;
    static constexpr int numPatterns = 8;

    // voies par pas : on, note, vel (1-127), len (5-100 % de la duree), prob (0-100 %), slide (0/1), mod (0-100 -> source SEQ)
    enum Lane { laneNote = 0, laneVel, laneLen, laneProb, laneSlide, laneMod, numLanes };

    struct PatData { std::array<int, maxSteps> on {}, note {}, vel {}, len {}, prob {}, slide {}, mod {}; };

    StepSequencerData();

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

    // lecture / ecriture d'une voie (l'interface et le thread audio partagent des atomiques)
    int  get (int lane, int step) const noexcept;
    void set (int lane, int step, int value) noexcept;
    static int  laneDefault (int lane) noexcept;
    static void laneRange (int lane, int& lo, int& hi) noexcept;

    PatData snapshot() const;                  // motif courant -> valeurs
    void load (const PatData&);                // valeurs -> motif courant
    void selectPattern (int index);            // memorise le motif courant, charge l'autre
    void rotate (int amount, int length);      // decale tout le motif courant
    int  currentPattern() const noexcept { return cur.load(); }

    std::array<std::atomic<bool>, maxSteps> on;
    std::array<std::atomic<int>, maxSteps> note;
    std::array<std::atomic<int>, maxSteps> vel, len, prob, slide, mod;
    std::atomic<int> revision { 0 };          // incrémenté à chaque modification (pour rafraîchir l'écran)
    std::atomic<int> cur { 0 };
    mutable std::array<PatData, numPatterns> stored;
};

//==============================================================================
class SynthSound : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override    { return true; }
    bool appliesToChannel (int) override { return true; }
};

//==============================================================================
class SynthVoice : public juce::SynthesiserVoice
{
public:
    static constexpr int maxUnison = 7;
    static constexpr int numMixSlots = 12;

    SynthVoice (juce::AudioProcessorValueTreeState& state, const WavetableBank& wavetables,
                std::atomic<float>& modWheelRef, std::atomic<float>& pressureRef, std::atomic<float>& seqModRef, std::atomic<double>& bpmRef);

    void prepare (double sampleRate, int blockSize);

    bool canPlaySound (juce::SynthesiserSound* s) override
    {
        return dynamic_cast<SynthSound*> (s) != nullptr;
    }

    void startNote (int midiNote, float velocity, juce::SynthesiserSound*, int pitchWheelPosition) override;
    void stopNote (float velocity, bool allowTailOff) override;
    void pitchWheelMoved (int newValue) override;
    void controllerMoved (int, int) override {}
    void renderNextBlock (juce::AudioBuffer<float>&, int startSample, int numSamples) override;

    // Mode mono / legato : change la note sans redéclencher les enveloppes
    void legatoTo (int midiNote, float velocity);
    bool isKeyDown() const noexcept { return keyDown; }

private:
    // Lecture d'un paramètre par son nom. La recherche par nom (arbre de chaînes) coûtait cher : chaque nom (littéral) est résolu une seule fois,
    // puis retrouvé par son adresse dans une petite table (une case par voix). Une collision écrase simplement la case.
    float param (const char* id) const
    {
        auto& c = paramCache[(((size_t) (uintptr_t) id) >> 3) * 2654435761u >> 7 & (paramCacheSize - 1)];
        if (c.key != id)
        {
            c.p = apvts.getRawParameterValue (id);
            c.key = id;
        }
        return c.p->load();
    }

    static constexpr size_t paramCacheSize = 1024;
    struct ParamSlot { const char* key = nullptr; std::atomic<float>* p = nullptr; };
    mutable std::array<ParamSlot, paramCacheSize> paramCache {};

    juce::AudioProcessorValueTreeState& apvts;
    const WavetableBank& bank;
    std::atomic<float>& modWheel;
    std::atomic<float>& pressure;
    std::atomic<float>& seqMod;
    float seqModSm = 0.0f;
    std::atomic<double>& hostBpm;
    std::array<std::atomic<float>*, numMixSlots * 4> mixParams {};   // source, cible, quantité de chaque route

    juce::ADSR adsr;      // volume
    juce::ADSR modEnv;    // position de la wavetable
    juce::ADSR fltEnv;    // fréquence de coupure du filtre
    juce::dsp::StateVariableTPTFilter<float> filter, filter2;   // filter2 : 2e étage pour le LP 24 dB
    float voiceGainSm = -1.0f;                                  // gain de voix lissé (évite le clic quand on tourne le bouton)
    ms::NlFilter nlf;                                           // filtres à caractère (échelle, diode, sales, cascade)
    juce::dsp::StateVariableTPTFilter<float> f2a, f2b, f2c;      // FILTRE 2 (f2b/f2c : NOTCH et FORMANTS)
    juce::SmoothedValue<float> position;

    double sr = 44100.0;
    std::array<double, maxUnison> phasesA {}, phasesB {}, phasesM {};      // phasesM : modulateur sinus de la FM
    std::array<float, maxUnison> uniSemis {};                              // intervalle d'accord de chaque voix d'unison (demi-tons)
    double phaseSub = 0.0;
    double lfoPhase = 0.0;
    double lfo2Phase = 0.0;
    double lfo3Phase = 0.0;
    std::array<std::array<float, 4096>, 2> combBuf {};      // filtre en peigne (COMB)
    int combPos = 0;
    double lfo4Phase = 0.0;
    double drawPhase = 0.0;
    std::array<std::atomic<float>*, 32> drawParams {};   // courbe dessinée (32 points)
    juce::Random rng;

    // Bruit, enveloppe de hauteur, distorsion
    struct NoiseGen { float b[7] {}; float lp = 0.0f; float held = 0.0f; int hold = 0; };
    std::array<NoiseGen, 2> noiseGen;
    // Corde pincee (Karplus-Strong) : 3eme source, a cote de l'OSC A et de l'OSC B
    static constexpr int strSize = 8192;
    std::array<float, strSize> strBuf {};
    int strWrite = 0;
    float strPrev = 0.0f;
    float strDelay = 100.0f;        // longueur de la boucle en echantillons (suit la hauteur)
    float strGain = 0.99f;          // gain par passage dans la boucle (donne la duree)
    float pitchEnvVal = 1.0f;       // 1 -> 0 (décroissance exponentielle depuis le début de la note)
    float noiseEnvVal = 1.0f;
    std::array<float, 2> crushHeld {};
    int crushCount = 0;

    float nextNoise (NoiseGen& n, int type, float tone);

    double currentNote = 60.0;     // note actuelle (peut glisser vers targetNote)
    double targetNote = 60.0;
    float bendNorm = 0.0f;         // pitch bend, de -1 à +1
    float velocity = 0.0f;
    float noteRandom = 0.0f;       // valeur aléatoire tirée à chaque note (-1..1)
    bool keyDown = false;
    bool fastRel = false;          // fondu rapide (5 ms) quand une note est coupée sans queue
    int  osF = 1;                  // facteur de suréchantillonnage courant (1, 2 ou 4)

    // Décimateur FIR (fenêtre de Kaiser, 70 dB) : ramène un signal suréchantillonné à la fréquence normale.
    // Le retard est toujours de 16 échantillons à la fréquence normale, quel que soit le facteur.
    struct Decim
    {
        static constexpr int maxTaps = 129;
        std::array<float, maxTaps> h {};
        std::array<float, 2 * maxTaps> hl {}, hr {};
        int taps = 65, factor = 2, pos = 0;

        static double bessel0 (double x)
        {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 40; ++k) { const double q = x / (2.0 * k); t *= q * q; s += t; }
            return s;
        }

        void design (int f)
        {
            factor = f;
            taps = f >= 4 ? 129 : 65;
            const double A = 70.0, beta = 0.1102 * (A - 8.7);
            const double trans = (A - 8.0) / (2.285 * juce::MathConstants<double>::twoPi * (double) (taps - 1));
            const double fc = 0.5 / (double) f - trans * 0.5;
            const int M = (taps - 1) / 2;
            std::array<double, maxTaps> tmp {};
            double sum = 0.0;
            for (int n = 0; n < taps; ++n)
            {
                const double x = (double) (n - M);
                const double sinc = n == M ? 2.0 * fc : std::sin (juce::MathConstants<double>::twoPi * fc * x) / (juce::MathConstants<double>::pi * x);
                const double q = x / (double) M;
                tmp[(size_t) n] = sinc * bessel0 (beta * std::sqrt (juce::jmax (0.0, 1.0 - q * q))) / bessel0 (beta);
                sum += tmp[(size_t) n];
            }
            for (int n = 0; n < taps; ++n)
                h[(size_t) n] = (float) (tmp[(size_t) n] / sum);
            reset();
        }

        void reset() { hl.fill (0.0f); hr.fill (0.0f); pos = 0; }

        void push (float l, float r) noexcept
        {
            pos = pos + 1 >= taps ? 0 : pos + 1;
            hl[(size_t) pos] = hl[(size_t) (pos + taps)] = l;
            hr[(size_t) pos] = hr[(size_t) (pos + taps)] = r;
        }

        void out (float& l, float& r) const noexcept
        {
            const float* a = hl.data() + pos + 1;
            const float* b = hr.data() + pos + 1;
            const int M = (taps - 1) / 2;
            float sl = h[(size_t) M] * a[M], sr = h[(size_t) M] * b[M];
            for (int k = 0; k < M; ++k)             // le filtre est symétrique : deux échantillons par multiplication
            {
                const float cf = h[(size_t) k];
                sl += cf * (a[k] + a[taps - 1 - k]);
                sr += cf * (b[k] + b[taps - 1 - k]);
            }
            l = sl; r = sr;
        }
    };

    // Traitement non linéaire suréchantillonné K fois (K = 2 ou 4) : le signal est suréchantillonné (points intermédiaires en
    // cubique, 4 points), passe dans la fonction, puis décimation. Le signal sec est retardé de 17 échantillons pour rester aligné.
    template <int K>
    struct OsK
    {
        Decim dec;
        float hl[3] {}, hr[3] {};                 // x[n-1], x[n-2], x[n-3]
        std::array<float, 64> dl {}, dr {};
        int dp = 0;
        int skipped = 0;                          // nombre d'echantillons recents non traites (etage inactif) : l'historique du filtre est rejoue a l'activation
        float xp[2] {}, Fp[2] {};                 // état de l'antialiasing par primitive (ADAA), canaux G et D
        bool adaaPrimed = false;

        OsK() { dec.design (K); }
        void reset() { dec.reset(); for (auto& v : hl) v = 0.0f; for (auto& v : hr) v = 0.0f; dl.fill (0.0f); dr.fill (0.0f); dp = 0; skipped = 0; adaaPrimed = false; }

        // Fonction sans mémoire
        template <class F>
        void run (float l, float r, bool active, F sh, float& wl, float& wr, float& dryL, float& dryR)
        {
            core (l, r, active, [&] (float x, int) { return sh (x); }, wl, wr, dryL, dryR);
        }

        // Fonction avec état par canal : sh (x, canal) ; utilisée par les filtres à caractère (leur état avance à la cadence suréchantillonnée)
        template <class F>
        void runCh (float l, float r, F sh, float& wl, float& wr, float& dryL, float& dryR)
        {
            core (l, r, true, sh, wl, wr, dryL, dryR);
        }

        // Avec antialiasing par primitive : y = (F(x) - F(x1)) / (x - x1), F = primitive de la fonction f.
        // Combiné avec le suréchantillonnage, le repliement des fonctions dures (écrêtage, repli, tanh) baisse nettement.
        template <class F, class IF>
        void runAdaa (float l, float r, bool active, F f, IF F1, float& wl, float& wr, float& dryL, float& dryR)
        {
            if (! active)
                adaaPrimed = false;
            else if (! adaaPrimed)
            {
                xp[0] = xp[1] = 0.0f;
                Fp[0] = Fp[1] = F1 (0.0f);
                adaaPrimed = true;
            }
            core (l, r, active, [&] (float x, int ch)
            {
                const float Fx = F1 (x);
                const float dx = x - xp[ch];
                const float y = std::fabs (dx) > 1.0e-2f ? (Fx - Fp[ch]) / dx : f (0.5f * (x + xp[ch]));
                xp[ch] = x;  Fp[ch] = Fx;
                return y;
            }, wl, wr, dryL, dryR);
        }

    private:
        // Points suréchantillonnés entre x[m-1] et x[m-2] (voisins x[m-3] .. x[m]) puis x[m-1] lui-même, poussés tels quels dans le décimateur
        void pushDry (float x3, float x2, float x1, float x0, float y3, float y2, float y1, float y0)
        {
            for (int j = 1; j <= K; ++j)
            {
                if (j < K)
                {
                    const float fr = (float) j / (float) K;
                    dec.push (ms::cubic4 (x3, x2, x1, x0, fr), ms::cubic4 (y3, y2, y1, y0, fr));
                }
                else
                    dec.push (x1, y1);
            }
        }

        template <class S>
        void core (float l, float r, bool active, S shape, float& wl, float& wr, float& dryL, float& dryR)
        {
            const int cur = dp;
            dl[(size_t) dp] = l;  dr[(size_t) dp] = r;
            dryL = dl[(size_t) ((dp - 17) & 63)];  dryR = dr[(size_t) ((dp - 17) & 63)];
            dp = (dp + 1) & 63;

            if (! active)
            {
                // etage inactif : rien a calculer, seul l'historique (signal sec) est conserve ; le filtre sera remis a jour a l'activation
                hl[2] = hl[1]; hl[1] = hl[0]; hl[0] = l;
                hr[2] = hr[1]; hr[1] = hr[0]; hr[0] = r;
                skipped = juce::jmin (skipped + 1, 40);
                wl = dryL; wr = dryR;
                return;
            }

            if (skipped > 0)
            {
                // rejoue les echantillons sautes (dans l'ordre) : le decimateur retrouve exactement l'etat qu'il aurait eu en les traitant
                // un par un ; hl/hr portent deja x[n-1..n-3] pour l'echantillon courant, dl/dr gardent les precedents
                auto at = [&] (const std::array<float, 64>& a, int back) { return a[(size_t) ((cur - back) & 63)]; };
                for (int t = skipped; t >= 1; --t)
                    pushDry (at (dl, t + 3), at (dl, t + 2), at (dl, t + 1), at (dl, t), at (dr, t + 3), at (dr, t + 2), at (dr, t + 1), at (dr, t));
                skipped = 0;
            }

            // points entre x[n-2] et x[n-1] (voisins : x[n-3], x[n-2], x[n-1], x[n]), puis x[n-1] lui-même
            for (int j = 1; j <= K; ++j)
            {
                float a, b;
                if (j < K)
                {
                    const float fr = (float) j / (float) K;
                    a = ms::cubic4 (hl[2], hl[1], hl[0], l, fr);
                    b = ms::cubic4 (hr[2], hr[1], hr[0], r, fr);
                }
                else
                {
                    a = hl[0];  b = hr[0];
                }
                dec.push (shape (a, 0), shape (b, 1));
            }
            hl[2] = hl[1]; hl[1] = hl[0]; hl[0] = l;
            hr[2] = hr[1]; hr[1] = hr[0]; hr[0] = r;

            dec.out (wl, wr);
        }
    };
    using Os2 = OsK<2>;
    using Os4 = OsK<4>;

    // Résonateur modal (corde, barre, cloche, tube...), enveloppe de timbre, suivi du clavier, LFO aléatoires
    ms::ModalBank modal;
    float excEnv = 0.0f, excLp = 0.0f;
    juce::uint32 excSeed = 2463534242u;
    std::array<float, 6> rsPrev {};
    bool modalDirty = true;
    double modalF = 0.0;
    float tbEnv = 1.0f, tbA = 1.0f;
    float tbS1[2] {}, tbS2[2] {};
    double baseFreqNow = 261.6;
    float keyOct = 0.0f;                 // (note - 60) / 12
    float keyGainNow = 1.0f;
    double noteSamples = 0.0;
    bool  ampWasAudible = false;         // l'enveloppe de volume a deja depasse -60 dB depuis le debut de la note
    int   silentRun = 0;                 // echantillons de suite a -100 dB
    float cutoffHeld = 1000.0f;          // cutoff du filtre, recalcule tous les 4 echantillons
    float drV[4] {}, drT[4] {};          // derive lente propre a la voix (hauteur, position, cutoff, niveau)
    int   drCount = 0;
    float tolPitch = 0.0f, tolCut = 0.0f, tolLvl = 1.0f, envJit = 1.0f;     // tolerances de la voix, tirees a chaque note
    float finLp[2] {};
    float finXp[2] {}, finFp[2] {};          // etat ADAA de la finition
    float rateMul[4] { 1.0f, 1.0f, 1.0f, 1.0f };
    ms::EnvShape shAmp, shFlt, shMod;
    std::array<float, 4> rndCur {}, rndNext {};

    Decim oscDec;
    std::array<float, 16> oDlyL {}, oDlyR {};   // retard du signal des oscillateurs quand le suréchantillonnage est inutile
    int oDlyPos = 0;
    Os2 driveOs, distOs, nlOs;       // nlOs : filtres à caractère à 2x (qualité normale)
    Os4 distOs4, nlOs4;               // 4x : repli d'onde (FOLD) et filtres à caractère en qualité HAUTE          // nlOs4 : filtres à caractère à 4x (qualité haute) ;                // repli d'onde (FOLD) : spectre très large, suréchantillonné 4 fois
};

//==============================================================================
// Synthé qui peut fonctionner en polyphonie ou en mono (une seule voix, legato)
class MonoCapableSynth : public juce::Synthesiser
{
public:
    void setMono (bool shouldBeMono);

    void noteOn (int midiChannel, int midiNoteNumber, float velocity) override;
    void noteOff (int midiChannel, int midiNoteNumber, float velocity, bool allowTailOff) override;

private:
    bool mono = false;
    juce::Array<int> held;       // notes tenues, dans l'ordre d'appui
};

//==============================================================================
class MonSyntheProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    MonSyntheProcessor();
    ~MonSyntheProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MS1"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    const WavetableBank& getBank() const noexcept { return bank; }

    // Pour l'interface : couleur du thème et voyants d'activité
    float getThemeHue() const noexcept            { return themeHue.load(); }
    void setThemeHue (float hue, bool save);
    int getActiveVoiceMask() const noexcept       { return activeVoiceMask.load(); }
    double getHostPpq() const noexcept            { return hostPpq.load(); }
    bool isHostPlaying() const noexcept           { return hostPlaying.load(); }
    double getHostBpm() const noexcept            { return hostBpm.load(); }

    // Retour visuel : derniers échantillons de sortie (les plus récents à la fin)
    void copyRecentSamples (float* dest, int numSamples) const;

    // Séquenceur
    StepSequencerData sequencer;
    juce::MidiKeyboardState keyboardState;     // clavier a l'ecran : notes jouees a la souris, et MIDI recu (touches allumees)
    std::atomic<int> currentStep { -1 };

    // Wavetables importées depuis un fichier audio (emplacements USER 1 et USER 2)
    bool loadUserWavetable (int slot, const juce::File& file, juce::String& error);

    // Resample : capture ~3 s de la sortie des voix (avant effets), puis la transforme en wavetable USER
    void startResample();
    int getResampleState() const noexcept      { return capState.load(); }      // 0 repos, 1 capture, 2 prêt
    float getResampleProgress() const noexcept { return capBuf.empty() ? 0.0f : (float) capPos.load() / (float) capBuf.size(); }
    bool finishResample (int slot, juce::String& error);
    juce::String getUserTableName (int slot) const;

    // Presets d'usine
    static int getNumFactoryPresets();
    static juce::String getFactoryPresetName (int index);
    static juce::String getFactoryPresetCategory (int index);
    void loadFactoryPreset (int index);
    void mutateSound (float amount);          // varie le son courant de façon musicale (amount : 0,15 douce, 0,5 forte)

    // Listes de la matrice de modulation
    static juce::StringArray warpModeNames();
    static juce::StringArray lfoSyncNames();
    static juce::StringArray lfoShapeNames();
    static double lfoBeatsPerCycle (int syncIndex) noexcept
    {
        static const double b[] = { 0.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
        return b[juce::jlimit (0, 8, syncIndex)];
    }
    static juce::StringArray modSourceNames();
    static juce::StringArray modTargetNames();

    // Banque de presets (fichiers .mspreset dans le dossier utilisateur)
    static juce::File getPresetDirectory();
    juce::StringArray getPresetNames() const;
    bool savePreset (const juce::String& name);
    bool loadPreset (const juce::String& name);
    bool deletePreset (const juce::String& name);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::ValueTree makeState();
    void applyState (const juce::ValueTree&);
    void generateSequencerMidi (juce::MidiBuffer&, int numSamples);
    void applyEffects (juce::AudioBuffer<float>&);

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    std::atomic<float> modWheel { 0.0f };    // molette de modulation (CC1), lue par les voix
    std::atomic<float> pressure { 0.0f };    // aftertouch (pression de canal ou par note), lu par les voix
    std::atomic<float> seqMod { 0.0f };      // voie MOD du pas courant du sequenceur (source de modulation SEQ), lue par les voix
    bool seqWasOn = false;
    int limQuietSamples = 0;                 // echantillons de suite sous 70 % du plafond du limiteur (il est saute au-dela de 0,3 s)
    double dlWob = 0.0;                      // ondulation lente du delay
    std::atomic<double> hostBpm { 120.0 };   // tempo de l'hôte, lu par les voix (LFO synchronisés)
    std::atomic<double> hostPpq { 0.0 };     // position de lecture de l'hôte, en temps
    std::atomic<bool> hostPlaying { false };
    std::atomic<int> activeVoiceMask { 0 };  // voix en cours de jeu (un bit par voix)
    std::atomic<float> themeHue { 0.52f };   // couleur centrale de l'interface
    WavetableBank bank;      // doit rester déclaré avant "synth"
    MonoCapableSynth synth;

    // Effets
    ms::ModChorus chorus;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> delayLine;
    ms::FdnReverb reverb;
    ms::Phaser6 phaser;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> preDelay { 48000 };
    juce::AudioBuffer<float> reverbBuf;
    float dlLp[2] = { 0.0f, 0.0f }, dlHp[2] = { 0.0f, 0.0f };      // filtres du feedback de delay
    float rvLp[2] = { 0.0f, 0.0f }, rvHp[2] = { 0.0f, 0.0f };      // filtres de la reverb
    juce::dsp::Compressor<float> compressor;     // page MASTER
    juce::dsp::Limiter<float> limiter;
    juce::AudioBuffer<float> dryBuffer;          // copie du signal pour le mix parallèle du compresseur
    float lastMaster = 1.0f;
    float loadGain = 1.0f;                       // fondu au changement de preset
    std::atomic<bool> presetLoading { false };

    // EQ 8 bandes (page EQ)
    struct EqBand
    {
        std::array<juce::dsp::IIR::Filter<float>, 2> f;
        float lastFreq = -1.0f, lastGain = -99.0f, lastQ = -1.0f;
        int lastType = -1;
    };
    std::array<EqBand, 8> eqBands;
    std::array<std::atomic<float>*, 40> eqParams {};      // par bande : on, type, freq, gain, Q
    std::atomic<float>* eqOutParam = nullptr;
    float lastEqOut = 1.0f;

    // Rack d'effets (4 emplacements, juste avant le master)
    FxRack fxRack;
    std::array<std::atomic<float>*, 4 * 7> fxParams {};   // par emplacement : type, on, mix, a, b, c, d
    std::atomic<float> lastNoteHz { 0.0f };
    // MIDI learn : un CC appris pilote un réglage (la correspondance est globale, mémorisée dans un fichier)
public:
    void startMidiLearn (const juce::String& paramId);
    void cancelMidiLearn() { learnParam.store (nullptr); }
    bool isMidiLearning() const noexcept { return learnParam.load() != nullptr; }
    int getCcForParam (const juce::String& paramId) const;
    void forgetCcForParam (const juce::String& paramId);
    // --- Maschine+ (mode contrôleur) : potards CC 70-77 = les 8 potards de la page affichée, CC 108-115 = macros et pupitre,
    //     boutons CC 22-29 = onglets, CC 60-69 = actions ; les 10 boutons de gauche sont appris avec l'assistant
    void setPageKnob (int i, juce::RangedAudioParameter* p) noexcept
    {
        if (i >= 0 && i < 8) { pageKnob[(size_t) i].store (p); pageGen.fetch_add (1); }
    }
    void startFamilyLearn() noexcept  { familyLearn.store (0); }
    void cancelFamilyLearn() noexcept { familyLearn.store (-1); }
    int  familyLearnIndex() const noexcept { return familyLearn.load(); }      // -1 inactif, 0..9 en cours, 10 terminé
    std::atomic<int> navFamily { -1 }, navTab { -1 }, navAction { 0 };         // demandes lues par l'éditeur
    std::array<std::atomic<int>, 10> familyCc;
    juce::RangedAudioParameter* takeMovedParam() noexcept { return lastMovedParam.exchange (nullptr); }   // dernier réglage bougé au MIDI
    bool isMidiFine() const noexcept { return ccFineHeld; }
    int takeLearnedCc() noexcept { return lastLearnedCc.exchange (-1); }       // numéro de CC qui vient d'être appris, ou -1
    juce::String getLastLearnedParamName() const { return lastLearnedName; }
private:
    void handleAsyncUpdate() override { saveMidiMap(); }
    void loadMidiMap();
    void saveMidiMap();
    static juce::File midiMapFile();
    std::array<std::atomic<juce::RangedAudioParameter*>, 128> ccParam {};
    std::atomic<juce::RangedAudioParameter*> learnParam { nullptr };
    std::atomic<int> lastLearnedCc { -1 };
    std::array<float, 128> ccExpect {};        // dernière valeur posée par chaque CC (mode reprise) ; -1 = inconnue
    std::array<float, 128> ccLastRaw {};       // dernière valeur brute reçue (mode fin)
    bool ccFineHeld = false;                   // pédale CC 64 enfoncée : les potards MIDI deviennent 10x plus fins
    std::atomic<juce::RangedAudioParameter*> lastMovedParam { nullptr };
    std::array<std::atomic<juce::RangedAudioParameter*>, 8> pageKnob {};
    std::atomic<int> pageGen { 0 }, familyLearn { -1 };
    int lastPageGen = 0;
    juce::String lastLearnedName;
    bool midiMapLoaded = false;

    std::vector<float> capBuf;
    std::atomic<int> capPos { 0 }, capState { 0 };
    double capSr = 44100.0;

    juce::String userTableNames[WavetableBank::numUserTables];
    juce::String userTablePaths[WavetableBank::numUserTables];

    // Anneau de visualisation (lu par l'analyseur de l'interface)
    static constexpr int scopeSize = 4096;
    std::array<std::atomic<float>, scopeSize> scopeRing;
    std::atomic<int> scopeWrite { 0 };

    // Séquenceur : état interne
    int seqNote = -1;                 // note actuellement tenue par le séquenceur
    juce::Random seqRng;              // tirage des probabilites par pas
    juce::int64 seqNoteOffAbs = 0;    // instant (en échantillons) de son note-off
    juce::int64 sampleClock = 0;
    double freeBeat = 0.0;            // position en temps quand l'hôte ne joue pas

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MonSyntheProcessor)
};
