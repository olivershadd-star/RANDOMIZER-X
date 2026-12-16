// RANDOMIZER - ANKS Labs
// Le générateur : lit une recette de style et construit le rack (parties,
// modules, câbles, réglages), puis fabrique les 8 variantes de chaque partie.
// Même principe que MODURAND : du hasard tenu en laisse par la recette
// (probabilités, plages de valeurs, listes pondérées, blocs nommés).
#pragma once

#include "RackModel.h"
#include "Recipe.h"
#include "Beats.h"

#include <cctype>
#include <cmath>
#include <map>
#include <random>

namespace rr
{
// ============================================================ générateur
// La classe ne contient que les déclarations, rangées dans l'ordre du tirage.
// Les corps sont dans Source/Core/Gen/ (un fichier par tiroir), inclus en bas de ce fichier.
class Generator
{
public:
    enum class Mode { Replace, Add, Solo };

    // ---------------------------------------------------------------- Random
    static Model random (const Recipe& base, uint32_t seed, const Model* keepLocked = nullptr);

    // ---------------------------------------------------------------- pistes choisies (0.5.0)
    // Tire un rack avec exactement ces pistes, dans cet ordre. Si 'keep' est donné, ses pistes verrouillées
    // restent à leur place (roles doit alors suivre l'ordre de ses pistes).
    static Model fromRoles (const Recipe& base, uint32_t seed, std::vector<std::string> roles, const Model* keep = nullptr);

    // Notes figées (1.3.0) : une piste gardée par RANDOM (verrouillée, ou notes figées)
    static bool kept (const Part& pt);

    // Le tempo d'un style : zones pondérées [[min, max, poids], ...]
    static double pickTempo (const Recipe& R, Rng& r);

    // Plage de tempo d'un style (pour l'alerte quand Ableton n'y est pas)
    static std::pair<double, double> tempoRange (const Recipe& R);

    // RANDOM en gardant des pistes : le tempo suit le style quand on en change, le beat est retiré
    // sauf si une batterie gardée en dépend
    static void keepGlobals (Model& m, const Recipe& R, Rng& r);

    // Pistes aux notes figées : RANDOM change leur son mais garde leur séquenceur et leurs notes (les 8 variantes).
    // Le nouveau son est tiré jusqu'à tomber sur le même genre de séquenceur ; sinon la piste reste telle quelle.
    static void resoundFixed (Model& m, const Recipe& R, Rng& r);

    static bool resoundOne (Model& m, const Recipe& R, Rng& r, int pi);

    // Refait une piste (même rôle, même place) ; garde volume, muet, solo, glissé
    static void rerollTrack (Model& m, const Recipe& base, int pi, uint32_t seed);

    // Ajoute une piste d'un rôle donné, à la fin
    static int addTrack (Model& m, const Recipe& base, const std::string& role, uint32_t seed);

    static void setLevel (Model& m, int pi, float db);

    // ---------------------------------------------------------------- boutons de partie
    static void rollPart (Model& m, const Recipe& base, const std::string& role, Mode mode, uint32_t seed);

    // ---------------------------------------------------------------- retouches à la main (0.4.0)
    struct SoundOption { std::string label, merge; const char* needs; };

    // Les sons possibles pour un rôle : moteur et voix (ce que « Changer le son » propose)
    static std::vector<SoundOption> soundOptions (const std::string& role);

    // Refait le son d'une partie (autre moteur ou autre voix) en gardant son rythme et ses notes,
    // son volume, son verrou, son muet et son solo. Renvoie l'index de la nouvelle partie.
    static int changeSound (Model& m, const Recipe& base, int pi, const std::string& mergeJson);

    // Nouvelles notes, même son (0.8.0) : tire un nouveau motif du même genre de séquenceur et le met
    // à la place de l'ancien, dans les 8 variantes ; le son ne bouge pas. false si impossible.
    static bool rerollNotes (Model& m, const Recipe& base0, int pi, uint32_t seed);

    // Les effets qu'on peut insérer avant la sortie d'une partie
    static bool chainIsStereo (const Model& m, int pi);

    static bool isRemovable (const Model& m, int mi);

    // Insère un effet juste avant la sortie de la partie (ou un envoi delay / réverbe). Renvoie l'index du module, -1 si impossible.
    static int insertEffect (Model& m, int pi, const std::string& type);

    // ---------------------------------------------------------------- Variation
    // Modifie la variante en cours de chaque partie non verrouillée
    static void variation (Model& m, const Recipe& R0, float amount, uint32_t seed, const std::vector<int>& currentSlots);

