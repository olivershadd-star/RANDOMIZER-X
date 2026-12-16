// RANDOMIZER - ANKS Labs
// Le modèle du rack : modules, câbles, parties et leurs 8 variantes (A à H).
// C'est la « partition » que le moteur audio joue et que l'interface affiche.
#pragma once

#include "Json.h"
#include "Modules.h"

#include <array>
#include <string>
#include <vector>

namespace rr
{
// Les 13 rôles = les 13 sorties audio
static const std::array<const char*, 13> kRoles { "KICK", "SNARE", "CLAP", "HAT", "CYMBAL", "PERC", "BASS", "LEAD", "CHORD", "PAD", "ATMOS", "DRONE", "FX" };
static const std::array<const char*, 13> kRoleNames { "Kick", "Snare", "Clap", "Hats", "Cymbale", "Perc", "Basse", "Lead", "Accords", "Nappe", "Atmos", "Drone", "FX" };
static const std::array<int, 13> kRoleMidiNote { 36, 38, 39, 42, 51, 47, -1, -1, -1, -1, -1, -1, -1 };
constexpr int kNumRoles = 13;
constexpr int kMaxTracks = 16;   // pistes (= sorties stéréo et boutons de variante dans Ableton)
constexpr int kNumSlots = 8;

inline int roleIndex (const std::string& r)
{
    for (int i = 0; i < kNumRoles; ++i) if (r == kRoles[(size_t) i]) return i;
    return -1;
}

struct ModuleState
{
    std::string type;
    std::string label;                         // nom affiché (ex. « Basse · filtre »)
    std::vector<float> p;                      // réglages
    std::vector<float> data;                   // motif
    std::vector<std::pair<float, float>> range; // plage de tirage par réglage (Random knobs)
    int part = -1;                             // -1 = module global (horloge, harmonie)
    float x = -1.0f, y = -1.0f;                // place dans la vue Rack (0.9.0) ; -1 = à ranger
};

struct Cable
{
    int src = 0, srcPort = 0, dst = 0, dstPort = 0;
    float amt = 1.0f;
};

struct SlotState
{
    std::vector<std::vector<float>> p;    // par module de la partie
    std::vector<std::vector<float>> data;
};

// Une liaison de modulation (0.6.0) : la sortie d'un module de la piste fait bouger un réglage
// d'un autre module de la même piste. dst = -1 : la liaison vise la profondeur de la liaison n° dstParam
// (modulation de modulation). Une profondeur par variante A-H (0 = coupée dans cette variante).
struct ModRoute
{
    int src = -1, srcPort = 0, dst = -1, dstParam = 0;
    std::array<float, kNumSlots> depth {};
};

// Arrange (1.0.0) : un bloc = une variante qui joue pendant quelques mesures ; pas de bloc = la piste se tait
struct SongBlock
{
    int start = 0, len = 4;      // en mesures
    int slot = 0;                // variante A-H
    bool transition = false;     // les boutons glissent depuis la variante d'avant pendant tout le bloc
    std::string note;            // « allégée », « variée forte », « transition »…
};

struct SongSection
{
    int start = 0, len = 8;
    std::string name;            // INTRO, MONTÉE, BREAK, DROP, SORTIE…
};

struct Song
{
    bool on = false;             // « Suit la lecture d'Ableton » : l'arrange pilote les variantes et les silences
    int length = 64;             // en mesures
    int loopStart = 0, loopEnd = 0;  // boucle de l'écoute dans le plugin (fin <= début : tout le morceau)
    std::vector<SongSection> sections;
    std::vector<std::pair<float, float>> movement;  // automation du bouton MOUVEMENT : (mesure, valeur 0..2) ; vide = le bouton
};

// Pistes liées (1.2.0) : une piste agit sur le son d'une autre
// 0 = pompe (la cible baisse quand la source joue fort), 1 = hachée (la cible ne passe que pendant les notes de la source),
// 2 = répond (la cible se tait quand la source joue, et répond dans les trous)
struct TrackLink
{
    int from = 0, to = 0, kind = 0;
    float amount = 0.6f;
};

struct Part
{
    std::string role;
    std::string desc;            // ex. « acid · phrase acid »
    std::vector<int> modules;    // indices dans Model::modules
    int noteModule = -1;         // séquenceur principal (export MIDI, sidechain)
    int notePitchPort = -1, noteGatePort = 0;
    int outModule = -1;          // module OUT
    int chordModule = -1;        // harmonie jouée (export MIDI des accords)
    bool locked = false, mute = false, glide = false, solo = false;
    bool notesFixed = false;     // notes figées (1.3.0) : RANDOM, VARIATION et LIBERTÉ ne touchent plus aux notes
    bool stableDrumSound = false;
    bool straightKick = false;  // kick techno sans variations automatiques
    bool midiIn = false;         // jouée par Ableton (1.3.0) : le MIDI du canal (piste + 1) remplace le séquenceur
    std::string surprise;        // surprise reçue (0.2.0) : "" aucune, "fragment:<nom>", "son", "jeu"
    std::array<SlotState, kNumSlots> slots;
    uint32_t seed = 0;
    std::vector<ModRoute> routes;
    std::vector<SongBlock> blocks;   // arrange (1.0.0)

