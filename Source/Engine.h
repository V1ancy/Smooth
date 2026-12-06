// Smooth - pre-limiter peak smoother (Dietcoke audio)
//
// Signal flow, per sample (stereo):
//   phase rotation (all-pass chain, automatic like the Gyraf G21)
//   -> LOW band control: band-limited lookahead gain (smooth, cycle-length ramps, no IMD)
//      + Tight (shortens the low tail, keeps the attack) + dynamic resonance bells (filter-bank detection)
//   -> tilted-threshold soft clip, 4x oversampled, in correction form:
//        y = x + W^-1( clip_T(W x) - W x )
//      W is the threshold weighting (linear / pink / red tilt + LOW/MID/HIGH offsets). When nothing is
//      clipped the correction is exactly zero, so the dry path is never filtered.
//   -> output gain, gain match, ceiling (4x oversampled, correction form too)
//
// The threshold follows the programme (slow RMS and peak references), so the same Smooth setting
// behaves the same on a bus or on the master. No user time constants.
#pragma once

#include <algorithm>
#include <array>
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

// Threshold weighting W (or its exact inverse): gain * low shelf * high shelf * tilt sections.
// A rising tilt lowers the clip threshold towards the highs (pink: -3 dB/oct, red: -5 dB/oct).
struct Weighting
{
    static constexpr int maxSections = 8;
    double gain = 1.0;
    Biquad lowShelf, highShelf;
    FirstOrder tilt[maxSections];
    int nTilt = 0;

    inline double process (double x)
    {
        double y = lowShelf.process (x * gain);
        y = highShelf.process (y);
        for (int i = 0; i < nTilt; ++i) y = tilt[i].process (y);
        return y;
    }

    double magnitude (double f, double sr) const
    {
        double m = gain * lowShelf.magnitude (f, sr) * highShelf.magnitude (f, sr);
        for (int i = 0; i < nTilt; ++i) m *= tilt[i].magnitude (f, sr);
        return m;
    }

    // keeps filter states, only replaces coefficients
    void design (double sr, double slopeDbPerOct, double lowFreq, double offLowDb, double offMidDb, double offHighDb, bool inverse)
    {
        // a threshold raised by +x dB in a band means the weighting is -x dB there
        const double sign = inverse ? 1.0 : -1.0;
        gain = dbToGain (sign * offMidDb);
        Biquad ls = Biquad::lowShelf (lowFreq, sign * (offLowDb - offMidDb), sr);
        Biquad hs = Biquad::highShelf (4000.0, sign * (offHighDb - offMidDb), sr);
        // the shelves are designed with +/-dB, which already makes them exact inverses of each other up to
        // numerical precision; swapping coefficients makes the inverse exact
        if (inverse)
        {
            Biquad lsF = Biquad::lowShelf (lowFreq, -(offLowDb - offMidDb), sr);
            Biquad hsF = Biquad::highShelf (4000.0, -(offHighDb - offMidDb), sr);
            ls.setInverseOf (lsF); hs.setInverseOf (hsF);
        }
        copyCoefs (lowShelf, ls); copyCoefs (highShelf, hs);

        int n = 0;
        if (slopeDbPerOct > 0.01)
        {
            // one first-order section per octave from 250 Hz to ~7 kHz:
            // zero at f, pole at f * 10^(slope/20) -> average slope = slope dB/oct.
            // Unity in the low end: the programme threshold applies as is to the lows and drops towards the highs.
            const double K = 2.0 * sr, ratio = dbToGain (slopeDbPerOct);
            for (double f = 250.0; f < 5000.0 && n < maxSections; f *= 2.0, ++n)
            {
                const double fz = f, fp = std::min (f * ratio, 0.45 * sr);
                const double wz = K * std::tan (pi * fz / sr), wp = K * std::tan (pi * fp / sr);
                // H(s) = (s + wz) / (s + wp) * (wp / wz)  (unity at DC, rising)
                double B0 = K + wz, B1 = -K + wz, A0 = K + wp, A1 = -K + wp;
                const double g = wp / wz;
                FirstOrder s;
                if (! inverse) { s.b0 = g * B0 / A0; s.b1 = g * B1 / A0; s.a1 = A1 / A0; }
                else           { s.b0 = A0 / (g * B0); s.b1 = A1 / (g * B0); s.a1 = B1 / B0; }
                tilt[n].b0 = s.b0; tilt[n].b1 = s.b1; tilt[n].a1 = s.a1;
            }
        }
        for (int i = n; i < maxSections; ++i) tilt[i].z = 0;
        nTilt = n;
    }

private:
    static void copyCoefs (Biquad& d, const Biquad& s) { d.b0 = s.b0; d.b1 = s.b1; d.b2 = s.b2; d.a1 = s.a1; d.a2 = s.a2; }
};

