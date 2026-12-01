#pragma once

// Kategorie 1: Sanfte Sättigung und Colour

#include "../Effect.h"

namespace dbank::fx
{
/** Pegelausgleich: Signale ab ca. -12 dBFS behalten etwa ihren Pegel, egal wie viel Drive. */
inline float driveMakeup (float g) noexcept { return 0.25f / std::tanh (0.25f * g); }

// ---------------------------------------------------------------------------------------------
class Tape : public PerSampleEffect<Tape>
{
public:
    void reset() override { bump.reset(); hf.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 30.0f);
        bias = p.p2 * 0.4f;
        const float speed = p.p3; // 0 = 7.5 ips, 1 = 30 ips
        bump.set (lerp (55.0f, 110.0f, speed), 1.2f, sampleRate);
        bumpAmt = lerp (0.9f, 0.4f, speed);
        hf.set (lerp (9000.0f, 20000.0f, speed), 0.6f, sampleRate);
        makeup = driveMakeup (g);
    }
    float tick (float x, int c)
    {
        float u = x * g;
        u += bumpAmt * bump.bp (u, c);
        float y = std::tanh (u + bias) - std::tanh (bias);
        y = 0.7f * y + 0.3f * (u / (1.0f + std::abs (u))); // weicheres Knie, mehr Kompression
        y = hf.lp (y, c);
        return dc.process (y, c) * makeup;
    }

private:
    SVF bump, hf;
    DCBlocker dc;
    float g = 1, bias = 0, bumpAmt = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class TubeTriode : public PerSampleEffect<TubeTriode>
{
public:
    void reset() override { dc.prepare (sampleRate); warm.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 36.0f);
        bias = p.p2 * 0.6f;
        warm.set (expMap (1.0f - p.p3, 3500.0f, 22000.0f), 0.707f, sampleRate);
        makeup = driveMakeup (g);
    }
    static float stage (float u) noexcept
    {
        // positive Halbwelle weich, negative härter und früher (Gitterstrom) -> gerade Obertöne
        return u >= 0.0f ? std::tanh (u) : -(1.0f - std::exp (1.4f * u)) / 1.4f;
    }
    float tick (float x, int c)
    {
        const float y = stage (x * g + bias) - stage (bias);
        return dc.process (warm.lp (y, c), c) * makeup;
    }

private:
    DCBlocker dc;
    SVF warm;
    float g = 1, bias = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class TubePentode : public PerSampleEffect<TubePentode>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 40.0f);
        k = 2.0f + p.p2 * 8.0f;
        bias = p.p3 * 0.5f;
        offset = kneeClip (bias, k);
        makeup = driveMakeup (g);
    }
    float tick (float x, int c)
    {
        return dc.process (kneeClip (x * g + bias, k) - offset, c) * makeup;
    }

private:
    DCBlocker dc;
    float g = 1, k = 3, bias = 0, offset = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class Transformer : public PerSampleEffect<Transformer>
{
public:
    void reset() override { split.reset(); state.fill (0.0f); split.setCutoff (160.0f, sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 24.0f);
        iron = 1.0f + p.p2 * 4.0f;
        hyst = p.p3 * 0.45f;
        makeup = driveMakeup (g);
    }
    float tick (float x, int c)
    {
        const float low = split.lp (x, c);
        const float high = x - low;
        auto& s = state[(size_t) c];
        // Bass sättigt stärker (Eisenkern), mit einfacher Hysterese über den vorigen Ausgang
        const float lowSat = std::tanh (low * g * iron + hyst * s) / iron;
        s = lowSat * iron;
        const float highSat = std::tanh (high * g * 0.8f) / 0.8f;
        return (lowSat + highSat) * makeup;
    }

private:
    OnePole split;
    std::array<float, kMaxChannels> state {};
    float g = 1, iron = 1, hyst = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class Console : public Effect
{
public:
    void reset() override { noise = Random (0xC0FFEEu); presence.prepare (sampleRate); }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float g = dbToGain (p.p1 * 18.0f);
        const float ct = p.p2 * 0.12f;
        const float noiseGain = p.p3 > 0.001f ? dbToGain (lerp (-100.0f, -55.0f, p.p3)) : 0.0f;
        const float makeup = 1.0f / g;
        for (int i = 0; i < n; ++i)
        {
            float l = ch[0][i];
            float r = numCh > 1 ? ch[1][i] : l;
            if (numCh > 1)
            {
                const float l0 = l;
                l += ct * r;
                r += ct * l0;
            }
            const float amt = presence.process (std::max (std::abs (l), std::abs (r)), 0);
            auto stage = [&] (float x)
            {
                float u = x * g * 0.66f;
                u = std::abs (u) < 1.0f ? u - u * u * u / 3.0f : sgn (u) * (2.0f / 3.0f);
                return u * 1.5f * makeup + noiseGain * amt * noise.bipolar();
            };
            ch[0][i] = stage (l);
            if (numCh > 1) ch[1][i] = stage (r);
        }
    }

private:
    Random noise;
    SignalPresence presence;
};

