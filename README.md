# Duress

A distortion compressor modelled on the controls and behaviour of the classic EL8-style "distressing" compressor.
Open `index.html` in a browser (works straight from disk), press Play for the built-in drum & bass loop, or drop in your own audio.

## Controls (left to right, as on the hardware)
- **Input** 0–10: drives the signal into a fixed threshold (5 = unity, 10 = +30 dB). More input = more compression.
- **Attack** 0–10: 50 µs … 30 ms. **Release** 0.5–10: 50 ms … 3.5 s. Fast release rides the waveform and adds low-frequency distortion, like the original.
- **Ratio** button: 1:1 · 2:1 (very soft knee) · 3:1 · 4:1 · 6:1 · 10:1 (two-stage, program-dependent "opto" release) · 20:1 · NUKE (brick wall) · BRIT (all LEDs lit: over-compresses big peaks, extra grit).
- **Gain reduction** LEDs: 1 2 3 4 6 10 15 20 dB.
- **DET** button: HP (100 Hz sidechain high-pass) · BAND (+6 dB at 6.8 kHz in the sidechain, for de-essing) · LINK (stereo link), in every combination.
- **AUDIO** button: DIST 2 (even harmonics, tube-like) · DIST 3 (odd harmonics, tape-like) · HP (80 Hz audio high-pass), and HP with either Dist.
- **Output** 0–10, **IN** (hard-wire bypass).

Shift-click a mode button to step back; click an LED label to jump straight to it.

## Files
- `duress-worklet.js` — the DSP (AudioWorklet). Also loads as a plain script so the page runs from disk.
- `index.html` — faceplate, transport and demo loop.
