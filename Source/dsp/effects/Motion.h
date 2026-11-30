#pragma once

// Kategorie 6: Modulation und Bewegung

#include "Colour.h"

namespace dbank::fx
{
inline float lfoRate (float t) noexcept { return expMap (t, 0.02f, 12.0f); }

// ---------------------------------------------------------------------------------------------
class Phaser : public Effect
{
public:
    static constexpr int kStages = 6;
    void reset() override
    {
        for (auto& s : stages) s.reset();
        fbState.fill (0.0f);
        lfo.reset();
    }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float rate = lfoRate (p.p1);
        const float depth = p.p2;
        const float fb = p.p3 * 0.9f;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < numCh; ++c)
            {
                const float m = lfo.value (0.0f, c == 0 ? 0.0f : 0.25f);
                const float f = expMap (clamp01 (0.5f + 0.5f * depth * m), 120.0f, 6000.0f);
                const float t = std::tan (kPi * std::min (f, (float) sampleRate * 0.45f) / (float) sampleRate);
                const float a = (t - 1.0f) / (t + 1.0f);
                float y = ch[c][i] + fb * fbState[(size_t) c];
                for (auto& s : stages)
                    y = s.process (y, a, c);
                fbState[(size_t) c] = y;
                ch[c][i] = 0.5f * (ch[c][i] + y);
            }
            lfo.advance (rate, sampleRate);
        }
    }

private:
    std::array<Allpass1, kStages> stages;
    std::array<float, kMaxChannels> fbState {};
    LFO lfo;
};

// ---------------------------------------------------------------------------------------------
class Flanger : public Effect
{
public:
    void prepare (double sr, int block) override { delay.prepare (sr, 0.02f); Effect::prepare (sr, block); }
    void reset() override { delay.reset(); lfo.reset(); fbState.fill (0.0f); }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float rate = lfoRate (p.p1);
        const float sweep = p.p2 * 0.006f * (float) sampleRate;
        const float base = 0.0003f * (float) sampleRate;
        const float fb = (p.p3 - 0.5f) * 1.9f;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < numCh; ++c)
            {
                const float m = 0.5f + 0.5f * lfo.value (0.33f, c == 0 ? 0.0f : 0.25f);
                const float x = ch[c][i];
                const float d = delay.read (base + sweep * m, c);
                delay.push (std::tanh (x + fb * d), c);
                ch[c][i] = 0.5f * (x + d);
            }
            lfo.advance (rate, sampleRate);
        }
    }

private:
    DelayLine delay;
    LFO lfo;
    std::array<float, kMaxChannels> fbState {};
};

// ---------------------------------------------------------------------------------------------
class Chorus : public Effect
{
public:
    static constexpr int kVoices = 3;
    void prepare (double sr, int block) override { delay.prepare (sr, 0.05f); Effect::prepare (sr, block); }
    void reset() override { delay.reset(); lfo.reset(); }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float rate = lfoRate (p.p1 * 0.7f);
        const float depth = p.p2 * 0.004f * (float) sampleRate;
        const float base = expMap (p.p3, 0.008f, 0.03f) * (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < numCh; ++c)
            {
                const float x = ch[c][i];
                delay.push (x, c);
                float sum = 0.0f;
                for (int v = 0; v < kVoices; ++v)
                {
                    const float off = (float) v / (float) kVoices + (c == 0 ? 0.0f : 0.5f / (float) kVoices);
                    sum += delay.read (base + depth * (0.5f + 0.5f * lfo.value (0.0f, off)), c);
                }
                ch[c][i] = 0.7f * x + 0.7f * sum / (float) kVoices;
            }
            lfo.advance (rate, sampleRate);
        }
    }

private:
    DelayLine delay;
    LFO lfo;
};

// ---------------------------------------------------------------------------------------------
class Vibrato : public PerSampleEffect<Vibrato>
{
public:
    void prepare (double sr, int block) override { delay.prepare (sr, 0.03f); Effect::prepare (sr, block); }
    void reset() override { delay.reset(); lfo.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        rate = lfoRate (p.p1);
        depth = p.p2 * 0.005f * (float) sampleRate;
        shape = p.p3 * 0.33f;
    }
    float tick (float x, int c)
    {
        delay.push (x, c);
        return delay.read (0.006f * (float) sampleRate + depth * lfo.value (shape), c);
    }
    void endSample() { lfo.advance (rate, sampleRate); }

private:
    DelayLine delay;
    LFO lfo;
    float rate = 5, depth = 0, shape = 0;
};

