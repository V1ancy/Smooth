// Smooth - pre-limiter peak smoother (Dietcoke audio)
//
// Signal flow, per sample (stereo):
//   phase rotation (fixed all-pass network, automatic like the Gyraf G21)
//   -> tilted-threshold soft clip, 4x oversampled, in correction form:
//        y = x + W^-1( clip_T(W x) - W x )
//      W is the threshold weighting (white / pink / red tilt). When nothing is clipped the correction is
//      exactly zero, so the dry path is never filtered.
//      Detection low cut: Linkwitz-Riley 2nd-order split placed before the clipper. Only the high band is
//      clipped, the low band is added back. Low and high sum to a first-order all-pass, and the dry path goes
//      through that same all-pass, so the correction stays in phase with the sound it corrects: what is under
//      the cut is really left alone. (Up to 1.7 the correction was phase-shifted against the dry path around
//      the cut, which distorted the low end instead of protecting it.) With the cut off, nothing is added.
//   -> output gain (trim). Gain match never touches the processed signal: it lowers the bypassed one.
//
// Fixed threshold (Smooth, in dB below 0 dBFS), like the G21: only the passages that reach it are clipped.
// The phase rotation is always on (like the G21), so even at Off the waveform is rotated. No user time constants.
#pragma once

#include <algorithm>
#include <array>
#include <initializer_list>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace sm
{
constexpr double pi = 3.14159265358979323846;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1e-12)); }

// ---------------------------------------------------------------- filters
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    inline double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    // exact inverse (only for minimum-phase sections: shelves)
    void setInverseOf (const Biquad& q) { set (1.0, q.a1, q.a2, q.b0, q.b1, q.b2); }

    double magnitude (double f, double sr) const
    {
        const double w = 2 * pi * f / sr;
        const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
        const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
        const double dr = 1 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    }

    static Biquad lowpass (double f, double q, double sr)
    {
        Biquad b; const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        b.set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); return b;
    }
    static Biquad highpass (double f, double q, double sr)
    {
        Biquad b; const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        b.set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); return b;
    }
    static Biquad bandpass (double f, double q, double sr)
    {
        Biquad b; const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        b.set (al, 0, -al, 1 + al, -2 * c, 1 - al); return b;
    }
    static Biquad allpass (double f, double q, double sr)
    {
        Biquad b; const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        b.set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); return b;
    }
    static Biquad peaking (double f, double q, double db, double sr)
    {
        Biquad b; const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
        b.set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); return b;
    }
    static Biquad lowShelf (double f, double db, double sr)
    {
        Biquad b; const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w);
        const double al = std::sin (w) / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        b.set (A * ((A + 1) - (A - 1) * c + sA), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sA),
               (A + 1) + (A - 1) * c + sA, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sA);
        return b;
    }
    static Biquad highShelf (double f, double db, double sr)
    {
        Biquad b; const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w);
        const double al = std::sin (w) / 2 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
        b.set (A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
               (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
        return b;
    }
};

struct FirstOrder
{
    double b0 = 1, b1 = 0, a1 = 0, z = 0;
    inline double process (double x)
    {
        const double y = b0 * x + z;
        z = b1 * x - a1 * y;
        return y;
    }
    double magnitude (double f, double sr) const
    {
        const double w = 2 * pi * f / sr, cr = std::cos (w), ci = -std::sin (w);
        const double nr = b0 + b1 * cr, ni = b1 * ci, dr = 1 + a1 * cr, di = a1 * ci;
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    }
};

// Threshold weighting W (or its exact inverse): a rising tilt that lowers the clip threshold towards the
// highs (pink: -3 dB/oct, red: -5 dB/oct). Unity in the low end.
struct Weighting
{
    static constexpr int maxSections = 8;
    FirstOrder tilt[maxSections];
    int nTilt = 0;

    inline double process (double x)
    {
        for (int i = 0; i < nTilt; ++i) x = tilt[i].process (x);
        return x;
    }

