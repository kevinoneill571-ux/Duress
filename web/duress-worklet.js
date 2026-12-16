/* Duress — compressor engine (AudioWorklet).
   Modelled on the behaviour of the classic EL8-style "distortion compressor":
   fixed threshold driven by the Input knob, 8 ratio curves with their own knees,
   a fast log-domain detector (so fast release rides the waveform and adds low-frequency distortion),
   detector HP / band emphasis / stereo link, and Dist 2 / Dist 3 / audio HP colour stages.
   For drums: GRIT (DRIVE overdrive, FUZZ hard clip or CRUSH bit/rate reduction, level-matched, fizz rolled off) and MIX (parallel).
   Loads two ways: as an AudioWorklet module, or as a plain <script> (then it hands its own source to the page,
   so index.html works straight from disk without a web server). */
function duressEngine() {
const RATIOS = [
  // name,   ratio, knee dB, mode
  ['1:1',    1,     0,  ''],
  ['2:1',    2,     30, ''],      // very soft knee: starts compressing well below threshold
  ['3:1',    3,     18, ''],
  ['4:1',    4,     14, ''],
  ['6:1',    6,     10, ''],
  ['10:1',   10,    8,  'opto'],  // two-stage, program-dependent release
  ['20:1',   20,    4,  ''],
  ['NUKE',   1000,  0,  'nuke'],  // brick wall
  ['BRIT',   20,    2,  'brit'],  // all-buttons-in: over-compresses big peaks, extra grit
];
const THRESH = -14;                 // dBFS after the Input gain (fixed, like the hardware)

const db2lin = d => Math.pow(10, d / 20);
const knobDb = k => (k <= 0 ? -Infinity : 6 * (k - 5)); // 5 = unity, 10 = +30 dB, 0 = off
// GRIT types (same as Source/DuressDSP.h): 0 DRIVE up to +36 dB, 1 FUZZ up to +45 dB (curve (k/10)^1.3),
// 2 CRUSH up to +8 dB then bits/rate down, loud hits crushed harder than the quiet "whisper" between them
const gritDriveDb = (k, t) => t === 2 ? 0.8 * k : (t === 1 ? 45 : 36) * Math.pow(Math.max(0, k) / 10, 1.3);
const fuzzClip = v => v / Math.pow(1 + Math.pow(Math.abs(v), 4), 0.25);
const gritShape = (u, t, k = 0) => t === 1 ? fuzzClip(u + 0.35 + 0.025 * k) - fuzzClip(0.35 + 0.025 * k)
  : Math.tanh(1.6 * (Math.tanh(u + 0.25) - Math.tanh(0.25))) / 1.6;
// make-up keeping a -14 dBFS sine at the same RMS, tabulated over the knob
const GRIT_MAKEUP = [0, 1, 2].map(t => Array.from({ length: 201 }, (_, i) => {
  const d = db2lin(gritDriveDb(i / 20, t)), N = 64, ys = []; let eIn = 0, mean = 0, eOut = 0;
  for (let j = 0; j < N; j++) { const x = 0.2 * Math.sin(2 * Math.PI * (j + 0.5) / N); ys.push(gritShape(d * x, t, i / 20)); mean += ys[j] / N; eIn += x * x; }
  for (const y of ys) eOut += (y - mean) ** 2;
  return Math.sqrt(eIn / Math.max(1e-18, eOut));
}));
const gritMakeup = (k, t) => { const x = Math.min(10, Math.max(0, k)) * 20, i = Math.min(199, Math.floor(x)); return GRIT_MAKEUP[t][i] + (GRIT_MAKEUP[t][i + 1] - GRIT_MAKEUP[t][i]) * (x - i); };

// RBJ biquads
function biquad(type, f, q, gainDb, fs) {
  const w = 2 * Math.PI * f / fs, c = Math.cos(w), s = Math.sin(w), al = s / (2 * q);
  let b0, b1, b2, a0, a1, a2;
  if (type === 'hp') { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
  else { // peak
    const A = Math.pow(10, gainDb / 40);
    b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A;
  }
  return [b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0];
}
const newState = () => [0, 0, 0, 0];
function run(co, st, x) {
  const y = co[0] * x + co[1] * st[0] + co[2] * st[1] - co[3] * st[2] - co[4] * st[3];
  st[1] = st[0]; st[0] = x; st[3] = st[2]; st[2] = y;
  return y;
}

class DuressProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.p = { input: 5, attack: 5, release: 5, output: 5, ratio: 3, hp: false, band: false, link: true,
               dist: 0 /* 0 none, 2, 3 */, audioHp: false, active: true, grit: 0, gritType: 0, mix: 10 /* 0–10 = 0–100 % */ };
    this.ch = [0, 1].map(() => ({ dHp: newState(), dBand: newState(), aHp: newState(),
      env: 0, slow: 0, dcx: 0, dcy: 0, glp: 0, gdcx: 0, gdcy: 0, ph: 0, held: 0, cenv: 0 }));
    this.gGrit = 0; this.wm = 1;
    this.gIn = 1; this.gOut = 1;
    this.meterGr = 0; this.meterOut = 0; this.meterIn = 0; this.count = 0;
    this.port.onmessage = e => { Object.assign(this.p, e.data); this.coefs(); };
    this.coefs();
  }
  coefs() {
    const fs = sampleRate, p = this.p;
    this.cDetHp = biquad('hp', 100, 0.707, 0, fs);
    this.cBand = biquad('peak', 6800, 1.0, 6, fs);
    this.cAudHp = biquad('hp', 80, 0.707, 0, fs);
    // Attack 0–10: 50 µs … 30 ms. Release 0–10: 50 ms … 3.5 s (log tapers)
    this.atkT = 0.00005 * Math.pow(600, p.attack / 10);
    this.relT = 0.05 * Math.pow(70, p.release / 10);
    const r = RATIOS[p.ratio];
    this.R = r[1]; this.W = r[2]; this.mode = r[3];
    const tc = t => 1 - Math.exp(-1 / (t * fs));
    this.aA = tc(this.mode === 'nuke' ? Math.min(this.atkT, 0.0005) : this.atkT);
    this.aR = tc(this.mode === 'opto' ? this.relT * 0.4 : this.relT);
    this.aSlowUp = tc(0.4); this.aSlowDn = tc(this.relT * 5);
    this.inT = db2lin(knobDb(p.input)); this.outT = db2lin(knobDb(p.output));
    this.aDc = 1 - Math.exp(-2 * Math.PI * 8 / fs);
    this.gType = Math.max(0, Math.min(2, p.gritType | 0));
    this.aCrushAtk = tc(0.001); this.aCrushRel = tc(0.06);
    this.aGritLp = 1 - Math.exp(-2 * Math.PI * [12000, 8000, 16000][this.gType] / fs);
    this.gritT = Math.max(0, Math.min(10, p.grit)); this.mixT = Math.max(0, Math.min(10, p.mix)) / 10;
    this.aG = tc(0.02);
  }
  computer(lvl) {
    const over = lvl - THRESH, R = this.R, W = this.W, s = 1 - 1 / R;
    let gr;
    if (W > 0 && 2 * Math.abs(over) <= W) gr = s * (over + W / 2) ** 2 / (2 * W);
    else gr = over > 0 ? s * over : 0;
    if (this.mode === 'brit' && over > 6) gr += (over - 6) * 0.3; // big peaks pushed past flat
    return gr;
  }
  process(inputs, outputs) {
    const inp = inputs[0], out = outputs[0];
    if (!out.length) return true;
    const n = out[0].length, nc = out.length, p = this.p;
    const src = c => (inp.length ? inp[Math.min(c, inp.length - 1)] : null);
    const lvl = [0, 0], xs = [0, 0];
    let grMax = 0, outPk = 0, inPk = 0;
    for (let i = 0; i < n; i++) {
      this.gIn += (this.inT - this.gIn) * this.aG;
      this.gOut += (this.outT - this.gOut) * this.aG;
      this.gGrit += (this.gritT - this.gGrit) * this.aG;
      this.wm += (this.mixT - this.wm) * this.aG;
      const gt = this.gType, gd = db2lin(gritDriveDb(this.gGrit, gt)), gw = Math.min(1, this.gGrit), gm = gritMakeup(this.gGrit, gt), ga = this.gGrit / 10;
      for (let c = 0; c < nc; c++) {
        const s = src(c); const raw = s ? s[i] : 0;
        if (Math.abs(raw) > inPk) inPk = Math.abs(raw);
        const x = raw * this.gIn; xs[c] = x;
        const st = this.ch[c];
        let d = x;
        if (p.hp) d = run(this.cDetHp, st.dHp, d);
        if (p.band) d = run(this.cBand, st.dBand, d);
        lvl[c] = 20 * Math.log10(Math.abs(d) + 1e-9);
      }
      if (p.link && nc > 1) lvl[0] = lvl[1] = Math.max(lvl[0], lvl[1]);
      for (let c = 0; c < nc; c++) {
        const st = this.ch[c], s = src(c), raw = s ? s[i] : 0;
        if (!p.active) { out[c][i] = raw; continue; }
        const target = this.computer(lvl[c]);
        st.env += (target - st.env) * (target > st.env ? this.aA : this.aR);
        let gr = st.env;
        if (this.mode === 'opto') { // slow memory: the more and longer it compresses, the longer the tail
          st.slow += (st.env * 0.75 - st.slow) * (st.env * 0.75 > st.slow ? this.aSlowUp : this.aSlowDn);
          gr = Math.max(st.env, st.slow);
        }
        if (gr > grMax) grMax = gr;
        let y = xs[c] * db2lin(-gr);
        if (p.audioHp) y = run(this.cAudHp, st.aHp, y);
        // colour stages: harmonic level rises with signal level, like the hardware
        if (p.dist === 2) y = y + 0.14 * Math.min(y * y, 2.5);
        if (p.dist === 3 || this.mode === 'brit') { const g = this.mode === 'brit' && p.dist !== 3 ? 1.25 : 1.15; y = Math.tanh(g * y) / g; }
        if (p.dist === 2) { // DC blocker for the even-order stage
          const hp = y - st.dcx + (1 - this.aDc) * st.dcy; st.dcx = y; st.dcy = hp; y = hp;
        }
        if (this.gGrit > 1e-4) { // GRIT: level-matched at the working level; only its added harmonics are low-passed
          let sat = gritShape(gd * y, gt, this.gGrit) * gm;
          if (gt === 2) { // CRUSH: 16 -> 5 bits, sample rate down to 1/8, sample and hold
            const lvl = Math.abs(sat); st.cenv += (lvl - st.cenv) * (lvl > st.cenv ? this.aCrushAtk : this.aCrushRel);
            const hit = Math.min(1, Math.max(0, (st.cenv - 0.07) / 0.13)); // hits lose up to 2.5 more bits; the whisper keeps its steps
            const hold = Math.pow(8, ga), q = Math.pow(2, 15 - 11 * ga - 2.5 * ga * ga * hit);
            if ((st.ph += 1) >= hold) { st.ph -= hold; st.held = Math.round(sat * q) / q; }
            sat = st.held * (1 - 0.14 * ga * ga * hit);
          }
          st.glp += ((sat - y) - st.glp) * this.aGritLp;
          const yy = y + gw * st.glp, hp = yy - st.gdcx + (1 - this.aDc) * st.gdcy; st.gdcx = yy; st.gdcy = hp; y = hp;
        }
        y *= this.gOut;
        y = y * this.wm + raw * (1 - this.wm); // MIX: parallel compression
        out[c][i] = y;
        if (Math.abs(y) > outPk) outPk = Math.abs(y);
      }
    }
    this.meterGr = Math.max(this.meterGr, grMax);
    this.meterOut = Math.max(this.meterOut, outPk); this.meterIn = Math.max(this.meterIn, inPk);
    if (++this.count >= 12) {
      this.port.postMessage({ gr: p.active ? this.meterGr : 0, out: this.meterOut, inp: this.meterIn });
      this.count = 0; this.meterGr = 0; this.meterOut = 0; this.meterIn = 0;
    }
    return true;
  }
}
registerProcessor('duress', DuressProcessor);
}
if (typeof registerProcessor === 'function') duressEngine();
else window.DURESS_WORKLET_SRC = '(' + duressEngine.toString() + ')()';
