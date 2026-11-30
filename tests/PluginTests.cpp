// Integrationstest des kompletten Plugins (Processor + Editor), ohne Host.
// - alle Oversampling-Stufen, alle Effekttypen in allen Bändern, wechselnde Blockgrößen
// - State speichern/laden
// - Editor erzeugen und als PNG rendern (optional: Pfad als erstes Argument)

#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

namespace
{
void setParam (juce::AudioProcessorValueTreeState& s, const juce::String& id, float value)
{
    auto* p = s.getParameter (id);
    jassert (p != nullptr);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

bool processAndCheck (DistortionBankProcessor& proc, int blocks, int blockSize, float& peakOut)
{
    juce::AudioBuffer<float> buf (2, blockSize);
    juce::MidiBuffer midi;
    juce::Random rng (42);
    bool finite = true;
    static double phase = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const float x = 0.5f * (float) std::sin (phase) + 0.05f * (rng.nextFloat() * 2.0f - 1.0f);
            phase += juce::MathConstants<double>::twoPi * 220.0 / 48000.0;
            buf.setSample (0, i, x);
            buf.setSample (1, i, x * 0.9f);
        }
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < blockSize; ++i)
            {
                const float v = buf.getSample (c, i);
                finite = finite && std::isfinite (v);
                peakOut = std::max (peakOut, std::abs (v));
            }
    }
    return finite;
}

void snapshot (juce::Component& c, const juce::File& file)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (img, out);
    std::printf ("Screenshot: %s\n", file.getFullPathName().toRawUTF8());
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto& reg = dbank::getEffectRegistry();

    auto proc = std::make_unique<DistortionBankProcessor>();
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);

    // 1) Oversampling-Stufen: Latenz und Stabilität
    for (int os = 0; os < 4; ++os)
    {
        setParam (proc->apvts, ids::oversampling, (float) os);
        proc->prepareToPlay (48000.0, 512);
        float peak = 0.0f;
        CHECK (processAndCheck (*proc, 40, 512, peak), "OS %d: nicht endlich", os);
        CHECK (peak > 0.01f && peak < 8.0f, "OS %d: Pegel unplausibel %.3f", os, peak);
        CHECK ((os == 0) == (proc->getLatencySamples() == 0), "OS %d: Latenz %d", os, proc->getLatencySamples());
        std::printf ("Oversampling %dx: Latenz %d Samples, Peak %.3f\n", 1 << os, proc->getLatencySamples(), peak);
    }

    // 2) Jeder Effekttyp in jedem Band (4 Bänder, 4x Oversampling), auch mit größeren Blöcken als angekündigt
    setParam (proc->apvts, ids::numBands, 4.0f);
    setParam (proc->apvts, ids::oversampling, 2.0f);
    setParam (proc->apvts, ids::dryThru, 0.3f);
    for (int t = 1; t < (int) reg.size(); ++t)
    {
        for (int b = 0; b < dbank::kMaxBands; ++b)
            setParam (proc->apvts, ids::slot (b, b % dbank::kSlotsPerBand, "type"), (float) t);
        proc->prepareToPlay (48000.0, 512);
        float peak = 0.0f;
        CHECK (processAndCheck (*proc, 8, 512, peak), "%s: nicht endlich", reg[(size_t) t].name.c_str());
        CHECK (processAndCheck (*proc, 2, 1500, peak), "%s: großer Block nicht endlich", reg[(size_t) t].name.c_str());
        CHECK (peak < 16.0f, "%s: Pegel %.2f", reg[(size_t) t].name.c_str(), peak);
    }

    // 3) Dry Thru allein: Wet 0, Dry Thru 100 % -> Signal kommt (allpass-gefiltert) mit vollem Pegel durch
    {
        setParam (proc->apvts, ids::wet, 0.0f);
        setParam (proc->apvts, ids::dryThru, 1.0f);
        setParam (proc->apvts, ids::oversampling, 0.0f);
        proc->prepareToPlay (48000.0, 512);
        float peak = 0.0f;
        processAndCheck (*proc, 60, 512, peak);
        CHECK (peak > 0.45f && peak < 0.7f, "Dry Thru: Peak %.3f", peak);
        setParam (proc->apvts, ids::wet, 1.0f);
        setParam (proc->apvts, ids::dryThru, 0.0f);
    }

    // 4) State speichern und in neue Instanz laden
    {
        setParam (proc->apvts, ids::slot (2, 1, "type"), 17.0f);
        setParam (proc->apvts, ids::slot (2, 1, "p2"), 0.123f);
        setParam (proc->apvts, ids::crossover (1), 1234.0f);
        juce::MemoryBlock mb;
        proc->getStateInformation (mb);
        auto other = std::make_unique<DistortionBankProcessor>();
        other->setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (juce::roundToInt (other->apvts.getRawParameterValue (ids::slot (2, 1, "type"))->load()) == 17, "State: Typ");
        CHECK (std::abs (other->apvts.getRawParameterValue (ids::slot (2, 1, "p2"))->load() - 0.123f) < 1.0e-3f, "State: P2");
        CHECK (std::abs (other->apvts.getRawParameterValue (ids::crossover (1))->load() - 1234.0f) < 1.0f, "State: Crossover");
    }

    // 5) Editor erzeugen (und optional rendern)
    {
        setParam (proc->apvts, ids::numBands, 3.0f);
        setParam (proc->apvts, ids::slot (0, 0, "type"), 4.0f);  // Transformer
        setParam (proc->apvts, ids::slot (0, 1, "type"), 54.0f); // Compressor
        setParam (proc->apvts, ids::slot (1, 0, "type"), 2.0f);  // Tube Triode
        setParam (proc->apvts, ids::slot (1, 1, "type"), 22.0f); // Wavefolder
        setParam (proc->apvts, ids::slot (1, 2, "type"), 40.0f); // Phaser
        setParam (proc->apvts, ids::dryThru, 0.25f);
        proc->prepareToPlay (48000.0, 512);
        float peak = 0.0f;
        processAndCheck (*proc, 20, 512, peak);

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
        CHECK (editor != nullptr, "Editor fehlt");
        if (editor != nullptr && argc > 1)
        {
            editor->setSize (1000, 660);
            snapshot (*editor, juce::File (juce::String (argv[1])));
        }
    }

    std::printf (failures == 0 ? "Alle Plugin-Tests bestanden.\n" : "%d Fehler.\n", failures);
    return failures == 0 ? 0 : 1;
}
