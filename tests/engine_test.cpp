// Offline checks of the Smooth engine (no JUCE): c++ -O2 -std=c++17 -ISource tests/engine_test.cpp
#include "Engine.h"
#include <cstdio>
#include <cstdint>
#include <complex>

static int failures = 0;
static void check (bool ok, const char* what, double v = 0)
{
    std::printf ("%s  %-58s %10.4f\n", ok ? "OK  " : "FAIL", what, v);
    if (! ok) ++failures;
}

struct Sig { std::vector<float> l, r; };

static Sig run (sm::Engine& e, const Sig& in, int block = 480)
{
    Sig out = in;
    for (size_t i = 0; i < in.l.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.l.size() - i);
        e.process (out.l.data() + i, out.r.data() + i, n);
    }
    return out;
}

static double peak (const std::vector<float>& v, size_t from = 0, size_t to = 0)
{
    if (to == 0) to = v.size();
    double p = 0; for (size_t i = from; i < to; ++i) p = std::max (p, (double) std::abs (v[i])); return p;
}
static double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0; for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (to - from));
}

// drum-and-bass-like programme: asymmetric kick (50 Hz with fast pitch drop), bass, noise hats
static Sig programme (double sr, double seconds, double gain = 0.5)
{
    const size_t n = (size_t) (sr * seconds);
    Sig s { std::vector<float> (n), std::vector<float> (n) };
    uint32_t seed = 12345u;   // own generator: identical noise on every platform
    auto nd = [&seed] { double a = 0; for (int k = 0; k < 4; ++k) { seed = seed * 1664525u + 1013904223u; a += (seed >> 8) / 16777216.0 - 0.5; } return a * 1.732; };
    double hp = 0, ph = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr, tb = std::fmod (t, 0.5);
        const double f = 48.0 + 120.0 * std::exp (-tb * 40.0);
        ph += 2 * sm::pi * f / sr;
        const double kick = std::exp (-tb * 6.0) * (std::sin (ph) + 0.35 * std::abs (std::sin (ph)));   // asymmetric, long tail
        const double bass = 0.25 * std::sin (2 * sm::pi * 82.4 * t);
        const double nz = nd(); hp = 0.6 * (nz - hp);
        const double hat = (std::fmod (t, 0.125) < 0.02 ? 0.35 : 0.06) * hp;
        const double mid = 0.15 * std::sin (2 * sm::pi * 440 * t) * (0.6 + 0.4 * std::sin (2 * sm::pi * 0.7 * t));
        s.l[i] = (float) (gain * (kick + bass + hat + mid));
        s.r[i] = (float) (gain * (kick + bass + 0.8 * hat + mid * 0.9));
    }
    return s;
}

