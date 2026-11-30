#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/Engine.h"

namespace ids
{
inline const juce::String input = "input";
inline const juce::String output = "output";
inline const juce::String wet = "wet";
inline const juce::String dryThru = "drythru";
inline const juce::String autoGain = "autogain";
inline const juce::String oversampling = "oversampling";
inline const juce::String numBands = "bands";

inline juce::String crossover (int i) { return "xover" + juce::String (i + 1); }

inline juce::String band (int b, const char* what) { return "b" + juce::String (b + 1) + "_" + what; }
inline juce::String slot (int b, int s, const char* what) { return "b" + juce::String (b + 1) + "_s" + juce::String (s + 1) + "_" + what; }
} // namespace ids

namespace defaults
{
/** Start-Belegung: Bass Transformer, Mitten Tube, Höhen Tape, Air Exciter. */
inline dbank::Engine::TypeGrid typeGrid()
{
    dbank::Engine::TypeGrid g {};
    g[0][0] = 4;  // Transformer
    g[1][0] = 2;  // Tube Triode
    g[2][0] = 1;  // Tape
    g[3][0] = 8;  // Exciter
    return g;
}
inline constexpr float crossover[3] = { 180.0f, 2200.0f, 8000.0f };
} // namespace defaults

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
