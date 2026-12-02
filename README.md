# Sine Star — Swarm & Quartet

Two modules: **Swarm** (supersaw swarm oscillator) and **Quartet** (Matriarch-style paraphonic arp voice).

## Swarm

A 4-voice paraphonic **supersaw / supersquare** oscillator for VCV Rack and the 4ms MetaModule.
Inspired by the idea of the Acid Rain Ripsaw, written from scratch.

Each voice is a swarm of up to 7 detuned oscillators. Every oscillator is a hard-sync pair, so
**Shift** sweeps a sync "formant" through the whole swarm. The oscillators are spread across a stereo field.

## Controls (12HP)

| Control | What it does |
|---|---|
| **Coarse** | ±24 semitones (snaps) |
| **Fine** | ±100 cents |
| **Width** | Stereo spread of the swarm, mono → full width |
| **Shape** | Morphs every oscillator from sawtooth to square |
| **Spread** | Detune amount. Uses the JP-8000 detune curve, so the knob is fine near the bottom and wild near the top. Also crossfades centre/side oscillator levels as on the JP |
| **Shift** | Raises each oscillator's hard-synced slave 0 → +3 octaves above its master |
| **CV** trims + jacks | Attenuverter and CV input for Shape, Spread and Shift (±10 V = full range) |
| **Quant** | Quantises the four V/oct inputs to semitones |
| **Osc 3·5·7** | Oscillators per voice. Fewer oscillators sound thinner and use less CPU |
| **V/oct 1–4** | One input per voice, with a light per voice. Unpatched voices are silent. If nothing is patched, voice 1 drones. A **polyphonic cable into V/oct 1** feeds voices 1–4 from its channels |
| **Out L / R** | Stereo out: about ±4 V for one voice, up to ±8 V for full chords (gently soft-limited) |

## Quartet (22HP)

The oscillator and arpeggiator heart of the Moog Matriarch, with no filter, VCA or delay. Pair it with your own envelope and VCA, driven from its Gate out.

**Oscillators (cyan)**: four saw/square oscillators.

