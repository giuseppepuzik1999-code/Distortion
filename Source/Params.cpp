#include "Params.h"

namespace
{
juce::NormalisableRange<float> freqRange (float lo, float hi)
{
    return { lo, hi, [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float, float, float v) { return v; } };
}

juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
juce::String hz (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }
juce::String db (float v, int) { return juce::String (v, 1) + " dB"; }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const int version = 1;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (percent);
    auto dbAttr = AudioParameterFloatAttributes().withStringFromValueFunction (db).withLabel ("dB");
    auto hzAttr = AudioParameterFloatAttributes().withStringFromValueFunction (hz);

    // --- Global
    auto global = std::make_unique<AudioProcessorParameterGroup> ("global", "Global", "|");
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::input, version }, "Input", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, version }, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttr));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::wet, version }, "Wet", NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
    global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::dryThru, version }, "Dry Thru", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
    global->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::autoGain, version }, "Auto Gain", false));
    global->addChild (std::make_unique<AudioParameterChoice> (ParameterID { ids::oversampling, version }, "Oversampling",
                                                              StringArray { "Aus", "2x", "4x", "8x" }, 1,
                                                              AudioParameterChoiceAttributes().withAutomatable (false)));
    global->addChild (std::make_unique<AudioParameterInt> (ParameterID { ids::numBands, version }, "Bands", 1, dbank::kMaxBands, 3));
    for (int i = 0; i < dbank::kMaxBands - 1; ++i)
        global->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::crossover (i), version }, "Crossover " + String (i + 1),
                                                                 freqRange (20.0f, 20000.0f), defaults::crossover[i], hzAttr));
    layout.add (std::move (global));

    // --- Effekttypen als Liste
    StringArray typeNames;
    const auto& reg = dbank::getEffectRegistry();
    for (const auto& info : reg)
        typeNames.add (info.name);

    const auto grid = defaults::typeGrid();

    for (int b = 0; b < dbank::kMaxBands; ++b)
    {
        const String bandName = "Band " + String (b + 1);
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), bandName, "|");
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::band (b, "gain"), version }, bandName + " Gain", NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f, dbAttr));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::band (b, "mix"), version }, bandName + " Mix", NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::band (b, "mute"), version }, bandName + " Mute", false));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::band (b, "solo"), version }, bandName + " Solo", false));
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { ids::band (b, "bypass"), version }, bandName + " Bypass", false));

        for (int s = 0; s < dbank::kSlotsPerBand; ++s)
        {
            const String slotName = bandName + " Slot " + String (s + 1);
            const int defType = grid[(size_t) b][(size_t) s];
            const auto& info = reg[(size_t) defType];
            // Effekttyp-Wechsel baut Objekte -> nicht automatisierbar
            group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { ids::slot (b, s, "type"), version }, slotName + " Type",
                                                                     typeNames, defType, AudioParameterChoiceAttributes().withAutomatable (false)));
            group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::slot (b, s, "p1"), version }, slotName + " P1", NormalisableRange<float> (0.0f, 1.0f), info.defaults[0], pct));
            group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::slot (b, s, "p2"), version }, slotName + " P2", NormalisableRange<float> (0.0f, 1.0f), info.defaults[1], pct));
            group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::slot (b, s, "p3"), version }, slotName + " P3", NormalisableRange<float> (0.0f, 1.0f), info.defaults[2], pct));
            group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::slot (b, s, "tone"), version }, slotName + " Tone", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
                                                                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)); })));
            group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { ids::slot (b, s, "mix"), version }, slotName + " Mix", NormalisableRange<float> (0.0f, 1.0f), info.defaultMix, pct));
        }
        layout.add (std::move (group));
    }
    return layout;
}
