#pragma once

// Kategorie 2: Clipping und Overdrive

#include "Colour.h"

namespace dbank::fx
{
// ---------------------------------------------------------------------------------------------
class SoftClip : public PerSampleEffect<SoftClip>
{
public:
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 36.0f);
        k = expMap (p.p2, 1.0f, 12.0f);
        ceiling = dbToGain (lerp (-12.0f, 0.0f, p.p3));
        makeup = 0.25f / kneeClip (0.25f * g, k);
    }
    float tick (float x, int) { return ceiling * kneeClip (x * g * makeup / ceiling, k); }

private:
    float g = 1, k = 2, ceiling = 1, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
/** Hard Clip mit Antiderivative-Antialiasing 1. Ordnung (ADAA), deutlich weniger Aliasing auch ohne Oversampling. */
class HardClip : public PerSampleEffect<HardClip>
{
public:
    void reset() override { x1.fill (0.0f); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 36.0f);
        thr = dbToGain (lerp (-24.0f, 0.0f, p.p2));
        out = dbToGain (lerp (-12.0f, 6.0f, p.p3));
    }
    static float f (float x) noexcept { return std::clamp (x, -1.0f, 1.0f); }
    static float F (float x) noexcept { return std::abs (x) <= 1.0f ? 0.5f * x * x : std::abs (x) - 0.5f; }
    float tick (float x, int c)
    {
        const float u = x * g / thr;
        auto& prev = x1[(size_t) c];
        const float d = u - prev;
        const float y = std::abs (d) < 1.0e-5f ? f (0.5f * (u + prev)) : (F (u) - F (prev)) / d;
        prev = u;
        return y * out;
    }

private:
    std::array<float, kMaxChannels> x1 {};
    float g = 1, thr = 1, out = 1;
};

// ---------------------------------------------------------------------------------------------
class AsymClip : public PerSampleEffect<AsymClip>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 36.0f);
        bias = (p.p2 - 0.5f) * 0.8f;
        neg = lerp (0.2f, 1.0f, p.p3);
        offset = shape (bias);
        makeup = driveMakeup (g);
    }
    float shape (float u) const noexcept { return u >= 0.0f ? std::tanh (u) : neg * std::tanh (u / neg); }
    float tick (float x, int c) { return dc.process (shape (x * g + bias) - offset, c) * makeup; }

private:
    DCBlocker dc;
    float g = 1, bias = 0, neg = 1, offset = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class Diode : public PerSampleEffect<Diode>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 40.0f);
        // Typ: 0 = Germanium (niedrige Schwelle, weich), 0.5 = Silizium, 1 = LED (hohe Schwelle, hart)
        vth = lerp (0.3f, 1.0f, p.p2);
        n = lerp (1.5f, 6.0f, p.p2);
        asym = p.p3; // 0 = symmetrisch, 1 = nur eine Diode in Gegenrichtung
        makeup = 0.25f / kneeClip (0.25f * g / vth, n) / vth;
    }
    float tick (float x, int c)
    {
        const float u = x * g;
        const float pos = vth * kneeClip (u / vth, n);
        const float vNeg = vth * lerp (1.0f, 2.5f, asym);
        const float negClip = vNeg * kneeClip (u / vNeg, n);
        const float y = u >= 0.0f ? pos : negClip;
        return dc.process (y, c) * makeup;
    }

private:
    DCBlocker dc;
    float g = 1, vth = 0.6f, n = 3, asym = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
/** Pedal-Overdrive: cleaner Anteil plus weich geclippter, im Bass beschnittener Anteil, dann Tone-Filter. */
class Overdrive : public PerSampleEffect<Overdrive>
{
public:
    void reset() override { preHp.reset(); mid.reset(); tone.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (lerp (6.0f, 42.0f, p.p1));
        preHp.set (720.0f, 0.707f, sampleRate);
        tone.set (expMap (p.p2, 800.0f, 9000.0f), 0.707f, sampleRate);
        mid.set (900.0f, 0.9f, sampleRate);
        midAmt = p.p3 * 1.5f;
    }
    float tick (float x, int c)
    {
        const float hp = preHp.hp (x, c);
        float y = x + std::tanh (hp * g) * 0.5f;
        y += midAmt * mid.bp (y, c);
        return tone.lp (std::tanh (y), c) * 0.8f;
    }

private:
    SVF preHp, mid, tone;
    float g = 1, midAmt = 0;
};

