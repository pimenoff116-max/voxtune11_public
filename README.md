# VoxTune 1.1 — studio vocal: pitch correction + vocal chain

VoxTune is a JUCE audio plugin (VST3 / AU) for monophonic vocal tracks:

* **Pitch correction** — YIN detector (65 Hz … 1.2 kHz), target notes from
  **key/scale**, from **live MIDI input**, or from a **MIDI file** (drag & drop
  or "LOAD MIDI") — so the vocal can be pulled onto the melody of the minus.
* **Formant-preserving shifter (TD-PSOLA)** — big shifts keep the natural
  vocal timbre; a classic granular shifter is still available (FORMANT off).
* **Studio vocal chain** — high-pass, gate, de-esser, 4-band EQ, compressor,
  saturation, doubler, reverb, tempo-synced delay, output gain, look-ahead
  limiter.
* **Presets** (also exposed as host programs): Init, Natural Polish, Pop Vocal,
  Trap Tune, Rock Vocal, Ballad, Voice-over (no tuning).
* Custom dark GUI with three pages (**PITCH / TONE / FX**): tuner arc, note
  name + frequency, live piano strip with the target scale and the sung /
  targeted notes, meters (compressor GR, de-esser, output).

## Layout

```
Source/
  dsp/PitchEngine.h / .cpp   – YIN + PSOLA/granular shifter, scale quantizer, external target
  dsp/VocalChain.h / .cpp    – pre chain (HPF, gate) and post chain (de-esser … limiter)
  dsp/MelodyMap.h            – monophonic melody timeline (from MIDI notes)
  PluginProcessor.h / .cpp   – AudioProcessor, parameters (APVTS), presets, MIDI file loader
  PluginEditor.h / .cpp      – custom-painted editor (3 pages)
Tests/
  engine_test.cpp            – standalone DSP tests (pitch engine, chain, melody map)
CMakeLists.txt
.github/workflows/windows.yml  – Windows VST3 build on GitHub Actions
```

## Build

Local (Windows / macOS / Linux):

```bash
git clone --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target VoxTune_VST3
# Windows: build\VoxTune_artefacts\Release\VST3\VoxTune.vst3
# Linux:   build/VoxTune_artefacts/Release/VST3/VoxTune.vst3
```

Without a local `JUCE/` folder CMake fetches JUCE 9.0.7 itself (needs git).
On Linux the usual JUCE dev packages are required: `libasound2-dev libxrandr-dev
libxcursor-dev libxinerama-dev libxcomposite-dev libxext-dev libxrender-dev
libxi-dev libxfixes-dev libfreetype6-dev libfontconfig1-dev`.

GitHub Actions: push the repository (project root = repo root) with
`.github/workflows/windows.yml` — the workflow builds `VoxTune.vst3` and uploads
it as an artifact.

DSP tests (no JUCE needed):

```bash
g++ -O2 -std=c++17 Tests/engine_test.cpp Source/dsp/PitchEngine.cpp Source/dsp/VocalChain.cpp -o engine_test
./engine_test
```

## Using the pitch target modes

* **Scale** — classic auto-tune: vocal is quantized to key + scale (+ transpose).
* **MIDI Input** — route a MIDI track with the melody (or draw notes) into
  VoxTune's MIDI input. The last held note is the target; with OCTAVE MATCH on
  the target is moved to the octave the singer is actually in.
* **MIDI File** — drop a `.mid` file onto the plugin window (or LOAD MIDI);
  the melody is taken from the file, synchronized to the host playhead
  (`MIDI OFFSET` shifts it in ms). Select a track or "All tracks" — where notes
  overlap the highest pitch wins.

If no target note is active (no MIDI note held / no MIDI file note at this
time) the vocal passes through uncorrected.

## Parameters (main)

| Page | ID | Range | Default |
|------|----|-------|---------|
| Pitch | `target` | Scale / MIDI Input / MIDI File | Scale |
| Pitch | `key`, `scale` | 12 keys, 13 scales | C, Major |
| Pitch | `retune` | 0 … 400 ms | 25 |
| Pitch | `amount` | 0 … 100 % | 100 |
| Pitch | `tolerance` | 0 … 50 ct | 0 |
| Pitch | `mix` | 0 … 100 % | 100 |
| Pitch | `transpose` | -12 … +12 st | 0 |
| Pitch | `formant` | on/off | on |
| Pitch | `octave` | on/off | on |
| Pitch | `midiTrack`, `midiOffset` | track choice, -500 … +500 ms | All, 0 |
| Tone | `hpf` | 20 … 300 Hz | 80 |
| Tone | `gate` | -80 … -20 dB (Off at -80) | Off |
| Tone | `deess` | 0 … 100 % | 0 |
| Tone | `eqLow`, `eqMud`, `eqPres`, `eqAir` | -12 … +12 dB | 0 |
| Tone | `compThresh` | -40 … 0 dB | -18 |
| Tone | `compRatio` | 1 … 10 :1 (Off at 1) | Off |
| Tone | `compAttack`, `compRelease`, `compMakeup` | 0.5…50 ms, 20…500 ms, 0…18 dB | 10, 100, 0 |
| Tone | `sat` | 0 … 100 % | 0 |
| FX | `double` | 0 … 100 % | 0 |
| FX | `revMix`, `revDecay`, `revPre`, `revTone` | %, %, 0…100 ms, % | 0, 50, 20, 50 |
| FX | `dlyMix`, `dlyTime`, `dlyFb` | %, 1/16 … 1/2 (tempo-synced), % | 0, 1/8, 30 |
| FX | `gain` | -12 … +12 dB | 0 |
| — | `bypass` | on/off | off |

Latency: pitch engine ≈ 33 ms @ 48 kHz + limiter look-ahead (≈ 1.5 ms), reported to the host.
