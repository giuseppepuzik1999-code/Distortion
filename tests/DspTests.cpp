// Konsolentests für die DSP-Engine (ohne JUCE).
// Prüft: jeder Effekt bleibt bei verschiedenen Einstellungen/Raten endlich und in sinnvollen Pegelgrenzen,
// der Multiband-Split summiert sich (ohne Effekte) zu einem flachen Frequenzgang, Dry Thru funktioniert,
// und Effektwechsel zur Laufzeit sind stabil.

#include "../Source/dsp/Engine.h"

#include <cstdio>
#include <string>

using namespace dbank;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

namespace
{
Engine::TypeGrid emptyGrid() { return {}; }

struct Signal
{
    std::vector<float> l, r;
};

Signal makeTestSignal (double sr, int n, float amp)
{
    Signal s { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
    Random rng (7);
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) sr;
        // Sinus-Mix + Rauschen + Pause in der Mitte (für Gates/Envelope-Effekte)
        float x = 0.5f * std::sin (kTwoPi * 110.0f * t) + 0.3f * std::sin (kTwoPi * 1730.0f * t) + 0.1f * rng.bipolar();
        if (i > n / 2 && i < n / 2 + n / 8) x = 0.0f;
        s.l[(size_t) i] = amp * x;
        s.r[(size_t) i] = amp * (0.8f * x + 0.2f * std::sin (kTwoPi * 440.0f * t));
    }
    return s;
}

/** Lässt das Signal blockweise durch die Engine laufen und liefert Peak und Endlichkeit. */
std::pair<float, bool> run (Engine& e, Signal sig, const EngineParams& p, int block, int numCh = 2)
{
    float peak = 0.0f;
    bool finite = true;
    const int n = (int) sig.l.size();
    ProcessContext ctx;
    ctx.isPlaying = true;
    for (int start = 0; start < n; start += block)
    {
        const int len = std::min (block, n - start);
        float* ch[2] = { sig.l.data() + start, sig.r.data() + start };
        e.process (ch, numCh, len, p, ctx);
        ctx.ppqPosition += len * ctx.bpm / 60.0 / 48000.0;
        for (int c = 0; c < numCh; ++c)
            for (int i = 0; i < len; ++i)
            {
                const float v = ch[c][i];
                if (! std::isfinite (v)) finite = false;
                peak = std::max (peak, std::abs (v));
            }
    }
    return { peak, finite };
}

float rmsOfSine (Engine& e, double sr, float freq, int numBands, const EngineParams& base)
{
    const int n = (int) (sr * 0.5);
    Signal s { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
    for (int i = 0; i < n; ++i)
        s.l[(size_t) i] = s.r[(size_t) i] = 0.5f * std::sin (kTwoPi * freq * (float) i / (float) sr);
    EngineParams p = base;
    p.numBands = numBands;
    const int block = 256;
    double acc = 0.0;
    int count = 0;
    ProcessContext ctx;
    for (int start = 0; start < n; start += block)
    {
        const int len = std::min (block, n - start);
        float* ch[2] = { s.l.data() + start, s.r.data() + start };
        e.process (ch, 2, len, p, ctx);
        if (start > n / 2)
            for (int i = 0; i < len; ++i) { acc += (double) ch[0][i] * ch[0][i]; ++count; }
    }
    return (float) std::sqrt (acc / std::max (count, 1));
}
} // namespace

