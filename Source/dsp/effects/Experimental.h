#pragma once

// Kategorie 5: Spezial und Experimentell

#include "Colour.h"

namespace dbank::fx
{
// ---------------------------------------------------------------------------------------------
class RingMod : public PerSampleEffect<RingMod>
{
public:
    void reset() override { osc.reset(); drift.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        freq = expMap (p.p1, 20.0f, 5000.0f);
        wave = p.p2;
        driftDepth = p.p3;
        carrier = 0.0f;
    }
    float tick (float x, int c)
    {
        if (c == 0)
        {
            const float s = std::sin (kTwoPi * osc.phase);
            carrier = lerp (s, std::tanh (8.0f * s), wave);
        }
        return x * carrier;
    }
    void endSample()
    {
        drift.advance (0.25f, sampleRate);
        const float f = freq * std::pow (2.0f, driftDepth * drift.value (0.0f));
        osc.advance (f, sampleRate);
    }

private:
    LFO osc, drift;
    float freq = 440, wave = 0, driftDepth = 0, carrier = 0;
};

// ---------------------------------------------------------------------------------------------
/** Drive folgt der Lautstärke: laute Noten zerren stärker. */
class EnvelopeDrive : public PerSampleEffect<EnvelopeDrive>
{
public:
    void reset() override { env.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        sens = dbToGain (p.p1 * 30.0f);
        env.set (3.0f, expMap (p.p2, 20.0f, 800.0f), sampleRate);
        depth = p.p3 * 42.0f;
    }
    float tick (float x, int c)
    {
        const float e = std::min (env.process (x, c) * sens, 1.0f);
        const float g = dbToGain (depth * e);
        return std::tanh (x * g) * driveMakeup (g);
    }

private:
    EnvelopeFollower env;
    float sens = 1, depth = 0;
};

// ---------------------------------------------------------------------------------------------
/** Verzerrer in einer Rückkopplungsschleife mit Delay: singt und pfeift bei hohem Feedback. */
class FeedbackDistortion : public PerSampleEffect<FeedbackDistortion>
{
public:
    void prepare (double sr, int block) override
    {
        delay.prepare (sr, 0.06f);
        Effect::prepare (sr, block);
    }
    void reset() override { delay.reset(); loopLp.reset(); dc.prepare (sampleRate); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        fb = p.p1 * 1.1f;
        time = expMap (p.p2, 0.0005f, 0.05f) * (float) sampleRate;
        g = dbToGain (p.p3 * 24.0f);
        loopLp.set (6000.0f, 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const float back = loopLp.lp (delay.read (time, c), c);
        const float y = std::tanh (g * x + fb * back);
        delay.push (dc.process (y, c), c);
        return y * 0.7f;
    }

private:
    DelayLine delay;
    SVF loopLp;
    DCBlocker dc;
    float fb = 0, time = 100, g = 1;
};

// ---------------------------------------------------------------------------------------------
/** Stimmbarer Kammfilter-Resonator mit Sättigung in der Schleife. */
class CombResonator : public PerSampleEffect<CombResonator>
{
public:
    void prepare (double sr, int block) override
    {
        delay.prepare (sr, 0.06f);
        Effect::prepare (sr, block);
    }
    void reset() override { delay.reset(); damp.reset(); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        const float note = lerp (24.0f, 96.0f, p.p1);
        const float hz = 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f);
        period = (float) sampleRate / hz;
        fb = p.p2 * 0.98f;
        damp.setCutoff (expMap (1.0f - p.p3, 800.0f, 20000.0f), sampleRate);
    }
    float tick (float x, int c)
    {
        const float back = damp.lp (delay.read (period, c), c);
        const float y = x + fb * back;
        delay.push (std::tanh (y), c);
        return y * (1.0f - 0.7f * fb);
    }

private:
    DelayLine delay;
    OnePole damp;
    float period = 100, fb = 0.5f;
};

// ---------------------------------------------------------------------------------------------
/** Octaver nach Flipflop-Prinzip: Oktave tiefer aus Nulldurchgängen, Oktave höher per Gleichrichtung. */
class SubOctave : public PerSampleEffect<SubOctave>
{
public:
    void reset() override
    {
        track1.reset(); track2.reset(); tone.reset(); env.reset(); dc.prepare (sampleRate);
        flip.fill (1.0f); lastSign.fill (0.0f);
        track1.setCutoff (300.0f, sampleRate);
        track2.setCutoff (300.0f, sampleRate);
        env.set (2.0f, 80.0f, sampleRate);
    }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        sub = p.p1 * 1.5f;
        up = p.p2 * 1.5f;
        tone.set (expMap (p.p3, 150.0f, 4000.0f), 0.707f, sampleRate);
    }
    float tick (float x, int c)
    {
        const auto ci = (size_t) c;
        const float t = track2.lp (track1.lp (x, c), c);
        const float s = t >= 0.0f ? 1.0f : -1.0f;
        if (s > 0.0f && lastSign[ci] <= 0.0f)
            flip[ci] = -flip[ci];
        lastSign[ci] = s;
        const float e = env.process (t, c);
        const float subOsc = flip[ci] * e;
        const float upOsc = dc.process (std::abs (t) * 2.0f, c);
        return x + tone.lp (sub * subOsc + up * upOsc, c);
    }

private:
    OnePole track1, track2;
    SVF tone;
    EnvelopeFollower env;
    DCBlocker dc;
    std::array<float, kMaxChannels> flip {}, lastSign {};
    float sub = 0, up = 0;
};

// ---------------------------------------------------------------------------------------------
/** Frequenzverschiebung (Bode-Prinzip) über Hilbert-Transformation. */
class FrequencyShifter : public PerSampleEffect<FrequencyShifter>
{
public:
    void reset() override { hilbert.reset(); osc.reset(); last.fill (0.0f); }
    void begin (const EffectParams& p, const ProcessContext&, int)
    {
        shift = bipolarExpMap (p.p1, 0.5f, 2500.0f);
        fb = p.p2 * 0.9f;
        g = dbToGain (p.p3 * 24.0f);
    }
    float tick (float x, int c)
    {
        auto& l = last[(size_t) c];
        const float in = std::tanh ((x + fb * l) * g) / std::max (1.0f, g * 0.5f);
        const auto [re, im] = hilbert.process (in, c);
        const float ph = kTwoPi * osc.phase;
        l = re * std::cos (ph) - im * std::sin (ph);
        return l;
    }
    void endSample()
    {
        osc.phase += shift / (float) sampleRate;
        osc.phase -= std::floor (osc.phase);
    }

private:
    Hilbert hilbert;
    LFO osc;
    std::array<float, kMaxChannels> last {};
    float shift = 0, fb = 0, g = 1;
};

} // namespace dbank::fx