// ---------------------------------------------------------------------------------------------
class WowFlutter : public PerSampleEffect<WowFlutter>
{
public:
    void prepare (double sr, int block) override { delay.prepare (sr, 0.04f); Effect::prepare (sr, block); }
    void reset() override { delay.reset(); wow.reset(); flutter.reset(); rng = Random (5150); driftLp.reset(); driftVal = 0.0f; }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        wowDepth = p.p1 * 0.004f * (float) sampleRate;
        flutterDepth = p.p2 * 0.0003f * (float) sampleRate;
        driftDepth = p.p3 * 0.004f * (float) sampleRate;
        driftLp.setCutoff (0.8f, sampleRate);
        mod = 0.0f;
    }
    float tick (float x, int c)
    {
        delay.push (x, c);
        return delay.read (0.012f * (float) sampleRate + mod, c);
    }
    void endSample()
    {
        wow.advance (0.55f, sampleRate);
        flutter.advance (7.3f, sampleRate);
        driftVal = driftLp.lp (rng.bipolar() * 30.0f, 0);
        mod = wowDepth * wow.value (0.0f) + flutterDepth * flutter.value (0.0f) + driftDepth * std::clamp (driftVal, -1.0f, 1.0f);
    }

private:
    DelayLine delay;
    LFO wow, flutter;
    Random rng;
    OnePole driftLp;
    float wowDepth = 0, flutterDepth = 0, driftDepth = 0, driftVal = 0, mod = 0;
};

// ---------------------------------------------------------------------------------------------
class Tremolo : public PerSampleEffect<Tremolo>
{
public:
    void reset() override { lfo.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        rate = expMap (p.p1, 0.1f, 20.0f);
        depth = p.p2;
        shape = p.p3 * 0.66f;
        gain = 1.0f - depth * (0.5f - 0.5f * lfo.value (shape));
    }
    float tick (float x, int) { return x * gain; }
    void endSample()
    {
        lfo.advance (rate, sampleRate);
        gain = 1.0f - depth * (0.5f - 0.5f * lfo.value (shape));
    }

private:
    LFO lfo;
    float rate = 4, depth = 0.5f, shape = 0, gain = 1;
};

// ---------------------------------------------------------------------------------------------
class AutoPan : public Effect
{
public:
    void reset() override { lfo.reset(); }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float rate = expMap (p.p1, 0.05f, 15.0f);
        const float depth = p.p2;
        const float shape = p.p3 * 0.66f;
        if (numCh < 2) { lfo.advance (rate, sampleRate, n); return; }
        for (int i = 0; i < n; ++i)
        {
            const float pan = depth * lfo.value (shape); // -1..1
            const float ang = (pan + 1.0f) * kPi * 0.25f;
            const float gl = std::cos (ang) * 1.41421356f;
            const float gr = std::sin (ang) * 1.41421356f;
            ch[0][i] *= gl;
            ch[1][i] *= gr;
            lfo.advance (rate, sampleRate);
        }
    }

private:
    LFO lfo;
};

// ---------------------------------------------------------------------------------------------
class AutoFilter : public PerSampleEffect<AutoFilter>
{
public:
    void reset() override { filt.reset(); lfo.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        centre = p.p1;
        rate = lfoRate (p.p2);
        q = expMap (p.p3, 0.5f, 12.0f);
        update();
    }
    void update() { filt.set (expMap (clamp01 (centre + 0.2f * lfo.value (0.0f)), 60.0f, 14000.0f), q, sampleRate); }
    float tick (float x, int c) { return filt.lp (x, c); }
    void endSample()
    {
        lfo.advance (rate, sampleRate);
        if (++counter >= 8) { counter = 0; update(); }
    }

private:
    SVF filt;
    LFO lfo;
    int counter = 0;
    float centre = 0.5f, rate = 1, q = 1;
};

// ---------------------------------------------------------------------------------------------
class EnvelopeFilter : public PerSampleEffect<EnvelopeFilter>
{
public:
    void reset() override { filt.reset(); env.reset(); env.set (4.0f, 120.0f, sampleRate); level = 0.0f; }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        sens = dbToGain (p.p1 * 36.0f);
        q = expMap (p.p2, 0.7f, 14.0f);
        base = expMap (p.p3, 80.0f, 1200.0f);
    }
    float tick (float x, int c)
    {
        const float e = env.process (x, c);
        if (c == 0) level = e;
        const auto o = filt.process (x, c);
        return o.lp * 0.6f + o.bp * 1.2f / std::sqrt (q);
    }
    void endSample()
    {
        if (++counter >= 8)
        {
            counter = 0;
            const float f = base * std::pow (2.0f, 4.0f * std::min (level * sens, 1.0f));
            filt.set (f, q, sampleRate);
        }
    }

