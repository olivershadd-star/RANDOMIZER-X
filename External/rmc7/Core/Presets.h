#pragma once

#include "Project.h"

// Banque de sons ANKS : des Tones originaux, construits uniquement par synthese.
// Aucun son de Roland n'est copie : ce sont des points de depart a retravailler.

namespace mcr7
{
    int  numTonePresets();
    const char* tonePresetName (int index);
    const char* tonePresetCategory (int index);
    void applyTonePreset (ToneData& tone, int index);
    int  findTonePreset (const juce::String& name);   // -1 si absent

    // Kits ANKS (sons de synthese du generateur interne)
    int  numKitPresets();
    const char* kitPresetName (int index);
    void applyKitPreset (Project& project, int track, int index);
}
