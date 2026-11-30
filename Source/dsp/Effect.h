#pragma once

// Gemeinsame Schnittstelle aller Effekte der Bank.
//
// Ein neuer Effekt braucht genau zwei Dinge:
//   1. eine Klasse, die von Effect (oder PerSampleEffect) erbt,
//   2. einen Eintrag am ENDE der Liste in EffectRegistry.cpp.
// Slots, Parameter, Oberfläche und Tests übernehmen ihn automatisch.

#include "DspUtils.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dbank
{
/** Host-Informationen für tempo-synchrone Effekte. */
struct ProcessContext
{
    double bpm = 120.0;
    double ppqPosition = 0.0; // Position in Vierteln am Blockanfang
    bool isPlaying = false;
};

/** Die drei effektspezifischen Regler eines Slots, jeweils normiert 0..1.
    Tone und Mix sind für alle Effekte gleich und werden vom Slot selbst verarbeitet. */
struct EffectParams
{
    float p1 = 0.5f, p2 = 0.5f, p3 = 0.5f;
};

enum class Category
{
    None,
    Colour,       // Sanfte Sättigung
    Clip,         // Clipping & Overdrive
    Shape,        // Wavefolding & Waveshaping
    LoFi,         // Digital & Lo-Fi
    Experimental, // Spezial
    Motion,       // Modulation & Bewegung
    Filter,       // Filter & Tonformung
    Dynamics      // Dynamik
};

inline const char* categoryName (Category c)
{
    switch (c)
    {
        case Category::Colour:       return "Colour";
        case Category::Clip:         return "Clip & Drive";
        case Category::Shape:        return "Shape & Fold";
        case Category::LoFi:         return "Lo-Fi";
        case Category::Experimental: return "Experimentell";
        case Category::Motion:       return "Motion";
        case Category::Filter:       return "Filter";
        case Category::Dynamics:     return "Dynamik";
        case Category::None:         break;
    }
    return "";
}

class Effect
{
public:
    virtual ~Effect() = default;

    /** Wird außerhalb des Audio-Threads aufgerufen; hier (und nur hier) darf Speicher angelegt werden. */
    virtual void prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = newSampleRate;
        maxBlock = maxBlockSize;
        reset();
    }

    virtual void reset() {}

    /** In-place-Verarbeitung von numChannels (1 oder 2) Kanälen. */
    virtual void process (float* const* channels, int numChannels, int numSamples,
                          const EffectParams& params, const ProcessContext& context) = 0;

protected:
    double sampleRate = 44100.0;
    int maxBlock = 512;
};

/** Bequeme Basis für Effekte, die Sample für Sample und Kanal für Kanal rechnen.
    Derived implementiert:  void begin (const EffectParams&, const ProcessContext&, int numSamples)
                            float tick (float x, int channel)
    und optional            void endSample()  (wird nach jedem Sample-Frame aller Kanäle aufgerufen). */
template <class Derived>
class PerSampleEffect : public Effect
{
public:
    void process (float* const* ch, int numChannels, int numSamples,
                  const EffectParams& p, const ProcessContext& ctx) override
    {
        auto& d = static_cast<Derived&> (*this);
        d.begin (p, ctx, numSamples);
        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < numChannels; ++c)
                ch[c][i] = d.tick (ch[c][i], c);
            d.endSample();
        }
    }
    void endSample() {}
};

struct EffectInfo
{
    std::string id;            // stabile ID (für spätere Presets/Migration), nie ändern
    std::string name;          // Anzeigename
    Category category = Category::None;
    std::array<std::string, 3> labels;   // Beschriftung der Regler P1..P3
    std::array<float, 3> defaults { 0.5f, 0.5f, 0.5f };
    float defaultMix = 1.0f;
    std::function<std::unique_ptr<Effect>()> create;
};

/** Alle Effekte. Index 0 ist der leere Slot. Neue Effekte nur hinten anhängen,
    damit gespeicherte Sessions ihre Auswahl behalten. */
const std::vector<EffectInfo>& getEffectRegistry();

} // namespace dbank