    // keeps filter states, only replaces coefficients
    void design (double sr, double slopeDbPerOct, bool inverse)
    {
        int n = 0;
        if (slopeDbPerOct > 0.01)
        {
            // one first-order section per octave from 500 Hz to ~4 kHz:
            // zero at f, pole at f * 10^(slope/20) -> average slope = slope dB/oct
            const double K = 2.0 * sr, ratio = dbToGain (slopeDbPerOct);
            for (double f = 500.0; f < 3000.0 && n < maxSections; f *= 2.0, ++n)
            {
                const double fz = f, fp = std::min (f * ratio, 0.45 * sr);
                const double wz = K * std::tan (pi * fz / sr), wp = K * std::tan (pi * fp / sr);
                // H(s) = (s + wz) / (s + wp) * (wp / wz)  (unity at DC, rising)
                const double B0 = K + wz, B1 = -K + wz, A0 = K + wp, A1 = -K + wp, g = wp / wz;
                auto& t = tilt[n];
                if (! inverse) { t.b0 = g * B0 / A0; t.b1 = g * B1 / A0; t.a1 = A1 / A0; }
                else           { t.b0 = A0 / (g * B0); t.b1 = A1 / (g * B0); t.a1 = B1 / B0; }
            }
        }
        for (int i = n; i < maxSections; ++i) tilt[i].z = 0;
        nTilt = n;
    }
};

// ---------------------------------------------------------------- 4x oversampling: two half-band stages
// Used in correction form only: what goes up and down is a clip residual, never the music itself.
inline double kaiserBessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }

// one x2 half-band stage (linear phase). Every other coefficient is zero, which halves the work.
template <int N>
struct HalfBand
{
    static_assert ((N - 3) % 4 == 0, "half-band length must be 4k + 3");
    static constexpr int centre = (N - 1) / 2;
    static constexpr int hist = 64;                 // power of two >= N
    std::array<double, N> h {};
    // polyphase branches for up-sampling: branch p uses h[p + 2k]
    std::vector<std::pair<int, double>> br[2];
    double l1 = 1.0;
    double xb[2 * hist] {};   int xp = 0;     // input history for up-sampling (written twice)
    double vb[2 * hist] {};   int vp = 0;     // input history for down-sampling

    explicit HalfBand (double beta)
    {
        double sum = 0;
        for (int i = 0; i < N; ++i)
        {
            const double m = i - centre;
            const double sinc = m == 0 ? 0.5 : std::sin (pi * 0.5 * m) / (pi * m);
            const double r = m / (double) centre;
            h[(size_t) i] = sinc * kaiserBessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / kaiserBessel0 (beta);
            if (m != 0 && ((int) std::abs (m)) % 2 == 0) h[(size_t) i] = 0.0;   // exact zeros
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        l1 = 0;
        for (int p = 0; p < 2; ++p)
        {
            double a = 0;
            for (int k = 0; p + 2 * k < N; ++k)
                if (h[(size_t) (p + 2 * k)] != 0.0) { br[p].push_back ({ k, 2.0 * h[(size_t) (p + 2 * k)] }); a += std::abs (2.0 * h[(size_t) (p + 2 * k)]); }
            l1 = std::max (l1, a);
        }
    }

    void reset() { std::fill (std::begin (xb), std::end (xb), 0.0); std::fill (std::begin (vb), std::end (vb), 0.0); xp = vp = 0; }

    inline void push (double x) { xp = (xp + 1) & (hist - 1); xb[xp] = x; xb[xp + hist] = x; }
    // two outputs for the last pushed input
    inline void up (double* o2) const
    {
        const double* w = xb + xp + hist;   // w[-k] = x[n - k]
        for (int p = 0; p < 2; ++p)
        {
            double s = 0;
            for (const auto& c : br[p]) s += c.second * w[-c.first];
            o2[p] = s;
        }
    }
    // two inputs in, one output (aligned on the first of the two)
    inline double down (double v0, double v1)
    {
        vp = (vp + 1) & (hist - 1); vb[vp] = v0; vb[vp + hist] = v0;
        const int first = vp;
        vp = (vp + 1) & (hist - 1); vb[vp] = v1; vb[vp + hist] = v1;
        const double* w = vb + first + hist;
        double s = h[centre] * w[-centre];
        for (int i = (centre & 1) ? 0 : 1; i < N; i += 2) s += h[(size_t) i] * w[-i];   // non-zero taps: parity opposite to the centre
        return s;
    }
    inline void downSilent() { for (int k = 0; k < 2; ++k) { vp = (vp + 1) & (hist - 1); vb[vp] = 0; vb[vp + hist] = 0; } }
};

struct Oversampler4
{
    static constexpr int latencyBase = 32;     // up + down, base-rate samples
    HalfBand<55> s1 { 7.86 };                  // base <-> 2x, steep
    HalfBand<19> s2 { 7.86 };                  // 2x <-> 4x, relaxed
    double l1 = 1.0;
    int zeroRun = 1 << 20, loud = 0;
    double pad[2] {};                          // 2 samples at 4x make the round trip an integer number of base samples
    double u2[2] {};                           // 2x values of the current base sample

