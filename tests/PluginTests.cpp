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
        setParam (proc->apvts, ids::slot (0, 1, "type"), 11.0f); // Soft Clip
        setParam (proc->apvts, ids::slot (1, 0, "type"), 2.0f);  // Tube Triode
        setParam (proc->apvts, ids::slot (1, 1, "type"), 22.0f); // Wavefolder
        setParam (proc->apvts, ids::slot (1, 2, "type"), 40.0f); // Phaser
        setParam (proc->apvts, ids::dryThru, 0.25f);
        proc->prepareToPlay (48000.0, 512);
        float peak = 0.0f;
        processAndCheck (*proc, 20, 512, peak);

        std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditorIfNeeded());
        CHECK (editor != nullptr, "Editor fehlt");
        // Klick in jedes Band der Bandansicht muss dieses Band auswählen
        if (editor != nullptr)
        {
            editor->setSize (1040, 680);
            ui::CrossoverView* view = nullptr;
            for (auto* c : editor->getChildren())
                if (auto* v = dynamic_cast<ui::CrossoverView*> (c)) view = v;
            CHECK (view != nullptr, "Bandansicht fehlt");
            if (view != nullptr)
            {
                auto src = juce::Desktop::getInstance().getMainMouseSource();
                for (int b = 0; b < 3; ++b)
                {
                    const float lo = b == 0 ? 20.0f : proc->apvts.getRawParameterValue (ids::crossover (b - 1))->load();
                    const float hi = b == 2 ? 20000.0f : proc->apvts.getRawParameterValue (ids::crossover (b))->load();
                    const float f = std::sqrt (lo * hi);
                    const float x = std::log (f / 20.0f) / std::log (1000.0f) * (float) view->getWidth();
                    const juce::Point<float> pos (x, 40.0f);
                    juce::MouseEvent e (src, pos, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, view, view, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
                    view->mouseDown (e);
                    view->mouseUp (e);
                    CHECK (view->selectedBand == b, "Klick auf Band %d waehlt Band %d (x=%.0f, Breite %d)", b + 1, view->selectedBand + 1, x, view->getWidth());
                }
            }
        }
        // Bandauswahl per Reiter, Vollband-Modus, Effekt-Blättern und Effekt-Übersicht
        if (editor != nullptr)
        {
            editor->setSize (1040, 680);
            std::vector<ui::SlotPanel*> panels;
            ui::EffectBrowser* browser = nullptr;
            std::vector<juce::TextButton*> topButtons;
            for (auto* c : editor->getChildren())
            {
                if (auto* sp = dynamic_cast<ui::SlotPanel*> (c)) panels.push_back (sp);
                if (auto* br = dynamic_cast<ui::EffectBrowser*> (c)) browser = br;
                if (auto* tb = dynamic_cast<juce::TextButton*> (c)) topButtons.push_back (tb);
            }
            CHECK (panels.size() == (size_t) dbank::kSlotsPerBand && browser != nullptr, "Slots/Browser fehlen");

            // Reiter "Band 3" anklicken -> Slots zeigen Band 3
            for (auto* tb : topButtons)
                if (tb->getButtonText() == "Band 3" && tb->onClick) tb->onClick();
            CHECK (! panels.empty() && panels[0]->getBand() == 2, "Reiter Band 3 waehlt nicht Band 3");

            // Vollband: Knopf "Aus" setzt 1 Band
            for (auto* tb : topButtons)
                if (tb->getButtonText() == "Aus" && tb->onClick) tb->onClick();
            CHECK (juce::roundToInt (proc->apvts.getRawParameterValue (ids::numBands)->load()) == 1, "Vollband nicht aktiv");
            CHECK (! panels.empty() && panels[0]->getBand() == 0, "Vollband: Band 1 nicht gewaehlt");
            if (argc > 2) snapshot (*editor, juce::File (juce::String (argv[2])));

            // Blättern: nächster Effekt nach Transformer (Band 1, Slot 1)
            if (! panels.empty())
            {
                const auto& order = ui::browserOrder();
                auto* p0 = panels[0];
                const int before = p0->getShownType();
                const auto it = std::find (order.begin(), order.end(), before);
                const int expected = order[(size_t) ((std::distance (order.begin(), it) + 1) % (long) order.size())];
                for (auto* c : p0->getChildren())
                    if (auto* tb = dynamic_cast<juce::TextButton*> (c))
                        if (tb->getButtonText() == ">" && tb->onClick) tb->onClick();
                CHECK (juce::roundToInt (proc->apvts.getRawParameterValue (ids::slot (0, 0, "type"))->load()) == expected, "Weiter-Pfeil");

                // Leerer Slot 3 -> Übersicht öffnen und "Fuzz" wählen
                auto* p2 = panels[2];
                CHECK (p2->getShownType() == 0, "Slot 3 sollte leer sein");
                if (p2->onBrowse) p2->onBrowse (*p2);
                CHECK (browser != nullptr && browser->isVisible(), "Uebersicht nicht offen");
                if (browser != nullptr && argc > 3) snapshot (*editor, juce::File (juce::String (argv[3])));
                if (browser != nullptr)
                    for (auto* c : browser->getChildren())
                        if (auto* tb = dynamic_cast<juce::TextButton*> (c))
                            if (tb->getButtonText() == "Fuzz" && tb->onClick) { tb->onClick(); break; }
                CHECK (juce::roundToInt (proc->apvts.getRawParameterValue (ids::slot (0, 2, "type"))->load()) == 17, "Fuzz nicht gewaehlt");
                CHECK (browser == nullptr || ! browser->isVisible(), "Uebersicht nicht geschlossen");
            }

            setParam (proc->apvts, ids::numBands, 3.0f);
            editor->resized();
            if (argc > 1) snapshot (*editor, juce::File (juce::String (argv[1])));
        }
    }

    std::printf (failures == 0 ? "Alle Plugin-Tests bestanden.\n" : "%d Fehler.\n", failures);
    return failures == 0 ? 0 : 1;
}