    // Arrange (1.0.0) : « Varier » un bloc. La variante src est recopiée dans dst puis modifiée (rythme, réglages, modulations).
    static void varySlot (Model& m, const Recipe& R, int pi, int src, int dst, float amount, uint32_t seed);

    // Pistes liées (1.2.0) : la cible laisse la place à la source
    static void avoidTrack (Model& m, int target, int source);
    static void varyBeatPublic (std::vector<float>& d, const std::string& role, Rng& r, float amount);

    // Retire tous les réglages (pas les câbles) de la variante en cours
    static void randomKnobs (Model& m, uint32_t seed, const std::vector<int>& currentSlots);

    // Ajoute une source de modulation à une partie (bouton « + Modulation »)
    static int addModSourcePublic (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type);

    // Refait les variantes B à H d'une partie à partir de A
    static void makeSlots (Model& m, const Recipe& R, int pi, uint32_t seed);

    // Recette d'un morceau déjà tiré (0.2.0) : la variante et l'ouverture du morceau, socle protégé
    static Recipe recipeFor (const Recipe& base, const Model& m);

    // Le socle d'une recette (0.2.0) : ce qui ne se tire jamais autrement (ta béchamel).
    // Par défaut : tempo, gamme, mix ; plus le kick pour la techno.
    static std::vector<std::string> socleOf (const Recipe& R);

    static bool inSocle (const Recipe& R, const std::string& what);

    // Les variantes de la recette (0.2.0) : "variantes": [{ "nom": "...", "poids": 1, "merge": {...} }]
    static std::string varName (const Json& v, size_t i);

private:
    // ================================================================ global
    static void keepSocle (Recipe& out, const Recipe& base);

    static void applyVariante (Recipe& R, const Recipe& base, const std::string& name);

    static void setOpenness (Recipe& R, const Recipe& base, const std::string& variante, float f);

    static void forModel (Recipe& R, const Recipe& base, const Model& m);

    // Tire la recette d'un nouveau morceau : variante (une seule, pour tout le morceau) et ouverture.
    // Ces tirages ont leur propre suite (rv) : une recette sans variante ni ouverture tire comme avant.
    static Recipe drawRecipe (const Recipe& base, Rng& r, Rng& rv, std::string& variante, float& ouverture);

    // Les surprises comptées (0.2.0) : de 0 à "surprises.max" par morceau (2 par défaut), sur des pistes
    // tirées au hasard. Jamais sur le socle (le kick techno) ni sur une piste gardée.
    static std::vector<bool> surpriseMask (const Recipe& R, const std::vector<std::string>& roles, const Model& m, Rng& rv);

    // Une piste refaite ou ajoutée à la main : une surprise possible, tant que le morceau n'a pas atteint le maximum
    static bool trackSurprise (const Recipe& R, const Model& m, const std::string& role, uint32_t seed);

    static Recipe withAlternates (const Recipe& base, Rng& r);

    static void setupGlobals (Model& m, const Recipe& R, Rng& r);

    static std::vector<std::string> partList (const Recipe& R, Rng& r);

    // ================================================================ outils motifs
    static std::vector<float> trigPattern (int len, const std::vector<int>& hits, float vel = 1.0f);

public:
    // Motif de départ d'un module posé à la main dans le Rack (0.9.0) : on l'entend tout de suite
    static std::vector<float> defaultData (const std::string& type);

private:
    static std::vector<float> emptySteps (int len);

    static void setStep (std::vector<float>& d, int idx, int semi, bool acc = false, bool slide = false);

    static int semiOf (const Model& m, int degree);

    // ================================================================ parties
    static int newPart (Model& m, const std::string& role, uint32_t seed, const std::string& desc);

    static std::string label (const std::string& role, const std::string& what);

    // Règle un module depuis une clé de recette ("kick.params.DECAY" → [a,b])
    static void knob (Model& m, const Recipe& R, Rng& r, int mod, const std::string& key, const std::string& param, float lo, float hi);

    // Les banques expérimentales ont leur propre tirage. Ajouter une carte ne change pas
    // les poids relatifs des fragments historiques, ni la suite aléatoire du générateur.
    static const Json* extraCard (const Recipe& R, const std::string& role, const char* bankType, uint32_t seed, float defaultChance);

    // Carte de jeu X (surprise "jeu") : si elle ne peut pas jouer sur cette piste, la surprise est rendue
    static void applyPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly);

    static bool tryPlayCard (Model& m, const Recipe& R, int pi, bool notesOnly);

    static bool isStraightKick (const Recipe& R, const std::string& role);