| Control | What it does |
|---|---|
| **Oct** | 32' to 2' (−2 to +2 octaves) |
| **Tune** | ±7 semitones |
| **Saw/Sqr** | Waveform |
| **Sync to N** | Hard-syncs oscillator 2 to 1, 3 to 2, and 4 to 3. Resets travel down the chain, so a synced oscillator also resets the next one if that one is synced |
| **Level** | Level in the Mix output (the individual outs are always full level and ungated, like the Matriarch's wave outs) |
| **Mix rel** | Mixer gate release, 2 ms to 1 s. How quickly an oscillator fades out of the Mix when its note ends. Short is tight and staccato. Long lets notes overlap into chords and tails |

**Arpeggiator (yellow)**

| Control | What it does |
|---|---|
| **Rate** | Internal clock, 0.25 to 22 Hz. Patching **Clock** overrides it, and the gate length then follows the measured clock period |
| **Octaves** | 1 to 4 |
| **Pattern** | Up, Down, Up-down, As played, Random |
| **Gate** | Gate length as a fraction of each step |
| **Arp** | Off plays the held keys directly |
| **Latch** | Notes keep playing after release. The next key you press after letting go of everything starts a new chord |
| **Voices** | **1** (mono): all four oscillators play each note. **2**: 2-note, oscillators 1+2 and 3+4 are two voices. **4**: 4-note, one oscillator per note. New notes go round-robin to the next free voice |
| **Para uni** | Off (default, as on the Matriarch): each oscillator is only heard in the Mix while it has a note. On: all four always sound, each holding its last note |
| **Glide** | Portamento on every oscillator, up to 2 s |

**How the mixer gates work (and why the arp sounds so good).** Each oscillator has its own gate in front of the mixer, as on the Matriarch. In 2-note and 4-note modes, an oscillator's channel opens only while its note is playing: for the arp step's gate length, or while the key is held. Muted oscillators keep **running** at their last note, so they still drive sync. When osc 2 plays an arp note while synced to a silent osc 1 sitting on an older note, the timbre of each step depends on the notes before it, and it shifts as the pattern cycles.

**Jacks**

- **V/oct A + Gate A**: notes 1–4 as polyphonic cables. On the MetaModule, patch these from the built-in *MIDI to CV* module, with the Keystep Pro in the USB-C port. In Rack, use Core *MIDI-CV* in polyphonic mode. Mono cables work too (one note).
- **V/oct B + Gate B**: notes 5–8 (the MetaModule's second 4-voice MIDI cable), for chords of up to 8 notes.
- **Outputs**: Osc 1–4, Mix, Gate (10 V, one per arp step) and Pitch (the current note, V/oct).

To lock the arp to MIDI clock from the Keystep, patch the Clock output of the MIDI to CV module (or any clock) into **Clock**.

## Code layout

```
src/SwarmCore.hpp   Swarm DSP engine. Pure C++, no Rack dependencies
src/Swarm.cpp       Swarm VCV Rack module and panel layout
src/QuartetCore.hpp Quartet oscillators, note tracking and arpeggiator. Pure C++
src/Quartet.cpp     Quartet VCV Rack module and panel layout
src/plugin.cpp/hpp  Plugin registration
res/*.svg           Rack panels (text already converted to paths)
metamodule/         MetaModule build: CMakeLists.txt, plugin-mm.json, assets/*.png (240 px faceplates)
tools/make_panel*.py Regenerate the panels (pip install fonttools)
test/render*.cpp    Offline tests: write demo WAVs and time the engines
.github/workflows/  Cloud build of the .mmplugin
```

### How the DSP works

- **Oscillator:** Each oscillator runs a silent master phase at the note frequency and an audible slave at `master × 2^(3·shift)`. When the master wraps, it resets the slave.
- **Waveform:** The slave's waveform is `saw + shape × (square − saw)`. The square's polarity is chosen so its fundamental adds to the saw's instead of cancelling it.
- **Anti-aliasing:** Every discontinuity is band-limited with a 2-sample PolyBLEP, using one sample of latency. That covers the wrap, the square's mid-cycle flip, and the sync reset, at its exact sub-sample time. In tests, aliasing products sit around −40 dB even at C7.
- **Control rate:** Pitches, detune and pan gains update every 16 samples.

## Building for VCV Rack

1. Download the Rack SDK (v2.x) for your OS from vcvrack.com/downloads and unzip it.
2. Install the build tools Rack's plugin tutorial lists for your OS. On Windows that's MSYS2 MinGW64, on macOS the Xcode command-line tools.
3. Build and install:
   ```bash
   export RACK_DIR=/path/to/Rack-SDK
   make install      # builds and copies into your Rack user plugins folder
   ```
4. Restart Rack. **Swarm** is under the **Sine Star** brand.

## Building for the MetaModule

**Easiest: build in the cloud.** Push this folder to a GitHub repo, open **Actions → Build MetaModule plugin → Run workflow**,
then download `SineStar-v2.1.0.mmplugin` from the run's Artifacts. Set `sdk_ref` to the SDK tag that matches your
MetaModule firmware. The default is `api-v2.4.0`.

**Locally:** You need the Arm GNU Toolchain **12.3.Rel1** (or 15.3), cmake ≥ 3.22, ninja and python3.
```bash
git clone --recursive --branch api-v2.4.0 https://github.com/4ms/metamodule-plugin-sdk
cmake -S metamodule -B metamodule/build -G Ninja -DMETAMODULE_SDK_DIR=$PWD/metamodule-plugin-sdk
cmake --build metamodule/build        # → metamodule/metamodule-plugins/SineStar.mmplugin
```

**Installing:** Copy the `.mmplugin` to the MetaModule's SD card or USB drive, then load it from the Plugins tab in Settings.
Build your patch in Rack with Swarm and the MetaModule hub module, and export as usual. The slugs match, so the
patch finds the plugin on the hardware.

## Listening tests without Rack

```bash
cd test && mkdir -p out
g++ -O2 -std=c++17 render.cpp -o render && ./render                  # Swarm
g++ -O2 -std=c++17 render_quartet.cpp -o rq && ./rq                 # Quartet (also runs arp logic tests)
```

## Licence

GPL-3.0-or-later. See LICENSE-GPLv3.txt.
