// Duress DSP behaviour tests: static curves per ratio, bypass, colour harmonics, stability.
#include "DuressDSP.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* what, double got, double want)
{
    std::printf ("%s %-44s got %8.2f  want %8.2f\n", ok ? "PASS" : "FAIL", what, got, want);
    if (! ok) ++failures;
}

struct Result { double peakDb; bool finite; std::vector<float> out; };

static Result run (duress::Params p, double ampDb, double freq = 1000.0, double secs = 1.0, double fs = 48000.0)
{
    duress::Engine e;
    e.prepare (fs, 256, 2);
    e.setParams (p);
    e.reset();
    const int n = (int) (secs * fs);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    const double a = std::pow (10.0, ampDb / 20.0);
    for (int i = 0; i < n; ++i) L[(size_t) i] = R[(size_t) i] = (float) (a * std::sin (2 * M_PI * freq * i / fs));
    float* io[2] = { L.data(), R.data() };
    for (int i = 0; i < n; i += 256) { float* b[2] = { io[0] + i, io[1] + i }; e.process (b, 2, std::min (256, n - i)); }
    Result r { -200.0, true, L };
    double pk = 0;
    for (int i = n / 2; i < n; ++i) { pk = std::max (pk, (double) std::abs (L[(size_t) i])); if (! std::isfinite (L[(size_t) i])) r.finite = false; }
    r.peakDb = 20 * std::log10 (pk + 1e-12);
    return r;
}

// Amplitude of harmonic k of f in x (single-bin DFT over the second half)
static double harmonic (const std::vector<float>& x, double f, int k, double fs = 48000.0)
{
    double re = 0, im = 0; const size_t n0 = x.size() / 2, n = x.size() - n0;
    for (size_t i = 0; i < n; ++i) { const double w = 2 * M_PI * f * k * (double) i / fs; re += x[n0 + i] * std::cos (w); im += x[n0 + i] * std::sin (w); }
    return 2 * std::sqrt (re * re + im * im) / (double) n;
}

