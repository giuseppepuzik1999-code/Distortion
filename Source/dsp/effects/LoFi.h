#pragma once

// Kategorie 4: Digital und Lo-Fi

#include "Colour.h"

namespace dbank::fx
{
inline float quantize (float x, float steps) noexcept { return std::round (x * steps) / steps; }

// ---------------------------------------------------------------------------------------------
class Bitcrusher : public PerSampleEffect<Bitcrusher>
{
public:
    void reset() override { rng = Random (1234); presence.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        const float bits = lerp (16.0f, 1.0f, p.p1);
        steps = std::pow (2.0f, bits - 1.0f);
        dither = p.p2;
        g = dbToGain (p.p3 * 24.0f);
    }
    float tick (float x, int c)
    {
        // TPDF-Dither, nur solange Signal anliegt (sonst rauscht es bei Stille)
        const float d = dither * presence.process (x, c, 100.0f) * (rng.unipolar() - rng.unipolar()) / steps;
        const float u = std::clamp (x * g, -1.0f, 1.0f);
        return quantize (u + d, steps) / g;
    }

private:
    Random rng;
    SignalPresence presence;
    float steps = 32768, dither = 0, g = 1;
};

// ---------------------------------------------------------------------------------------------
class Downsampler : public PerSampleEffect<Downsampler>
{
public:
    void reset() override { phase = 1.0f; hold.fill (0.0f); aa.reset(); rng = Random (99); take = true; }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        rate = expMap (1.0f - p.p1, 150.0f, 48000.0f);
        jitter = p.p2;
        aaAmount = p.p3;
        aa.set (rate * 0.45f, 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float filtered = lerp (x, aa.lp (x, c), aaAmount);
        if (take)
            hold[(size_t) c] = filtered;
        return hold[(size_t) c];
    }
    void endSample()
    {
        phase += rate / (float) sampleRate * (1.0f + jitter * 0.9f * rng.bipolar());
        take = phase >= 1.0f;
        if (take)
            phase -= std::floor (phase);
    }

private:
    SVF aa;
    Random rng;
    std::array<float, kMaxChannels> hold {};
    float phase = 1, rate = 8000, jitter = 0, aaAmount = 0;
    bool take = true;
};

// ---------------------------------------------------------------------------------------------
class MuLaw : public PerSampleEffect<MuLaw>
{
public:
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        mu = expMap (p.p1, 1.0f, 255.0f);
        norm = 1.0f / std::log1p (mu);
        steps = std::pow (2.0f, lerp (16.0f, 4.0f, p.p2) - 1.0f);
        g = dbToGain (p.p3 * 18.0f);
    }
    float tick (float x, int)
    {
        const float u = std::clamp (x * g, -1.0f, 1.0f);
        float c = sgn (u) * std::log1p (mu * std::abs (u)) * norm; // kompandieren
        c = quantize (c, steps);
        const float e = sgn (c) * (std::pow (1.0f + mu, std::abs (c)) - 1.0f) / mu; // expandieren
        return e / g;
    }

private:
    float mu = 255, norm = 1, steps = 128, g = 1;
};

// ---------------------------------------------------------------------------------------------
/** Früher Sampler: Anti-Alias-Filter, niedrige Rate, 8 bis 12 Bit, leichte Sättigung im Eingang. */
class VintageSampler : public PerSampleEffect<VintageSampler>
{
public:
    void reset() override { pre.reset(); post.reset(); hold.fill (0.0f); phase = 1.0f; take = true; }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        rate = expMap (1.0f - p.p1, 4000.0f, 40000.0f);
        steps = std::pow (2.0f, lerp (12.0f, 6.0f, p.p2) - 1.0f);
        const float fc = rate * lerp (0.45f, 0.15f, p.p3);
        pre.set (fc, 0.6f, sampleRate);
        post.set (fc, 0.6f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float in = pre.lp (std::tanh (x * 1.3f) / 1.3f, c);
        if (take)
            hold[(size_t) c] = quantize (in, steps);
        return post.lp (hold[(size_t) c], c);
    }
    void endSample()
    {
        phase += rate / (float) sampleRate;
        take = phase >= 1.0f;
        if (take) phase -= std::floor (phase);
    }

private:
    SVF pre, post;
    std::array<float, kMaxChannels> hold {};
    float rate = 26000, steps = 2048, phase = 1;
    bool take = true;
};