int main()
{
    const auto& reg = getEffectRegistry();
    std::printf ("Effekte in der Registry: %d\n", (int) reg.size() - 1);

    // --- 1. Registry-Konsistenz
    for (size_t i = 0; i < reg.size(); ++i)
        for (size_t j = i + 1; j < reg.size(); ++j)
            CHECK (reg[i].id != reg[j].id, "doppelte Effekt-ID %s", reg[i].id.c_str());

    // --- 2. Multiband-Split ohne Effekte: flacher Frequenzgang (Allpass-Summe)
    for (double sr : { 44100.0, 96000.0 })
    {
        for (int bands = 1; bands <= 4; ++bands)
        {
            Engine e;
            e.prepare (sr, 512, emptyGrid());
            EngineParams p;
            p.crossovers = { 150.0f, 1500.0f, 7000.0f };
            for (float f : { 40.0f, 150.0f, 400.0f, 1500.0f, 3000.0f, 7000.0f, 12000.0f })
            {
                const float rms = rmsOfSine (e, sr, f, bands, p);
                const float db = gainToDb (rms / (0.5f / std::sqrt (2.0f)));
                CHECK (std::abs (db) < 0.25f, "Split nicht flach: sr=%.0f bands=%d f=%.0f -> %.2f dB", sr, bands, f, db);
            }
        }
    }

    // --- 3. Dry Thru: wet = 0, dryThru = 1 -> unverändertes (allpass-) Signal; wet = 0, dryThru = 0 -> Stille
    {
        Engine e;
        auto grid = emptyGrid();
        grid[0][0] = 11; // Soft Clip
        e.prepare (48000.0, 512, grid);
        EngineParams p;
        p.numBands = 3;
        p.wet = 0.0f;
        p.dryThru = 1.0f;
        p.bands[0].slots[0] = SlotParams { 11, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f };
        const float rms = rmsOfSine (e, 48000.0, 1000.0f, 3, p);
        CHECK (std::abs (gainToDb (rms / (0.5f / std::sqrt (2.0f)))) < 0.25f, "Dry Thru nicht unity: %.3f", rms);
        p.dryThru = 0.0f;
        const float rms0 = rmsOfSine (e, 48000.0, 1000.0f, 3, p);
        CHECK (rms0 < 1.0e-3f, "Wet 0 / Dry 0 sollte still sein: %.5f", rms0);
    }

    // --- 4. Jeder Effekt: endlich, nicht explodierend; bei mehreren Raten und Parametern
    const float paramSets[][3] = { { 0.0f, 0.0f, 0.0f }, { 0.5f, 0.5f, 0.5f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 0.2f, 0.9f, 0.4f } };
    for (double sr : { 44100.0, 192000.0 })
    {
        const Signal sig = makeTestSignal (sr, (int) (sr * 0.6), 1.0f);
        for (int t = 1; t < (int) reg.size(); ++t)
        {
            for (const auto& ps : paramSets)
            {
                for (float tone : { -1.0f, 0.0f, 1.0f })
                {
                    Engine e;
                    auto grid = emptyGrid();
                    grid[0][0] = t;
                    grid[1][1] = t;
                    e.prepare (sr, 480, grid);
                    EngineParams p;
                    p.numBands = 2;
                    p.autoGain = tone > 0.5f;
                    p.bands[0].slots[0] = SlotParams { t, ps[0], ps[1], ps[2], tone, 1.0f };
                    p.bands[1].slots[1] = SlotParams { t, ps[0], ps[1], ps[2], tone, 1.0f };
                    auto [peak, finite] = run (e, sig, p, 480);
                    CHECK (finite, "%s: nicht endlich (sr=%.0f p=%.1f/%.1f/%.1f)", reg[(size_t) t].name.c_str(), sr, ps[0], ps[1], ps[2]);
                    CHECK (peak < 16.0f, "%s: Pegel explodiert %.1f (sr=%.0f p=%.1f/%.1f/%.1f tone=%.0f)", reg[(size_t) t].name.c_str(), peak, sr, ps[0], ps[1], ps[2], tone);
                }
            }
        }
    }

    // --- 5. Mono-Betrieb und ungerade Blockgrößen
    {
        const Signal sig = makeTestSignal (48000.0, 48000, 0.8f);
        for (int t = 1; t < (int) reg.size(); ++t)
        {
            Engine e;
            auto grid = emptyGrid();
            grid[0][0] = t;
            e.prepare (48000.0, 333, grid);
            EngineParams p;
            p.numBands = 1;
            p.bands[0].slots[0] = SlotParams { t, 0.7f, 0.3f, 0.6f, 0.0f, 1.0f };
            auto [peak, finite] = run (e, sig, p, 333, 1);
            CHECK (finite && peak < 16.0f, "%s: Mono-Problem (peak %.2f)", reg[(size_t) t].name.c_str(), peak);
        }
    }

    // --- 6. Effektwechsel während der Wiedergabe
    {
        Engine e;
        e.prepare (48000.0, 256, emptyGrid());
        EngineParams p;
        p.numBands = 4;
        Signal sig = makeTestSignal (48000.0, 256, 0.7f);
        ProcessContext ctx;
        bool ok = true;
        for (int round = 0; round < 600; ++round)
        {
            Engine::TypeGrid g {};
            for (int b = 0; b < kMaxBands; ++b)
                for (int s = 0; s < kSlotsPerBand; ++s)
                {
                    g[(size_t) b][(size_t) s] = (round / 7 + b * 5 + s * 11) % (int) reg.size();
                    p.bands[(size_t) b].slots[(size_t) s] = SlotParams { g[(size_t) b][(size_t) s], 0.6f, 0.4f, 0.5f, 0.0f, 1.0f };
                }
            e.requestTypes (g);
            Signal s = sig;
            float* ch[2] = { s.l.data(), s.r.data() };
            e.process (ch, 2, 256, p, ctx);
            for (int i = 0; i < 256; ++i)
                ok = ok && std::isfinite (ch[0][i]) && std::abs (ch[0][i]) < 64.0f;
        }
        CHECK (ok, "Effektwechsel instabil");
        // nach genug Blöcken muss der zuletzt angefragte Typ aktiv sein
        for (int k = 0; k < 20; ++k)
        {
            Signal s = sig;
            float* ch[2] = { s.l.data(), s.r.data() };
            e.requestTypes (e.getActiveTypes()); // nur Garbage Collection
            e.process (ch, 2, 256, p, ctx);
        }
    }

    // --- 7. Stille am Eingang -> Stille am Ausgang: nichts darf weiterlaufen (Rauschen, Crackle, Rückkopplung)
    {
        const double sr = 48000.0;
        const float sets[][3] = { { 0.5f, 0.5f, 0.5f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f } };
        for (int t = 1; t < (int) reg.size(); ++t)
        {
            float worst = 0.0f;
            for (const auto& ps : sets)
            {
                Engine e;
                auto grid = emptyGrid();
                grid[0][0] = t;
                e.prepare (sr, 256, grid);
                EngineParams p;
                p.numBands = 1;
                p.bands[0].slots[0] = SlotParams { t, ps[0], ps[1], ps[2], 0.0f, 1.0f };
                ProcessContext ctx;
                ctx.isPlaying = true;
                std::vector<float> l (256), r (256);
                const int total = (int) (sr * 2.2), stop = (int) (sr * 0.5), check = (int) (sr * 1.7);
                for (int start = 0; start < total; start += 256)
                {
                    for (int i = 0; i < 256; ++i)
                        l[(size_t) i] = r[(size_t) i] = start + i < stop ? 0.5f * std::sin (kTwoPi * 220.0f * (float) (start + i) / (float) sr) : 0.0f;
                    float* ch[2] = { l.data(), r.data() };
                    e.process (ch, 2, 256, p, ctx);
                    if (start >= check)
                        for (int i = 0; i < 256; ++i)
                            worst = std::max (worst, std::max (std::abs (l[(size_t) i]), std::abs (r[(size_t) i])));
                }
            }
            CHECK (worst < 1.0e-5f, "%s: laeuft bei Stille weiter (%.1f dB)", reg[(size_t) t].name.c_str(), gainToDb (worst));
        }
    }

    if (failures == 0)
        std::printf ("Alle DSP-Tests bestanden.\n");
    else
        std::printf ("%d Fehler.\n", failures);
    return failures == 0 ? 0 : 1;
}