    // retire la liaison k et recale les liaisons qui visaient des liaisons
    void eraseRoute (int k)
    {
        if (k < 0 || k >= (int) routes.size()) return;
        routes.erase (routes.begin() + k);
        for (int i = (int) routes.size() - 1; i >= 0; --i)
        {
            auto& r = routes[(size_t) i];
            if (r.dst != -1) continue;
            if (r.dstParam == k) { routes.erase (routes.begin() + i); continue; }
            if (r.dstParam > k) r.dstParam -= 1;
        }
    }
};

struct Model
{
    std::string styleId, styleName;
    int root = 0, scale = 0;
    double tempo = 128.0;
    uint32_t seed = 0;
    std::vector<ModuleState> modules;
    std::vector<Cable> cables;
    std::vector<Part> parts;
    int clockModule = -1, harmonyModule = -1;
    float glue = 0.4f;
    // table de mixage (0.8.0) : deux bus d'envoi partagés (A réverbe, B delay), plafond du master, mise à niveau auto
    std::array<ModuleState, 2> buses;
    std::array<float, 2> busDb { { -3.0f, -6.0f } };
    float ceiling = -0.3f;
    bool autoLevel = true;
    Song song;                    // arrange (1.0.0)
    std::vector<TrackLink> links; // pistes liées (1.2.0)
    std::string beat, beatStyle;  // beat complet tiré pour ce rack (1.3.0) : kick, caisse et hats écrits ensemble ; "-" = motifs libres
    std::string variante;         // variante de recette tirée pour ce morceau (0.2.0) ; "" = recette de base
    float ouverture = 0.0f;       // ouverture tirée pour ce morceau (0.2.0) : élargit plages et choix, jamais le socle

    Model() { defaultBuses(); }

    // Les bus par défaut : réverbe (Surge si présente) et delay synchronisé
    void defaultBuses()
    {
        auto make = [] (const char* type, const char* fallback)
        {
            ModuleState ms;
            const ModuleDesc* d = findModule (type);
            if (! d) d = findModule (fallback);
            if (! d) return ms;
            ms.type = d->type;
            ms.part = -1;
            for (auto& pd : d->params) { ms.p.push_back (pd.def); ms.range.emplace_back (pd.def, pd.def); }
            return ms;
        };
        buses[0] = make ("REVERB2", "REVERB");
        buses[0].label = "Bus A";
        buses[1] = make ("DELAY", "DELAY");
        buses[1].label = "Bus B";
        setBusParam (0, "MIX", 1.0f);
    }
    void setBusParam (int b, const std::string& name, float v)
    {
        if (b < 0 || b > 1) return;
        auto* d = findModule (buses[(size_t) b].type);
        const int k = d ? d->param (name) : -1;
        if (k >= 0 && k < (int) buses[(size_t) b].p.size()) buses[(size_t) b].p[(size_t) k] = clampf (v, d->params[(size_t) k].min, d->params[(size_t) k].max);
    }

    // ------------------------------------------------------------ construction
    int addModule (const std::string& type, int part, const std::string& label = {})
    {
        const ModuleDesc* d = findModule (type);
        ModuleState m;
        m.type = type;
        m.label = label;
        m.part = part;
        if (d)
            for (auto& pd : d->params)
            {
                m.p.push_back (pd.def);
                m.range.emplace_back (pd.def, pd.def); // fixe tant que le générateur ne donne pas de plage
            }
        modules.push_back (std::move (m));
        int idx = (int) modules.size() - 1;
        if (part >= 0 && part < (int) parts.size()) parts[(size_t) part].modules.push_back (idx);
        return idx;
    }

