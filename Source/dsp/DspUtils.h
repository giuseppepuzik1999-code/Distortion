#pragma once

// Kleine, JUCE-unabhängige DSP-Bausteine, die von allen Effekten geteilt werden.
// Alles hier ist header-only, allokationsfrei im process()-Pfad und pro Kanal (max. 2).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace dbank
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr int kMaxChannels = 2;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float clamp01 (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }

/** Exponentielle Abbildung 0..1 -> lo..hi (für Frequenzen, Zeiten, Raten). */
inline float expMap (float t, float lo, float hi) noexcept { return lo * std::pow (hi / lo, clamp01 (t)); }

/** Bipolare exponentielle Abbildung 0..1 -> -hi..+hi mit feiner Auflösung um 0. */
inline float bipolarExpMap (float t, float lo, float hi) noexcept
{
    const float c = t * 2.0f - 1.0f;
    if (std::abs (c) < 1.0e-3f)
        return 0.0f;
    return (c < 0.0f ? -1.0f : 1.0f) * expMap (std::abs (c), lo, hi);
}

inline float sgn (float x) noexcept { return x < 0.0f ? -1.0f : 1.0f; }

/** Weiche Begrenzung mit einstellbarer Härte k (1 = sehr weich, >10 ~ hart). */
inline float kneeClip (float x, float k) noexcept
{
    return x / std::pow (1.0f + std::pow (std::abs (x), k), 1.0f / k);
}