    // La surprise d'une partie (0.2.0) : seulement si le morceau lui en a donné une (surprises comptées).
    // Trois sortes : un fragment de recette, une carte son X, une carte de jeu X (appliquée après la construction).
    // Les mélanges signalés par « Mauvais tirage » sortent moins souvent.
    static Recipe withFragment (const Recipe& R, const std::string& role, uint32_t seed, std::string& name, bool surprise, std::string& kind);

    static int buildPart (Model& m, const Recipe& R0, const std::string& role, uint32_t seed, bool surprise = false);

    // Réglages de caractère des modules d'origine (0.3.0) : type de filtre MS1, déformation de phase,
    // unison, filtre de la nappe et de la voix acid. Tirés une fois par rack ; Variation ne change pas le type.
    static void characterize (Model& m, const Recipe& R, Rng& r, int pi);

    // ================================================================ moteurs externes
    static bool has (const char* type);
    static bool isStereo (const Model& m, int mod);

    // Modules lourds (moteurs de MODULAR) : au-delà du budget de la recette, on prend plus léger
    static bool isHeavy (const std::string& t);
    static int heavyCount (const Model& m);

    static std::string pickW (Rng& r, const Weights& w);

    // Tire un moteur pondéré parmi ceux qui sont disponibles.
    // 0.6.0 : MS1, les kits de RMC7 et l'ancien moteur complet de MODULAR (RESO) ne sont plus tirés.
    // Les recettes qui les demandent sont redirigées : ms1 → tone (ligne de son de RMC7) ou modular
    // (modules éclatés de MODULAR pour les textures), reso → modular, kit → synthèse d'origine.
    static std::string pickAvail (const Model& m, const Recipe& R, Rng& r, const std::string& key, Weights defaults);

    static std::vector<std::string> strings (const Recipe& R, const std::string& key, std::vector<std::string> defaults);

    static std::string upper (std::string s);
    static std::string lowerS (std::string s);

    // Un son de la banque d'un moteur, dans une des catégories voulues
    static int bankPick (Rng& r, const std::string& module, const std::vector<std::string>& cats);

    static std::string bankName (const std::string& module, int i);