int main()
{
    const double sr = 48000;

    // 1. neutral (Smooth 0, rotation off, gain match off) = delayed input, bit for bit
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 0; p.phaseRotation = false; p.gainMatch = false; p.ceilingDb = 0; e.setParams (p);
        auto in = programme (sr, 2.0);
        auto out = run (e, in);
        const int L = e.latency();
        double maxErr = 0;
        for (size_t i = (size_t) L; i < in.l.size(); ++i)
            maxErr = std::max ({ maxErr, (double) std::abs (out.l[i] - in.l[i - (size_t) L]), (double) std::abs (out.r[i] - in.r[i - (size_t) L]) });
        check (maxErr == 0.0, "neutral is bit-exact (delayed input)", maxErr);
    }

    // 2. latency reported = measured
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 0; p.phaseRotation = false; p.gainMatch = false; p.ceilingDb = 0; e.setParams (p);
        Sig in { std::vector<float> (4000, 0.0f), std::vector<float> (4000, 0.0f) }; in.l[10] = in.r[10] = 0.5f;
        auto out = run (e, in);
        int at = -1; for (int i = 0; i < 4000; ++i) if (out.l[(size_t) i] != 0.0f) { at = i; break; }
        check (at - 10 == e.latency(), "latency matches impulse delay (samples)", at - 10);
    }

    auto in = programme (sr, 6.0, 0.6);
    const size_t a = (size_t) (sr * 2), b = in.l.size();
    const double pin = peak (in.l, a, b), rin = rms (in.l, a, b);

    // 3. Smooth reduces peaks, keeps loudness, all modes
    for (int mode = 0; mode < 3; ++mode)
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 3.0; p.mode = mode; p.ceilingDb = 0; p.gainMatch = false; e.setParams (p);
        auto out = run (e, in);
        const int L = e.latency();
        const double po = peak (out.l, a + (size_t) L, b), ro = rms (out.l, a + (size_t) L, b);
        const double crestIn = sm::gainToDb (pin / rin), crestOut = sm::gainToDb (po / ro);
        char t[96]; std::snprintf (t, sizeof t, "mode %d: crest factor reduced (dB)", mode);
        check (crestIn - crestOut > 0.5 && crestIn - crestOut < 9.0, t, crestIn - crestOut);
        std::snprintf (t, sizeof t, "mode %d: peak reduction (dB)", mode);
        check (sm::gainToDb (pin / po) > 0.7, t, sm::gainToDb (pin / po));
        std::snprintf (t, sizeof t, "mode %d: rms change small (dB)", mode);
        check (std::abs (sm::gainToDb (ro / rin)) < 2.0, t, sm::gainToDb (ro / rin));
        bool finite = true; for (float v : out.l) finite = finite && std::isfinite (v);
        std::snprintf (t, sizeof t, "mode %d: output finite", mode);
        check (finite, t);
    }

    // 4. more Smooth = more reduction (monotonic)
    {
        double prev = -1; bool mono = true;
        for (double s : { 1.0, 3.0, 6.0, 9.0 })
        {
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = s; p.ceilingDb = 0; p.gainMatch = false; e.setParams (p);
            auto out = run (e, in);
            const double red = sm::gainToDb (pin) - sm::gainToDb (peak (out.l, a + (size_t) e.latency(), b));
            mono = mono && red >= prev - 0.05; prev = red;
        }
        check (mono, "peak reduction grows with Smooth", prev);
    }

    // 5. ceiling holds
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 1.0; p.ceilingDb = -3.0; p.outDb = 6.0; p.gainMatch = false; e.setParams (p);
        auto out = run (e, in);
        const double po = sm::gainToDb (peak (out.l, (size_t) sr, b));
        check (po < -2.7, "ceiling -3 dB holds with +6 dB output (dBFS)", po);
    }

    // 6. phase rotation lowers the peaks of an asymmetric waveform
    {
        const size_t n = (size_t) sr * 2;
        Sig s { std::vector<float> (n), std::vector<float> (n) };
        for (size_t i = 0; i < n; ++i)
        {
            // asymmetric wave (cosine-phase harmonics, like a voice or a brass note)
            const double t = (double) i / sr; double v = 0;
            for (int k = 1; k <= 12; ++k) v += std::cos (2 * sm::pi * 110.0 * k * t) / k;
            s.l[i] = s.r[i] = (float) (0.3 * v);
        }
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 0; p.phaseRotation = true; p.gainMatch = false; p.ceilingDb = 0; e.setParams (p);
        auto out = run (e, s);
        const double red = sm::gainToDb (peak (s.l, n / 2, n)) - sm::gainToDb (peak (out.l, n / 2, n));
        check (red > 0.8, "phase rotation reduces asymmetric peaks (dB)", red);
        const double rr = sm::gainToDb (rms (out.l, n / 2, n) / rms (s.l, n / 2, n));
        check (std::abs (rr) < 0.05, "phase rotation keeps rms (dB)", rr);
    }

    // 7. LOW: steady loud sub is contained without distortion (3rd harmonic stays low)
    {
        const size_t n = (size_t) sr * 4;
        Sig s { std::vector<float> (n), std::vector<float> (n) };
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / sr;
            const double env = std::fmod (t, 0.5) < 0.15 ? 1.0 : 0.0;   // loud sub bursts over steady mids
            s.l[i] = s.r[i] = (float) (0.9 * env * std::sin (2 * sm::pi * 50 * t) + 0.05 * std::sin (2 * sm::pi * 1000 * t));
        }
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 4.0; p.mode = 0; p.ceilingDb = 0; p.gainMatch = false; p.tight = 0; e.setParams (p);
        auto out = run (e, s);
        // measure 50 / 150 Hz in the middle of a loud burst (after settling)
        const size_t from = (size_t) (sr * 3.04) + (size_t) e.latency(), len = (size_t) (sr * 0.1);
        auto tone = [&] (double f) { double re = 0, im = 0; for (size_t i = 0; i < len; ++i) { const double w = 2 * sm::pi * f * (double) i / sr; re += out.l[from + i] * std::cos (w); im += out.l[from + i] * std::sin (w); } return std::sqrt (re * re + im * im) * 2 / (double) len; };
        const double f1 = tone (50), f3 = tone (150);
        check (sm::gainToDb (f1) < sm::gainToDb (0.9) - 0.5, "loud sub reduced (dB)", sm::gainToDb (f1) - sm::gainToDb (0.9));
        check (sm::gainToDb (f3 / f1) < -40.0, "sub control: 3rd harmonic (dB rel.)", sm::gainToDb (f3 / f1));
    }

    // 8. Tight shortens the low tail and keeps the attack
    {
        auto kick = [&] (double tight, double& attackDb, double& tailDb)
        {
            const size_t n = (size_t) sr * 6;
            Sig s { std::vector<float> (n), std::vector<float> (n) };
            double ph = 0;
            for (size_t i = 0; i < n; ++i)
            {
                const double t = (double) i / sr, tb = std::fmod (t, 1.0);
                ph += 2 * sm::pi * (45.0 + 80.0 * std::exp (-tb * 50.0)) / sr;
                s.l[i] = s.r[i] = (float) (0.7 * std::exp (-tb * 2.0) * std::sin (ph) + 0.02 * std::sin (2 * sm::pi * 3000 * t));
            }
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 4.0; p.tight = tight; p.ceilingDb = 0; p.gainMatch = false; e.setParams (p);
            auto out = run (e, s);
            const size_t L = (size_t) e.latency(), beat = (size_t) sr * 4;
            attackDb = sm::gainToDb (peak (out.l, beat + L, beat + L + (size_t) (0.03 * sr)));
            tailDb = sm::gainToDb (rms (out.l, beat + L + (size_t) (0.35 * sr), beat + L + (size_t) (0.9 * sr)));
        };
        double a0, t0, a1, t1;
        kick (0.0, a0, t0); kick (1.0, a1, t1);
        check (t0 - t1 > 2.0, "Tight 100 %: tail energy reduced (dB)", t0 - t1);
        check (a0 - a1 < 1.0, "Tight 100 %: attack kept (dB lost)", a0 - a1);
    }

    // 9. robustness: silence, denormals, extreme levels, other sample rates, odd block sizes
    {
        bool ok = true;
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            sm::Engine e; e.prepare (rate);
            sm::Engine::Params p; p.smooth = 12.0; p.mode = 2; p.tight = 1.0; p.ceilingDb = -0.3; e.setParams (p);
            auto s = programme (rate, 1.5, 4.0);   // +12 dB too hot
            for (size_t i = 0; i < 2000; ++i) s.l[i] = s.r[i] = 1e-39f;
            auto out = run (e, s, 333);
            for (float v : out.l) ok = ok && std::isfinite (v) && std::abs (v) < 1.2f;
        }
        check (ok, "finite and bounded at 44.1/96/192 kHz, +12 dB input");
    }

    // 10. delta = what is removed: processed + delta ~ rotated dry
    {
        sm::Engine e1, e2; e1.prepare (sr); e2.prepare (sr);
        sm::Engine::Params p; p.smooth = 6.0; p.ceilingDb = 0; p.gainMatch = false; p.phaseRotation = false;
        e1.setParams (p); p.delta = true; e2.setParams (p);
        auto o1 = run (e1, in), o2 = run (e2, in);
        const size_t L = (size_t) e1.latency(); double err = 0;
        for (size_t i = a; i < b; ++i) err = std::max (err, (double) std::abs (o1.l[i] + o2.l[i] - in.l[i - L]));
        check (err < 1e-5, "processed + delta = dry", err);
    }

    // 11. fixed threshold: a quiet passage is untouched (bit-exact), a loud one is smoothed
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 3.0; p.mode = 0; p.phaseRotation = false; p.gainMatch = false; p.ceilingDb = 0; e.setParams (p);
        auto quiet = programme (sr, 3.0, 0.15), loud = programme (sr, 3.0, 0.9);
        Sig s { quiet.l, quiet.r };
        s.l.insert (s.l.end(), loud.l.begin(), loud.l.end()); s.r.insert (s.r.end(), loud.r.begin(), loud.r.end());
        auto out = run (e, s);
        const size_t L = (size_t) e.latency(), n3 = (size_t) (sr * 3);
        double err = 0;
        for (size_t i = L; i < n3; ++i) err = std::max (err, (double) std::abs (out.l[i] - s.l[i - L]));
        check (err == 0.0, "quiet passage under the threshold: bit-exact", err);
        const double red = sm::gainToDb (peak (s.l, n3 + (size_t) sr, 2 * n3)) - sm::gainToDb (peak (out.l, n3 + (size_t) sr + L, 2 * n3));
        check (red > 1.5, "loud passage: peaks smoothed (dB)", red);
    }

    // 12. LOW split is phase-linear: a gain on the low band does not smear the phase (sub reduced, 1 kHz untouched)
    {
        const size_t n = (size_t) sr * 2;
        Sig s { std::vector<float> (n), std::vector<float> (n) };
        for (size_t i = 0; i < n; ++i) { const double t = (double) i / sr; s.l[i] = s.r[i] = (float) (0.95 * std::sin (2 * sm::pi * 40 * t) + 0.02 * std::sin (2 * sm::pi * 1000 * t)); }
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 3.0; p.mode = 0; p.tight = 0; p.phaseRotation = false; p.gainMatch = false; p.ceilingDb = 0; e.setParams (p);
        auto out = run (e, s);
        const size_t L = (size_t) e.latency(), from = n / 2, len = (size_t) sr / 2;
        auto tone = [&] (const std::vector<float>& v, size_t off, double f) { double re = 0, im = 0; for (size_t i = 0; i < len; ++i) { const double w = 2 * sm::pi * f * (double) i / sr; re += v[off + i] * std::cos (w); im += v[off + i] * std::sin (w); } return std::complex<double> (re, im) * (2.0 / (double) len); };
        const auto in1k = tone (s.l, from - L, 1000), out1k = tone (out.l, from, 1000);
        const auto in40 = tone (s.l, from - L, 40), out40 = tone (out.l, from, 40);
        check (std::abs (sm::gainToDb (std::abs (out1k) / std::abs (in1k))) < 0.05, "1 kHz level kept (dB)", sm::gainToDb (std::abs (out1k) / std::abs (in1k)));
        check (std::abs (std::arg (out40 / in40)) < 0.02, "40 Hz phase unchanged (rad)", std::arg (out40 / in40));
        check (sm::gainToDb (std::abs (out40) / std::abs (in40)) < -0.5, "40 Hz reduced (dB)", sm::gainToDb (std::abs (out40) / std::abs (in40)));
    }

    std::printf (failures ? "\n%d FAILURE(S)\n" : "\nall good\n", failures);
    return failures ? 1 : 0;
}