// ---------------------------------------------------------------- 4x oversampling (linear phase, polyphase)
// Used in correction form only: the stream that goes up and down is a clip residual, never the music itself.
struct Oversampler4
{
    static constexpr int taps = 129, latencyBase = (taps - 1) / 4;   // 32 base-rate samples, up + down
    static constexpr int ph = 33;                                     // taps per polyphase branch (padded)
    std::array<double, taps> h {};
    alignas (32) double hp[4][ph] {};          // polyphase branches, reversed (oldest first)
    alignas (32) double xBuf[2 * 64] {};       // base-rate history, written twice -> contiguous windows
    alignas (32) double vBuf[2 * 256] {};      // oversampled residual history, same trick
    int xPos = 0, vPos = 0;

    Oversampler4()
    {
        // Kaiser-windowed sinc, cutoff 0.45 x base rate (0.1125 cycles per oversampled sample)
        const double fc = 0.45 / 4.0, beta = 8.0;
        auto bessel0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            const double m = i - (taps - 1) / 2.0;
            const double sinc = m == 0 ? 2 * fc : std::sin (2 * pi * fc * m) / (pi * m);
            const double r = m / ((taps - 1) / 2.0);
            h[(size_t) i] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel0 (beta);
            sum += h[(size_t) i];
        }
        for (auto& v : h) v /= sum;
        l1 = 0;
        for (int p = 0; p < 4; ++p)
        {
            double a = 0;
            for (int k = 0; k < ph; ++k)
            {
                const int i = p + 4 * k;
                const double c = i < taps ? 4.0 * h[(size_t) i] : 0.0;
                hp[p][ph - 1 - k] = c;      // window index ph-1 is the newest sample
                a += std::abs (c);
            }
            l1 = std::max (l1, a);
        }
        l1 *= 1.0001;
    }

    // worst-case gain from base-rate samples to any oversampled value
    double l1 = 1.0;
    int zeroRun = 1 << 20, loud = 0;

    void reset()
    {
        std::fill (std::begin (xBuf), std::end (xBuf), 0.0);
        std::fill (std::begin (vBuf), std::end (vBuf), 0.0);
        xPos = vPos = 0; zeroRun = 1 << 20; loud = 0;
    }

    static inline double dot (const double* a, const double* b, int n)
    {
        double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
        int i = 0;
        for (; i + 4 <= n; i += 4) { s0 += a[i] * b[i]; s1 += a[i + 1] * b[i + 1]; s2 += a[i + 2] * b[i + 2]; s3 += a[i + 3] * b[i + 3]; }
        for (; i < n; ++i) s0 += a[i] * b[i];
        return (s0 + s1) + (s2 + s3);
    }

    // Feeds one base sample and tells whether the clip residual can be non-zero over the window that the
    // oversampled values depend on (otherwise the residual is exactly zero and nothing needs computing).
    inline bool feed (double x, double clipStart)
    {
        xPos = (xPos + 1) & 63;
        xBuf[xPos] = x; xBuf[xPos + 64] = x;
        if (std::abs (x) * l1 >= clipStart) loud = ph + 1;
        else if (loud > 0) --loud;
        return loud > 0;
    }

    // after feed(): the 4 oversampled values of the current base sample
    inline void upFromHistory (double* out4) const
    {
        // newest sample at xBuf[xPos + 64]; window of ph samples ending there
        const double* w = xBuf + xPos + 64 - (ph - 1);
        for (int p = 0; p < 4; ++p) out4[p] = dot (hp[p], w, ph);
    }

    // used by the tests: plain up-sampling
    inline void up (double x, double* out4) { feed (x, 1e30); upFromHistory (out4); }

    // residual is zero: cheap path
    inline double downZeros()
    {
        static const double z[4] = { 0, 0, 0, 0 };
        if (zeroRun > taps + 4)
        {
            for (int p = 0; p < 4; ++p) { vPos = (vPos + 1) & 255; vBuf[vPos] = 0; vBuf[vPos + 256] = 0; }
            return 0.0;
        }
        return down (z);
    }

    // 4 oversampled values in -> 1 base sample out (the value at the first of the 4)
    inline double down (const double* in4)
    {
        int first = 0;
        for (int p = 0; p < 4; ++p)
        {
            vPos = (vPos + 1) & 255;
            vBuf[vPos] = in4[p]; vBuf[vPos + 256] = in4[p];
            if (p == 0) first = vPos;
            zeroRun = in4[p] == 0.0 ? zeroRun + 1 : 0;
        }
        // h is symmetric: window of taps samples ending at 'first'
        return dot (h.data(), vBuf + first + 256 - (taps - 1), taps);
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

// sliding window minimum (monotonic queue)
struct SlidingMin
{
    std::vector<double> val; std::vector<long long> idx; int head = 0, tail = 0, cap = 0, win = 1; long long n = 0;
    void setup (int window) { win = std::max (1, window); cap = win + 2; val.assign ((size_t) cap, 0); idx.assign ((size_t) cap, 0); head = tail = 0; n = 0; }
    inline double process (double x)
    {
        while (tail != head && val[(size_t) ((tail - 1 + cap) % cap)] >= x) tail = (tail - 1 + cap) % cap;
        val[(size_t) tail] = x; idx[(size_t) tail] = n; tail = (tail + 1) % cap;
        while (idx[(size_t) head] <= n - win) head = (head + 1) % cap;
        ++n;
        return val[(size_t) head];
    }
};

struct BoxFilter
{
    std::vector<double> buf; int pos = 0, len = 1; double sum = 0; int count = 0;
    void setup (int length, double init) { len = std::max (1, length); buf.assign ((size_t) len, init); sum = init * len; pos = 0; count = 0; }
    inline double process (double x)
    {
        sum += x - buf[(size_t) pos];
        buf[(size_t) pos] = x;
        if (++pos == len) pos = 0;
        if (++count >= 4096) { count = 0; sum = 0; for (double v : buf) sum += v; }   // no drift
        return sum / len;
    }
};

inline double onePoleCoef (double ms, double sr) { return ms <= 0 ? 0.0 : std::exp (-1000.0 / (ms * sr)); }

// ---------------------------------------------------------------- engine
class Engine
{
public:
    struct Params
    {
        double smooth = 0.62;        // 0..1
        int mode = 1;                // 0 Clair (linear, firm knee), 1 Equilibre (pink, soft), 2 Rond (red, round)
        double lowDb = 1.5, midDb = 0.0, highDb = -1.0;   // per-band threshold offsets
        double tight = 0.45;         // 0..1, LOW band
        bool phaseRotation = true;
        int detectHpf = 1;           // 0 off, 1 30 Hz, 2 60 Hz
        double ceilingDb = -1.0;     // >= 0 means off
        double outDb = 0.0;
        bool gainMatch = true, delta = false, bypass = false, oversampling = true;
    };

    static constexpr double lowFreq = 110.0;   // LOW / MID split, shared by the LOW controller and the weighting
    static constexpr int scopeCols = 560;

    // ---- analysis for the editor (written on the audio thread, read on the GUI thread)
    struct Scope
    {
        float inHi[scopeCols] {}, inLo[scopeCols] {}, outHi[scopeCols] {}, outLo[scopeCols] {}, red[scopeCols] {};
        std::atomic<int> writeCol { 0 };
    } scope;
    std::atomic<float> peakRedDb { 0 }, rotationDb { 0 }, clipDb { 0 }, crestOutDb { 0 }, crestInDb { 0 },
                       meterInDb { -100 }, meterOutDb { -100 }, gainMatchDb { 0 }, lowRedDb { 0 }, thresholdDb { 0 };
    std::atomic<bool> midActive { false }, highActive { false };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        la = std::max (8, (int) std::lround (0.012 * sr));
        la += la & 1;
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            for (int k = 0; k < 3; ++k) s.ap[k].reset();
            s.lp1 = Biquad::lowpass (lowFreq, std::sqrt (0.5), sr);
            s.lp2 = s.lp1;
            s.hp1 = Biquad::highpass (lowFreq, std::sqrt (0.5), sr);
            s.hp2 = s.hp1;
            s.xrDelay.setup (la); s.lowDelay.setup (la);
            s.xpDelay.setup (Oversampler4::latencyBase);
            s.yDelay.setup (Oversampler4::latencyBase);
            s.dryDelay.setup (la + 2 * Oversampler4::latencyBase);
            s.deltaRefDelay.setup (Oversampler4::latencyBase);
            s.deltaDelay.setup (Oversampler4::latencyBase);
            s.baseClipDelay.setup (Oversampler4::latencyBase); s.baseCeilDelay.setup (Oversampler4::latencyBase);
            {   // 1st-order high-pass at 4 kHz to split the clip residual into MID / HIGH activity
                const double K = 2 * sr, w = K * std::tan (pi * 4000.0 / sr);
                s.actHp.b0 = K / (K + w); s.actHp.b1 = -K / (K + w); s.actHp.a1 = (w - K) / (K + w); s.actHp.z = 0;
            }
            s.osClip.reset(); s.osCeil.reset();
            s.W = s.Winv = s.Wdet = Weighting();
            s.hpf.reset(); s.hpfDet.reset(); s.hpfDetW.reset();
            for (auto& b : s.bell) b.reset();
        }
        static const double bankF[nBank] = { 32, 40, 50, 63, 80, 100, 125, 160 };
        for (int b = 0; b < nBank; ++b) { bank[b] = Biquad::bandpass (bankF[b], 4.3, sr); bankPow[b] = 0; }
        for (auto& sl : slot) sl = BellSlot();
        bellCounter = 0;

        pkMaxWin.setup (la); pkWWin.setup (la); peakHoldW = 0;
        lowMin.setup (la);
        box1.setup (la / 2, 1.0); box2.setup (la / 2, 1.0);
        rmsRef = 0; warmup = (int) (0.4 * sr); peakHold = 0; thr = 1.0;
        gRel = 1.0; envF = envS = 0; tightDb = 0;
        gmIn = gmOut = 1e-6; gm = 1.0; lowMix = 0.0; outGain = 1.0; bypassMix = cur.bypass ? 1.0 : 0.0; rotMix = cur.phaseRotation ? 1.0 : 0.0;
        statN = 0; statDry = statRot = statOut = statOutSq = statDrySq = 0; colN = 0; colInHi = colInLo = colOutHi = colOutLo = 0;
        meterIn = meterOut = 0; meterFall = std::pow (10.0, -20.0 / 20.0 / sr);   // -20 dB/s
        scope.writeCol = 0;
        for (int i = 0; i < scopeCols; ++i) scope.inHi[i] = scope.inLo[i] = scope.outHi[i] = scope.outLo[i] = scope.red[i] = 0;
        designed = false;
        fresh = true;
        designFilters();
    }

    int latency() const { return la + 2 * Oversampler4::latencyBase; }

    void setParams (const Params& p)
    {
        const bool redesign = ! designed || p.mode != cur.mode || p.lowDb != cur.lowDb || p.midDb != cur.midDb
                              || p.highDb != cur.highDb || p.detectHpf != cur.detectHpf;
        cur = p;
        if (redesign) designFilters();
        if (fresh)
        {
            fresh = false;
            outGain = dbToGain (cur.outDb); lowMix = cur.smooth > 0.001 ? 1.0 : 0.0; bypassMix = cur.bypass ? 1.0 : 0.0; rotMix = cur.phaseRotation ? 1.0 : 0.0;
        }
    }

    void process (float* left, float* right, int n)
    {
        float* io[2] = { left, right };
        const double s = std::clamp (cur.smooth, 0.0, 1.0);
        const bool clipOn = s > 0.001;
        const double crestDb = 17.0 - 10.0 * s;            // programme-relative threshold
        const double depthDb = 1.0 + 5.0 * s;              // never more than this below the peaks
        const double tightEff = cur.tight * std::clamp (s / 0.25, 0.0, 1.0);
        constexpr double ln10over20 = 2.302585092994046 / 20.0;
        const double kneeDb = cur.mode == 0 ? 1.0 : cur.mode == 1 ? 3.0 : 6.0;
        const double kneeLin = dbToGain (-kneeDb);
        const double ceilLin = cur.ceilingDb >= -0.001 ? 0.0 : dbToGain (cur.ceilingDb);
        const double outTarget = dbToGain (cur.outDb), ceilKnee = dbToGain (-0.5);
        const double cOut = onePoleCoef (20.0, sr), cMix = onePoleCoef (8.0, sr);
        const double cRms = onePoleCoef (1500.0, sr), cRmsFast = onePoleCoef (60.0, sr);
        const double peakRel = std::pow (10.0, -10.0 / 20.0 / sr);      // -10 dB/s
        const double cThr = onePoleCoef (3.0, sr);
        const double gRelCoef = onePoleCoef (140.0, sr);
        const double cFa = onePoleCoef (5.0, sr), cFr = onePoleCoef (30.0, sr), cSa = onePoleCoef (40.0, sr), cSr = onePoleCoef (800.0, sr);
        const double cTight = onePoleCoef (20.0, sr), cTightUp = onePoleCoef (3.0, sr);
        const double cGm = onePoleCoef (2500.0, sr);
        const int colLen = std::max (1, (int) (sr * 4.0 / scopeCols));

        for (int i = 0; i < n; ++i)
        {
            double x[2] = { io[0][i], io[1][i] };
            if (! std::isfinite (x[0])) x[0] = 0;
            if (! std::isfinite (x[1])) x[1] = 0;

            outGain = glide (outGain, outTarget, cOut);
            bypassMix = glide (bypassMix, cur.bypass ? 1.0 : 0.0, cMix);
            rotMix = glide (rotMix, cur.phaseRotation ? 1.0 : 0.0, cMix);
            lowMix = glide (lowMix, clipOn ? 1.0 : 0.0, cMix);

            // ---- phase rotation + detection / reference + low band
            double xr[2], xa[2], dd[2], ddW[2], L[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[c];
                double a = x[c];
                for (int k = 0; k < 3; ++k) a = st.ap[k].process (a);
                xr[c] = x[c] + rotMix * (a - x[c]);
                dd[c] = st.hpfDet.process (xr[c]);                              // programme reference (raw)
                ddW[c] = st.hpfDetW.process (st.Wdet.process (xr[c]));          // weighted, for the depth guard
                // Linkwitz-Riley split: L + H is an all-pass of xr, so L is exactly in phase with the
                // low end of xa and the LOW gain below acts like a true band gain (no phase smear)
                L[c] = st.lp2.process (st.lp1.process (xr[c]));
                const double H = st.hp2.process (st.hp1.process (xr[c]));
                xa[c] = xr[c] + lowMix * (L[c] + H - xr[c]);
            }

            // programme references (stereo linked)
            const double ms = 0.5 * (dd[0] * dd[0] + dd[1] * dd[1]);
            if (ms > 1e-8)
            {
                const double cr = warmup > 0 ? cRmsFast : cRms;
                rmsRef = ms + cr * (rmsRef - ms);
            }
            if (warmup > 0) --warmup;
            const double pk = pkMaxWin.process (-std::max (std::abs (dd[0]), std::abs (dd[1])));   // sliding max via min of negatives
            peakHold = std::max (-pk, peakHold * peakRel);
            const double pkW = -pkWWin.process (-std::max (std::abs (ddW[0]), std::abs (ddW[1])));
            peakHoldW = std::max (pkW, peakHoldW * peakRel);
            double thrTarget = 1e6;
            if (clipOn && rmsRef > 1e-8)
                thrTarget = std::max ({ std::sqrt (rmsRef) * dbToGain (crestDb), peakHold * dbToGain (-depthDb),
                                        peakHoldW * dbToGain (-depthDb - 6.0) });   // highs: never clipped deeper than this
            thrTarget = std::min (thrTarget, 1e6);
            // log-domain smoothing, rises before the delayed peak arrives (sliding max covers the lookahead)
            thr = std::exp (std::log (thrTarget) + cThr * (std::log (thr) - std::log (thrTarget)));
            const double thrLow = clipOn ? thr * lowThrScale : 1e6;   // same level the clipper would start at on the lows

            // ---- LOW: required gain (peaks + Tight), sliding min, release, two boxes -> smooth ramps over the lookahead
            const double lm = std::max (std::abs (L[0]), std::abs (L[1]));
            double greq = lm > thrLow ? thrLow / lm : 1.0;

            const double lp = 0.5 * (L[0] * L[0] + L[1] * L[1]);
            envF = lp + (lp > envF ? cFa : cFr) * (envF - lp);
            envS = lp + (lp > envS ? cSa : cSr) * (envS - lp);
            double tTarget = 0;
            if (tightEff > 0 && envS > 1e-10)
            {
                const double ratioDb = 10.0 * std::log10 (std::max (envF, 1e-14) / envS);   // < 0 in the tail
                const double gate = std::clamp ((std::sqrt (envS) / std::min (thrLow, 1e3) - 0.12) / 0.25, 0.0, 1.0);
                tTarget = std::max (-10.0, std::min (0.0, ratioDb) * 1.2 * tightEff * gate);
            }
            // Tight is not part of the lookahead minimum (that would carry the tail reduction into the next
            // attack); it is computed ahead of the delayed audio and recovers fast, so attacks pass untouched
            tightDb = tTarget + (tTarget > tightDb ? cTightUp : cTight) * (tightDb - tTarget);

            double gm1 = lowMin.process (greq);
            gRel = gm1 < gRel ? gm1 : gm1 + gRelCoef * (gRel - gm1);
            const double gLow = box2.process (box1.process (gRel)) * std::exp (tightDb * ln10over20);

            // ---- resonance detection (filter bank on the low band) -> two dynamic bells
            const double lmono = 0.5 * (L[0] + L[1]);
            for (int b = 0; b < nBank; ++b)
            {
                const double v = bank[b].process (lmono);
                bankPow[b] = v * v + bankCoef * (bankPow[b] - v * v);
            }
            if (++bellCounter >= 64) { bellCounter = 0; updateBells (tightEff, thrLow); }

            double xp[2], yCore[2], deltaSig[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& st = ch[c];
                const double xrD = st.xrDelay.process (xa[c]);
                const double LD = st.lowDelay.process (L[c]);
                double v = xrD + lowMix * (gLow - 1.0) * LD;
                for (int k = 0; k < nSlots; ++k)
                    if (slot[k].active) v = st.bell[k].process (v);
                xp[c] = v;

                // ---- tilted-threshold soft clip, 4x, correction form
                const double d = st.hpf.process (st.W.process (v));
                double r = 0;
                if (! cur.oversampling)
                {
                    // base-rate clip, same latency
                    st.osClip.feed (d, 1e30);
                    r = st.baseClipDelay.process (clipOn ? softClip (d, thr, kneeLin) - d : 0.0);
                    st.osClip.downZeros();
                }
                else if (st.osClip.feed (d, clipOn ? thr * kneeLin : 1e30))
                {
                    double up4[4], r4[4];
                    st.osClip.upFromHistory (up4);
                    for (int p = 0; p < 4; ++p) r4[p] = softClip (up4[p], thr, kneeLin) - up4[p];
                    r = st.osClip.down (r4);
                }
                else r = st.osClip.downZeros();
                const double xpD = st.xpDelay.process (xp[c]);
                const double rw = st.Winv.process (r);
                yCore[c] = xpD + rw;
                const double rh = st.actHp.process (rw);
                actHighAcc += rh * rh; actMidAcc += (rw - rh) * (rw - rh);
                deltaSig[c] = st.deltaRefDelay.process (xrD) - yCore[c];
            }

            // gain match (processing loss only; Output stays a real gain)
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
                const double y2 = yCore[c] * outGain * gm;
                double rc = 0;
                if (! cur.oversampling)
                {
                    st.osCeil.feed (y2, 1e30);
                    rc = st.baseCeilDelay.process (ceilLin > 0 ? softClip (y2, ceilLin, ceilKnee) - y2 : 0.0);
                    st.osCeil.downZeros();
                }
                else if (st.osCeil.feed (y2, ceilLin > 0 ? ceilLin * ceilKnee : 1e30))
                {
                    double up4[4], r4[4];
                    st.osCeil.upFromHistory (up4);
                    for (int p = 0; p < 4; ++p) r4[p] = softClip (up4[p], ceilLin, ceilKnee) - up4[p];
                    rc = st.osCeil.down (r4);
                }
                else rc = st.osCeil.downZeros();
                double y3 = st.yDelay.process (y2) + rc;
                if (ceilLin > 0) y3 = std::clamp (y3, -ceilLin, ceilLin);   // guard for content above 0.45 fs
                const double dl = st.deltaDelay.process (deltaSig[c]);
                const double dry = st.dryDelay.process (x[c]);
                const double wet = cur.delta ? dl : y3;
                y[c] = wet + bypassMix * (dry - wet);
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
                statDrySq += inP; statOutSq += 0.5 * (yCore[0] * yCore[0] + yCore[1] * yCore[1]);
                lowRedAcc = std::min (lowRedAcc, gLow);
                if (++statN >= (int) (sr * 0.35)) publishStats();

                const double dm = 0.5 * (dryOut[0] + dryOut[1]), om = 0.5 * (y[0] + y[1]);
                if (colN == 0) { colInHi = colInLo = dm; colOutHi = colOutLo = om; colPkIn = dA; colPkOut = oA; }
                colInHi = std::max (colInHi, dm); colInLo = std::min (colInLo, dm);
                colOutHi = std::max (colOutHi, om); colOutLo = std::min (colOutLo, om);
                colPkIn = std::max (colPkIn, dA); colPkOut = std::max (colPkOut, oA);
                if (++colN >= colLen) publishColumn();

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

    // one-pole glide that lands exactly on the target (keeps the neutral setting bit-exact)
    static inline double glide (double v, double target, double coef)
    {
        v = target + coef * (v - target);
        return std::abs (v - target) < 1e-7 ? target : v;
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
    static constexpr int nBank = 8, nSlots = 2;

    struct Channel
    {
        Biquad ap[3], lp1, lp2, hp1, hp2, hpf, hpfDet, hpfDetW, bell[nSlots];
        Weighting W, Winv, Wdet;
        Delay xrDelay, lowDelay, xpDelay, yDelay, dryDelay, deltaRefDelay, deltaDelay, baseClipDelay, baseCeilDelay;
        FirstOrder actHp;
        Oversampler4 osClip, osCeil;
    } ch[2];

    struct BellSlot { bool active = false; double freq = 60, gainDb = 0, targetDb = 0; int band = -1; };
    BellSlot slot[nSlots];
    Biquad bank[nBank];
    double bankPow[nBank] {};
    double bankCoef = 0.99;
    int bellCounter = 0;

    void designFilters()
    {
        const double slope = cur.mode == 0 ? 0.0 : cur.mode == 1 ? 3.0 : 5.0;
        const double hpfF = cur.detectHpf == 2 ? 60.0 : 30.0;
        for (int c = 0; c < 2; ++c)
        {
            auto& st = ch[c];
            st.W.design (sr, slope, lowFreq, cur.lowDb, cur.midDb, cur.highDb, false);
            st.Wdet.design (sr, slope, lowFreq, cur.lowDb, cur.midDb, cur.highDb, false);
            st.Winv.design (sr, slope, lowFreq, cur.lowDb, cur.midDb, cur.highDb, true);
            Biquad h = cur.detectHpf == 0 ? Biquad() : Biquad::highpass (hpfF, std::sqrt (0.5), sr);
            copyCoefs (st.hpf, h); copyCoefs (st.hpfDet, h); copyCoefs (st.hpfDetW, h);
            static const double apF[3] = { 120.0, 240.0, 480.0 };
            for (int k = 0; k < 3; ++k) copyCoefs (st.ap[k], Biquad::allpass (apF[k], 0.6, sr));
        }
        // raw-level threshold of the LOW band relative to the weighted-domain threshold
        lowThrScale = 1.0 / std::max (1e-6, ch[0].W.magnitude (60.0, sr));
        bankCoef = onePoleCoef (450.0, sr);
        designed = true;
    }

    static void copyCoefs (Biquad& d, const Biquad& s) { d.b0 = s.b0; d.b1 = s.b1; d.b2 = s.b2; d.a1 = s.a1; d.a2 = s.a2; }

    void updateBells (double tightEff, double thrLow)
    {
        static const double bankF[nBank] = { 32, 40, 50, 63, 80, 100, 125, 160 };
        double lv[nBank], sorted[nBank];
        for (int b = 0; b < nBank; ++b) { lv[b] = 10.0 * std::log10 (bankPow[b] + 1e-14); sorted[b] = lv[b]; }
        std::sort (sorted, sorted + nBank);
        const double median = 0.5 * (sorted[3] + sorted[4]);
        const double floorDb = gainToDb (std::min (thrLow, 1e3) * 0.12);   // ignore a quiet low end

        // pick the two strongest excesses
        int best[nSlots] = { -1, -1 }; double ex[nSlots] = { 0, 0 };
        for (int b = 0; b < nBank; ++b)
        {
            const double e = lv[b] - median - 4.0;
            if (e <= 0 || lv[b] < floorDb) continue;   // both in dB of rms amplitude
            if (e > ex[0]) { ex[1] = ex[0]; best[1] = best[0]; ex[0] = e; best[0] = b; }
            else if (e > ex[1]) { ex[1] = e; best[1] = b; }
        }

        for (auto& s : slot) s.targetDb = 0;
        for (int k = 0; k < nSlots; ++k)
        {
            if (best[k] < 0 || tightEff <= 0) continue;
            const double target = -std::min (6.0, 0.75 * ex[k]) * tightEff;
            int use = -1;
            for (int j = 0; j < nSlots; ++j) if (slot[j].band == best[k]) use = j;
            if (use < 0) for (int j = 0; j < nSlots; ++j) if (std::abs (slot[j].gainDb) < 0.05 && slot[j].targetDb == 0) { use = j; break; }
            if (use < 0) continue;
            if (slot[use].band != best[k]) { slot[use].band = best[k]; slot[use].freq = bankF[best[k]]; }
            slot[use].targetDb = target;
        }

        const double step = 6.0 * 64.0 / (0.25 * sr);   // 6 dB per 250 ms
        for (int k = 0; k < nSlots; ++k)
        {
            auto& s = slot[k];
            const double d = s.targetDb - s.gainDb;
            s.gainDb += std::clamp (d, -step, step);
            const bool was = s.active;
            s.active = std::abs (s.gainDb) > 0.01 || s.targetDb != 0;
            if (! s.active)
            {
                s.gainDb = 0; s.band = -1;
                if (was) for (auto& c : ch) c.bell[k].reset();
                continue;
            }
            const auto b = Biquad::peaking (s.freq, 5.0, s.gainDb, sr);
            for (auto& c : ch) copyCoefs (c.bell[k], b);
        }
    }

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
        smoothTo (lowRedDb, std::max (0.0, -gainToDb (lowRedAcc)));
        // residual level relative to the programme: > ~ -40 dB means the band is being clipped
        const double ref = std::max (statOutSq, 1e-12);
        midActive = actMidAcc / ref > 1e-4; highActive = actHighAcc / ref > 1e-4;
        actMidAcc = actHighAcc = 0;
        statN = 0; statDry = statRot = statOut = statOutSq = statDrySq = 0; lowRedAcc = 1.0;
    }

    void publishColumn()
    {
        const int w = scope.writeCol.load();
        scope.inHi[w] = (float) colInHi; scope.inLo[w] = (float) colInLo;
        scope.outHi[w] = (float) colOutHi; scope.outLo[w] = (float) colOutLo;
        scope.red[w] = (float) std::max (0.0, gainToDb (colPkIn) - gainToDb (std::max (colPkOut, 1e-9)));
        scope.writeCol = (w + 1) % scopeCols;
        colN = 0;
    }

    Params cur;
    bool designed = false, fresh = true;
    double sr = 48000.0;
    int la = 576;
    double lowThrScale = 1.0;

    SlidingMin pkMaxWin, pkWWin, lowMin;
    BoxFilter box1, box2;
    double rmsRef = 0, peakHold = 0, peakHoldW = 0, thr = 1.0; int warmup = 0;
    double gRel = 1.0, envF = 0, envS = 0, tightDb = 0;
    double lowMix = 0.0, gmIn = 1e-6, gmOut = 1e-6, gm = 1.0, outGain = 1.0, bypassMix = 0.0, rotMix = 1.0;
    double dryOut[2] {};

    double actMidAcc = 0, actHighAcc = 0;
    int statN = 0; double statDry = 0, statRot = 0, statOut = 0, statOutSq = 0, statDrySq = 0, lowRedAcc = 1.0;
    int colN = 0; double colInHi = 0, colInLo = 0, colOutHi = 0, colOutLo = 0, colPkIn = 0, colPkOut = 0;
    double meterIn = 0, meterOut = 0, meterFall = 0.99985;
};
} // namespace sm
