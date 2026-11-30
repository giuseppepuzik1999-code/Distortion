#include "PluginProcessor.h"
#include "PluginEditor.h"

DistortionBankProcessor::DistortionBankProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DistortionBank", createParameterLayout())
{
    pInput = apvts.getRawParameterValue (ids::input);
    pOutput = apvts.getRawParameterValue (ids::output);
    pWet = apvts.getRawParameterValue (ids::wet);
    pDryThru = apvts.getRawParameterValue (ids::dryThru);
    pAutoGain = apvts.getRawParameterValue (ids::autoGain);
    pOversampling = apvts.getRawParameterValue (ids::oversampling);
    pNumBands = apvts.getRawParameterValue (ids::numBands);
    for (int i = 0; i < dbank::kMaxBands - 1; ++i)
        pCrossover[(size_t) i] = apvts.getRawParameterValue (ids::crossover (i));

    for (int b = 0; b < dbank::kMaxBands; ++b)
    {
        auto& bp = pBands[(size_t) b];
        bp.gain = apvts.getRawParameterValue (ids::band (b, "gain"));
        bp.mix = apvts.getRawParameterValue (ids::band (b, "mix"));
        bp.mute = apvts.getRawParameterValue (ids::band (b, "mute"));
        bp.solo = apvts.getRawParameterValue (ids::band (b, "solo"));
        bp.bypass = apvts.getRawParameterValue (ids::band (b, "bypass"));
        for (int s = 0; s < dbank::kSlotsPerBand; ++s)
        {
            auto& sp = bp.slots[(size_t) s];
            sp.type = apvts.getRawParameterValue (ids::slot (b, s, "type"));
            sp.p1 = apvts.getRawParameterValue (ids::slot (b, s, "p1"));
            sp.p2 = apvts.getRawParameterValue (ids::slot (b, s, "p2"));
            sp.p3 = apvts.getRawParameterValue (ids::slot (b, s, "p3"));
            sp.tone = apvts.getRawParameterValue (ids::slot (b, s, "tone"));
            sp.mix = apvts.getRawParameterValue (ids::slot (b, s, "mix"));
        }
    }

    startTimerHz (30);
}

DistortionBankProcessor::~DistortionBankProcessor()
{
    stopTimer();
}

bool DistortionBankProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

dbank::Engine::TypeGrid DistortionBankProcessor::readTypeGrid() const
{
    dbank::Engine::TypeGrid g {};
    for (int b = 0; b < dbank::kMaxBands; ++b)
        for (int s = 0; s < dbank::kSlotsPerBand; ++s)
            g[(size_t) b][(size_t) s] = juce::roundToInt (pBands[(size_t) b].slots[(size_t) s].type->load());
    return g;
}

void DistortionBankProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate;
    baseBlock = juce::jmax (1, samplesPerBlock);

    const int numCh = juce::jmax (1, juce::jmin (2, getTotalNumInputChannels()));
    for (int k = 1; k < (int) oversamplers.size(); ++k)
    {
        oversamplers[(size_t) k] = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) numCh, (size_t) k, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversamplers[(size_t) k]->initProcessing ((size_t) baseBlock);
    }

    inputGain.reset (sampleRate, 0.02);
    outputGain.reset (sampleRate, 0.02);
    inputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    prepareEngine();
}

void DistortionBankProcessor::prepareEngine()
{
    const juce::ScopedLock sl (engineLock);
    if (baseRate <= 0.0)
        return;

    const int os = juce::jlimit (0, 3, juce::roundToInt (pOversampling->load()));
    const int factor = 1 << os;
    engine.prepare (baseRate * factor, baseBlock * factor, readTypeGrid());
    if (os > 0)
        oversamplers[(size_t) os]->reset();

    setLatencySamples (os > 0 ? juce::roundToInt (oversamplers[(size_t) os]->getLatencyInSamples()) : 0);
    activeOs.store (os);
}

