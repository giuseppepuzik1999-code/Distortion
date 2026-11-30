#pragma once

// Kategorie 7: Filter und Tonformung, Kategorie 8: Dynamik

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

// ---------------------------------------------------------------------------------------------
/** Kompressor (Feed-Forward, Stereo-verlinkt). Amount senkt die Schwelle und erhöht die Ratio gemeinsam. */
class Compressor : public Effect
{
public:
    void reset() override { envDb = 0.0f; }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float thr = lerp (0.0f, -40.0f, p.p1);
        const float ratio = lerp (1.5f, 10.0f, p.p1);
        const float attMs = expMap (1.0f - p.p2, 0.3f, 40.0f);
        const float relMs = expMap (1.0f - p.p2, 30.0f, 600.0f);
        const float att = std::exp (-1.0f / (attMs * 0.001f * (float) sampleRate));
        const float rel = std::exp (-1.0f / (relMs * 0.001f * (float) sampleRate));
        const float makeup = dbToGain (p.p3 * 18.0f);
        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < numCh; ++c) peak = std::max (peak, std::abs (ch[c][i]));
            const float inDb = gainToDb (peak);
            const float over = inDb - thr;
            const float knee = 6.0f;
            float gr = 0.0f;
            if (over > knee * 0.5f) gr = over * (1.0f - 1.0f / ratio);
            else if (over > -knee * 0.5f) { const float t = over + knee * 0.5f; gr = (1.0f - 1.0f / ratio) * t * t / (2.0f * knee); }
            envDb = gr + (gr > envDb ? att : rel) * (envDb - gr);
            const float g = dbToGain (-envDb) * makeup;
            for (int c = 0; c < numCh; ++c) ch[c][i] *= g;
        }
    }

    float getGainReductionDb() const noexcept { return envDb; }

private:
    float envDb = 0.0f;
};

// ---------------------------------------------------------------------------------------------
/** Transient Shaper: Differenz aus schneller und langsamer Hüllkurve steuert Attack und Sustain. */
class TransientShaper : public Effect
{
public:
    void reset() override { fast = slow = 0.0f; }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float attack = (p.p1 - 0.5f) * 2.0f;
        const float sustain = (p.p2 - 0.5f) * 2.0f;
        const float speed = expMap (1.0f - p.p3, 5.0f, 80.0f);
        const float cf = std::exp (-1.0f / (0.0005f * (float) sampleRate));
        const float cs = std::exp (-1.0f / (speed * 0.001f * (float) sampleRate));
        const float cr = std::exp (-1.0f / (0.25f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            float a = 0.0f;
            for (int c = 0; c < numCh; ++c) a = std::max (a, std::abs (ch[c][i]));
            fast = a + (a > fast ? cf : cs) * (fast - a);
            slow = a + (a > slow ? cs : cr) * (slow - a);
            const float transient = std::clamp ((fast - slow) / (slow + 1.0e-4f), 0.0f, 4.0f);
            const float body = std::clamp (slow / (fast + 1.0e-4f), 0.0f, 1.0f);
            const float gDb = attack * 12.0f * std::min (transient, 1.0f) + sustain * 9.0f * body * (1.0f - std::min (transient, 1.0f));
            const float g = dbToGain (std::clamp (gDb, -24.0f, 18.0f));
            for (int c = 0; c < numCh; ++c) ch[c][i] *= g;
        }
    }

private:
    float fast = 0, slow = 0;
};

// ---------------------------------------------------------------------------------------------
class NoiseGate : public Effect
{
public:
    void reset() override { env = 0.0f; gain = 1.0f; }
    void process (float* const* ch, int numCh, int n, const EffectParams& p, const ProcessContext&) override
    {
        const float thr = dbToGain (lerp (-80.0f, -10.0f, p.p1));
        const float relMs = expMap (p.p2, 10.0f, 1000.0f);
        const float floorGain = dbToGain (-p.p3 * 80.0f);
        const float ce = std::exp (-1.0f / (0.005f * (float) sampleRate));
        const float ca = std::exp (-1.0f / (0.0005f * (float) sampleRate));
        const float cr = std::exp (-1.0f / (relMs * 0.001f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            float a = 0.0f;
            for (int c = 0; c < numCh; ++c) a = std::max (a, std::abs (ch[c][i]));
            env = a + (a > env ? 0.0f : ce) * (env - a);
            const float target = env >= thr ? 1.0f : floorGain;
            gain = target + (target > gain ? ca : cr) * (gain - target);
            for (int c = 0; c < numCh; ++c) ch[c][i] *= gain;
        }
    }

private:
    float env = 0, gain = 1;
};

} // namespace dbank::fx
