// RANDOMIZER X - ANKS Labs
// Ce que tous les fichiers du processeur partagent (0.2.1).
#pragma once

#include "../PluginProcessor.h"
#include "../PluginEditor.h"
#include "../Engines/Engines.h"

#include <BinaryData.h>

using namespace rr;

inline juce::String U8 (const char* t) { return juce::String::fromUTF8 (t); }
