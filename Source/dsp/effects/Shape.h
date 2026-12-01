#pragma once

// Kategorie 3: Wavefolding und Waveshaping

#include "Colour.h"

namespace dbank::fx
{
inline float triangleFold (float x) noexcept
{
    // 1 - |((x + 1) mod 4) - 2|  -> faltet an +-1 zurück
    float t = std::fmod (x + 1.0f, 4.0f);
    if (t < 0.0f) t += 4.0f;
    return 1.0f - std::abs (t - 2.0f);
}

// ---------------------------------------------------------------------------------------------
class TriangleFold : public PerSampleEffect<TriangleFold>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = lerp (1.0f, 12.0f, p.p1 * p.p1);
        offset = (p.p2 - 0.5f) * 2.0f;
        soft = p.p3;
    }
    float tick (float x, int c)
    {
        float y = triangleFold (x * g + offset) - triangleFold (offset);
        y = lerp (y, std::tanh (1.8f * y) / std::tanh (1.8f), soft);
        return dc.process (y, c) * 0.8f;
    }

private:
    DCBlocker dc;
    float g = 1, offset = 0, soft = 0;
};

// ---------------------------------------------------------------------------------------------
class SineFold : public PerSampleEffect<SineFold>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = lerp (1.0f, 10.0f, p.p1 * p.p1);
        offset = (p.p2 - 0.5f) * kPi;
        blend = p.p3;
    }
    float tick (float x, int c)
    {
        const float y = std::sin (x * g * kPi * 0.5f + offset) - std::sin (offset);
        return dc.process (lerp (y, std::tanh (x * g), blend), c) * 0.8f;
    }

private:
    DCBlocker dc;
    float g = 1, offset = 0, blend = 0;
};

// ---------------------------------------------------------------------------------------------
/** Mehrstufiger Folder im Stil analoger Serge/Buchla-Schaltungen: kaskadierte weiche Faltstufen. */
class SergeFold : public PerSampleEffect<SergeFold>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = lerp (1.0f, 8.0f, p.p1);
        sym = (p.p2 - 0.5f);
        stages = 1.0f + p.p3 * 3.0f;
    }
    static float stage (float u) noexcept { return u - 1.6f * std::tanh (u) + 0.6f * std::tanh (3.0f * u) / 3.0f + std::tanh (u * 0.5f); }
    float tick (float x, int c)
    {
        float u = x * g + sym;
        const int whole = (int) stages;
        for (int i = 0; i < whole; ++i)
            u = std::sin (stage (u) * 1.3f) * 1.4f;
        const float frac = stages - (float) whole;
        const float next = std::sin (stage (u) * 1.3f) * 1.4f;
        const float y = lerp (u, next, frac);
        return dc.process (std::tanh (y), c) * 0.8f;
    }

private:
    DCBlocker dc;
    float g = 1, sym = 0, stages = 1;
};

// ---------------------------------------------------------------------------------------------
class Chebyshev : public PerSampleEffect<Chebyshev>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        order = 2.0f + p.p1 * 6.0f;
        amount = p.p2;
        g = dbToGain (p.p3 * 18.0f);
    }
    float tick (float x, int c)
    {
        const float u = std::tanh (x * g);
        // T0..T8 per Rekursion T(n+1) = 2u T(n) - T(n-1); jeweils ohne Gleichanteil T(n)(0)
        float t[9];
        float z[9];
        t[0] = 1.0f; t[1] = u;
        z[0] = 1.0f; z[1] = 0.0f;
        for (int n = 2; n <= 8; ++n)
        {
            t[n] = 2.0f * u * t[n - 1] - t[n - 2];
            z[n] = -z[n - 2];
        }
        const int lo = std::min ((int) order, 7);
        const float f = order - (float) lo;
        const float h = lerp (t[lo] - z[lo], t[lo + 1] - z[lo + 1], f);
        return dc.process (lerp (x, h * 0.7f, amount), c);
    }

private:
    DCBlocker dc;
    float order = 2, amount = 0.5f, g = 1;
};

// ---------------------------------------------------------------------------------------------
/** Phase Distortion: das Signal moduliert seine eigene Verzögerung (Phase statt Amplitude). */
class PhaseDistortion : public PerSampleEffect<PhaseDistortion>
{
public:
    void prepare (double sr, int block) override
    {
        delay.prepare (sr, 0.03f);
        Effect::prepare (sr, block);
    }
    void reset() override { delay.reset(); mod.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        amount = p.p1;
        mod.set (expMap (1.0f - p.p2, 200.0f, 18000.0f), 0.707f, sampleRate);
        base = expMap (p.p3, 0.0005f, 0.008f) * (float) sampleRate;
    }
    float tick (float x, int c)
    {
        delay.push (x, c);
        const float m = std::tanh (mod.lp (x, c) * 2.0f);
        return delay.read (base * (1.0f + 0.95f * amount * m), c);
    }

private:
    DelayLine delay;
    SVF mod;
    float amount = 0.5f, base = 10;
};

// ---------------------------------------------------------------------------------------------
class SlewLimiter : public PerSampleEffect<SlewLimiter>
{
public:
    void reset() override { last.fill (0.0f); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        rise = expMap (1.0f - p.p1, 50.0f, 200000.0f) / (float) sampleRate;
        fall = expMap (1.0f - p.p2, 50.0f, 200000.0f) / (float) sampleRate;
        g = dbToGain (p.p3 * 18.0f);
    }
    float tick (float x, int c)
    {
        auto& l = last[(size_t) c];
        const float d = x * g - l;
        l += std::clamp (d, -fall, rise);
        return l / g;
    }

private:
    std::array<float, kMaxChannels> last {};
    float rise = 1, fall = 1, g = 1;
};

} // namespace dbank::fx
