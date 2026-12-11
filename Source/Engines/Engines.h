// RANDOMIZER - ANKS Labs
// Moteurs et modules venus des autres instruments, branchés comme modules du rack.
// Depuis 0.6.0 : des modules unitaires plutôt que des instruments entiers.
//   TONE   : la ligne tone de RMC7 (banque ANKS de 128 sons, réglages communs)
//   MFX    : les effets de RMC7 ; SCATTER : ses effets rythmiques
//   SHAPER : les waveshapers de Surge XT
//   registerSurge()   : FILTER, OSC et les effets de Surge (SurgeModules.cpp)
//   registerModular() : EXCITER, RESONATOR, GRANULAR, FREEZE, SEMI, WTABLE, COMBULATOR, FRAGMENT (ModularModules.cpp)
//   registerPlaits()  : PLAITS, les 24 moteurs de Plaits de Mutable Instruments (PlaitsModule.cpp)
//   Gardés pour les anciens racks, plus tirés : MS1, FXR, KIT, RESO
#pragma once

namespace rr::engines
{
// À appeler une fois au démarrage, avant tout usage du catalogue de modules.
void registerAll();
void registerSurge();
void registerModular();
void registerPlaits();
}