    Oversampler4() { l1 = s1.l1 * s2.l1 * 1.0001; }

    void reset() { s1.reset(); s2.reset(); zeroRun = 1 << 20; loud = 0; pad[0] = pad[1] = 0; u2[0] = u2[1] = 0; }

    // Feeds one base sample and tells whether the clip residual can be non-zero over the window that the
    // oversampled values depend on (otherwise the residual is exactly zero and nothing needs computing).
    inline bool feed (double x, double clipStart)
    {
        s1.push (x);
        s1.up (u2);                 // cheap, keeps the 2x history complete
        s2.push (u2[0]);
        s2.push (u2[1]);
        if (std::abs (x) * l1 >= clipStart) loud = 40;
        else if (loud > 0) --loud;
        return loud > 0;
    }

    // after feed(): the 4 oversampled values of the current base sample
    inline void upFromHistory (double* out4)
    {
        // s2 history holds ..., u2[0], u2[1]; outputs for u2[0] need the history one step back
        const int saved = s2.xp;
        s2.xp = (s2.xp - 1) & (HalfBand<19>::hist - 1);
        s2.up (out4);
        s2.xp = saved;
        s2.up (out4 + 2);
    }

    inline void up (double x, double* out4) { feed (x, 1e30); upFromHistory (out4); }

    inline double down (const double* in4)
    {
        // 2-sample delay at 4x
        const double d0 = pad[0], d1 = pad[1];
        double a0, a1, a2, a3;
        a0 = d0; a1 = d1; a2 = in4[0]; a3 = in4[1];
        pad[0] = in4[2]; pad[1] = in4[3];
        for (int p = 0; p < 4; ++p) zeroRun = in4[p] == 0.0 ? zeroRun + 1 : 0;
        const double v0 = s2.down (a0, a1), v1 = s2.down (a2, a3);
        return s1.down (v0, v1);
    }

    inline double downZeros()
    {
        static const double z[4] = { 0, 0, 0, 0 };
        if (zeroRun > 100) { s2.downSilent(); s2.downSilent(); s1.downSilent(); pad[0] = pad[1] = 0; return 0.0; }
        return down (z);
    }
};

// ---------------------------------------------------------------- small helpers
struct Delay
{
    std::vector<double> buf; int pos = 0, len = 0;
    void setup (int samples) { len = std::max (samples, 0); buf.assign ((size_t) len + 1, 0.0); pos = 0; }
    inline double process (double x)
    {
        if (len == 0) return x;
        buf[(size_t) pos] = x;
        pos = pos + 1 > len ? 0 : pos + 1;
        return buf[(size_t) pos];
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }
};

inline double onePoleCoef (double ms, double sr) { return ms <= 0 ? 0.0 : std::exp (-1000.0 / (ms * sr)); }

// ---------------------------------------------------------------- diode ladder (Doux, Rond)
// Static model of a passive diode clipper like the G21's: a series resistor (1 kOhm) feeding antiparallel
// pairs of diodes, each pair with its own series resistor, so the diode types come in one after the other.
// Each branch is solved exactly with the Lambert W function (diode + series resistor), the input voltage is
// then explicit in the output voltage, and the curve is tabulated once and inverted. SPICE parameters from
// datasheets: germanium 1N34A-type (Is 200 nA, n 1.3), Schottky (Is 50 nA, n 1.05), silicon 1N4148
// (Is 2.52 nA, n 1.752). The linear part (the diodes' small-signal conductance) is normalised out, the curve
// is scaled so that x = 1 is its -1 dB point, and it fades in over one octave below the point where it departs
// from linear by 1e-4, so the quiet passages stay exactly untouched.
//   Doux: germanium (150 Ohm) > Schottky (60 Ohm) > silicon (10 Ohm), the G21-like ladder
//   Rond: germanium (400 Ohm) + two germanium in series (150 Ohm), the softest
// The scale (0.886 / 0.754 of the threshold) was calibrated on a loud master so that, at the same setting,
// the diodes remove as much as the former Doux / Rond knee curves did.
class DiodeLadder
{
public:
    static constexpr int tabN = 16384;
    static constexpr double tabXmax = 40.0;
    struct Branch { double Is, n, r; };