    // Voix d'un synthé importé (MS1 ou TONE de RMC7) : notes simples ou accords (chordSrc = HARMONY)
    static int engineVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& engine, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int chordSrc, int octave, std::vector<std::string> catsMs1 = {}, std::vector<std::string> catsTone = {});

    // ---------------------------------------------------------------- Plaits (0.7.0)
    // 0 VA+VCF 1 Dist. phase 2-4 FM 6 op. 5 Terrain 6 String machine 7 Chiptune 8 VA 9 Waveshaping 10 FM 2 op. 11 Formants
    // 12 Additif 13 Table 14 Accords 15 Voix 16 Essaim 17 Bruit 18 Particules 19 Corde 20 Modal 21 Grosse caisse 22 Caisse claire 23 Charleston
    static int plaitsModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, bool pitched);

    // Un instrument d'un kit de RMC7 (sans le brancher)
    static int kitModule (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int pad);

    static int kitVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int trigSrc, const std::string& trigOut, int pad);

    // Le moteur de MODULAR : 0 Metal, 1 Bois, 2 Grain, 3 Gel, 4 Peigne, 5 Choc
    static int resoVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int kind, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, int tuneSemis);

    // Note tenue sur la tonique (suit l'harmonie si elle existe) : pour nappes, drones, textures
    static int holdSource (Model& m, int pi, const std::string& role, int oct);

    // ---------------------------------------------------------------- KICK
    // ================================================================ beats complets (1.3.0)
    // Le beat du rack : tiré une fois par style (clé "beat" : familles ou beats précis, "free" = motifs séparés),
    // partagé par le kick, la caisse claire et le premier charleston
    static const BeatDef* beatOf (Model& m, const Recipe& R, Rng& r);

    // Petites différences d'un tirage à l'autre : le groove reste reconnaissable
    static void varyBeat (std::vector<float>& d, const std::string& role, Rng& r, float amount);

    static int buildKick (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- SNARE / CLAP
    static int buildSnareClap (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role);

    // ---------------------------------------------------------------- HAT / CYMBAL
    static int buildHat (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role);

    // ---------------------------------------------------------------- PERC
    static int buildPerc (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- phrases mélodiques
    static std::vector<float> phrase (const Model& m, Rng& r, const std::string& name, int& len);

    // Chaîne de voix soustractive : oscillateur(s) → filtre → VCA, enveloppe
    static int subtractiveVoice (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& key, int pitchSrc, const std::string& pitchOut, int gateSrc, const std::string& gateOut, bool super, float cutLo, float cutHi);

    // ---------------------------------------------------------------- BASS
    static int buildBass (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- LEAD
    static int buildLead (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- CHORD / PAD
    static int ensureHarmony (Model& m, Rng& r);

    static int buildChordPad (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role);

    // ---------------------------------------------------------------- ATMOS
    // Choeur sombre tenu (1.2.0) : voix de formants sur une note tenue, voyelle qui dérive
    static int choirTexture (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed, const std::string& role);

    // ================================================================ pistes liées (1.2.0)
    // Retire les notes d'une piste là où une autre frappe (la basse laisse la place au kick...)
    static void avoidSteps (Model& m, int target, int source);

    static void linkTracks (Model& m, const Recipe& R, Rng& r);

    static int buildAtmos (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- DRONE
    static int buildDrone (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // ---------------------------------------------------------------- FX
    static int buildFx (Model& m, const Recipe& R, Rng& r, int& pi, uint32_t seed);

    // Change le type d'un module en gardant les réglages de même nom (mêmes prises : VCF → FILTER, VCO → OSC)
    static void retype (Model& m, int k, const char* type);

    static float noteHz (int midi);

    // MODULAR éclaté : une excitation (bois, métal, choc...) qui frappe un résonateur à deux corps
    static int modularStrike (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, const std::string& kn, int pitchSrc, const std::string& pitchOut, int trigSrc, const std::string& trigOut, int tuneSemis, bool longTail);

    // MODULAR éclaté pour les textures : grains, souffle résonant, gel, table d'onde, peigne
    static int modularTexture (Model& m, const Recipe& R, Rng& r, int pi, const std::string& role, int hold, int oct);

    // ---------------------------------------------------------------- effets de Surge, de MODULAR et FRAGMENT
    static std::string pickFx (const Recipe& R, Rng& r, const std::string& role, bool ind, bool soft, const std::vector<std::string>& used);

    // Réglages de départ d'un effet (aussi pour ceux qu'on ajoute à la main) : plages autour du défaut pour que les variantes bougent
    static void styleFx (Model& m, Rng& r, int fx, const std::string& role, bool ind);

    // ---------------------------------------------------------------- modulations tirées (0.6.0)
    // Des sources (LFO en pas, macro lente, LFO, suiveur du kick) modulent 1 à 6 réglages de la partie.
    // Chaque liaison a une profondeur par variante ; une macro peut moduler la profondeur d'une autre liaison.
    static int addModSource (Model& m, const Recipe& R, Rng& r, int pi, const std::string& type);

    static void addModulations (Model& m, const Recipe& R, Rng& r, int pi);

    // Profondeurs des variantes B à H à partir de A : certaines liaisons se coupent, d'autres s'ouvrent
    static void slotDepths (Part& pt, Rng& r);

    // ================================================================ traitement + sortie
    static void finishChain (Model& m, const Recipe& R, Rng& r, int pi, int dry);

    static std::string outName (const Model& m, int mod);

    static void finishPart (Model& m, const Recipe& R, int pi, bool notesOnly = false);

    // ================================================================ motifs vivants (1.1.0)
    // Chaque séquenceur reçoit un peu de « vivant » selon son rôle (et le style : clé alive.ROLE = [min, max])
    static void setAlive (Model& m, const Recipe& R, Rng& r, int pi);

    // ================================================================ grammaires de batterie (1.1.0)
    // Un motif d'une mesure devient une phrase de 2 mesures : la 2e répond à la 1re (relance, trou, roulement, réponse).
    // Les percussions se posent dans les trous du kick et de la caisse claire, par cellules (3-3-2, clave, galop...).
    static std::array<float, 16> drumMask (const Model& m, const char* role);

    static std::array<float, 16> percCells (const Model& m, const Recipe& R, Rng& r, std::string& name);

    static void drumGrammar (Model& m, const Recipe& R, Rng& r, int pi);

    static void addConditions (std::vector<float>& d, const std::string& role, Rng& r);

    // ================================================================ variations
    static void redrawKnobs (Model& m, int mi, Rng& r, float amount);

    static int nearestDegree (const Scale& sc, int semi);

    static void mutatePart (Model& m, const Recipe& R, int pi, float a, Rng& r, bool forSlots);

    // Variante H : version allégée (moins de coups, moins de notes)
    static void thinPart (Model& m, int pi, Rng& r);
};

} // namespace rr

// Les corps des fonctions du générateur, rangés par tiroir (0.2.1)
#include "Gen/GenActions.h"
#include "Gen/GenRecette.h"
#include "Gen/GenParties.h"
#include "Gen/GenMoteurs.h"
#include "Gen/GenBatterie.h"
#include "Gen/GenMelodie.h"
#include "Gen/GenTextures.h"
#include "Gen/GenEffets.h"
#include "Gen/GenSortie.h"
#include "Gen/GenVivant.h"