// ---------------------------------------------------------------------------------------------
/** Distortion: viel Gain, harte Dioden gegen Masse, Tone-Tiefpass. */
class Distortion : public PerSampleEffect<Distortion>
{
public:
    void reset() override { pre.reset(); tone.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (lerp (12.0f, 60.0f, p.p1));
        tone.set (expMap (1.0f - p.p2, 600.0f, 12000.0f), 0.707f, sampleRate);
        pre.set (expMap (p.p3, 30.0f, 600.0f), 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float u = pre.hp (x, c) * g;
        const float y = kneeClip (u, 6.0f) * 0.7f;
        return tone.lp (y, c);
    }

private:
    SVF pre, tone;
    float g = 1;
};

// ---------------------------------------------------------------------------------------------
/** Fuzz: extremes Clipping mit Bias; bei leisem Signal bricht es (Gating) wie ein unterversorgter Transistor. */
class Fuzz : public PerSampleEffect<Fuzz>
{
public:
    void reset() override { env.reset(); tone.reset(); dc.prepare (sampleRate); env.set (2.0f, 60.0f, sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (lerp (12.0f, 54.0f, p.p1));
        bias = p.p2 * 0.6f;
        tone.set (expMap (p.p3, 700.0f, 10000.0f), 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float e = env.process (x, c);
        // Bias wirkt stärker bei leisen Signalen -> Sputtern / Gate
        const float u = x * g - bias * (1.0f - std::min (e * 8.0f, 1.0f));
        const float y = std::tanh (4.0f * u) * 0.6f + 0.4f * std::clamp (u, -1.0f, 1.0f);
        return tone.lp (dc.process (y, c), c) * 0.6f;
    }

private:
    EnvelopeFollower env;
    SVF tone;
    DCBlocker dc;
    float g = 1, bias = 0;
};

// ---------------------------------------------------------------------------------------------
class OctaveFuzz : public PerSampleEffect<OctaveFuzz>
{
public:
    void reset() override { tone.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (lerp (6.0f, 48.0f, p.p1));
        octave = p.p2;
        tone.set (expMap (p.p3, 700.0f, 10000.0f), 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float rect = std::abs (x) * 2.0f;               // Vollweg -> Oktave hoch
        const float src = lerp (x, rect, octave);
        const float y = std::tanh (src * g);
        return tone.lp (dc.process (y, c), c) * 0.6f;
    }

private:
    SVF tone;
    DCBlocker dc;
    float g = 1, octave = 0.5f;
};

// ---------------------------------------------------------------------------------------------
class Rectifier : public PerSampleEffect<Rectifier>
{
public:
    void reset() override { smooth.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        mode = p.p1;
        smooth.set (expMap (1.0f - p.p2, 300.0f, 22000.0f), 0.707f, sampleRate);
        g = dbToGain (p.p3 * 24.0f);
    }
    float tick (float x, int c)
    {
        const float u = x * g;
        const float half = std::max (u, 0.0f) * 2.0f;
        const float full = std::abs (u) * 2.0f;
        const float y = lerp (half, full, mode);
        return std::tanh (smooth.lp (dc.process (y, c), c));
    }

private:
    SVF smooth;
    DCBlocker dc;
    float mode = 1, g = 1;
};

// ---------------------------------------------------------------------------------------------
class Crossover : public PerSampleEffect<Crossover>
{
public:
    void reset() override { tone.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        dz = p.p1 * 0.3f;
        g = dbToGain (p.p2 * 24.0f);
        tone.set (expMap (1.0f - p.p3, 1500.0f, 22000.0f), 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float u = x * g;
        const float mag = std::max (std::abs (u) - dz, 0.0f) / (1.0f - dz); // Totzone um den Nullpunkt (Class B)
        return tone.lp (std::tanh (sgn (u) * mag), c) / std::max (1.0f, g * 0.5f);
    }

private:
    SVF tone;
    float dz = 0, g = 1;
};

// ---------------------------------------------------------------------------------------------
/** Dying Battery: Versorgungsspannung bricht bei lauten Passagen ein, leise Signale sputtern. */
class DyingBattery : public PerSampleEffect<DyingBattery>
{
public:
    void reset() override { env.reset(); env.set (5.0f, 250.0f, sampleRate); rng = Random (77); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        sag = p.p1;
        gate = p.p2 * 0.08f;
        g = dbToGain (lerp (6.0f, 36.0f, p.p3));
    }
    float tick (float x, int c)
    {
        const float e = env.process (x, c);
        const float rail = std::max (0.08f, 1.0f - sag * std::min (e * 3.0f, 0.9f));
        float y = rail * std::tanh (x * g / rail);
        if (e < gate)
            y *= rng.unipolar() < (e / std::max (gate, 1.0e-6f)) ? 1.0f : 0.0f; // Sputtern
        return dc.process (y, c) * 0.7f;
    }

private:
    EnvelopeFollower env;
    Random rng;
    DCBlocker dc;
    float sag = 0.5f, gate = 0, g = 1;
};

} // namespace dbank::fx