    explicit DiodeLadder (std::initializer_list<Branch> branches, double scaleToThreshold)
        : scale (scaleToThreshold)
    {
        const double Vt = 0.02585, R = 1000.0, vmax = 3.0;
        const int N = 200000;
        std::vector<Branch> br (branches);
        double g = 0;
        for (auto& b : br) g += b.Is / (b.n * Vt);
        const double g0 = 1.0 / (1.0 + R * g);                       // small-signal gain, normalised out
        std::vector<double> vin ((size_t) N), y ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double v = vmax * i / (N - 1);
            double I = 0;
            for (auto& b : br) I += branchCurrent (v, b.Is, b.n * Vt, b.r);
            vin[(size_t) i] = v + R * I;
            y[(size_t) i] = v / g0;
        }
        // -1 dB point
        double v1 = vin[1];
        for (int i = 1; i < N; ++i) if (y[(size_t) i] < vin[(size_t) i] * 0.8912509381337456) { v1 = vin[(size_t) i]; break; }
        // resample on a uniform grid of x = vin / v1 (vin is monotonic)
        int j = 0;
        for (int k = 0; k < tabN; ++k)
        {
            const double x = tabXmax * k / (tabN - 1), target = x * v1;
            while (j < N - 2 && vin[(size_t) j + 1] < target) ++j;
            const double f = (target - vin[(size_t) j]) / std::max (1e-30, vin[(size_t) j + 1] - vin[(size_t) j]);
            tab[k] = (y[(size_t) j] + std::clamp (f, 0.0, 1.0) * (y[(size_t) j + 1] - y[(size_t) j])) / v1;
        }
        const double dx = tabXmax / (tabN - 1);
        int i = 1; while (i < tabN - 1 && std::abs (tab[i] - i * dx) / (i * dx) < 1e-4) ++i;
        onset = i * dx;
    }

    // u: signal, T: Smooth threshold
    double clip (double u, double T) const
    {
        const double S = T * scale, m = std::abs (u) / S;
        if (m <= 0.5 * onset) return u;
        double y = lookup (m);
        if (m < onset) { const double w = (m - 0.5 * onset) / (0.5 * onset), s = w * w * (3 - 2 * w); y = m + s * (y - m); }
        return u < 0 ? -y * S : y * S;
    }
    double gate (double T) const { return T * scale * 0.5 * onset; }   // below this the curve is the identity

private:
    double tab[tabN] {};
    double onset = 1, scale = 1;

    double lookup (double x) const
    {
        const double dx = tabXmax / (tabN - 1), p = x / dx;
        const int i = (int) p;
        if (i >= tabN - 1) return tab[tabN - 1] + (x - tabXmax) * (tab[tabN - 1] - tab[tabN - 2]) / dx;
        return tab[i] + (p - i) * (tab[i + 1] - tab[i]);
    }
    // W(e^y) for real y, Newton on w + ln w = y
    static double lambertWexp (double y)
    {
        double w = y > 1 ? y - std::log (y) : std::exp (y);
        for (int it = 0; it < 50; ++it)
        {
            const double f = w + std::log (w) - y, dw = f / (1 + 1 / w);
            w = std::max (w - dw, 1e-300);
            if (std::abs (dw) < 1e-14 * w) break;
        }
        return w;
    }
    // one diode (one direction) with series resistor r: v = a ln (I / Is + 1) + r I
    static double branchCurrent (double v, double Is, double a, double r)
    {
        const double y = std::log (Is * r / a) + (v + Is * r) / a;
        return (a / r) * lambertWexp (y) - Is;
    }
};

inline const DiodeLadder& diodeCurve (int character)
{
    static const DiodeLadder doux ({ { 2.0e-7, 1.30, 150.0 }, { 5.0e-8, 1.05, 60.0 }, { 2.52e-9, 1.752, 10.0 } }, 0.886);
    static const DiodeLadder rond ({ { 2.0e-7, 1.30, 400.0 }, { 2.0e-7, 2.60, 150.0 } }, 0.754);
    return character == 3 ? rond : doux;
}

// detection low cut positions: 25/35 Hz keep the sub out (G21), 60 Hz leaves the kick and 808 fundamentals
// alone, 100 Hz leaves the whole low end alone (only the body and the top are smoothed)
constexpr int numDetectCut = 5;
inline double detectCutHz (int i) { static const double t[numDetectCut] = { 0, 25, 35, 60, 100 }; return t[std::clamp (i, 0, numDetectCut - 1)]; }

