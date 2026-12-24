// Offline checks of the Smooth engine (no JUCE): c++ -O2 -std=c++17 -ISource tests/engine_test.cpp
#include "Engine.h"
#include <cstdio>
#include <cstdint>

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
        sm::Engine::Params p; p.smooth = 0; p.detectHpf = 0; p.phaseRotation = false; p.gainMatch = false; e.setParams (p);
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
        sm::Engine::Params p; p.smooth = 0; p.detectHpf = 0; p.phaseRotation = false; p.gainMatch = false; e.setParams (p);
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
        sm::Engine::Params p; p.smooth = 3.0; p.slope = mode; p.gainMatch = false; e.setParams (p);
        auto out = run (e, in);
        const int L = e.latency();
        const double po = peak (out.l, a + (size_t) L, b), ro = rms (out.l, a + (size_t) L, b);
        const double crestIn = sm::gainToDb (pin / rin), crestOut = sm::gainToDb (po / ro);
        char t[96]; std::snprintf (t, sizeof t, "slope %d: crest factor reduced (dB)", mode);
        check (crestIn - crestOut > 0.5 && crestIn - crestOut < 9.0, t, crestIn - crestOut);
        std::snprintf (t, sizeof t, "slope %d: peak reduction (dB)", mode);
        check (sm::gainToDb (pin / po) > 0.7, t, sm::gainToDb (pin / po));
        std::snprintf (t, sizeof t, "slope %d: rms change small (dB)", mode);
        check (std::abs (sm::gainToDb (ro / rin)) < 2.0, t, sm::gainToDb (ro / rin));
        bool finite = true; for (float v : out.l) finite = finite && std::isfinite (v);
        std::snprintf (t, sizeof t, "slope %d: output finite", mode);
        check (finite, t);
    }

    // 4. more Smooth = more reduction (monotonic)
    {
        double prev = -1; bool mono = true;
        for (double s : { 1.0, 3.0, 6.0, 9.0 })
        {
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = s; p.gainMatch = false; e.setParams (p);
            auto out = run (e, in);
            const double red = sm::gainToDb (pin) - sm::gainToDb (peak (out.l, a + (size_t) e.latency(), b));
            mono = mono && red >= prev - 0.05; prev = red;
        }
        check (mono, "peak reduction grows with Smooth", prev);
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
        sm::Engine::Params p; p.smooth = 0; p.phaseRotation = true; p.gainMatch = false; e.setParams (p);
        auto out = run (e, s);
        const double red = sm::gainToDb (peak (s.l, n / 2, n)) - sm::gainToDb (peak (out.l, n / 2, n));
        check (red > 0.8, "phase rotation reduces asymmetric peaks (dB)", red);
        const double rr = sm::gainToDb (rms (out.l, n / 2, n) / rms (s.l, n / 2, n));
        check (std::abs (rr) < 0.05, "phase rotation keeps rms (dB)", rr);
    }

    // 7. detection low cut (Linkwitz-Riley split): only what is under the cut passes untouched
    {
        const size_t n = (size_t) sr * 2;
        auto sine = [&] (double f, double amp)
        {
            Sig s { std::vector<float> (n), std::vector<float> (n) };
            for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = (float) (amp * std::sin (2 * sm::pi * f * (double) i / sr));
            return s;
        };
        auto peakOut = [&] (const Sig& s, int cut)
        {
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 6.0; p.slope = 0; p.character = 1; p.detectHpf = cut; p.phaseRotation = false; p.gainMatch = false; e.setParams (p);
            auto out = run (e, s);
            return sm::gainToDb (peak (out.l, n / 2, n));
        };
        const double in0 = sm::gainToDb (0.95);
        // a 12 Hz sub under the 35 Hz cut is left (almost) alone, with the cut off it is smoothed
        const auto sub = sine (12, 0.95);
        check (in0 - peakOut (sub, 2) < 1.0, "35 Hz cut: 12 Hz sub left alone (dB reduction)", in0 - peakOut (sub, 2));
        check (in0 - peakOut (sub, 0) > 2.0, "cut off: the sub is smoothed like the rest (dB reduction)", in0 - peakOut (sub, 0));
        // the kick fundamental (55 Hz) is smoothed at 25 Hz (regression: the old high-pass split let it through)
        const auto kick = sine (55, 0.95);
        check (in0 - peakOut (kick, 1) > 2.0, "25 Hz cut: 55 Hz kick smoothed (dB reduction)", in0 - peakOut (kick, 1));
        // ... and left alone at 100 Hz, while a 400 Hz tone is still smoothed
        check (in0 - peakOut (kick, 4) < 1.0, "100 Hz cut: 55 Hz kick left alone (dB reduction)", in0 - peakOut (kick, 4));
        check (in0 - peakOut (sine (400, 0.95), 4) > 3.0, "100 Hz cut: 400 Hz still smoothed (dB reduction)", in0 - peakOut (sine (400, 0.95), 4));
    }

    // 7b. switching the Pente while clipping does not click
    {
        const size_t n = (size_t) sr;
        Sig s { std::vector<float> (n), std::vector<float> (n) };
        for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = (float) (0.9 * std::sin (2 * sm::pi * 1000 * (double) i / sr));
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 6.0; p.slope = 0; p.gainMatch = false; e.setParams (p);
        e.process (s.l.data(), s.r.data(), (int) n / 2);
        p.slope = 2; e.setParams (p);
        e.process (s.l.data() + n / 2, s.r.data() + n / 2, (int) n / 2);
        auto d2 = [&] (size_t i) { return std::abs ((double) s.l[i + 1] - 2 * s.l[i] + s.l[i - 1]); };
        double jump = 0, steady = 0;
        for (size_t i = n / 2 - 100; i < n / 2 + 4000; ++i) jump = std::max (jump, d2 (i));
        for (size_t i = n / 4; i < n / 4 + 4000; ++i) steady = std::max (steady, d2 (i));
        for (size_t i = n - 4000; i < n - 1; ++i) steady = std::max (steady, d2 (i));
        check (jump < 1.5 * steady, "Pente switch while clipping: no click (2nd difference ratio)", jump / steady);
    }

    // 7c. zone meters: a shaved 80 Hz tone shows in the low zone only, a shaved 6 kHz tone in the high zone
    //     only, nothing under the threshold, and the max is held until reset
    {
        auto zones = [&] (double f, double amp, sm::Engine& e)
        {
            const size_t n = (size_t) sr;
            Sig s { std::vector<float> (n), std::vector<float> (n) };
            for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = (float) (amp * std::sin (2 * sm::pi * f * (double) i / sr));
            run (e, s);
        };
        sm::Engine::Params p; p.smooth = 6.0; p.slope = 0; p.character = 1; p.detectHpf = 0; p.gainMatch = false; p.phaseRotation = false;
        sm::Engine lo; lo.prepare (sr); lo.setParams (p); zones (80, 0.95, lo);
        sm::Engine hi; hi.prepare (sr); hi.setParams (p); zones (6000, 0.95, hi);
        sm::Engine q; q.prepare (sr); q.setParams (p); zones (1000, 0.3, q);
        std::printf ("zones (now dB) 80 Hz: %.2f / %.2f / %.2f | 6 kHz: %.2f / %.2f / %.2f | quiet 1 kHz max: %.2f\n",
                     lo.zoneNowDb[0].load(), lo.zoneNowDb[1].load(), lo.zoneNowDb[2].load(),
                     hi.zoneNowDb[0].load(), hi.zoneNowDb[1].load(), hi.zoneNowDb[2].load(), q.zoneMaxDb[1].load());
        check (lo.zoneNowDb[0] > 2.0 && lo.zoneNowDb[1] < 0.1 && lo.zoneNowDb[2] < 0.1, "zone meters: 80 Hz shaved shows in the low zone", lo.zoneNowDb[0].load());
        check (hi.zoneNowDb[2] > 2.0 && hi.zoneNowDb[0] < 0.1 && hi.zoneNowDb[1] < 0.1, "zone meters: 6 kHz shaved shows in the high zone", hi.zoneNowDb[2].load());
        check (q.zoneMaxDb[0] + q.zoneMaxDb[1] + q.zoneMaxDb[2] < 0.01f, "zone meters: nothing under the threshold");
        const float held = lo.zoneMaxDb[0];
        p.smooth = 0.0; lo.setParams (p); zones (80, 0.95, lo);
        check (std::abs (lo.zoneMaxDb[0] - held) < 1e-6f && lo.zoneAvgDb[0] < held, "zone meters: max held after it stops", lo.zoneMaxDb[0].load());
        lo.zoneResetMax = true; zones (80, 0.95, lo);
        check (lo.zoneMaxDb[0] < 0.01f, "zone meters: max reset", lo.zoneMaxDb[0].load());
    }

    // 8. characters: the softer the curve, the earlier it starts bending (more change at the same threshold)
    {
        double prev = -1; bool mono = true;
        for (int ch = 0; ch < 4; ++ch)
        {
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 3.0; p.character = ch; p.slope = 0; p.detectHpf = 0; p.gainMatch = false; p.phaseRotation = false; e.setParams (p);
            auto out = run (e, in);
            double diff = 0; const size_t L = (size_t) e.latency();
            for (size_t i = a; i < b; ++i) diff += std::pow (out.l[i] - in.l[i - L], 2.0);
            mono = mono && diff > prev; prev = diff;
        }
        check (mono, "characters Net -> Rond act progressively more");
    }

    // 9. robustness: silence, denormals, extreme levels, other sample rates, odd block sizes
    {
        bool ok = true;
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            sm::Engine e; e.prepare (rate);
            sm::Engine::Params p; p.smooth = 12.0; p.slope = 2; p.character = 3; e.setParams (p);
            auto s = programme (rate, 1.5, 4.0);   // +12 dB too hot
            for (size_t i = 0; i < 2000; ++i) s.l[i] = s.r[i] = 1e-39f;
            auto out = run (e, s, 333);
            for (float v : out.l) ok = ok && std::isfinite (v);
        }
        check (ok, "finite at 44.1/96/192 kHz, +12 dB input");
    }

    // 10. delta = what is removed: processed + delta ~ rotated dry
    {
        sm::Engine e1, e2; e1.prepare (sr); e2.prepare (sr);
        sm::Engine::Params p; p.smooth = 6.0; p.detectHpf = 0; p.gainMatch = false; p.phaseRotation = false;
        e1.setParams (p); p.delta = true; e2.setParams (p);
        auto o1 = run (e1, in), o2 = run (e2, in);
        const size_t L = (size_t) e1.latency(); double err = 0;
        for (size_t i = a; i < b; ++i) err = std::max (err, (double) std::abs (o1.l[i] + o2.l[i] - in.l[i - L]));
        check (err < 1e-5, "processed + delta = dry", err);
    }

    // 11. fixed threshold: a quiet passage is untouched (bit-exact), a loud one is smoothed
    {
        sm::Engine e; e.prepare (sr);
        sm::Engine::Params p; p.smooth = 3.0; p.detectHpf = 0; p.slope = 0; p.character = 1; p.phaseRotation = false; p.gainMatch = false; e.setParams (p);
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

    // 12. the low cut keeps the low end clean: harmonics added to a loud 50 Hz tone (1.7 gave 38 % at 60 Hz)
    {
        const size_t n = (size_t) sr * 2;
        auto thd = [&] (int cut)
        {
            Sig s { std::vector<float> (n), std::vector<float> (n) };
            for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = (float) (0.95 * std::sin (2 * sm::pi * 50 * (double) i / sr));
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 6.0; p.slope = 0; p.character = 0; p.detectHpf = cut; e.setParams (p);
            auto out = run (e, s);
            auto amp = [&] (double f) { double c = 0, q = 0; for (size_t i = n / 2; i < n; ++i) { const double w = 2 * sm::pi * f * (double) i / sr; c += out.l[i] * std::cos (w); q += out.l[i] * std::sin (w); } return std::sqrt (c * c + q * q); };
            double h = 0; for (int k = 2; k < 20; ++k) h += std::pow (amp (50.0 * k), 2.0);
            return 100.0 * std::sqrt (h) / amp (50.0);
        };
        const double off = thd (0);
        check (off > 15.0, "cut off: the 50 Hz tone distorts (THD %)", off);
        check (thd (1) < 0.7 * off, "25 Hz cut: cleaner than off (THD %)", thd (1));
        check (thd (3) < 0.1, "60 Hz cut: 50 Hz tone stays clean (THD %)", thd (3));
        check (thd (4) < 0.1, "100 Hz cut: 50 Hz tone stays clean (THD %)", thd (4));
    }

    // 13. switching the low cut while playing does not click
    {
        const size_t n = (size_t) sr;
        double worst = 0;
        for (int from = 0; from < 5; ++from) for (int to = 0; to < 5; ++to)
        {
            Sig s { std::vector<float> (n), std::vector<float> (n) };
            for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = (float) (0.4 * std::sin (2 * sm::pi * 50 * (double) i / sr));
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 3.0; p.detectHpf = from; e.setParams (p);
            e.process (s.l.data(), s.r.data(), (int) n / 2 + 100);
            p.detectHpf = to; e.setParams (p);
            e.process (s.l.data() + n / 2 + 100, s.r.data() + n / 2 + 100, (int) n / 2 - 100);
            for (size_t i = n / 4; i < n; ++i) worst = std::max (worst, (double) std::abs (s.l[i] - s.l[i - 1]));
        }
        const double steady = 0.4 * 2 * sm::pi * 50 / sr;
        check (worst < 1.6 * steady, "low cut switch: no click (step ratio)", worst / steady);
    }

    // 14. gain match never moves the processed signal, and brings the bypassed one to its loudness
    {
        auto play = [&] (bool gm, bool byp)
        {
            sm::Engine e; e.prepare (sr);
            sm::Engine::Params p; p.smooth = 6.0; p.gainMatch = gm; p.bypass = byp; e.setParams (p);
            return run (e, programme (sr, 14.0, 0.8));
        };
        const auto on = play (true, false), off = play (false, false), byp = play (true, true);
        double err = 0; for (size_t i = 0; i < on.l.size(); ++i) err = std::max (err, (double) std::abs (on.l[i] - off.l[i]));
        check (err == 0.0, "gain match leaves the processed signal bit-exact", err);
        const size_t s0 = (size_t) sr * 12, s1 = on.l.size();
        const double diff = sm::gainToDb (rms (byp.l, s0, s1) / rms (on.l, s0, s1));
        check (std::abs (diff) < 0.3, "bypass is level-matched (dB)", diff);
    }

    std::printf (failures ? "\n%d FAILURE(S)\n" : "\nall good\n", failures);
    return failures ? 1 : 0;
}
