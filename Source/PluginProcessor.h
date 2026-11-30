#pragma once

#include "Params.h"

class DistortionBankProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    DistortionBankProcessor();
    ~DistortionBankProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    float getBandLevel (int band) const noexcept { return engine.getBandLevel (band); }
    float getAutoGainDb() const noexcept { return engine.getAutoGainDb(); }

private:
    void timerCallback() override;
    void prepareEngine();
    dbank::Engine::TypeGrid readTypeGrid() const;
    void readEngineParams (dbank::EngineParams& p) const noexcept;

    dbank::Engine engine;
    juce::CriticalSection engineLock; // schützt die Nicht-Echtzeit-Aufrufe der Engine untereinander

    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> oversamplers; // [0] ungenutzt (1x)
    std::atomic<int> activeOs { -1 };
    double baseRate = 0.0;
    int baseBlock = 0;

    juce::SmoothedValue<float> inputGain, outputGain;
    dbank::EngineParams engineParams;

    // Gecachte Parameter-Zeiger
    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pWet = nullptr;
    std::atomic<float>* pDryThru = nullptr;
    std::atomic<float>* pAutoGain = nullptr;
    std::atomic<float>* pOversampling = nullptr;
    std::atomic<float>* pNumBands = nullptr;
    std::array<std::atomic<float>*, dbank::kMaxBands - 1> pCrossover {};

    struct SlotPtrs { std::atomic<float>* type, * p1, * p2, * p3, * tone, * mix; };
    struct BandPtrs
    {
        std::atomic<float>* gain, * mix, * mute, * solo, * bypass;
        std::array<SlotPtrs, dbank::kSlotsPerBand> slots;
    };
    std::array<BandPtrs, dbank::kMaxBands> pBands {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DistortionBankProcessor)
};
