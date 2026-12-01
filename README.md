# Distortion & Colour Bank

VST3-Plugin (JUCE 8) mit einer großen Bank aus Sättigung, Verzerrung, Lo-Fi und Bewegung, die pro Frequenzband eingesetzt werden kann.

![Oberfläche](docs/oberflaeche.png)

![Effekt-Übersicht](docs/effekt-uebersicht.png)

## Signalfluss

```
Input ─► [Oversampling ↑] ─► Multiband-Split (1–4 Bänder, Linkwitz-Riley 24 dB/Okt.)
                                  │
              ┌───────────────────┼────────────────────┐
           Band 1              Band 2      …        Band 4
     Slot 1 ► Slot 2 ► Slot 3   (je Band 3 Effekt-Slots in Serie)
     Band Mix · Band Gain · Solo · Mute · Bypass
              └───────────────────┼────────────────────┘
                                  ▼
               Σ Wet × Auto Gain × Wet  +  Σ Dry × Dry Thru
                                  │
                        [Oversampling ↓] ─► Output
```

* **Frequenzweiche:** „Aus“ verarbeitet das volle Signal ganz ohne Frequenzweiche, oder 2 bis 4 Bänder. Die Crossover-Punkte zieht man direkt in der Bandansicht; ein Band wählt man über die Band-Reiter oder per Klick in die Bandansicht. Die tieferen Bänder werden per Allpass phasenkorrigiert, sodass die Summe ohne Effekte flach ist (getestet, < 0,25 dB Abweichung).
* **Dry Thru:** Schickt zusätzlich unbearbeitetes Signal durch. Das Dry-Signal stammt aus derselben Bandaufteilung wie das Wet-Signal und läuft durch dasselbe Oversampling. Dadurch ist es phasen- und latenzgleich und kämmt beim Mischen nicht. **Wet** regelt unabhängig davon den Pegel des bearbeiteten Signals.
* **Pro Slot:** Ein leerer Slot zeigt „+ Effekt wählen“ und öffnet die Effekt-Übersicht (alle Effekte nach Kategorie). Mit den Pfeilen < > blättert man zum vorherigen/nächsten Effekt, „x“ leert den Slot, ein Klick auf den Namen öffnet wieder die Übersicht. Dazu drei effektspezifische Regler (Beschriftung wechselt mit dem Effekt), Tone (Tilt dunkel/hell) und Mix. Beim Wechsel des Effekts werden die Regler auf sinnvolle Startwerte gesetzt.
* **Stille bleibt Stille:** Rauschen, Crackle und Dither laufen nur, solange Signal anliegt. Zusätzlich blendet jeder Slot seinen Effekt 1 s nach Ende des Eingangssignals aus, damit Rückkopplungen und Resonanzen nicht endlos weiterklingen.
* **Global:** Input, Output, Auto Gain (Pegelausgleich Wet gegen Dry), Oversampling Aus/2x/4x/8x (FIR, Latenz wird an den Host gemeldet).

## Effekte (53)

| Kategorie | Effekte |
|---|---|
| Colour | Tape, Tube Triode, Tube Pentode, Transformer, Console Bus, Class-A Preamp, Op-Amp, Exciter, Harmonics (Chebyshev 2.–5.), Psycho Bass |
| Clip & Drive | Soft Clip, Hard Clip (ADAA), Asymmetric Clip, Diode Clipper, Overdrive, Distortion, Fuzz, Octave Fuzz, Rectifier, Crossover Dist., Dying Battery |
| Shape & Fold | Wavefolder, Sine Fold, Serge Folder, Chebyshev, Phase Distortion, Slew Limiter |
| Lo-Fi | Bitcrusher, Downsampler, mu-Law, Vintage Sampler, Vinyl, Noise Layer |
| Experimentell | Ring Modulator, Envelope Drive, Feedback Dist., Comb Resonator, Octaver, Frequency Shifter |
| Motion | Phaser, Flanger, Chorus, Vibrato, Wow & Flutter, Tremolo, Auto-Pan, Auto-Filter, Auto-Wah, Vowel Filter, Stereo Widener, Trance Gate (Host-Sync) |
| Filter | Drive Filter (LP/BP/HP mit Sättigung), Emphasis EQ (Low Cut, High Cut, Tilt) |

Noch offen aus der Effektliste: Amp/Preamp mit Tonestack, Cabinet, Convolution, Codec/MP3, Glitch/Stutter, Barberpole Phaser, Through-Zero Flanger, Ensemble, Rotary, Comb-Modulation, Pitch-Shift-Detune, Spectral Distortion, Custom-Waveshaper-Editor, Modulationssystem (LFOs/Envelope per Drag), Mid/Side-Routing, Style-Morph, Presets.

## Architektur

```
Source/
  dsp/                 JUCE-unabhängiger DSP-Kern (separat testbar)
    DspUtils.h         Filter (SVF, LR4, One-Pole), LFO, Delay, Hüllkurve, Hilbert, DC-Blocker
    Effect.h           Schnittstelle Effect / PerSampleEffect, EffectInfo
    EffectRegistry.cpp Liste aller Effekte (Name, Kategorie, Reglernamen, Startwerte)
    EffectSlot.*       Slot: Typwechsel ohne Allokation im Audio-Thread, Glättung, Tone, Mix, NaN-Schutz
    Engine.*           Bandaufteilung, Bandketten, Summe, Dry Thru, Auto Gain
    effects/           Effekte nach Kategorie
  Params.*             Parameter-Layout (IDs: b1_s2_p1 usw.)
  PluginProcessor.*    Oversampling, Latenz, Host-Tempo, State
  PluginEditor.*       Oberfläche
tests/
  DspTests.cpp         alle Effekte bei mehreren Raten/Einstellungen, flache Bandsumme, Dry Thru, Typwechsel
  PluginTests.cpp      kompletter Processor + Editor ohne Host, State-Roundtrip, Screenshot
```

### Einen neuen Effekt hinzufügen

1. Klasse in `Source/dsp/effects/<Kategorie>.h` anlegen, von `PerSampleEffect<T>` (pro Sample) oder `Effect` (Stereo/Block) ableiten. Speicher nur in `prepare()` anlegen.
2. In `EffectRegistry.cpp` **am Ende** der Liste eintragen (Reihenfolge = gespeicherter Parameterwert).

Das war's: Parameter, Auswahlmenü, Reglerbeschriftung und Tests übernehmen den Effekt automatisch. Die Tests prüfen jeden registrierten Effekt auf Stabilität.

## Bauen

Voraussetzungen: CMake ≥ 3.22, ein C++17-Compiler (Visual Studio 2022, Xcode, GCC/Clang). JUCE 8.0.9 wird automatisch geladen; alternativ einen lokalen Checkout mit `-DJUCE_DIR=/pfad/zu/JUCE` angeben.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

Das VST3 liegt danach unter `build/DistortionBank_artefacts/Release/VST3/DistortionColourBank.vst3` (auf macOS zusätzlich AU, überall eine Standalone-App).

Jeder Push und Pull Request baut über GitHub Actions für Windows und Linux (macOS ist vorerst deaktiviert und lässt sich in `.github/workflows/build.yml` wieder einschalten); die fertigen Plugins hängen als Artefakte am Workflow-Lauf.