    void connect (int src, const std::string& out, int dst, const std::string& in, float amt = 1.0f)
    {
        if (src < 0 || dst < 0) return;
        auto* ds = findModule (modules[(size_t) src].type);
        auto* dd = findModule (modules[(size_t) dst].type);
        if (! ds || ! dd) return;
        int o = ds->out (out), i = dd->in (in);
        if (o < 0 || i < 0) return;
        cables.push_back ({ src, o, dst, i, amt });
    }

    void setParam (int m, const std::string& name, float v)
    {
        if (m < 0) return;
        auto* d = findModule (modules[(size_t) m].type);
        int k = d ? d->param (name) : -1;
        if (k >= 0) modules[(size_t) m].p[(size_t) k] = clampf (v, d->params[(size_t) k].min, d->params[(size_t) k].max);
    }

    // Fixe un réglage et sa plage de tirage ; la valeur est tirée dans la plage
    void setRange (int m, const std::string& name, float lo, float hi, float v)
    {
        if (m < 0) return;
        auto* d = findModule (modules[(size_t) m].type);
        int k = d ? d->param (name) : -1;
        if (k < 0) return;
        auto& pd = d->params[(size_t) k];
        lo = clampf (lo, pd.min, pd.max); hi = clampf (hi, pd.min, pd.max);
        if (hi < lo) std::swap (lo, hi);
        modules[(size_t) m].range[(size_t) k] = { lo, hi };
        modules[(size_t) m].p[(size_t) k] = clampf (v, pd.min, pd.max);
    }

    float getParam (int m, const std::string& name) const
    {
        auto* d = findModule (modules[(size_t) m].type);
        int k = d ? d->param (name) : -1;
        return k >= 0 ? modules[(size_t) m].p[(size_t) k] : 0.0f;
    }

    // Copie l'état actuel des modules d'une partie dans une variante
    void captureSlot (int part, int slot)
    {
        auto& pt = parts[(size_t) part];
        auto& s = pt.slots[(size_t) slot];
        s.p.clear(); s.data.clear();
        for (int m : pt.modules) { s.p.push_back (modules[(size_t) m].p); s.data.push_back (modules[(size_t) m].data); }
    }

    // Recopie une variante dans les modules de la partie
    void applySlot (int part, int slot)
    {
        auto& pt = parts[(size_t) part];
        auto& s = pt.slots[(size_t) slot];
        if (s.p.size() != pt.modules.size()) return;
        for (size_t k = 0; k < pt.modules.size(); ++k)
        {
            auto& m = modules[(size_t) pt.modules[k]];
            if (s.p[k].size() == m.p.size()) m.p = s.p[k];
            if (s.data[k].size() == m.data.size()) m.data = s.data[k];
        }
    }

    // Supprime une partie et ses modules, en renumérotant tout le reste
    void removePart (int part)
    {
        if (part < 0 || part >= (int) parts.size()) return;
        std::vector<int> remap (modules.size(), -1);
        std::vector<ModuleState> kept;
        for (size_t i = 0; i < modules.size(); ++i)
            if (modules[i].part != part)
            {
                remap[i] = (int) kept.size();
                kept.push_back (modules[i]);
                if (kept.back().part > part) kept.back().part -= 1;
            }
        std::vector<Cable> keptCables;
        for (auto c : cables)
            if (remap[(size_t) c.src] >= 0 && remap[(size_t) c.dst] >= 0)
            {
                c.src = remap[(size_t) c.src]; c.dst = remap[(size_t) c.dst];
                keptCables.push_back (c);
            }
        parts.erase (parts.begin() + part);
        std::vector<TrackLink> keptLinks;
        for (auto l : links)
        {
            if (l.from == part || l.to == part) continue;
            if (l.from > part) --l.from;
            if (l.to > part) --l.to;
            keptLinks.push_back (l);
        }
        links = std::move (keptLinks);
        for (auto& pt : parts)
        {
            for (auto& m : pt.modules) m = remap[(size_t) m];
            for (int k = (int) pt.routes.size() - 1; k >= 0; --k)
            {
                auto& r = pt.routes[(size_t) k];
                const bool toModule = r.dst >= 0;
                r.src = r.src >= 0 ? remap[(size_t) r.src] : -1;
                if (toModule) r.dst = remap[(size_t) r.dst];
                if (r.src < 0 || (toModule && r.dst < 0)) pt.eraseRoute (k);
            }
            if (pt.noteModule >= 0) pt.noteModule = remap[(size_t) pt.noteModule];
            if (pt.outModule >= 0) pt.outModule = remap[(size_t) pt.outModule];
            if (pt.chordModule >= 0) pt.chordModule = remap[(size_t) pt.chordModule];
        }
        if (clockModule >= 0) clockModule = remap[(size_t) clockModule];
        if (harmonyModule >= 0) harmonyModule = remap[(size_t) harmonyModule];
        modules = std::move (kept);
        cables = std::move (keptCables);
    }

