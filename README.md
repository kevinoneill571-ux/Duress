# Duress

A distortion compressor modelled on the controls and behaviour of the classic EL8-style "distressing" compressor.
It is an original implementation, not affiliated with Empirical Labs.

- **Plug-in** (AU / VST3 / Standalone, JUCE): build it as below; it installs itself into `~/Library/Audio/Plug-Ins`.
- **Web prototype**: open `web/index.html` in a browser (works straight from disk), press Play for the built-in drum & bass loop, or drop in your own audio.

## Build

```
export PATH="$HOME/Library/Python/3.9/bin:$PATH"   # cmake + ninja
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/DuressTests          # DSP behaviour tests
auval -v aufx Drs1 Drss      # Apple AU validation
```

JUCE comes from `../Slice Lab/external/JUCE` (else fetched, 8.0.10); KobDSP from `../KobDSP` (else fetched).
The colour stage runs 2x oversampled, so the plug-in reports 63 samples of latency; the IN bypass is latency-matched.

## Controls (left to right, as on the hardware)
- **Input** 0–10: drives the signal into a fixed threshold (5 = unity, 10 = +30 dB). More input = more compression.
- **Attack** 0–10: 50 µs … 30 ms. **Release** 0.5–10: 50 ms … 3.5 s. Fast release rides the waveform and adds low-frequency distortion, like the original.
- **Ratio** button: 1:1 · 2:1 (very soft knee) · 3:1 · 4:1 · 6:1 · 10:1 (two-stage, program-dependent "opto" release) · 20:1 · NUKE (brick wall) · BRIT (all LEDs lit: over-compresses big peaks, extra grit).
- **Gain reduction** LEDs: 1 2 3 4 6 10 15 20 dB.
- **DET** button: HP (100 Hz sidechain high-pass) · BAND (+6 dB at 6.8 kHz in the sidechain, for de-essing) · LINK (stereo link), in every combination.
- **AUDIO** button: DIST 2 (even harmonics, tube-like) · DIST 3 (odd harmonics, tape-like) · HP (80 Hz audio high-pass), and HP with either Dist.
- **Grit** 0–10 and its **TYPE** button (output section): dirt for drums, from a little to a lot. 0 = completely clean.
  - **DRIVE**: two-stage tube-style overdrive, up to +36 dB. Gentle low down, fully squared off at 10.
  - **FUZZ**: hard, asymmetric clipping, up to +45 dB, more lopsided and sputtery as it turns up; its fizz rolled off above ~8 kHz.
  - **CRUSH**: sampler-style lo-fi: a little drive, then bit depth down to 5 bits and sample rate down to 1/8 (6 kHz at 48 kHz). Loud hits lose up to 2.5 bits more; the quiet signal between hits keeps its own steps, which gives the "whisper" between hits (a test pins it).
  Every type is level-matched by RMS at the compressor's working level (-14 dBFS), so turning it up adds dirt rather than volume. DRIVE and FUZZ follow a curve, moderate through the middle and heavy at the top: at 10 quiet tails (room, ghost notes) come up 15+ dB.
- **Mix** 0–100 %: parallel ("New York") compression against the latency-matched dry signal.
- **Output** 0–10, **IN** (hard-wire bypass).
- **Presets** (plug-in): Drum Bus (the default), Kick Punch, Snare Crack, Room Smash, Parallel Smash, Overheads Tame, Brit Crush, Dirty Break (Crush).

Defaults are set for drums: attack 6 (~2.3 ms, so some transient gets through), release 3.5 (~220 ms), 4:1, detector HP on (the kick doesn't pump the whole kit).

Shift-click a mode button to step back; click an LED label to jump straight to it.

The plug-in window resizes (drag the corner) and keeps its proportions.

## Files
- `Source/DuressDSP.h` — the engine (plain C++, shared by the plug-in and the tests).
- `Source/PluginProcessor.*`, `Source/PluginEditor.*` — JUCE parameters and the faceplate.
- `Tests/DspTests.cpp` — static curves for every ratio, Input/Output, bypass, Dist 2/3 harmonics, detector HP/BAND, opto tail, Grit, Mix, stability.
- `web/duress-worklet.js`, `web/index.html` — the browser prototype (same maths).
