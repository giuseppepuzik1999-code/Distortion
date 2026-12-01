#pragma once

// Ein Slot in der Effektkette eines Bandes.
// Er kümmert sich um alles, was für jeden Effekt gleich ist:
//  - Effektwechsel ohne Allokation im Audio-Thread (Übergabe per atomarem Zeiger, kurzer Crossfade über Dry)
//  - Parameter-Glättung (in 32-Sample-Häppchen)
//  - DC-Blocker, Tone (Tilt) und Dry/Wet-Mix pro Slot
//  - Schutz gegen NaN/Inf

#include "Effect.h"

#include <atomic>

namespace dbank
{
struct SlotParams
{
    int type = 0;
    float p1 = 0.5f, p2 = 0.5f, p3 = 0.5f;
    float tone = 0.0f; // -1 (dunkel) .. +1 (hell)
    float mix = 1.0f;
};

class EffectSlot
{
public:
    static constexpr int kChunk = 32;

    EffectSlot() = default;
    ~EffectSlot();

    /** Nicht-Echtzeit. Legt den Effekt des gewünschten Typs direkt an. */
    void prepare (double sampleRate, int maxBlockSize, int type);

    /** Nicht-Echtzeit (Message-Thread). Baut bei Bedarf einen neuen Effekt und übergibt ihn an den Audio-Thread. */
    void requestType (int type);

    /** Nicht-Echtzeit. Löscht einen vom Audio-Thread ausgemusterten Effekt. */
    void collectGarbage();

    /** Echtzeit. In-place. */
    void process (float* const* channels, int numChannels, int numSamples,
                  const SlotParams& params, const ProcessContext& ctx) noexcept;

    int getActiveType() const noexcept { return activeType.load(); }

private:
    void resetSmoothing (const SlotParams& p) noexcept;

    double sr = 44100.0;
    int maxBlock = 0;

    std::unique_ptr<Effect> current;
    int currentType = 0;
    std::atomic<int> activeType { 0 };

    std::atomic<Effect*> incoming { nullptr };
    std::atomic<int> incomingType { 0 };
    std::atomic<Effect*> retired { nullptr };
    int requestedType = 0; // Sicht des Message-Threads

    // Crossfade beim Typwechsel
    enum class Fade { None, Out, In };
    Fade fadeState = Fade::None;
    float fade = 1.0f, fadeStep = 0.01f;

    // geglättete Werte
    bool smoothingValid = false;
    float sP1 = 0, sP2 = 0, sP3 = 0, sTone = 0, sMix = 1;
    float smoothCoeff = 0.5f;

    // Stille-Gate: kommt kein Eingangssignal mehr, wird der Effekt nach kurzer Haltezeit ausgeblendet,
    // damit Rückkopplungen, Resonanzen oder Rauschen nicht endlos weiterlaufen.
    int silenceHold = 0, silenceHoldLen = 0;
    float silenceGate = 0.0f, silenceStep = 0.001f;

    std::array<std::vector<float>, kMaxChannels> wet;
    DCBlocker dc;
    OnePole tilt;
};

} // namespace dbank