private:
    SVF filt;
    EnvelopeFollower env;
    int counter = 0;
    float sens = 1, q = 2, base = 300, level = 0;
};

// ---------------------------------------------------------------------------------------------
class VowelFilter : public PerSampleEffect<VowelFilter>
{
public:
    void reset() override { for (auto& f : formants) f.reset(); lfo.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        vowel = p.p1;
        q = lerp (3.0f, 18.0f, p.p2);
        rate = p.p3 > 0.01f ? lfoRate (p.p3) : 0.0f;
        update();
    }
    void update()
    {
        static constexpr float table[5][3] = {
            { 800.0f, 1150.0f, 2900.0f }, // A
            { 350.0f, 2000.0f, 2800.0f }, // E
            { 270.0f, 2140.0f, 2950.0f }, // I
            { 450.0f, 800.0f, 2830.0f },  // O
            { 325.0f, 700.0f, 2700.0f }   // U
        };
        float pos = vowel * 4.0f + (rate > 0.0f ? 1.0f * lfo.value (0.0f) : 0.0f);
        pos = std::clamp (pos, 0.0f, 4.0f);
        const int i0 = std::min ((int) pos, 3);
        const float f = pos - (float) i0;
        for (int k = 0; k < 3; ++k)
            formants[(size_t) k].set (lerp (table[i0][k], table[i0 + 1][k], f), q, sampleRate);
    }
    float tick (float x, int c)
    {
        constexpr float gains[3] = { 1.0f, 0.6f, 0.35f };
        float y = 0.0f;
        for (int k = 0; k < 3; ++k)
            y += gains[k] * formants[(size_t) k].bp (x, c) / q;
        return y * 2.5f;
    }
    void endSample()
    {
        lfo.advance (rate, sampleRate);
        if (++counter >= 16) { counter = 0; update(); }
    }

private:
    std::array<SVF, 3> formants;
    LFO lfo;
    int counter = 0;
    float vowel = 0, q = 8, rate = 0;
};

// ---------------------------------------------------------------------------------------------
class StereoWidener : public Effect
{
public:
    void prepare (double sr, int block) override { delay.prepare (sr, 0.03f); Effect::prepare (sr, block); }
    void reset() override { delay.reset(); sideHp.reset(); }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        if (numCh < 2) return;
        const float width = p.p1 * 2.0f;
        const float haas = p.p2 * 0.025f * (float) sampleRate;
        const bool monoBass = p.p3 > 0.01f;
        sideHp.set (expMap (p.p3, 40.0f, 400.0f), 0.707f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (ch[0][i] + ch[1][i]);
            float s = 0.5f * (ch[0][i] - ch[1][i]);
            if (monoBass) s = sideHp.hp (s, 0);
            s *= width;
            const float l = m + s;
            const float r = m - s;
            delay.push (r, 1);
            ch[0][i] = l;
            ch[1][i] = haas >= 1.0f ? delay.read (haas, 1) : r;
        }
    }

private:
    DelayLine delay;
    SVF sideHp;
};

// ---------------------------------------------------------------------------------------------
/** Rhythmisches Gate, synchron zum Host-Tempo. */
class TranceGate : public Effect
{
public:
    void reset() override { gain = 1.0f; freePos = 0.0; }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext& ctx) override
    {
        static constexpr uint16_t patterns[8] = {
            0b1111111111111111, 0b1010101010101010, 0b1011101110111011, 0b1001001010010010,
            0b1110111011101110, 0b1000100010001000, 0b1101101101101101, 0b1011010110110101
        };
        static constexpr double divisions[4] = { 1.0, 0.5, 0.25, 0.125 }; // Schrittlänge in Vierteln
        const double stepLen = divisions[std::min (3, (int) (p.p1 * 4.0f))];
        const uint16_t pat = patterns[std::min (7, (int) (p.p2 * 8.0f))];
        const float smoothMs = expMap (p.p3, 0.5f, 40.0f);
        const float coeff = std::exp (-1.0f / (smoothMs * 0.001f * (float) sampleRate));
        const double ppqPerSample = std::max (ctx.bpm, 1.0) / 60.0 / sampleRate;
        double pos = ctx.isPlaying ? ctx.ppqPosition : freePos;
        for (int i = 0; i < n; ++i)
        {
            const int step = (int) std::floor (pos / stepLen) & 15;
            const float target = ((pat >> (15 - step)) & 1) ? 1.0f : 0.0f;
            gain = target + coeff * (gain - target);
            for (int c = 0; c < numCh; ++c)
                ch[c][i] *= gain;
            pos += ppqPerSample;
        }
        freePos = std::fmod (pos, 64.0);
    }

private:
    float gain = 1;
    double freePos = 0;
};

} // namespace dbank::fx
