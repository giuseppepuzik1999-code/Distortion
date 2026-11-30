#include "Engine.h"

namespace dbank
{
void Engine::prepare (double sampleRate, int maxBlockSize, const TypeGrid& types)
{
    sr = sampleRate;
    maxBlock = std::max (1, maxBlockSize);

    for (int b = 0; b < kMaxBands; ++b)
    {
        for (int s = 0; s < kSlotsPerBand; ++s)
            slots[(size_t) b][(size_t) s].prepare (sr, maxBlock, types[(size_t) b][(size_t) s]);
        for (int c = 0; c < kMaxChannels; ++c)
        {
            bandBuf[(size_t) b][(size_t) c].assign ((size_t) maxBlock, 0.0f);
            bandDry[(size_t) b][(size_t) c].assign ((size_t) maxBlock, 0.0f);
        }
        bandLevel[(size_t) b].store (0.0f);
        bandPow[(size_t) b] = 0.0f;
    }
    for (auto& d : drySum) d.assign ((size_t) maxBlock, 0.0f);

    for (auto& f : lr) f.reset();
    ap0f2.reset(); ap0f3.reset(); ap1f3.reset();
    currentXo.fill (-1.0f);

    paramCoeff = std::exp (-1.0f / (0.02f * (float) sr));
    powCoeff = std::exp (-1.0f / (0.3f * (float) sr));
    agCoeff = std::exp (-1.0f / (0.5f * (float) sr));
    dryPow = wetPow = 0.0f;
    autoGainValue = 1.0f;
}

void Engine::requestTypes (const TypeGrid& types)
{
    for (int b = 0; b < kMaxBands; ++b)
        for (int s = 0; s < kSlotsPerBand; ++s)
            slots[(size_t) b][(size_t) s].requestType (types[(size_t) b][(size_t) s]);
}

Engine::TypeGrid Engine::getActiveTypes() const noexcept
{
    TypeGrid t {};
    for (int b = 0; b < kMaxBands; ++b)
        for (int s = 0; s < kSlotsPerBand; ++s)
            t[(size_t) b][(size_t) s] = slots[(size_t) b][(size_t) s].getActiveType();
    return t;
}

std::array<float, kMaxBands - 1> Engine::sanitizeCrossovers (std::array<float, kMaxBands - 1> f, double sampleRate) noexcept
{
    const float maxF = std::min (20000.0f, (float) sampleRate * 0.45f);
    std::sort (f.begin(), f.end());
    f[0] = std::clamp (f[0], 20.0f, maxF / 2.0f);
    for (size_t i = 1; i < f.size(); ++i)
        f[i] = std::clamp (f[i], f[i - 1] * 1.25f, maxF);
    return f;
}

void Engine::splitSample (float x, int ch, int numBands, float* out) noexcept
{
    switch (numBands)
    {
        case 1:
            out[0] = x;
            break;
        case 2:
            lr[0].split (x, ch, out[0], out[1]);
            break;
        case 3:
        {
            float low, rest;
            lr[0].split (x, ch, low, rest);
            lr[1].split (rest, ch, out[1], out[2]);
            out[0] = ap0f2.allpass (low, ch);
            break;
        }
        default:
        {
            float low, rest, mid, rest2;
            lr[0].split (x, ch, low, rest);
            lr[1].split (rest, ch, mid, rest2);
            lr[2].split (rest2, ch, out[2], out[3]);
            out[0] = ap0f3.allpass (ap0f2.allpass (low, ch), ch);
            out[1] = ap1f3.allpass (mid, ch);
            break;
        }
    }
}

void Engine::process (float* const* io, int numCh, int n, const EngineParams& p, const ProcessContext& ctx) noexcept
{
    numCh = std::min (numCh, kMaxChannels);
    if (n <= 0 || n > maxBlock)
        return;

    const int numBands = std::clamp (p.numBands, 1, kMaxBands);

    // Crossover nur neu berechnen, wenn sich etwas ändert
    const auto xo = sanitizeCrossovers (p.crossovers, sr);
    if (xo != currentXo)
    {
        currentXo = xo;
        lr[0].set (xo[0], sr);
        lr[1].set (xo[1], sr);
        lr[2].set (xo[2], sr);
        ap0f2.set (xo[1], sr);
        ap0f3.set (xo[2], sr);
        ap1f3.set (xo[2], sr);
    }

    // 1) Split
    for (int c = 0; c < numCh; ++c)
    {
        float* dry = drySum[(size_t) c].data();
        for (int i = 0; i < n; ++i)
        {
            float bands[kMaxBands] = {};
            splitSample (io[c][i], c, numBands, bands);
            float sum = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                bandBuf[(size_t) b][(size_t) c][(size_t) i] = bands[b];
                bandDry[(size_t) b][(size_t) c][(size_t) i] = bands[b];
                sum += bands[b];
            }
            dry[i] = sum; // phasengleich zur Wet-Summe -> Dry Thru kämmt nicht
        }
    }

