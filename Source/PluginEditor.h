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

/** Ein Effekt-Slot: Typauswahl, drei effektspezifische Regler, Tone, Mix. */
class SlotPanel : public juce::Component
{
public:
    explicit SlotPanel (DistortionBankProcessor&);
    void attach (int band, int slot);
    void refreshFromParameter();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void typeChosenByUser();

    DistortionBankProcessor& proc;
    int bandIndex = 0, slotIndex = 0, shownType = -1;
    juce::ComboBox typeBox;
    juce::Label title, category;
    std::array<Knob, 5> knobs; // P1, P2, P3, Tone, Mix
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5> attachments;
    juce::RangedAudioParameter* typeParam = nullptr;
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

    DistortionBankProcessor& proc;
    ui::LookAndFeel lnf;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    // Global
    ui::Knob input, wet, dryThru, output;
    juce::ToggleButton autoGain { "Auto Gain" };
    juce::ComboBox oversampling, bandCount;
    juce::Label osLabel, bandsLabel;
    std::unique_ptr<SA> inputAtt, wetAtt, dryAtt, outputAtt;
    std::unique_ptr<BA> autoGainAtt;
    std::unique_ptr<CA> osAtt, bandsAtt;

    ui::CrossoverView crossoverView;

    // Band
    int band = 0;
    juce::Label bandTitle;
    ui::Knob bandGain, bandMix;
    juce::ToggleButton solo { "Solo" }, mute { "Mute" }, bypass { "Bypass" };
    std::unique_ptr<SA> bandGainAtt, bandMixAtt;
    std::unique_ptr<BA> soloAtt, muteAtt, bypassAtt;

    std::array<std::unique_ptr<ui::SlotPanel>, dbank::kSlotsPerBand> slotPanels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DistortionBankEditor)
};