    // ------------------------------------------------------------ retouches à la main (0.4.0)
    // Décale tous les indices de modules >= at de delta (insertion : +1 ; suppression : -1, après retrait)
    void shiftIndices (int at, int delta)
    {
        auto f = [&] (int& i) { if (i >= at) i += delta; };
        for (auto& c : cables) { f (c.src); f (c.dst); }
        for (auto& pt : parts)
        {
            for (auto& m : pt.modules) f (m);
            for (auto& r : pt.routes) { f (r.src); if (r.dst >= 0) f (r.dst); }
            if (pt.noteModule >= 0) f (pt.noteModule);
            if (pt.outModule >= 0) f (pt.outModule);
            if (pt.chordModule >= 0) f (pt.chordModule);
        }
        if (clockModule >= 0) f (clockModule);
        if (harmonyModule >= 0) f (harmonyModule);
    }

    // Insère un module à la position at (il sera calculé avant ceux qui suivent) et l'ajoute aux variantes de sa partie
    int insertModule (int at, ModuleState ms)
    {
        at = std::max (0, std::min (at, (int) modules.size()));
        shiftIndices (at, 1);
        const int part = ms.part;
        modules.insert (modules.begin() + at, std::move (ms));
        if (part >= 0 && part < (int) parts.size())
        {
            auto& pt = parts[(size_t) part];
            pt.modules.push_back (at);
            for (auto& sl : pt.slots)
                if (! sl.p.empty()) { sl.p.push_back (modules[(size_t) at].p); sl.data.push_back (modules[(size_t) at].data); }
        }
        return at;
    }

    // Le signal qui traverse un module d'effet : sortie -> entrée correspondante
    static const char* throughIn (const ModuleDesc& d, const std::string& out)
    {
        if (out == "OUT" && d.in ("IN") >= 0) return "IN";
        if ((out == "L" || out == "R") && d.in (out) >= 0) return out == "L" ? "L" : "R";
        return nullptr;
    }