    // 2) Effektketten pro Band
    bool anySolo = false;
    for (int b = 0; b < numBands; ++b)
        anySolo = anySolo || p.bands[(size_t) b].solo;

    for (int b = 0; b < numBands; ++b)
    {
        const auto& bp = p.bands[(size_t) b];
        float* ptr[kMaxChannels] = {};
        for (int c = 0; c < numCh; ++c)
            ptr[c] = bandBuf[(size_t) b][(size_t) c].data();

        if (! bp.bypass)
            for (int s = 0; s < kSlotsPerBand; ++s)
                slots[(size_t) b][(size_t) s].process (ptr, numCh, n, bp.slots[(size_t) s], ctx);

        const bool audible = ! bp.mute && (! anySolo || bp.solo);
        const float targetGain = audible ? dbToGain (bp.gainDb) : 0.0f;
        const float targetMix = bp.bypass ? 0.0f : bp.mix;
        float& g = bandGainSmoothed[(size_t) b];
        float& m = bandMixSmoothed[(size_t) b];
        const float g0 = g, m0 = m;
        float pw = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            g = g0; m = m0;
            float* x = ptr[c];
            const float* d = bandDry[(size_t) b][(size_t) c].data();
            for (int i = 0; i < n; ++i)
            {
                g = targetGain + paramCoeff * (g - targetGain);
                m = targetMix + paramCoeff * (m - targetMix);
                x[i] = (d[i] + m * (x[i] - d[i])) * g;
                pw += x[i] * x[i];
            }
        }
        auto& bpw = bandPow[(size_t) b];
        bpw = 0.8f * bpw + 0.2f * pw / (float) (n * std::max (numCh, 1));
        bandLevel[(size_t) b].store (std::sqrt (bpw));
    }
    for (int b = numBands; b < kMaxBands; ++b)
        bandLevel[(size_t) b].store (0.0f);

    // 3) Summe, Auto Gain, Wet, Dry Thru
    for (int i = 0; i < n; ++i)
    {
        float wetFrame[kMaxChannels] = {};
        float dPow = 0.0f, wPow = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            float s = 0.0f;
            for (int b = 0; b < numBands; ++b)
                s += bandBuf[(size_t) b][(size_t) c][(size_t) i];
            wetFrame[c] = s;
            const float d = drySum[(size_t) c][(size_t) i];
            dPow += d * d;
            wPow += s * s;
        }
        dryPow = dPow + powCoeff * (dryPow - dPow);
        wetPow = wPow + powCoeff * (wetPow - wPow);

        float agTarget = 1.0f;
        if (p.autoGain && wetPow > 1.0e-9f && dryPow > 1.0e-9f)
            agTarget = std::clamp (std::sqrt (dryPow / wetPow), 0.0625f, 4.0f); // -24 .. +12 dB
        else if (p.autoGain)
            agTarget = autoGainValue; // in Pausen halten
        autoGainValue = agTarget + agCoeff * (autoGainValue - agTarget);

        dryThruSmoothed = p.dryThru + paramCoeff * (dryThruSmoothed - p.dryThru);
        wetSmoothed = p.wet + paramCoeff * (wetSmoothed - p.wet);

        for (int c = 0; c < numCh; ++c)
            io[c][i] = wetFrame[c] * autoGainValue * wetSmoothed + drySum[(size_t) c][(size_t) i] * dryThruSmoothed;
    }
}

} // namespace dbank
