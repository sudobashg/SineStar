# Sine Star — Swarm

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

## Code layout

```
src/SwarmCore.hpp   The DSP engine. Pure C++, no Rack dependencies
src/Swarm.cpp       The VCV Rack module and panel layout
src/plugin.cpp/hpp  Plugin registration
res/Swarm.svg       Rack panel (text already converted to paths)
metamodule/         MetaModule build: CMakeLists.txt, plugin-mm.json, assets/Swarm.png (240 px faceplate)
tools/make_panel.py Regenerates res/Swarm.svg (pip install fonttools)
test/render.cpp     Offline renderer: writes demo WAVs and times the engine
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
then download `SineStar-v2.0.0.mmplugin` from the run's Artifacts. Set `sdk_ref` to the SDK tag that matches your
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
cd test && g++ -O2 -std=c++17 render.cpp -o render && mkdir -p out && ./render
```

## Licence

GPL-3.0-or-later. See LICENSE-GPLv3.txt.