    // Retire un module. S'il est traversé par le son (effet, filtre), ce qui entrait est rebranché sur ce qui sortait.
    void removeModule (int mi)
    {
        if (mi < 0 || mi >= (int) modules.size()) return;
        const ModuleDesc* d = findModule (modules[(size_t) mi].type);
        std::vector<Cable> add;
        if (d)
            for (auto& co : cables)
            {
                if (co.src != mi || co.dst == mi) continue;
                const char* tin = throughIn (*d, d->outs[(size_t) co.srcPort]);
                if (! tin) continue;
                const int ip = d->in (tin);
                for (auto& ci : cables)
                    if (ci.dst == mi && ci.dstPort == ip && ci.src != mi)
                        add.push_back ({ ci.src, ci.srcPort, co.dst, co.dstPort, ci.amt * co.amt });
            }
        std::vector<Cable> kept;
        for (auto& c : cables) if (c.src != mi && c.dst != mi) kept.push_back (c);
        for (auto& c : add)
        {
            bool dup = false;
            for (auto& k : kept) dup |= (k.src == c.src && k.srcPort == c.srcPort && k.dst == c.dst && k.dstPort == c.dstPort);
            if (! dup) kept.push_back (c);
        }
        cables = std::move (kept);
        const int part = modules[(size_t) mi].part;
        if (part >= 0 && part < (int) parts.size())
        {
            auto& pt = parts[(size_t) part];
            for (size_t k = 0; k < pt.modules.size(); ++k)
                if (pt.modules[k] == mi)
                {
                    pt.modules.erase (pt.modules.begin() + (long) k);
                    for (auto& sl : pt.slots)
                    {
                        if (k < sl.p.size()) sl.p.erase (sl.p.begin() + (long) k);
                        if (k < sl.data.size()) sl.data.erase (sl.data.begin() + (long) k);
                    }
                    break;
                }
        }
        for (auto& pt : parts)
            for (int k = (int) pt.routes.size() - 1; k >= 0; --k)
                if (k < (int) pt.routes.size() && (pt.routes[(size_t) k].src == mi || pt.routes[(size_t) k].dst == mi)) pt.eraseRoute (k);
        for (auto& pt : parts)
        {
            if (pt.noteModule == mi) pt.noteModule = -1;
            if (pt.outModule == mi) pt.outModule = -1;
            if (pt.chordModule == mi) pt.chordModule = -1;
        }
        if (clockModule == mi) clockModule = -1;
        if (harmonyModule == mi) harmonyModule = -1;
        modules.erase (modules.begin() + mi);
        shiftIndices (mi + 1, -1);
    }

    // Range les parties : perm[k] = ancienne position de la partie qui va en position k
    void reorderParts (const std::vector<int>& perm)
    {
        if (perm.size() != parts.size()) return;
        std::vector<Part> np;
        std::vector<int> newIdx (parts.size(), -1);
        for (size_t k = 0; k < perm.size(); ++k) { np.push_back (parts[(size_t) perm[k]]); newIdx[(size_t) perm[k]] = (int) k; }
        for (auto& ms : modules) if (ms.part >= 0 && ms.part < (int) newIdx.size()) ms.part = newIdx[(size_t) ms.part];
        for (auto& l : links)
        {
            if (l.from >= 0 && l.from < (int) newIdx.size()) l.from = newIdx[(size_t) l.from];
            if (l.to >= 0 && l.to < (int) newIdx.size()) l.to = newIdx[(size_t) l.to];
        }
        parts = std::move (np);
    }

    // Déplace la partie 'from' en position 'to'
    void movePart (int from, int to)
    {
        const int n = (int) parts.size();
        if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
        std::vector<int> perm;
        for (int i = 0; i < n; ++i) if (i != from) perm.push_back (i);
        perm.insert (perm.begin() + to, from);
        reorderParts (perm);
    }

    std::vector<int> partsOfRole (const std::string& role) const
    {
        std::vector<int> r;
        for (size_t i = 0; i < parts.size(); ++i) if (parts[i].role == role) r.push_back ((int) i);
        return r;
    }

    // ------------------------------------------------------------ sauvegarde
    static Json floats (const std::vector<float>& v)
    {
        Json a = Json::array();
        for (float f : v) a.push ((double) f);
        return a;
    }
    static std::vector<float> toFloats (const Json& j)
    {
        std::vector<float> v;
        for (size_t i = 0; i < j.size(); ++i) v.push_back ((float) j[i].num());
        return v;
    }