// Linkwitz-Riley 2nd-order split (12 dB/oct). full = all-pass version of the input, high = full minus the low band.
struct LowSplit
{
    FirstOrder lpA, lpB, ap;
    bool on = false;
    void reset() { lpA.z = lpB.z = ap.z = 0; }
    void design (double cutHz, double sr)
    {
        on = cutHz > 0;
        reset();
        if (! on) return;
        const double K = 2 * sr, w = K * std::tan (pi * cutHz / sr), n = 1.0 / (K + w);
        lpA.b0 = lpA.b1 = w * n; lpA.a1 = (w - K) * n;
        lpB = lpA;
        ap.b0 = (K - w) * n; ap.b1 = -1.0; ap.a1 = (w - K) * n;
    }
    inline void process (double x, double& full, double& high)
    {
        if (! on) { full = high = x; return; }
        const double low = lpB.process (lpA.process (x));
        full = ap.process (x);
        high = full + low;
    }
};

// ---------------------------------------------------------------- engine
class Engine
{
public:
    struct Params
    {
        double smooth = 3.0;         // dB below 0 dBFS where peaks start being smoothed (0 = off)
        int character = 2;           // clip curve, like the G21's diode selector: 0 Net, 1 Ferme (knee curves), 2 Doux, 3 Rond (diode ladders)
        int slope = 1;               // threshold tilt, like the G21's Clip Range: 0 White (flat), 1 Pink (-3 dB/oct), 2 Red (-5 dB/oct)
        bool phaseRotation = true;   // always on in the plugin (kept switchable for the tests)
        int detectHpf = 1;           // detection low cut: 0 off, 1 25 Hz, 2 35 Hz, 3 60 Hz, 4 100 Hz (see detectCutHz)
        double outDb = 0.0;
        bool gainMatch = true, delta = false, bypass = false;
    };

