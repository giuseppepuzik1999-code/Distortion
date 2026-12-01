#pragma once

#include "PluginProcessor.h"

namespace ui
{
const juce::Colour background { 0xff15161a };
const juce::Colour panel { 0xff1f2127 };
const juce::Colour panelLight { 0xff2a2d35 };
const juce::Colour text { 0xffe8e6e3 };
const juce::Colour textDim { 0xff8d8f96 };
const juce::Colour accent { 0xffff7a3d };

inline juce::Colour bandColour (int b)
{
    static const juce::Colour c[] = { juce::Colour (0xffe0533d), juce::Colour (0xffe8a33a), juce::Colour (0xff4fb7a5), juce::Colour (0xff6c8cff) };
    return c[juce::jlimit (0, 3, b)];
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& bg, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

/** Drehregler mit Beschriftung darüber und Wert darunter. */
class Knob : public juce::Component
{
public:
    Knob();
    void setLabel (const juce::String& t) { label.setText (t, juce::dontSendNotification); }
    void setColour (juce::Colour c) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); }
    void resized() override;

    juce::Slider slider;
    juce::Label label;
};

/** Frequenzband-Ansicht: zeigt die Bänder, lässt die Crossover ziehen und ein Band auswählen. */
class CrossoverView : public juce::Component, private juce::Timer
{
public:
    explicit CrossoverView (DistortionBankProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    std::function<void (int)> onBandSelected;
    int selectedBand = 0;

private:
    void timerCallback() override { repaint(); }
    float freqToX (float f) const;
    float xToFreq (float x) const;
    int numBands() const;
    float crossover (int i) const;
    int hitCrossover (float x) const;

    DistortionBankProcessor& proc;
    int dragging = -1;
};

/** Reihenfolge der Effekte in der Übersicht und beim Blättern (nach Kategorie, ohne "leer"). */
const std::vector<int>& browserOrder();
const std::vector<dbank::Category>& browserCategories();

/** Effekt-Übersicht: legt sich über die Oberfläche, ein Klick auf einen Effekt wählt ihn für den Slot. */
class EffectBrowser : public juce::Component
{
public:
    EffectBrowser();
    void open (int band, int slot, int currentType, std::function<void (int)> onPick);
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    juce::Rectangle<int> panelBounds() const;

    std::vector<std::unique_ptr<juce::TextButton>> buttons; // Index = Position in browserOrder()
    std::vector<std::unique_ptr<juce::Label>> headings;
    juce::TextButton closeButton { juce::String::fromUTF8 ("Schlie\xc3\x9f" "en") };
    juce::String title;
    juce::Colour colour;
    std::function<void (int)> pick;
};

/** Ein Effekt-Slot: Effekt per Übersicht wählen oder mit Pfeilen blättern, drei effektspezifische Regler, Tone, Mix. */
class SlotPanel : public juce::Component
{
public:
    explicit SlotPanel (DistortionBankProcessor&);
    void attach (int band, int slot);
    void refreshFromParameter();
    void setSlotType (int type);
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (SlotPanel&)> onBrowse;
    int getBand() const noexcept { return bandIndex; }
    int getSlot() const noexcept { return slotIndex; }
    int getShownType() const noexcept { return shownType; }

private:
    void step (int direction);

    DistortionBankProcessor& proc;
    int bandIndex = 0, slotIndex = 0, shownType = -1;
    juce::TextButton addButton, nameButton, prevButton { "<" }, nextButton { ">" }, clearButton { "x" };
    juce::Label title, category;
    std::array<Knob, 5> knobs; // P1, P2, P3, Tone, Mix
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5> attachments;
};
} // namespace ui

class DistortionBankEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DistortionBankEditor (DistortionBankProcessor&);
    ~DistortionBankEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectBand (int b);
    void setNumBands (int n);
    void refreshBandButtons();

    DistortionBankProcessor& proc;
    ui::LookAndFeel lnf;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    // Global
    ui::Knob input, wet, dryThru, output;
    juce::ToggleButton autoGain { "Auto Gain" };
    juce::ComboBox oversampling;
    juce::Label osLabel;
    std::unique_ptr<SA> inputAtt, wetAtt, dryAtt, outputAtt;
    std::unique_ptr<BA> autoGainAtt;
    std::unique_ptr<CA> osAtt;

    // Frequenzweiche: Vollband / 2 / 3 / 4 Bänder
    juce::Label splitLabel;
    std::array<juce::TextButton, dbank::kMaxBands> splitButtons;
    int shownNumBands = -1;

    ui::CrossoverView crossoverView;

    // Band
    int band = 0;
    std::array<juce::TextButton, dbank::kMaxBands> bandTabs;
    ui::Knob bandGain, bandMix;
    juce::ToggleButton solo { "Solo" }, mute { "Mute" }, bypass { "Bypass" };
    std::unique_ptr<SA> bandGainAtt, bandMixAtt;
    std::unique_ptr<BA> soloAtt, muteAtt, bypassAtt;

    std::array<std::unique_ptr<ui::SlotPanel>, dbank::kSlotsPerBand> slotPanels;
    ui::EffectBrowser browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DistortionBankEditor)
};