// ---------------------------------------------------------------------------------------------
class Vinyl : public PerSampleEffect<Vinyl>
{
public:
    void reset() override
    {
        rng = Random (4242);
        click.fill (0.0f);
        rumbleLp.reset(); hp.reset(); lp.reset();
        rumbleLp.setCutoff (25.0f, sampleRate);
        presence.prepare (sampleRate);
    }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        density = p.p1 * p.p1 * 40.0f / (float) sampleRate; // Knackser pro Sample
        noise = p.p2 > 0.001f ? dbToGain (lerp (-80.0f, -36.0f, p.p2)) : 0.0f;
        hp.set (lerp (15.0f, 160.0f, p.p3), 0.707f, sampleRate);
        lp.set (expMap (1.0f - p.p3, 2800.0f, 20000.0f), 0.707f, sampleRate);
        decay = std::exp (-1.0f / (0.0004f * (float) sampleRate));
    }
    float tick (float x, int c)
    {
        // Crackle und Rauschen laufen nur mit, solange Signal anliegt
        const float amt = presence.process (x, c);
        auto& cl = click[(size_t) c];
        if (rng.unipolar() < density * amt)
            cl = rng.bipolar() * lerp (0.05f, 0.4f, rng.unipolar());
        cl *= decay;
        const float rumble = rumbleLp.lp (rng.bipolar(), c) * 8.0f;
        const float n = noise * amt * (rng.bipolar() * 0.5f + rumble);
        return lp.lp (hp.hp (x, c), c) + cl * amt + n;
    }

private:
    Random rng;
    std::array<float, kMaxChannels> click {};
    OnePole rumbleLp;
    SignalPresence presence;
    SVF hp, lp;
    float density = 0, noise = 0, decay = 0.9f;
};

// ---------------------------------------------------------------------------------------------
class NoiseLayer : public PerSampleEffect<NoiseLayer>
{
public:
    void reset() override
    {
        rng = Random (31337);
        for (auto& b : pink) b.fill (0.0f);
        brown.fill (0.0f);
        env.reset();
        env.set (5.0f, 150.0f, sampleRate);
        presence.prepare (sampleRate);
    }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        level = dbToGain (lerp (-70.0f, -12.0f, p.p1));
        colour = p.p2;
        follow = p.p3;
    }
    float tick (float x, int c)
    {
        const float w = rng.bipolar();
        auto& b = pink[(size_t) c];
        // Paul Kellets "economy" Pink-Filter
        b[0] = 0.99765f * b[0] + w * 0.0990460f;
        b[1] = 0.96300f * b[1] + w * 0.2965164f;
        b[2] = 0.57000f * b[2] + w * 1.0526913f;
        const float pk = (b[0] + b[1] + b[2] + w * 0.1848f) * 0.25f;
        auto& br = brown[(size_t) c];
        br = std::clamp (br * 0.998f + w * 0.03f, -1.0f, 1.0f);
        const float n = colour < 0.5f ? lerp (w * 0.5f, pk, colour * 2.0f) : lerp (pk, br * 2.0f, colour * 2.0f - 1.0f);
        const float e = env.process (x, c);
        // Env Follow 0: konstantes Rauschbett, solange Signal anliegt; 1: folgt zusätzlich der Hüllkurve
        const float gain = presence.process (x, c) * lerp (1.0f, std::min (e * 4.0f, 1.0f), follow);
        return x + n * level * gain;
    }

private:
    Random rng;
    std::array<std::array<float, 3>, kMaxChannels> pink {};
    std::array<float, kMaxChannels> brown {};
    EnvelopeFollower env;
    SignalPresence presence;
    float level = 0, colour = 0, follow = 0;
};

} // namespace dbank::fx