    // ---- analysis for the editor (written on the audio thread, read on the GUI thread)
    // Per zone (low < 200 Hz, mid 200 Hz - 3 kHz, high > 3 kHz): how much Smooth shaves off the peaks of
    // that zone, measured on 50 ms windows (dry vs processed, split for the display only, the audio is
    // not split). now = last window (LED), avg = average while it works (~2 s), max = held until reset.
    static constexpr int numZones = 3;
    static constexpr double zoneSplitLo = 200.0, zoneSplitHi = 3000.0;
    std::atomic<float> zoneNowDb[numZones] {}, zoneAvgDb[numZones] {}, zoneMaxDb[numZones] {};
    std::atomic<bool> zoneResetMax { false };
    std::atomic<float> peakRedDb { 0 }, rotationDb { 0 }, clipDb { 0 }, crestOutDb { 0 }, crestInDb { 0 },
                       meterInDb { -100 }, meterOutDb { -100 }, gainMatchDb { 0 }, thresholdDb { 0 };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            for (auto& a : s.ap) a.reset();
            s.xpDelay.setup (Oversampler4::latencyBase);
            s.dryDelay.setup (Oversampler4::latencyBase);
            s.deltaRefDelay.setup (Oversampler4::latencyBase);
            s.osClip.reset();
            s.W = s.Winv = Weighting();
            for (auto& sp : s.split) sp.design (detectCutHz (cur.detectHpf), sr);
        }
        splitCut = cur.detectHpf; splitIdx = 0; splitFade = 1.0;
        gmIn = gmOut = 1e-6; gm = 1.0;
        statN = 0; statDry = statRot = statOut = statOutSq = statDrySq = 0;
        meterIn = meterOut = 0; meterFall = std::pow (10.0, -20.0 / 20.0 / sr);   // -20 dB/s
        for (int c = 0; c < 2; ++c) { zoneIn[c].prepare (sr); zoneRes[c].prepare (sr); }
        diodeCurve (2); diodeCurve (3);   // build the diode tables here, never on the audio thread
        zoneN = 0;
        for (int z = 0; z < numZones; ++z) { zonePkIn[z] = zonePkOut[z] = 0; zoneAvg[z] = zoneMax[z] = 0; zoneNowDb[z] = zoneAvgDb[z] = zoneMaxDb[z] = 0; }
        designed = false;
        fresh = true;
        designFilters();
    }

    int latency() const { return Oversampler4::latencyBase; }   // oversampling only: 32 samples

    void setParams (const Params& p)
    {
        cur = p;
        slopeTarget = slopeDb (cur.slope);
        if (! designed || fresh) { slopeNow = slopeTarget; designFilters(); }
        if (fresh)
        {
            fresh = false;
            for (auto& s : ch) s.split[splitIdx].design (detectCutHz (cur.detectHpf), sr);
            splitCut = cur.detectHpf; splitFade = 1.0;
            outGain = dbToGain (cur.outDb); bypassMix = cur.bypass ? 1.0 : 0.0; rotMix = cur.phaseRotation ? 1.0 : 0.0;
            thr = cur.smooth > 0.01 ? dbToGain (-cur.smooth) : 1e6;
        }
    }

    void process (float* left, float* right, int n)
    {
        float* io[2] = { left, right };
        const bool clipOn = cur.smooth > 0.01;
        const double thrTarget = clipOn ? dbToGain (-cur.smooth) : 1e6;   // fixed threshold, like the G21
        static const double kneeTable[4] = { 0.5, 1.5, 3.5, 7.0 };   // Net / Ferme: dB below the threshold where the curve starts bending
        const double kneeDb = kneeTable[std::clamp (cur.character, 0, 3)];
        const double kneeLin = dbToGain (-kneeDb);
        const DiodeLadder* diode = cur.character >= 2 ? &diodeCurve (cur.character) : nullptr;
        const double outTarget = dbToGain (cur.outDb);
        const double cOut = onePoleCoef (20.0, sr), cMix = onePoleCoef (8.0, sr), cThr = onePoleCoef (30.0, sr);
        const double cGm = onePoleCoef (2500.0, sr);
        const double cSlope = onePoleCoef (40.0 / 16.0, sr);   // applied every 16 samples
        const int zoneLen = std::max (1, (int) (sr * 0.05));
        const double fadeStep = 1.0 / (0.03 * sr);

        // Coupe-bas: a new position starts in the spare split and is cross-faded in over 30 ms, no click
        if (splitFade >= 1.0 && splitCut != cur.detectHpf)
        {
            splitCut = cur.detectHpf;
            splitIdx ^= 1;
            for (auto& s : ch) s.split[splitIdx].design (detectCutHz (splitCut), sr);
            splitFade = 0.0;
        }

        for (int i = 0; i < n; ++i)
        {
            double x[2] = { io[0][i], io[1][i] };
            if (! std::isfinite (x[0])) x[0] = 0;
            if (! std::isfinite (x[1])) x[1] = 0;

            // Pente: the tilt glides over ~40 ms (coefficients refreshed every 16 samples), no click
            if (slopeNow != slopeTarget && (i & 15) == 0)
            {
                slopeNow = glide (slopeNow, slopeTarget, cSlope);
                if (std::abs (slopeNow - slopeTarget) < 0.01) slopeNow = slopeTarget;
                for (auto& st : ch) { st.W.design (sr, slopeNow, false); st.Winv.design (sr, slopeNow, true); }
            }
            outGain = glide (outGain, outTarget, cOut);
            bypassMix = glide (bypassMix, cur.bypass ? 1.0 : 0.0, cMix);
            rotMix = glide (rotMix, cur.phaseRotation ? 1.0 : 0.0, cMix);
            // threshold moves smoothly when the knob turns (log domain)
            if (thr != thrTarget)
            {
                if (thr >= 1e5 || thrTarget >= 1e5) thr = thrTarget;
                else
                {
                    thr = std::exp (std::log (thrTarget) + cThr * (std::log (thr) - std::log (thrTarget)));
                    if (std::abs (thr - thrTarget) < 1e-9) thr = thrTarget;
                }
            }

            // ---- phase rotation
            double xr[2];
            for (int c = 0; c < 2; ++c)
            {
                double a = x[c];
                for (auto& f : ch[c].ap) a = f.process (a);
                xr[c] = x[c] + rotMix * (a - x[c]);
            }

            // ---- detection low cut: high = what the clipper may touch
            double high[2];
            for (int c = 0; c < 2; ++c)
            {
                const double in = xr[c];
                ch[c].split[splitIdx].process (in, xr[c], high[c]);
                if (splitFade < 1.0)
                {
                    double f0, h0;
                    ch[c].split[splitIdx ^ 1].process (in, f0, h0);
                    xr[c] = f0 + splitFade * (xr[c] - f0);
                    high[c] = h0 + splitFade * (high[c] - h0);
                }
            }
            if (splitFade < 1.0) splitFade = std::min (1.0, splitFade + fadeStep);

            double yCore[2], deltaSig[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[c];
                const double v = xr[c];

                // ---- tilted-threshold soft clip, 4x, correction form
                const double d = st.W.process (high[c]);
                double r;
                if (st.osClip.feed (d, clipOn ? (diode ? diode->gate (thr) : thr * kneeLin) : 1e30))
                {
                    double up4[4], r4[4];
                    st.osClip.upFromHistory (up4);
                    if (diode) for (int p = 0; p < 4; ++p) r4[p] = diode->clip (up4[p], thr) - up4[p];
                    else       for (int p = 0; p < 4; ++p) r4[p] = softClip (up4[p], thr, kneeLin) - up4[p];
                    r = st.osClip.down (r4);
                }
                else r = st.osClip.downZeros();
                const double xpD = st.xpDelay.process (v);
                const double rw = st.Winv.process (r);
                yCore[c] = xpD + rw;
                deltaSig[c] = st.deltaRefDelay.process (v) - yCore[c];

                // zones, display only: split what comes in and what is removed, processed zone = in + removed
                if (clipOn)
                {
                    double zi[3], zr[3];
                    zoneIn[c].split (xpD, zi);
                    zoneRes[c].split (rw, zr);
                    for (int z = 0; z < numZones; ++z)
                    {
                        zonePkIn[z] = std::max (zonePkIn[z], std::abs (zi[z]));
                        zonePkOut[z] = std::max (zonePkOut[z], std::abs (zi[z] + zr[z]));
                    }
                }
            }

            // gain match: loudness lost in the processing, taken off the bypassed signal. The processed signal is
            // never moved, so nothing rides the level of the music.
            const double inP = 0.5 * (x[0] * x[0] + x[1] * x[1]), outP = 0.5 * (yCore[0] * yCore[0] + yCore[1] * yCore[1]);
            if (inP > 1e-9)
            {
                gmIn = inP + cGm * (gmIn - inP);
                gmOut = outP + cGm * (gmOut - outP);
            }
            const double gmTarget = cur.gainMatch && clipOn ? std::clamp (std::sqrt (gmIn / std::max (gmOut, 1e-12)), 0.5, 2.0) : 1.0;
            gm = glide (gm, gmTarget, cGm);

            double y[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[c];
                const double y3 = yCore[c] * outGain;
                const double dl = deltaSig[c];
                const double dry = st.dryDelay.process (x[c]);
                const double wet = cur.delta ? dl : y3;
                y[c] = wet + bypassMix * (dry / gm - wet);
                dryOut[c] = dry;
            }

            // ---- analysis (dry and processed are time-aligned here)
            {
                const double dA = std::max (std::abs (dryOut[0]), std::abs (dryOut[1]));
                const double oA = std::max (std::abs (y[0]), std::abs (y[1]));
                const double rA = std::max (std::abs (xr[0]), std::abs (xr[1]));
                const double cA = std::max (std::abs (yCore[0]), std::abs (yCore[1]));
                statDry = std::max (statDry, std::max (std::abs (x[0]), std::abs (x[1])));
                statRot = std::max (statRot, rA);
                statOut = std::max (statOut, cA);
                statDrySq += inP; statOutSq += outP;
                if (++statN >= (int) (sr * 0.35)) publishStats();

                if (++zoneN >= zoneLen) publishZones();

                meterIn = std::max (dA, meterIn * meterFall);
                meterOut = std::max (oA, meterOut * meterFall);
            }

            io[0][i] = (float) y[0];
            io[1][i] = (float) y[1];
        }
        meterInDb = (float) gainToDb (meterIn);
        meterOutDb = (float) gainToDb (meterOut);
        gainMatchDb = (float) gainToDb (gm);
        thresholdDb = (float) gainToDb (std::min (thr, 1e3));
    }

    // display-only 3-way split, each zone its own Linkwitz-Riley 4th-order filter (24 dB/oct):
    // low = LP 200 Hz, mid = HP 200 Hz + LP 3 kHz, high = HP 3 kHz
    struct ZoneSplit
    {
        Biquad f[8];
        void prepare (double fs)
        {
            const double q = std::sqrt (0.5);
            f[0] = f[1] = Biquad::lowpass (zoneSplitLo, q, fs);
            f[2] = f[3] = Biquad::highpass (zoneSplitLo, q, fs);
            f[4] = f[5] = Biquad::lowpass (zoneSplitHi, q, fs);
            f[6] = f[7] = Biquad::highpass (zoneSplitHi, q, fs);
            for (auto& b : f) b.reset();
        }
        void split (double x, double out[3])
        {
            out[0] = f[1].process (f[0].process (x));
            out[1] = f[5].process (f[4].process (f[3].process (f[2].process (x))));
            out[2] = f[7].process (f[6].process (x));
        }
    };

    // one-pole glide that lands exactly on the target (keeps settings bit-exact)
    static inline double glide (double v, double target, double coef)
    {
        v = target + coef * (v - target);
        return std::abs (v - target) < 1e-7 * std::max (1.0, std::abs (target)) ? target : v;
    }

    // soft clip with knee: linear below a = T * knee, then tanh towards T
    static inline double softClip (double u, double T, double knee)
    {
        const double a = T * knee, m = std::abs (u);
        if (m <= a) return u;
        const double span = T - a;
        const double y = a + span * std::tanh ((m - a) / span);
        return u < 0 ? -y : y;
    }