    Json toJson() const
    {
        Json j = Json::object();
        j.set ("format", 1);
        j.set ("style", styleId);
        j.set ("styleName", styleName);
        j.set ("root", root);
        j.set ("scale", scale);
        j.set ("tempo", tempo);
        j.set ("seed", (double) seed);
        if (! beat.empty()) { j.set ("beat", beat); j.set ("beatStyle", beatStyle); }
        if (! variante.empty()) j.set ("variante", variante);
        if (ouverture > 0.0f) j.set ("ouverture", (double) ouverture);
        j.set ("clock", clockModule);
        j.set ("harmony", harmonyModule);
        j.set ("glue", (double) glue);
        j.set ("ceiling", (double) ceiling);
        j.set ("autoLevel", autoLevel);
        Json bs = Json::array();
        for (size_t b = 0; b < buses.size(); ++b)
        {
            Json o = Json::object();
            o.set ("type", buses[b].type);
            o.set ("p", floats (buses[b].p));
            o.set ("db", (double) busDb[b]);
            bs.push (o);
        }
        j.set ("buses", bs);
        Json mods = Json::array();
        for (auto& m : modules)
        {
            Json o = Json::object();
            o.set ("type", m.type);
            o.set ("label", m.label);
            o.set ("part", m.part);
            o.set ("p", floats (m.p));
            o.set ("data", floats (m.data));
            Json r = Json::array();
            for (auto& pr : m.range) { Json q = Json::array(); q.push ((double) pr.first); q.push ((double) pr.second); r.push (q); }
            o.set ("range", r);
            if (m.x >= 0.0f) { o.set ("x", (double) m.x); o.set ("y", (double) m.y); }
            mods.push (o);
        }
        j.set ("modules", mods);
        Json cs = Json::array();
        for (auto& c : cables)
        {
            Json q = Json::array();
            q.push (c.src); q.push (c.srcPort); q.push (c.dst); q.push (c.dstPort); q.push ((double) c.amt);
            cs.push (q);
        }
        j.set ("cables", cs);
        Json ps = Json::array();
        for (auto& pt : parts)
        {
            Json o = Json::object();
            o.set ("role", pt.role);
            o.set ("desc", pt.desc);
            Json mi = Json::array();
            for (int m : pt.modules) mi.push (m);
            o.set ("modules", mi);
            o.set ("note", pt.noteModule);
            o.set ("notePitch", pt.notePitchPort);
            o.set ("noteGate", pt.noteGatePort);
            o.set ("out", pt.outModule);
            o.set ("chord", pt.chordModule);
            o.set ("locked", pt.locked);
            o.set ("mute", pt.mute);
            o.set ("glide", pt.glide);
            o.set ("solo", pt.solo);
            if (pt.notesFixed) o.set ("notesFixed", true);
            if (pt.midiIn) o.set ("midiIn", true);
            if (pt.straightKick) o.set ("straightKick", true);
            if (! pt.surprise.empty()) o.set ("surprise", pt.surprise);
            if (pt.stableDrumSound) o.set ("stableDrumSound", true);
            o.set ("seed", (double) pt.seed);
            Json sl = Json::array();
            for (auto& s : pt.slots)
            {
                Json so = Json::object();
                Json sp = Json::array(), sd = Json::array();
                for (auto& v : s.p) sp.push (floats (v));
                for (auto& v : s.data) sd.push (floats (v));
                so.set ("p", sp);
                so.set ("data", sd);
                sl.push (so);
            }
            o.set ("slots", sl);
            Json ro = Json::array();
            for (auto& r : pt.routes)
            {
                Json e = Json::array();
                e.push (r.src); e.push (r.srcPort); e.push (r.dst); e.push (r.dstParam);
                for (float d : r.depth) e.push ((double) d);
                ro.push (e);
            }
            o.set ("routes", ro);
            if (! pt.blocks.empty())
            {
                Json bl = Json::array();
                for (auto& b : pt.blocks)
                {
                    Json e = Json::array();
                    e.push (b.start); e.push (b.len); e.push (b.slot); e.push (b.transition ? 1 : 0); e.push (b.note);
                    bl.push (e);
                }
                o.set ("blocks", bl);
            }
            ps.push (o);
        }
        j.set ("parts", ps);
        // arrange
        Json sg = Json::object();
        sg.set ("on", song.on);
        sg.set ("length", song.length);
        sg.set ("loopStart", song.loopStart);
        sg.set ("loopEnd", song.loopEnd);
        Json se = Json::array();
        for (auto& s : song.sections)
        {
            Json e = Json::array();
            e.push (s.start); e.push (s.len); e.push (s.name);
            se.push (e);
        }
        sg.set ("sections", se);
        Json mv = Json::array();
        for (auto& [b, v] : song.movement) { mv.push ((double) b); mv.push ((double) v); }
        sg.set ("movement", mv);
        j.set ("song", sg);
        if (! links.empty())
        {
            Json ls = Json::array();
            for (auto& l : links)
            {
                Json e = Json::array();
                e.push (l.from); e.push (l.to); e.push (l.kind); e.push ((double) l.amount);
                ls.push (e);
            }
            j.set ("links", ls);
        }
        return j;
    }