int main()
{
    duress::Params base; base.attack = 3; base.release = 3;

    // Static curves: threshold -14 dBFS, Input at 5 = unity
    auto ratioAt = [&] (int r, double inDb) { auto p = base; p.ratio = r; return run (p, inDb).peakDb; };
    check (std::abs (ratioAt (0, -6) - -6) < 0.2, "1:1 passes level unchanged", ratioAt (0, -6), -6);
    check (std::abs (ratioAt (1, 0) - -7) < 0.8, "2:1, 14 dB over -> 7 dB over", ratioAt (1, 0), -7);
    check (ratioAt (1, -20) < -20.0, "2:1 soft knee works below threshold", ratioAt (1, -20), -20);
    check (std::abs (ratioAt (3, -6) - -12) < 0.8, "4:1, 8 dB over -> 2 dB over", ratioAt (3, -6), -12);
    check (std::abs (ratioAt (6, 0) - -13.3) < 0.6, "20:1, 14 dB over", ratioAt (6, 0), -13.3);
    check (std::abs (ratioAt (7, 0) - -14) < 0.3, "NUKE holds the threshold", ratioAt (7, 0), -14);
    check (ratioAt (8, 0) < ratioAt (8, -6), "BRIT: louder in, quieter out", ratioAt (8, 0), ratioAt (8, -6));
    check (std::abs (ratioAt (3, -26) - -26) < 0.2, "4:1 leaves -26 dBFS untouched", ratioAt (3, -26), -26);

    // Input knob drives into the threshold
    { auto p = base; p.input = 7.5; check (std::abs (run (p, -26).peakDb - -13.7) < 0.6, "Input +15 dB pushes -26 into the 4:1 knee", run (p, -26).peakDb, -13.7); }
    // Output knob
    { auto p = base; p.ratio = 0; p.output = 6; check (std::abs (run (p, -12).peakDb - -6) < 0.2, "Output 6 = +6 dB", run (p, -12).peakDb, -6); }
    // Bypass passes the signal unchanged (latency-matched)
    { auto p = base; p.active = false; p.input = 9; check (std::abs (run (p, -6).peakDb - -6) < 0.05, "IN off = clean bypass", run (p, -6).peakDb, -6); }

    // Colour: Dist 2 adds mostly 2nd harmonic, Dist 3 mostly 3rd
    {
        auto p = base; p.ratio = 0; p.dist = 2; auto r = run (p, -6, 500);
        const double h1 = harmonic (r.out, 500, 1), h2 = harmonic (r.out, 500, 2), h3 = harmonic (r.out, 500, 3);
        check (h2 / h1 > 0.01 && h2 > 3 * h3, "Dist 2: 2nd harmonic % (>1, > 3x the 3rd)", 100 * h2 / h1, 3);
        p.dist = 3; r = run (p, -6, 500);
        const double g1 = harmonic (r.out, 500, 1), g2 = harmonic (r.out, 500, 2), g3 = harmonic (r.out, 500, 3);
        check (g3 / g1 > 0.01 && g3 > 3 * g2, "Dist 3: 3rd harmonic % (>1, > 3x the 2nd)", 100 * g3 / g1, 3);
        p.dist = 0; r = run (p, -6, 500);
        check (harmonic (r.out, 500, 3) / harmonic (r.out, 500, 1) < 0.001, "clean: 3rd harmonic % below 0.1", 100 * harmonic (r.out, 500, 3) / harmonic (r.out, 500, 1), 0.1);
    }
    // Fast release on low notes distorts (the detector rides the waveform)
    {
        auto p = base; p.ratio = 4; p.input = 8; p.attack = 0; p.release = 0.5;
        auto r = run (p, -6, 60);
        check (harmonic (r.out, 60, 3) / harmonic (r.out, 60, 1) > 0.02, "fast release on 60 Hz: 3rd harmonic %", 100 * harmonic (r.out, 60, 3) / harmonic (r.out, 60, 1), 2);
    }
    // Detector HP: low notes compress less
    {
        auto p = base; p.ratio = 6; auto off = run (p, 0, 50).peakDb; p.detHp = true; auto on = run (p, 0, 50).peakDb;
        check (on > off + 3, "detector HP lets 50 Hz through louder", on - off, 3);
        p.detHp = false; p.detBand = true; auto band = run (p, -6, 6800).peakDb; p.detBand = false; auto flat = run (p, -6, 6800).peakDb;
        check (band < flat - 1, "BAND compresses 6.8 kHz harder", flat - band, 1);
    }
    // 10:1 opto: after heavy compression the release keeps a long tail (share of the peak GR left 300 ms later)
    {
        auto tail = [&] (int ratio)
        {
            auto p = base; p.ratio = ratio; p.input = 9; p.release = 3;
            duress::Engine e; e.prepare (48000, 240, 1); e.setParams (p); e.reset();
            std::vector<float> x (48000 + 14400);
            for (size_t i = 0; i < x.size(); ++i) x[i] = i < 48000 ? (float) (0.5 * std::sin (2 * M_PI * 200 * (double) i / 48000)) : 0.0f;
            float peak = 0;
            for (size_t i = 0; i < x.size(); i += 240)
            {
                float* b[1] = { x.data() + i }; e.process (b, 1, 240);
                if (i < 48000) peak = std::max (peak, e.lastGainReduction (0));
            }
            return 100.0 * e.lastGainReduction (0) / std::max (0.001f, peak);
        };
        const double opto = tail (5), plain = tail (6);
        check (opto > 2 * plain, "10:1 opto tail % vs 20:1 (300 ms after)", opto, 2 * plain);
    }
    // GRIT: off is exactly clean; DRIVE, FUZZ and CRUSH each add real dirt while staying level-matched
    {
        auto rmsDb = [] (const std::vector<float>& x) { double e = 0; const size_t n0 = x.size() / 2; for (size_t i = n0; i < x.size(); ++i) e += x[i] * x[i]; return 10 * std::log10 (e / (double) (x.size() - n0) + 1e-20); };
        // share of the output that is not the fundamental, in %
        auto dirt = [&] (const std::vector<float>& x, double f) { const double h1 = harmonic (x, f, 1); const double tot = std::pow (10.0, rmsDb (x) / 10.0); return 100.0 * std::sqrt (std::max (0.0, tot - h1 * h1 / 2) / tot); };
        auto p = base; p.ratio = 0;
        auto clean = run (p, -6, 500);
        check (dirt (clean.out, 500) < 0.1, "grit 0: dirt % below 0.1", dirt (clean.out, 500), 0.1);
        const char* names[] = { "DRIVE", "FUZZ", "CRUSH" };
        const double want5[] = { 14, 20, 3 }, want10[] = { 38, 38, 50 };  // the first single grit: ~3 % at 5
        for (int t = 0; t < 3; ++t)
        {
            p.gritType = t;
            p.grit = 5; auto g5 = run (p, -14, 500);
            p.grit = 10; auto g10 = run (p, -14, 500);
            char a[80], b[80], c[80];
            std::snprintf (a, sizeof a, "%s 5: dirt %% at -14 dBFS", names[t]);
            std::snprintf (b, sizeof b, "%s 10: dirt %% at -14 dBFS", names[t]);
            std::snprintf (c, sizeof c, "%s 10: RMS level change dB", names[t]);
            check (dirt (g5.out, 500) > want5[t], a, dirt (g5.out, 500), want5[t]);
            check (dirt (g10.out, 500) > want10[t], b, dirt (g10.out, 500), want10[t]);
            const double change = rmsDb (g10.out) - rmsDb (run (base, -14, 500).out);
            check (std::abs (change) < 3.0, c, change, 0);
            p.ratio = 8; p.input = 10; p.output = 10;
            std::snprintf (a, sizeof a, "%s at extremes stays finite", names[t]);
            check (run (p, 0, 50, 0.5).finite, a, 1, 1);
            p.ratio = 0; p.input = 5; p.output = 5;
        }
        {
            auto q = base; q.ratio = 0; q.grit = 5; q.gritType = 0; const double dd = dirt (run (q, -14, 500).out, 500);
            q.gritType = 1; const double fd = dirt (run (q, -14, 500).out, 500);
            check (fd > dd, "FUZZ is dirtier than DRIVE at the same setting", fd, dd);
        }
        // DRIVE squashes loud peaks and lifts quiet tails, without going wild
        p.gritType = 0; p.grit = 10;
        auto quiet = run (p, -30, 500).peakDb, loud = run (p, 0, 500).peakDb;
        check (quiet > -24 && quiet < -10, "DRIVE 10 lifts quiet tails hard (6-20 dB)", quiet, -16);
        check (loud < -4, "DRIVE 10 flattens a 0 dBFS peak", loud, -4);
        p.gritType = 1; auto fq = run (p, -30, 500).peakDb;
        check (fq > -24 && fq < -10, "FUZZ 10 lifts quiet tails hard (6-20 dB)", fq, -15);
        // CRUSH's whisper between hits: quiet signal is crushed exactly as before (values from the release you liked)
        p.gritType = 2; p.grit = 10;
        auto w26 = run (p, -26, 500);
        check (std::abs (rmsDb (w26.out) + 3.01 - -24.19) < 0.1, "CRUSH whisper unchanged: -26 dBFS level", rmsDb (w26.out) + 3.01, -24.19);
        check (std::abs (dirt (w26.out, 500) - 41.9) < 0.5, "CRUSH whisper unchanged: -26 dBFS dirt %", dirt (w26.out, 500), 41.9);
        // a mid setting stays moderate: DRIVE 3 is still gentle
        p.gritType = 0; p.grit = 3;
        check (dirt (run (p, -14, 500).out, 500) < 8, "DRIVE 3 stays gentle (dirt %)", dirt (run (p, -14, 500).out, 500), 8);
        // FUZZ's fizz is rolled off: 2nd harmonic of a 7 kHz tone is far below that of a 500 Hz one
        p.gritType = 1; p.grit = 6;
        auto lo = run (p, -14, 500), hi = run (p, -14, 7000);
        const double rlo = harmonic (lo.out, 500, 2) / harmonic (lo.out, 500, 1), rhi = harmonic (hi.out, 7000, 2) / harmonic (hi.out, 7000, 1);
        check (rhi < rlo * 0.6, "FUZZ fizz rolled off (7 kHz 2nd %)", 100 * rhi, 60 * rlo);
    }
    // MIX: 0 % = dry, 50 % sits between, 100 % = fully compressed
    {
        auto p = base; p.ratio = 7; p.input = 8;
        p.mix = 0; auto dry = run (p, -6).peakDb;
        p.mix = 100; auto wetDb = run (p, -6).peakDb;
        p.mix = 50; auto half = run (p, -6).peakDb;
        check (std::abs (dry - -6) < 0.05, "mix 0 = dry", dry, -6);
        check (half < dry && half > wetDb, "mix 50 between dry and wet", half, (dry + wetDb) / 2);
    }
    // Stability at extremes, all sample rates
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        auto p = base; p.ratio = 8; p.detHp = p.detBand = true; p.dist = 3; p.audioHp = true; p.attack = 0; p.release = 0.5; p.input = 10; p.output = 10;
        auto r = run (p, 0, 40, 0.5, fs);
        check (r.finite, "extreme settings stay finite", r.finite, 1);
    }
    std::printf ("\n%s (%d failed)\n", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