inline float fastTanh (float x) noexcept
{
    // Padé-Approximation, auf [-3,3] genau genug, außerhalb hart auf +-1
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/** Schneller Pseudo-Zufall (xorshift32), deterministisch, RT-sicher. */
struct Random
{
    uint32_t state = 0x12345678u;
    explicit Random (uint32_t seed = 0x12345678u) : state (seed ? seed : 1u) {}
    uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    /** -1..1 */
    float bipolar() noexcept { return (float) (next() & 0xFFFFFF) / 8388608.0f - 1.0f; }
    /** 0..1 */
    float unipolar() noexcept { return (float) (next() & 0xFFFFFF) / 16777216.0f; }
};

/** Einpoliger Tiefpass (und daraus abgeleiteter Hochpass), pro Kanal. */
struct OnePole
{
    float a = 0.0f;
    std::array<float, kMaxChannels> z {};

    void setCutoff (float hz, double sr) noexcept
    {
        hz = std::clamp (hz, 1.0f, (float) sr * 0.49f);
        a = std::exp (-kTwoPi * hz / (float) sr);
    }
    void reset() noexcept { z.fill (0.0f); }
    float lp (float x, int ch) noexcept { return z[(size_t) ch] = x + a * (z[(size_t) ch] - x); }
    float hp (float x, int ch) noexcept { return x - lp (x, ch); }
};

/** DC-Blocker (Hochpass ~5 Hz). */
struct DCBlocker
{
    float r = 0.999f;
    std::array<float, kMaxChannels> x1 {}, y1 {};
    void prepare (double sr) noexcept { r = std::exp (-kTwoPi * 5.0f / (float) sr); reset(); }
    void reset() noexcept { x1.fill (0.0f); y1.fill (0.0f); }
    float process (float x, int ch) noexcept
    {
        auto c = (size_t) ch;
        const float y = x - x1[c] + r * y1[c];
        x1[c] = x;
        y1[c] = y;
        return y;
    }
};

/** Zustandsvariables Filter (TPT / Zavalishin), liefert LP, BP und HP gleichzeitig. */
struct SVF
{
    float g = 0.0f, k = 1.414f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    std::array<float, kMaxChannels> ic1 {}, ic2 {};

    void set (float hz, float q, double sr) noexcept
    {
        hz = std::clamp (hz, 5.0f, (float) sr * 0.49f);
        g = std::tan (kPi * hz / (float) sr);
        k = 1.0f / std::max (q, 0.05f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() noexcept { ic1.fill (0.0f); ic2.fill (0.0f); }

    struct Out { float lp, bp, hp; };

    Out process (float x, int ch) noexcept
    {
        auto c = (size_t) ch;
        const float v3 = x - ic2[c];
        const float v1 = a1 * ic1[c] + a2 * v3;
        const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
        ic1[c] = 2.0f * v1 - ic1[c];
        ic2[c] = 2.0f * v2 - ic2[c];
        return { v2, v1, x - k * v1 - v2 };
    }
    float lp (float x, int ch) noexcept { return process (x, ch).lp; }
    float hp (float x, int ch) noexcept { return process (x, ch).hp; }
    float bp (float x, int ch) noexcept { return process (x, ch).bp; }
};

/** Einfacher LFO mit morphbarer Wellenform: 0 = Sinus, 0.33 = Dreieck, 0.66 = Rechteck, 1 = Sägezahn. */
struct LFO
{
    float phase = 0.0f;
    void reset (float p = 0.0f) noexcept { phase = p; }
    void advance (float hz, double sr, int samples = 1) noexcept
    {
        phase += hz * (float) samples / (float) sr;
        phase -= std::floor (phase);
    }
    static float shapeAt (float ph, float shape) noexcept
    {
        ph -= std::floor (ph);
        const float sine = std::sin (kTwoPi * ph);
        const float triAligned = (ph < 0.25f) ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f);
        const float square = std::tanh (12.0f * sine);
        const float saw = 2.0f * ph - 1.0f;
        shape = clamp01 (shape) * 3.0f;
        if (shape < 1.0f) return lerp (sine, triAligned, shape);
        if (shape < 2.0f) return lerp (triAligned, square, shape - 1.0f);
        return lerp (square, saw, shape - 2.0f);
    }
    float value (float shape, float phaseOffset = 0.0f) const noexcept { return shapeAt (phase + phaseOffset, shape); }
};

/** Hüllkurvenfolger (Peak) mit getrennten Attack/Release-Zeiten. */
struct EnvelopeFollower
{
    float att = 0.0f, rel = 0.0f;
    std::array<float, kMaxChannels> env {};
    void set (float attackMs, float releaseMs, double sr) noexcept
    {
        att = std::exp (-1.0f / (std::max (attackMs, 0.01f) * 0.001f * (float) sr));
        rel = std::exp (-1.0f / (std::max (releaseMs, 0.01f) * 0.001f * (float) sr));
    }
    void reset() noexcept { env.fill (0.0f); }
    float process (float x, int ch) noexcept
    {
        auto c = (size_t) ch;
        const float a = std::abs (x);
        const float coeff = a > env[c] ? att : rel;
        env[c] = a + coeff * (env[c] - a);
        return env[c];
    }
};

/** Wie viel Eingangssignal gerade anliegt, 0..1. Damit laufen erzeugte Geräusche (Rauschen, Crackle, Dither)
    nur, solange auch Signal kommt, und klingen nach dem Stoppen in ~0,3 s aus. */
struct SignalPresence
{
    EnvelopeFollower env;
    void prepare (double sr) noexcept { env.set (2.0f, 60.0f, sr); env.reset(); }
    /** 0 bei Stille, 1 ab etwa -30 dBFS (sensitivity skaliert). */
    float process (float x, int ch, float sensitivity = 30.0f) noexcept { return std::min (env.process (x, ch) * sensitivity, 1.0f); }
};

/** Fraktionale Verzögerungsleitung mit kubischer Interpolation. Speicher wird nur in prepare() angelegt. */
struct DelayLine
{
    std::array<std::vector<float>, kMaxChannels> buf;
    int size = 0, mask = 0;
    std::array<int, kMaxChannels> w {};

    void prepare (double sr, float maxSeconds)
    {
        int needed = (int) std::ceil (sr * maxSeconds) + 8;
        size = 1;
        while (size < needed) size <<= 1;
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        w.fill (0);
    }
    void reset() noexcept
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        w.fill (0);
    }
    void push (float x, int ch) noexcept
    {
        auto c = (size_t) ch;
        buf[c][(size_t) w[c]] = x;
        w[c] = (w[c] + 1) & mask;
    }
    /** Liest delaySamples hinter dem zuletzt geschriebenen Sample (>= 1). */
    float read (float delaySamples, int ch) const noexcept
    {
        auto c = (size_t) ch;
        delaySamples = std::clamp (delaySamples, 1.0f, (float) (size - 4));
        const float rp = (float) w[c] - delaySamples;
        const int i = (int) std::floor (rp);
        const float f = rp - (float) i;
        const auto& b = buf[c];
        auto at = [&] (int k) { return b[(size_t) ((i + k) & mask)]; };
        const float xm1 = at (-1), x0 = at (0), x1 = at (1), x2 = at (2);
        const float c0 = x0;
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }
};

/** Erstordnungs-Allpass (für Phaser). */
struct Allpass1
{
    std::array<float, kMaxChannels> z {};
    void reset() noexcept { z.fill (0.0f); }
    float process (float x, float a, int ch) noexcept
    {
        auto c = (size_t) ch;
        const float y = a * x + z[c];
        z[c] = x - a * y;
        return y;
    }
};

/** Hilbert-Transformator aus zwei Allpass-Ketten (Niemitalo-Koeffizienten), ~90° Phasendifferenz über 20 Hz..20 kHz. */
struct Hilbert
{
    struct AP2
    {
        float a2 = 0.0f;
        std::array<float, kMaxChannels> x1 {}, x2 {}, y1 {}, y2 {};
        float process (float x, int ch) noexcept
        {
            auto c = (size_t) ch;
            const float y = a2 * (x + y2[c]) - x2[c];
            x2[c] = x1[c]; x1[c] = x;
            y2[c] = y1[c]; y1[c] = y;
            return y;
        }
        void reset() noexcept { x1.fill (0); x2.fill (0); y1.fill (0); y2.fill (0); }
    };
    std::array<AP2, 4> pathA, pathB;
    std::array<float, kMaxChannels> delayB {};

    Hilbert()
    {
        const float a[4] = { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
        const float b[4] = { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
        for (int i = 0; i < 4; ++i) { pathA[(size_t) i].a2 = a[i] * a[i]; pathB[(size_t) i].a2 = b[i] * b[i]; }
    }
    void reset() noexcept
    {
        for (auto& p : pathA) p.reset();
        for (auto& p : pathB) p.reset();
        delayB.fill (0.0f);
    }
    /** Liefert (Realteil, Imaginärteil). */
    std::pair<float, float> process (float x, int ch) noexcept
    {
        float ya = x, yb = x;
        for (auto& p : pathA) ya = p.process (ya, ch);
        for (auto& p : pathB) yb = p.process (yb, ch);
        const float im = delayB[(size_t) ch];
        delayB[(size_t) ch] = yb;
        return { ya, im };
    }
};

/** Linkwitz-Riley 4. Ordnung (2x Butterworth-SVF), liefert Tiefpass und Hochpass, deren Summe ein Allpass ist. */
struct LR4
{
    SVF lp1, lp2, hp1, hp2;
    void set (float hz, double sr) noexcept
    {
        constexpr float q = 0.70710678f;
        lp1.set (hz, q, sr); lp2.set (hz, q, sr);
        hp1.set (hz, q, sr); hp2.set (hz, q, sr);
    }
    void reset() noexcept { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    void split (float x, int ch, float& low, float& high) noexcept
    {
        low = lp2.lp (lp1.lp (x, ch), ch);
        high = hp2.hp (hp1.hp (x, ch), ch);
    }
    /** Allpass mit derselben Phase wie (low + high), für die Phasenkompensation anderer Bänder. */
    float allpass (float x, int ch) noexcept
    {
        float l, h;
        split (x, ch, l, h);
        return l + h;
    }
};

} // namespace dbank