    static Model fromJson (const Json& j)
    {
        Model m;
        m.styleId = j.get ("style").str();
        m.styleName = j.get ("styleName").str();
        m.root = (int) j.get ("root").num();
        m.scale = (int) j.get ("scale").num();
        m.tempo = j.get ("tempo").num (128.0);
        m.seed = (uint32_t) j.get ("seed").num();
        m.beat = j.get ("beat").str();
        m.beatStyle = j.get ("beatStyle").str();
        m.variante = j.get ("variante").str();
        m.ouverture = (float) j.get ("ouverture").num (0.0);
        m.clockModule = (int) j.get ("clock").num (-1);
        m.harmonyModule = (int) j.get ("harmony").num (-1);
        m.glue = (float) j.get ("glue").num (0.4);
        m.ceiling = (float) j.get ("ceiling").num (-0.3);
        m.autoLevel = j.get ("autoLevel").num (1.0) > 0.5;
        m.defaultBuses();
        auto& bs = j.get ("buses");
        for (size_t b = 0; b < bs.size() && b < m.buses.size(); ++b)
        {
            const ModuleDesc* d = findModule (bs[b].get ("type").str());
            if (! d) continue;
            ModuleState ms;
            ms.type = d->type;
            ms.part = -1;
            ms.label = m.buses[b].label;
            ms.p = toFloats (bs[b].get ("p"));
            while (ms.p.size() < d->params.size()) ms.p.push_back (d->params[ms.p.size()].def);
            ms.p.resize (d->params.size());
            for (float v : ms.p) ms.range.emplace_back (v, v);
            m.buses[b] = ms;
            m.busDb[b] = (float) bs[b].get ("db").num (m.busDb[b]);
        }
        auto& mods = j.get ("modules");
        for (size_t i = 0; i < mods.size(); ++i)
        {
            auto& o = mods[i];
            const ModuleDesc* d = findModule (o.get ("type").str());
            if (! d) return Model(); // fichier d'une version inconnue : rack vide
            ModuleState s;
            s.type = d->type;
            s.label = o.get ("label").str();
            s.part = (int) o.get ("part").num (-1);
            s.p = toFloats (o.get ("p"));
            s.data = toFloats (o.get ("data"));
            auto& r = o.get ("range");
            for (size_t k = 0; k < r.size(); ++k) s.range.emplace_back ((float) r[k][0].num(), (float) r[k][1].num());
            // compatibilité : compléter les réglages manquants
            while (s.p.size() < d->params.size()) s.p.push_back (d->params[s.p.size()].def);
            s.p.resize (d->params.size());
            while (s.range.size() < d->params.size()) { float v = s.p[s.range.size()]; s.range.emplace_back (v, v); }
            s.range.resize (d->params.size());
            s.x = (float) o.get ("x").num (-1.0);
            s.y = (float) o.get ("y").num (-1.0);
            m.modules.push_back (std::move (s));
        }
        const int nm = (int) m.modules.size();
        auto& cs = j.get ("cables");
        for (size_t i = 0; i < cs.size(); ++i)
        {
            Cable c { (int) cs[i][0].num(), (int) cs[i][1].num(), (int) cs[i][2].num(), (int) cs[i][3].num(), (float) cs[i][4].num (1.0) };
            if (c.src >= 0 && c.src < nm && c.dst >= 0 && c.dst < nm) m.cables.push_back (c);
        }
        auto& ps = j.get ("parts");
        for (size_t i = 0; i < ps.size(); ++i)
        {
            auto& o = ps[i];
            Part pt;
            pt.role = o.get ("role").str();
            pt.desc = o.get ("desc").str();
            auto& mi = o.get ("modules");
            for (size_t k = 0; k < mi.size(); ++k)
            {
                int idx = (int) mi[k].num();
                if (idx >= 0 && idx < nm) pt.modules.push_back (idx);
            }
            pt.noteModule = (int) o.get ("note").num (-1);
            pt.notePitchPort = (int) o.get ("notePitch").num (-1);
            pt.noteGatePort = (int) o.get ("noteGate").num (0);
            pt.outModule = (int) o.get ("out").num (-1);
            pt.chordModule = (int) o.get ("chord").num (-1);
            pt.locked = o.get ("locked").num() > 0.5;
            pt.mute = o.get ("mute").num() > 0.5;
            pt.glide = o.get ("glide").num() > 0.5;
            pt.solo = o.get ("solo").num() > 0.5;
            pt.notesFixed = o.get ("notesFixed").num() > 0.5;
            pt.midiIn = o.get ("midiIn").num() > 0.5;
            pt.stableDrumSound = o.get ("stableDrumSound").num() > 0.5;
            pt.straightKick = pt.role == "KICK" && o.get ("straightKick").num() > 0.5;
            pt.surprise = o.get ("surprise").str();
            pt.seed = (uint32_t) o.get ("seed").num();
            auto& sl = o.get ("slots");
            for (size_t s = 0; s < sl.size() && s < (size_t) kNumSlots; ++s)
            {
                auto& sp = sl[s].get ("p");
                auto& sd = sl[s].get ("data");
                for (size_t k = 0; k < sp.size(); ++k) pt.slots[s].p.push_back (toFloats (sp[k]));
                for (size_t k = 0; k < sd.size(); ++k) pt.slots[s].data.push_back (toFloats (sd[k]));
            }
            auto& ro = o.get ("routes");
            for (size_t k = 0; k < ro.size(); ++k)
            {
                auto& e = ro[k];
                if (e.size() < 4 + (size_t) kNumSlots) continue;
                ModRoute r;
                r.src = (int) e[0].num(); r.srcPort = (int) e[1].num(); r.dst = (int) e[2].num(); r.dstParam = (int) e[3].num();
                for (int sl = 0; sl < kNumSlots; ++sl) r.depth[(size_t) sl] = (float) e[4 + (size_t) sl].num();
                if (r.src >= 0 && r.src < nm && r.dst < nm) pt.routes.push_back (r);
            }
            auto& bl = o.get ("blocks");
            for (size_t k = 0; k < bl.size(); ++k)
            {
                auto& e = bl[k];
                if (e.size() < 4) continue;
                SongBlock b;
                b.start = std::max (0, (int) e[0].num());
                b.len = std::max (1, (int) e[1].num());
                b.slot = std::max (0, std::min (kNumSlots - 1, (int) e[2].num()));
                b.transition = e[3].num() > 0.5;
                if (e.size() > 4) b.note = e[4].str();
                pt.blocks.push_back (b);
            }
            if (roleIndex (pt.role) < 0) continue;
            // compatibilité : les variantes d'un ancien rack n'ont pas les réglages ajoutés depuis
            for (auto& sl2 : pt.slots)
                for (size_t k = 0; k < sl2.p.size() && k < pt.modules.size(); ++k)
                {
                    const int mi = pt.modules[k];
                    if (mi < 0 || mi >= (int) m.modules.size()) continue;
                    auto& cur = m.modules[(size_t) mi].p;
                    while (sl2.p[k].size() < cur.size()) sl2.p[k].push_back (cur[sl2.p[k].size()]);
                }
            m.parts.push_back (std::move (pt));
        }
        auto& sg = j.get ("song");
        m.song.on = sg.get ("on").num (0.0) > 0.5;
        m.song.length = std::max (4, std::min (512, (int) sg.get ("length").num (64.0)));
        m.song.loopStart = (int) sg.get ("loopStart").num (0.0);
        m.song.loopEnd = (int) sg.get ("loopEnd").num (0.0);
        auto& se = sg.get ("sections");
        for (size_t k = 0; k < se.size(); ++k)
            if (se[k].size() >= 3) m.song.sections.push_back ({ (int) se[k][0].num(), std::max (1, (int) se[k][1].num()), se[k][2].str() });
        auto& mv = sg.get ("movement");
        for (size_t k = 0; k + 1 < mv.size(); k += 2) m.song.movement.push_back ({ (float) mv[k].num(), (float) mv[k + 1].num() });
        auto& ls = j.get ("links");
        for (size_t k = 0; k < ls.size(); ++k)
        {
            auto& e = ls[k];
            if (e.size() < 4) continue;
            TrackLink l { (int) e[0].num(), (int) e[1].num(), (int) e[2].num(), (float) e[3].num() };
            if (l.from >= 0 && l.to >= 0 && l.from < (int) m.parts.size() && l.to < (int) m.parts.size() && l.from != l.to && l.kind >= 0 && l.kind <= 2) m.links.push_back (l);
        }
        return m;
    }
};
} // namespace rr
