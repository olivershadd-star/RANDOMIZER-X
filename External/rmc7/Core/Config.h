#pragma once

// MCR7 - ANKS Labs
// Constantes de taille de la machine.
// Le MC-101 a 4 pistes. Pour la future version MC-707, il suffira de passer
// kNumTracks a 8 : tout le reste du code lit cette valeur.

namespace mcr7
{
    constexpr int kNumTracks      = 4;   // MC-101 : 4, MC-707 : 8
    constexpr int kClipsPerTrack  = 16;  // un clip par pad
    constexpr int kMaxSteps       = 128; // Step Length 1-128
    constexpr int kStepsPerPage   = 16;  // une mesure = 16 pads
    constexpr int kDrumInsts      = 16;  // un instrument par pad
    constexpr int kNotesPerStep   = 4;   // notes empilees sur un pas TONE
    constexpr int kToneVoices     = 16;  // polyphonie par piste TONE (unison compris)
    constexpr int kDrumVoices     = 24;  // polyphonie par piste DRUM
    constexpr int kNumPads        = 16;

    inline const char* versionString()
    {
       #ifdef MCR7_VERSION_STRING
        return MCR7_VERSION_STRING;
       #else
        return "0.1.0";
       #endif
    }
}
