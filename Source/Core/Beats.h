// RANDOMIZER - ANKS Labs
// Beats complets (1.3.0) : kick, caisse claire et charleston écrits ensemble, sur 2 mesures,
// rangés par famille (électro, breakbeat, électro-indus cassé, IDM, ambient, hardcore, minimal).
// Une recette choisit ses familles avec la clé "beat" ; "free" garde les motifs tirés séparément.
//
// Lecture des motifs (16 pas par mesure, les espaces ne comptent pas) :
//   X = coup fort   x = coup normal   o = coup léger   g = fantôme   . = rien
//   r = roulement de 2 coups   R = roulement de 3 coups   c = un tour sur deux   f = seulement dans les roulements surprises
#pragma once

#include <string>
#include <vector>

namespace rr
{
struct BeatDef
{
    const char* id;       // famille.nom
    const char* family;
    const char* name;     // affiché dans la description de la piste
    const char* kick;
    const char* snare;
    const char* hat;
};

inline const std::vector<BeatDef>& beatLibrary()
{
    static const std::vector<BeatDef> lib {
        // ---------------------------------------------------------- électro (808, Detroit, Drexciya)
        { "electro.planete", "electro", "electro planete",
          "X.....x...X..... X.....x...X...x.", "....X.......X... ....X.......X..o", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoXo" },
        { "electro.abysse", "electro", "electro abysse",
          "X......x..X..... X..x...x..X...x.", "....X.......X... ....X.......X.X.", "x.xox.xox.xox.xo x.xox.xox.xox.xx" },
        { "electro.boogie", "electro", "electro boogie",
          "X..x......X..... X..x......X..x..", "....X.......X... ....X..o....X...", "x.xxx.xxx.xxx.xx x.xxx.xxx.xxx.xx" },
        { "electro.cybernetique", "electro", "electro cybernetique",
          "X.....X.X....... X.....X.X.....x.", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x.x.x." },
        { "electro.froid", "electro", "electro froid",
          "X.........X...x. X.........X.....", "....X.......X... ....X.......X.o.", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.xx" },
        { "electro.robot", "electro", "electro robot",
          "X..X..X...X..... X..X..X...X..X..", "....X.......X... ....X.......X...", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxr" },

        // ---------------------------------------------------------- breakbeat
        { "breaks.amen", "breaks", "break amen",
          "X.X.......XX.... X.X.......X.....", "....X..o.o..X..o ....X..o.o....X.", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x." },
        { "breaks.pense", "breaks", "break pense",
          "X.....X...X..... X.....X...X..x..", "....X..o....X... ....X..o....X..o", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxo" },
        { "breaks.funky", "breaks", "break funky",
          "X.X...X...X..X.. X.X...X...X..X..", "....X..o.o..X..o ....X..o.o..X...", "xgxgxgxgxgxgxgxg xgxgxgxgxgxgxgxg" },
        { "breaks.nuskool", "breaks", "break nu skool",
          "X.....X..X...... X.....X..X....x.", "....X.......X... ....X.......X.xX", "..x...x...x...x. ..x...x...x...x." },
        { "breaks.deuxpas", "breaks", "break deux pas",
          "X.........X..... X.........X..x..", "....X.......X... ....X.......X...", "x.xxx.xxx.xxx.xx x.xxx.xxx.xxx.xx" },

        // ---------------------------------------------------------- électro-indus cassé (Orphx, Adam X, Ancient Methods)
        { "electro_indus.martele", "electro_indus", "indus martele",
          "X..X..X...X..... X..X..X...X.X...", "....X.......X... ....X.......X..X", "..x...x...x...x. ..x...x...x...xx" },
        { "electro_indus.machine", "electro_indus", "indus machine",
          "X.X...X.X...X... X.X...X.X.....X.", "....X.......X... ....X.......X...", "xxx.xxx.xxx.xxx. xxx.xxx.xxx.xxx." },
        { "electro_indus.lourd", "electro_indus", "indus lourd (demi-temps)",
          "X.........XX.... X..X......X.....", "........X....... ........X.....o.", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x." },
        { "electro_indus.rituel", "electro_indus", "indus rituel",
          "X..X...X..X..... X..X...X..X..X..", "....X.......X... ....X.....X.X...", "..x..x..x..x..x. ..x..x..x..x..x." },
        { "electro_indus.acier", "electro_indus", "indus acier",
          "X...X..X..X...X. X...X..X..X.....", "....X.......X... ....X.......X.o.", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxo" },
        { "electro_indus.ebm", "electro_indus", "EBM casse",
          "X.....X.X.....X. X.....X.X..X....", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },

        // ---------------------------------------------------------- IDM (demi-temps, décalé, plus lent)
        { "idm.demi", "idm", "idm demi-temps",
          "X......X..X..... X..X......X.....", "........X....... ........X.....o.", "x.xox.xox.xox.xo x.xox.xox.xox.xo" },
        { "idm.boite", "idm", "idm boite",
          "X....X.....X.... X....X..X.......", "....X........X.. ......X......X..", "xx.x.xx.x.xx.x.x x.x.xx.x.x.xx.x." },
        { "idm.derape", "idm", "idm derape",
          "X..X.......X..X. X.....X..X......", ".....X......X... ....X.....X...o.", "x.x.x.xx.x.x.xx. x.xx.x.x.xx.x.x." },
        { "idm.glitch", "idm", "idm glitch",
          "X.....X....X.... X..X.....X......", "....X..g....X.g. ....X.......XggX", "rx.xx.x.rx.x.xx. x.xx.rx.x.xx.x.R" },
        { "idm.break_lent", "idm", "idm break lent",
          "X.X.......X..... X.........X..X..", "....X..o.o..X..o ....X..o....X...", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x." },

        // ---------------------------------------------------------- ambient (lent, éthéré, peu de coups)
        { "ambient.souffle", "ambient", "ambient souffle",
          "X............... ..........X.....", "................ ........x.......", "..x...g...x...g. ..x...g...x..og." },
        { "ambient.demi", "ambient", "ambient demi-temps",
          "X.........X..... X...............", "........X....... ........X.......", "x.o.x.o.x.o.x.o. x.o.x.o.x.o.x.oo" },
        { "ambient.pouls", "ambient", "ambient pouls",
          "X.......X....... X.......X.......", "........x....... ............x...", "....x.......x... ....x.......x.o." },
        { "ambient.dub", "ambient", "ambient dub",
          "X.............X. ..........X.....", "........X....... ........X.......", "..x...x...x...x. ..x...x...x...xo" },

        // ---------------------------------------------------------- hardcore (4/4 rapide, relances)
        { "hardcore.gabber", "hardcore", "gabber",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "hardcore.roule", "hardcore", "gabber qui roule",
          "X...X...X...X... X...X...X.X.XXXX", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x.xxxx" },
        { "hardcore.indus", "hardcore", "hardcore indus",
          "X...X...X..XX... X...X..XX...X.X.", "....X.......X... ....X.......X..X", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxo" },
        { "hardcore.rebond", "hardcore", "hardcore rebond",
          "X...X...X...X..x X...X...X..xX...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...xr" },
        { "hardcore.casse", "hardcore", "hardcore casse",
          "X.........X..... X.....X...X.....", "....X.......X... ....X.......X.X.", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.xxxx" },

        // ---------------------------------------------------------- minimal (4/4 sec, clap décalé, petits clics)
        { "minimal.sec", "minimal", "minimal sec",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X......X.X..", "..x...x...x...x. ..x...x..ox...x." },
        { "minimal.glisse", "minimal", "minimal glisse",
          "X...X...X...X... X...X...X...X.x.", "....X.......X... ....X.....o.X...", "..xo..xo..xo..xo ..xo..xo..xo..x." },
        { "minimal.clic", "minimal", "minimal clic",
          "X...X...X...X... X...X...X...X...", ".......o....X... ....X.....o.....", "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x." },
        { "minimal.creux", "minimal", "minimal creux",
          "X...X...X...X... X...X...X.....x.", "....X........... ....X.......c...", "..x...x.c.x...x. ..x...x...x.f.x." },

        { "x.01", "x_techno", "Beat X 01",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.02", "x_techno", "Beat X 02",
          "X..gX...X..gX... X..gX...X..gX...", "....X..o....X.o. ....X..o....X.o.", "..x...x...x...x. ..x...x...x...x." },
        { "x.03", "x_techno", "Beat X 03",
          "X...X...X...X... X...X...X...X...", "..x...x...x..xx. ..x...x...x..xx.", "oxoxoxoxoxoxoxox oxoxoxoxoxoxoxox" },
        { "x.04", "x_techno", "Beat X 04",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.05", "x_techno", "Beat X 05",
          "X...X...X...X... X...X...X...X.x.", "....X.......X... ....X.......X..g", "xx.xx.xxx.xx.xx. xx.xx.xxx.xx.xx." },
        { "x.06", "x_techno", "Beat X 06",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.07", "x_techno", "Beat X 07",
          "X...X...X...X... X...X...X...X...", ".......x.......X .......x.......X", "..x...x...x...x. ..x...x...x...x." },
        { "x.08", "x_techno", "Beat X 08",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "xxXxxxXxxxXxxxXx xxXxxxXxxxXxxxXx" },
        { "x.09", "x_techno", "Beat X 09",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "oooooooooooooooo oooooooooooooooo" },
        { "x.10", "x_techno", "Beat X 10",
          "X...X...X...X... X...X...X..gX.g.", "....X.......X... ....X.......X..o", "..x...x...x..xx. ..x...x...x..xx." },
        { "x.11", "x_techno", "Beat X 11",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "oxoxoxoxoxoxoxox oxoxoxoxoxoxoxox" },
        { "x.12", "x_techno", "Beat X 12",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.13", "x_techno", "Beat X 13",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "..X...X...X..... ..X...X...X....." },
        { "x.14", "x_techno", "Beat X 14",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "x.o.x.o.x.o.x.o. x.o.x.o.x.o.x.o." },
        { "x.15", "x_techno", "Beat X 15",
          "X...X...X...X... X...X...X...X...", "....x.......X... ....x.......X...", "ooXoooXoooXoooXo ooXoooXoooXoooXo" },
        { "x.16", "x_techno", "Beat X 16",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X......oX.oo", "xoxoxoxoxoxoxoxo xoxoxoxoxoxoxoxo" },
        { "x.17", "x_techno", "Beat X 17",
          "X...X...X...X... X...X...X...X...", "....X........... ....x...........", "..x...x...x...x. ..x...x...x...x." },
        { "x.18", "x_techno", "Beat X 18",
          "X...X...X...X... X...X...X...X...", "................ ............X...", "..o...o...o...o. ..o...o...o...o." },
        { "x.19", "x_techno", "Beat X 19",
          "X...X...X...X... X...X...X...X...", "....x.......X... ....x.......X...", "..o...o...o...o. ..o...o...o...o." },
        { "x.20", "x_techno", "Beat X 20",
          "X...X...X...X... X...X...X...X...", "....x..x.x..X..x ....x..x.x..X..x", "oooooooooooooooo oooooooooooooooo" },
        { "x.21", "x_techno", "Beat X 21",
          "X...X...X...X... X...X...X...X...", "................ ....X...........", "..x...x...x...x. ..x...x...x...x." },
        { "x.22", "x_techno", "Beat X 22",
          "X...X...X...X... X...X...X...X...", "................ ............X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.23", "x_techno", "Beat X 23",
          "X...X...X...X... X...X...X...X...", "....X.......X..g ....X.......X..g", "..x...xo..x...xo ..x...xo..x...xo" },
        { "x.24", "x_techno", "Beat X 24",
          "X...X...X...X... X...X...X...X...", "....x.......X... ....x.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.25", "x_techno", "Beat X 25",
          "X...X...X...X... X...X...X...X...", "o.r.o.r.o.r.o.rX o.r.o.r.o.r.o.rR", "oooooooooooooooo oooooooooooooooo" },
        { "x.26", "x_techno", "Beat X 26",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", ".o.o.o.o.o.o.o.o .o.o.o.o.o.o.o.o" },
        { "x.27", "x_techno", "Beat X 27",
          "X...X...X...X... X...X...X...X...", "....x.......X... ....x.......X...", "..x...x...x...x. ..x...x...x...x." },
        { "x.28", "x_techno", "Beat X 28",
          "X...X...X...X... X...X...X...X...", "....X.......X... ....X.......X...", "oxoxoxoxoxoxoxox oxoxoxoxoxoxoxox" }
    };
    return lib;
}

inline const BeatDef* findBeat (const std::string& id)
{
    for (auto& b : beatLibrary()) if (id == b.id) return &b;
    return nullptr;
}

inline bool isBeatFamily (const std::string& f)
{
    for (auto& b : beatLibrary()) if (f == b.family) return true;
    return false;
}

// Un motif écrit -> données de TRIGSEQ [longueur, vélocités x64, conditions x64, roulements x64]
inline std::vector<float> beatData (const char* pattern)
{
    std::vector<float> d (193, 0.0f);
    int n = 0;
    for (const char* c = pattern; *c && n < 64; ++c)
    {
        if (*c == ' ') continue;
        float v = 0.0f;
        int cond = 0, rat = 0;
        switch (*c)
        {
            case 'X': v = 1.0f; break;
            case 'x': v = 0.75f; break;
            case 'o': v = 0.42f; break;
            case 'g': v = 0.25f; break;
            case 'r': v = 0.7f; rat = 2; break;
            case 'R': v = 0.8f; rat = 3; break;
            case 'c': v = 0.55f; cond = 1; break;
            case 'f': v = 0.5f; cond = 5; break;
            default: break;
        }
        d[(size_t) n + 1] = v;
        d[(size_t) (65 + n)] = (float) cond;
        d[(size_t) (129 + n)] = (float) rat;
        ++n;
    }
    d[0] = (float) (n > 0 ? n : 16);
    return d;
}
} // namespace rr