private:
    struct Channel
    {
        // phase rotation: fixed all-pass network, tuned for the best gain on asymmetric material
        // with the least loss on symmetric material and a low-end delay under 8 ms
        Biquad ap[4];
        LowSplit split[2];
        Weighting W, Winv;
        Delay xpDelay, dryDelay, deltaRefDelay;
        Oversampler4 osClip;
    } ch[2];

    void designFilters()
    {
        const double slope = slopeNow;
        static const double apF[4] = { 150.0, 150.0, 700.0, 700.0 };
        for (int c = 0; c < 2; ++c)
        {
            auto& st = ch[c];
            st.W.design (sr, slope, false);
            st.Winv.design (sr, slope, true);
            for (int k = 0; k < 4; ++k) copyCoefs (st.ap[k], Biquad::allpass (apF[k], 0.7, sr));
        }
        designed = true;
    }

    static double slopeDb (int s) { return s == 0 ? 0.0 : s == 1 ? 3.0 : 5.0; }
    static void copyCoefs (Biquad& d, const Biquad& s) { d.b0 = s.b0; d.b1 = s.b1; d.b2 = s.b2; d.a1 = s.a1; d.a2 = s.a2; }

    void publishStats()
    {
        auto smoothTo = [] (std::atomic<float>& a, double v) { a = (float) (0.6 * a.load() + 0.4 * v); };
        const double dryRms = std::sqrt (statDrySq / statN), outRms = std::sqrt (statOutSq / statN);
        if (statDry > 1e-5)
        {
            const double rot = std::max (0.0, gainToDb (statDry) - gainToDb (statRot));
            const double tot = std::max (0.0, gainToDb (statDry) - gainToDb (statOut));
            smoothTo (rotationDb, rot);
            smoothTo (peakRedDb, tot);
            smoothTo (clipDb, std::max (0.0, tot - rot));
            smoothTo (crestOutDb, gainToDb (statOut) - gainToDb (std::max (outRms, 1e-9)));
            smoothTo (crestInDb, gainToDb (statDry) - gainToDb (std::max (dryRms, 1e-9)));
        }
        statN = 0; statDry = statRot = statOut = statOutSq = statDrySq = 0;
    }

    void publishZones()
    {
        if (zoneResetMax.exchange (false)) for (auto& m : zoneMax) m = 0;
        const double loudest = std::max ({ zonePkIn[0], zonePkIn[1], zonePkIn[2] });
        for (int z = 0; z < numZones; ++z)
        {
            // a zone only counts when it carries real signal: above -60 dBFS and no more than 20 dB under the
            // loudest zone (filter leakage from a neighbour never lights it)
            const double red = (zonePkIn[z] > 1e-3 && zonePkIn[z] > 0.1 * loudest) ? std::max (0.0, gainToDb (zonePkIn[z]) - gainToDb (std::max (zonePkOut[z], 1e-9))) : 0.0;
            if (red > 0.05) zoneAvg[z] += 0.025 * (red - zoneAvg[z]);   // ~2 s while it works
            else zoneAvg[z] *= 0.995;                                    // fades out (~7 s) when it stops
            zoneMax[z] = std::max (zoneMax[z], red);
            zoneNowDb[z] = (float) red; zoneAvgDb[z] = (float) zoneAvg[z]; zoneMaxDb[z] = (float) zoneMax[z];
            zonePkIn[z] = zonePkOut[z] = 0;
        }
        zoneN = 0;
    }

    Params cur;
    bool designed = false, fresh = true;
    double sr = 48000.0;
    double thr = 1e6, slopeNow = 3.0, slopeTarget = 3.0;
    double gmIn = 1e-6, gmOut = 1e-6, gm = 1.0, outGain = 1.0, bypassMix = 0.0, rotMix = 1.0;
    double dryOut[2] {};
    int splitCut = 1, splitIdx = 0; double splitFade = 1.0;

    int statN = 0; double statDry = 0, statRot = 0, statOut = 0, statOutSq = 0, statDrySq = 0;
    ZoneSplit zoneIn[2], zoneRes[2];
    int zoneN = 0;
    double zonePkIn[numZones] {}, zonePkOut[numZones] {}, zoneAvg[numZones] {}, zoneMax[numZones] {};
    double meterIn = 0, meterOut = 0, meterFall = 0.99985;
};
} // namespace sm