void DistortionBankProcessor::timerCallback()
{
    if (activeOs.load() < 0)
        return;

    const int wantedOs = juce::jlimit (0, 3, juce::roundToInt (pOversampling->load()));
    if (wantedOs != activeOs.load())
    {
        suspendProcessing (true);
        prepareEngine();
        suspendProcessing (false);
        return;
    }

    const juce::ScopedLock sl (engineLock);
    engine.requestTypes (readTypeGrid());
}

void DistortionBankProcessor::readEngineParams (dbank::EngineParams& p) const noexcept
{
    p.numBands = juce::jlimit (1, dbank::kMaxBands, juce::roundToInt (pNumBands->load()));
    for (int i = 0; i < dbank::kMaxBands - 1; ++i)
        p.crossovers[(size_t) i] = pCrossover[(size_t) i]->load();
    p.wet = pWet->load();
    p.dryThru = pDryThru->load();
    p.autoGain = pAutoGain->load() > 0.5f;

    for (int b = 0; b < dbank::kMaxBands; ++b)
    {
        const auto& src = pBands[(size_t) b];
        auto& dst = p.bands[(size_t) b];
        dst.gainDb = src.gain->load();
        dst.mix = src.mix->load();
        dst.mute = src.mute->load() > 0.5f;
        dst.solo = src.solo->load() > 0.5f;
        dst.bypass = src.bypass->load() > 0.5f;
        for (int s = 0; s < dbank::kSlotsPerBand; ++s)
        {
            const auto& ss = src.slots[(size_t) s];
            auto& ds = dst.slots[(size_t) s];
            ds.type = juce::roundToInt (ss.type->load());
            ds.p1 = ss.p1->load();
            ds.p2 = ss.p2->load();
            ds.p3 = ss.p3->load();
            ds.tone = ss.tone->load();
            ds.mix = ss.mix->load();
        }
    }
}

void DistortionBankProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    const int numCh = juce::jmin (2, numIn, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    const int os = activeOs.load();
    if (numCh == 0 || n == 0 || os < 0)
        return;

    readEngineParams (engineParams);

    dbank::ProcessContext ctx;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) ctx.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) ctx.ppqPosition = *ppq;
            ctx.isPlaying = pos->getIsPlaying();
        }

    inputGain.setTargetValue (juce::Decibels::decibelsToGain (pInput->load()));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    for (int c = 0; c < numCh; ++c)
    {
        auto g = inputGain;
        g.applyGain (buffer.getWritePointer (c), n);
        if (c == numCh - 1) inputGain = g;
    }

    juce::dsp::AudioBlock<float> full (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
    for (int start = 0; start < n; start += baseBlock)
    {
        const int len = juce::jmin (baseBlock, n - start);
        auto sub = full.getSubBlock ((size_t) start, (size_t) len);

        if (os == 0)
        {
            float* ptrs[2] = { sub.getChannelPointer (0), numCh > 1 ? sub.getChannelPointer (1) : nullptr };
            engine.process (ptrs, numCh, len, engineParams, ctx);
        }
        else
        {
            auto& ovs = *oversamplers[(size_t) os];
            auto up = ovs.processSamplesUp (sub);
            float* ptrs[2] = { up.getChannelPointer (0), numCh > 1 ? up.getChannelPointer (1) : nullptr };
            engine.process (ptrs, numCh, (int) up.getNumSamples(), engineParams, ctx);
            ovs.processSamplesDown (sub);
        }
        ctx.ppqPosition += len * ctx.bpm / 60.0 / baseRate;
    }

    for (int c = 0; c < numCh; ++c)
    {
        auto g = outputGain;
        g.applyGain (buffer.getWritePointer (c), n);
        if (c == numCh - 1) outputGain = g;
    }
}

juce::AudioProcessorEditor* DistortionBankProcessor::createEditor()
{
    return new DistortionBankEditor (*this);
}

void DistortionBankProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DistortionBankProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const juce::ScopedLock sl (engineLock);
            engine.requestTypes (readTypeGrid());
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DistortionBankProcessor();
}
