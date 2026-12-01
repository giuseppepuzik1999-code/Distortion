#include "EffectSlot.h"

namespace dbank
{
namespace
{
    std::unique_ptr<Effect> createEffect (int type, double sr, int maxBlock)
    {
        const auto& reg = getEffectRegistry();
        type = std::clamp (type, 0, (int) reg.size() - 1);
        auto e = reg[(size_t) type].create();
        e->prepare (sr, maxBlock);
        return e;
    }
} // namespace

EffectSlot::~EffectSlot()
{
    delete incoming.exchange (nullptr);
    delete retired.exchange (nullptr);
}

void EffectSlot::prepare (double sampleRate, int maxBlockSize, int type)
{
    sr = sampleRate;
    maxBlock = std::max (1, maxBlockSize);
    delete incoming.exchange (nullptr);
    delete retired.exchange (nullptr);

    type = std::clamp (type, 0, (int) getEffectRegistry().size() - 1);
    current = createEffect (type, sr, maxBlock);
    currentType = type;
    requestedType = type;
    activeType.store (type);

    for (auto& w : wet) w.assign ((size_t) maxBlock, 0.0f);
    dc.prepare (sr);
    tilt.setCutoff (900.0f, sr);
    tilt.reset();

    fadeState = Fade::None;
    fade = 1.0f;
    fadeStep = 1.0f / (float) std::max (1.0, sr * 0.008); // 8 ms aus, 8 ms ein
    smoothCoeff = std::exp (-(float) kChunk / (0.02f * (float) sr)); // ~20 ms
    smoothingValid = false;

    silenceHold = 0;
    silenceHoldLen = (int) (sr * 1.0);           // 1 s Nachklang erlaubt
    silenceStep = 1.0f / (float) (sr * 0.15);    // danach in 150 ms ausblenden
    silenceGate = 0.0f;
}

void EffectSlot::requestType (int type)
{
    collectGarbage();
    type = std::clamp (type, 0, (int) getEffectRegistry().size() - 1);
    if (type == requestedType || current == nullptr)
        return;
    if (incoming.load() != nullptr || retired.load() != nullptr)
        return; // vorherige Übergabe läuft noch, beim nächsten Aufruf erneut versuchen

    auto e = createEffect (type, sr, maxBlock);
    incomingType.store (type);
    incoming.store (e.release(), std::memory_order_release);
    requestedType = type;
}

void EffectSlot::collectGarbage()
{
    delete retired.exchange (nullptr);
}

void EffectSlot::resetSmoothing (const SlotParams& p) noexcept
{
    sP1 = p.p1; sP2 = p.p2; sP3 = p.p3; sTone = p.tone; sMix = p.mix;
    smoothingValid = true;
}

void EffectSlot::process (float* const* ch, int numCh, int n, const SlotParams& p, const ProcessContext& ctx) noexcept
{
    if (current == nullptr || n <= 0)
        return;

    if (fadeState == Fade::None && incoming.load (std::memory_order_acquire) != nullptr)
        fadeState = Fade::Out;

    // leerer Slot ohne laufenden Wechsel: nichts zu tun
    if (currentType == 0 && fadeState == Fade::None)
        return;

    if (! smoothingValid)
        resetSmoothing (p);

    numCh = std::min (numCh, kMaxChannels);
    ProcessContext chunkCtx = ctx;
    const double ppqPerSample = ctx.bpm / 60.0 / sr;

    for (int start = 0; start < n; start += kChunk)
    {
        const int len = std::min (kChunk, n - start);

        // Typwechsel: wenn ausgeblendet, Effekt tauschen
        if (fadeState == Fade::Out && fade <= 0.0f)
        {
            if (auto* in = incoming.exchange (nullptr, std::memory_order_acq_rel))
            {
                retired.store (current.release());
                current.reset (in);
                currentType = incomingType.load();
                activeType.store (currentType);
                dc.reset();
                tilt.reset();
                resetSmoothing (p);
            }
            fadeState = Fade::In;
        }

        sP1 = p.p1 + smoothCoeff * (sP1 - p.p1);
        sP2 = p.p2 + smoothCoeff * (sP2 - p.p2);
        sP3 = p.p3 + smoothCoeff * (sP3 - p.p3);
        sTone = p.tone + smoothCoeff * (sTone - p.tone);
        sMix = p.mix + smoothCoeff * (sMix - p.mix);

        float* w[kMaxChannels] = {};
        for (int c = 0; c < numCh; ++c)
        {
            w[c] = wet[(size_t) c].data();
            std::copy (ch[c] + start, ch[c] + start + len, w[c]);
        }

        chunkCtx.ppqPosition = ctx.ppqPosition + ppqPerSample * start;
        current->process (w, numCh, len, EffectParams { sP1, sP2, sP3 }, chunkCtx);

        // Sicherheitsnetz gegen instabile Zustände
        float energy = 0.0f;
        for (int c = 0; c < numCh; ++c)
            for (int i = 0; i < len; ++i)
                energy += w[c][i] * w[c][i];
        if (! std::isfinite (energy) || energy > 1.0e8f)
        {
            current->reset();
            for (int c = 0; c < numCh; ++c)
                std::fill (w[c], w[c] + len, 0.0f);
        }

        const float gLow = dbToGain (-6.0f * sTone);
        const float gHigh = dbToGain (6.0f * sTone);
        const bool useTone = std::abs (sTone) > 1.0e-3f;

        for (int i = 0; i < len; ++i)
        {
            if (fadeState == Fade::Out) fade = std::max (0.0f, fade - fadeStep);
            else if (fadeState == Fade::In)
            {
                fade = std::min (1.0f, fade + fadeStep);
                if (fade >= 1.0f) fadeState = Fade::None;
            }
            float inLevel = 0.0f;
            for (int c = 0; c < numCh; ++c)
                inLevel = std::max (inLevel, std::abs (ch[c][start + i]));
            if (inLevel > 1.0e-5f) // ca. -100 dBFS
            {
                silenceHold = silenceHoldLen;
                silenceGate = 1.0f;
            }
            else if (silenceHold > 0)
                --silenceHold;
            else
                silenceGate = std::max (0.0f, silenceGate - silenceStep);

            const float wetAmt = (currentType == 0 ? 0.0f : sMix) * fade;
            for (int c = 0; c < numCh; ++c)
            {
                float y = dc.process (w[c][i], c) * silenceGate;
                if (useTone)
                {
                    const float lo = tilt.lp (y, c);
                    y = lo * gLow + (y - lo) * gHigh;
                }
                float& out = ch[c][start + i];
                out = out + wetAmt * (y - out);
            }
        }
    }
}

} // namespace dbank