// ---------------------------------------------------------------------------------------------
class Transistor : public PerSampleEffect<Transistor>
{
public:
    void reset() override { lowSplit.reset(); highSplit.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        lowSplit.setCutoff (220.0f, sampleRate);
        highSplit.setCutoff (4500.0f, sampleRate);
        g = dbToGain (p.p1 * 30.0f);
        lowGain = dbToGain ((p.p2 - 0.5f) * 18.0f) - 1.0f;
        highGain = dbToGain ((p.p3 - 0.5f) * 18.0f) - 1.0f;
        makeup = driveMakeup (g);
    }
    float tick (float x, int c)
    {
        const float lo = lowSplit.lp (x, c);
        const float hi = highSplit.hp (x, c);
        const float u = (x + lowGain * lo + highGain * hi) * g + 0.12f;
        const float y = u / (1.0f + std::abs (u)) - 0.12f / 1.12f;
        return dc.process (y, c) * makeup * 1.3f;
    }

private:
    OnePole lowSplit, highSplit;
    DCBlocker dc;
    float g = 1, lowGain = 0, highGain = 0, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class OpAmp : public PerSampleEffect<OpAmp>
{
public:
    void reset() override { last.fill (0.0f); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        g = dbToGain (p.p1 * 40.0f);
        rail = lerp (0.25f, 1.2f, p.p2);
        maxDelta = expMap (1.0f - p.p3, 3000.0f, 600000.0f) / (float) sampleRate;
        makeup = 1.0f / std::max (rail, 0.25f) * 0.5f;
    }
    float tick (float x, int c)
    {
        const float y = rail * kneeClip (x * g / rail, 10.0f);
        auto& l = last[(size_t) c];
        l += std::clamp (y - l, -maxDelta, maxDelta); // endliche Slew-Rate
        return l * makeup;
    }

private:
    std::array<float, kMaxChannels> last {};
    float g = 1, rail = 1, maxDelta = 1, makeup = 1;
};

// ---------------------------------------------------------------------------------------------
class Exciter : public PerSampleEffect<Exciter>
{
public:
    void reset() override { pre.reset(); post.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        const float f = expMap (p.p1, 1000.0f, 12000.0f);
        pre.set (f, 0.707f, sampleRate);
        post.set (f, 0.707f, sampleRate);
        amount = p.p2 * 1.5f;
        oddEven = p.p3;
    }
    float tick (float x, int c)
    {
        const float h = pre.hp (x, c) * 4.0f;
        const float gen = lerp (h * std::abs (h), fastTanh (3.0f * h) * 0.5f, oddEven);
        return x + amount * post.hp (gen, c) * 0.5f;
    }

private:
    SVF pre, post;
    float amount = 0, oddEven = 0.5f;
};

// ---------------------------------------------------------------------------------------------
class Harmonics : public PerSampleEffect<Harmonics>
{
public:
    void reset() override { dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int) { h2 = p.p1; h3 = p.p2; h45 = p.p3; }
    float tick (float x, int c)
    {
        const float u = std::tanh (x);
        const float u2 = u * u;
        const float t2 = 2.0f * u2 + 0.0f;                    // T2 - T2(0)
        const float t3 = u * (4.0f * u2 - 3.0f);              // T3
        const float t4 = 8.0f * u2 * u2 - 8.0f * u2;          // T4 - T4(0)
        const float t5 = u * (16.0f * u2 * u2 - 20.0f * u2 + 5.0f);
        const float add = 0.5f * h2 * t2 + 0.5f * h3 * t3 + 0.25f * h45 * (t4 + t5);
        return x + dc.process (add, c);
    }

private:
    DCBlocker dc;
    float h2 = 0, h3 = 0, h45 = 0;
};

// ---------------------------------------------------------------------------------------------
class SubBass : public PerSampleEffect<SubBass>
{
public:
    void reset() override { lp.reset(); bp.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        const float f = expMap (p.p1, 40.0f, 200.0f);
        lp.set (f, 0.707f, sampleRate);
        bp.set (f * 2.5f, 0.8f, sampleRate);
        amount = p.p2 * 3.0f;
        character = p.p3;
    }
    float tick (float x, int c)
    {
        const float b = lp.lp (x, c);
        const float gen = lerp (std::abs (b) * 2.0f, std::tanh (6.0f * b), character);
        return x + amount * bp.bp (dc.process (gen, c), c);
    }

private:
    SVF lp, bp;
    DCBlocker dc;
    float amount = 0, character = 0.5f;
};

} // namespace dbank::fx
