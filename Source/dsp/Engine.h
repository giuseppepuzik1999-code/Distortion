#pragma once

// Die Multiband-Engine: Split in bis zu 4 Bänder (Linkwitz-Riley 4. Ordnung, phasenkompensiert),
// pro Band eine Kette aus kSlotsPerBand Effekt-Slots, danach Summe + Dry Thru + Auto Gain.
// Läuft komplett mit der (ggf. überabgetasteten) Rate, die prepare() bekommt. JUCE-unabhängig.

#include "EffectSlot.h"

namespace dbank
{
constexpr int kMaxBands = 4;
constexpr int kSlotsPerBand = 3;

struct BandParams
{
    float gainDb = 0.0f;
    float mix = 1.0f;
    bool mute = false, solo = false, bypass = false;
    std::array<SlotParams, kSlotsPerBand> slots;
};

struct EngineParams
{
    int numBands = 3;
    std::array<float, kMaxBands - 1> crossovers { 200.0f, 2000.0f, 8000.0f };
    float wet = 1.0f;      // Pegel des bearbeiteten Signals (0..1)
    float dryThru = 0.0f;  // zusätzlich durchgeschicktes, unbearbeitetes Signal (0..1)
    bool autoGain = false;
    std::array<BandParams, kMaxBands> bands;
};

class Engine
{
public:
    using TypeGrid = std::array<std::array<int, kSlotsPerBand>, kMaxBands>;

    /** Nicht-Echtzeit. */
    void prepare (double sampleRate, int maxBlockSize, const TypeGrid& types);
    /** Nicht-Echtzeit: Effektwechsel an die Slots weiterreichen. */
    void requestTypes (const TypeGrid& types);
    /** Echtzeit, in-place. */
    void process (float* const* channels, int numChannels, int numSamples,
                  const EngineParams& params, const ProcessContext& ctx) noexcept;

    TypeGrid getActiveTypes() const noexcept;
    /** Pegel pro Band (RMS, linear), für die Anzeige. */
    float getBandLevel (int band) const noexcept { return bandLevel[(size_t) band].load(); }
    float getAutoGainDb() const noexcept { return gainToDb (autoGainValue); }

    /** Sortiert und begrenzt Crossover-Frequenzen, sodass f1 < f2 < f3 gilt. */
    static std::array<float, kMaxBands - 1> sanitizeCrossovers (std::array<float, kMaxBands - 1> f, double sampleRate) noexcept;

private:
    void splitSample (float x, int ch, int numBands, float* out) noexcept;

    double sr = 44100.0;
    int maxBlock = 0;

    std::array<std::array<EffectSlot, kSlotsPerBand>, kMaxBands> slots;

    // Crossover: lr[0] bei f1, lr[1] bei f2, lr[2] bei f3; Allpässe zur Phasenkompensation tieferer Bänder
    std::array<LR4, kMaxBands - 1> lr;
    LR4 ap0f2, ap0f3, ap1f3;
    std::array<float, kMaxBands - 1> currentXo { -1.0f, -1.0f, -1.0f };

    // Puffer: [Band][Kanal][Sample]
    std::array<std::array<std::vector<float>, kMaxChannels>, kMaxBands> bandBuf, bandDry;
    std::array<std::vector<float>, kMaxChannels> drySum;

    std::array<float, kMaxBands> bandGainSmoothed { 1, 1, 1, 1 };
    std::array<float, kMaxBands> bandMixSmoothed { 1, 1, 1, 1 };
    float dryThruSmoothed = 0.0f, wetSmoothed = 1.0f;
    float paramCoeff = 0.99f;

    // Auto Gain
    float dryPow = 0.0f, wetPow = 0.0f, autoGainValue = 1.0f, powCoeff = 0.999f, agCoeff = 0.9999f;

    std::array<std::atomic<float>, kMaxBands> bandLevel {};
    std::array<float, kMaxBands> bandPow {};
};

} // namespace dbank
