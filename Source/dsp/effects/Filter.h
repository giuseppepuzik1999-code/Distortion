#pragma once

// Kategorie 7: Filter und Tonformung

#include "Colour.h"

namespace dbank::fx
{
// ---------------------------------------------------------------------------------------------
/** Resonanzfilter mit Sättigung in der Rückkopplung; Modus blendet LP -> BP -> HP. */
class DriveFilter : public PerSampleEffect<DriveFilter>
{
public:
    void reset() override { s1.fill (0.0f); s2.fill (0.0f); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        const float f = expMap (p.p1, 40.0f, 16000.0f);
        g = std::tan (kPi * std::min (f, (float) sampleRate * 0.45f) / (float) sampleRate);
        res = p.p2;
        k = 2.0f - 1.98f * res;
        mode = p.p3;
    }
    float tick (float x, int c)
    {
        const auto ci = (size_t) c;
        // TPT-SVF, Rückkopplung über tanh -> wird bei hoher Resonanz dreckig statt instabil
        const float in = std::tanh (x * (1.0f + res));
        const float hp = (in - (k * std::tanh (s1[ci]) + g * s1[ci]) - s2[ci]) / (1.0f + g * k + g * g);
        const float bp = g * hp + s1[ci];
        s1[ci] = g * hp + bp;
        const float lp = g * bp + s2[ci];
        s2[ci] = g * bp + lp;
        const float m = mode * 2.0f;
        return m < 1.0f ? lerp (lp, bp, m) : lerp (bp, hp, m - 1.0f);
    }

private:
    std::array<float, kMaxChannels> s1 {}, s2 {};
    float g = 0.1f, k = 1.4f, res = 0, mode = 0;
};

// ---------------------------------------------------------------------------------------------
/** Emphasis: Low Cut, High Cut und Tilt. Vor einen Verzerrer gesetzt bestimmt es, welche Frequenzen zuerst zerren. */
class Emphasis : public PerSampleEffect<Emphasis>
{
public:
    void reset() override { lc.reset(); hc.reset(); tilt.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        lowCutOn = p.p1 > 0.005f;
        highCutOn = p.p2 > 0.005f;
        lc.set (expMap (p.p1, 20.0f, 2000.0f), 0.707f, sampleRate);
        hc.set (expMap (1.0f - p.p2, 500.0f, 20000.0f), 0.707f, sampleRate);
        tilt.setCutoff (800.0f, sampleRate);
        const float t = (p.p3 - 0.5f) * 2.0f;
        gLow = dbToGain (-9.0f * t);
        gHigh = dbToGain (9.0f * t);
    }
    float tick (float x, int c)
    {
        float y = lowCutOn ? lc.hp (x, c) : x;
        y = highCutOn ? hc.lp (y, c) : y;
        const float lo = tilt.lp (y, c);
        return lo * gLow + (y - lo) * gHigh;
    }

private:
    SVF lc, hc;
    OnePole tilt;
    bool lowCutOn = false, highCutOn = false;
    float gLow = 1, gHigh = 1;
};

} // namespace dbank::fx
