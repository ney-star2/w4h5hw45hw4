// Analysers: log-frequency spectrum for the display, and the tuning analyser
// (how far the music sits from 12-tone equal temperament, per frequency region,
// plus the strongest sub-bass tones for checking kick against bass).
#pragma once

#include <array>
#include <atomic>
#include <cstdio>
#include <vector>
#include "Fft.h"

namespace bb
{
//==============================================================================
class SpectrumAnalyzer
{
public:
    static constexpr int kN = 4096, kHop = 1024, kBands = 96;

    SpectrumAnalyzer() { for (auto& d : display) d.store (-100.0f); }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fft.prepare (kN);
        win.resize (kN);
        for (int n = 0; n < kN; ++n) win[(size_t) n] = 0.5 - 0.5 * std::cos (2.0 * kPi * n / kN);
        ring.assign (kN, 0.0);
        re.assign (kN, 0.0);
        im.assign (kN, 0.0);
        pos = 0; cnt = 0;
        for (auto& d : display) d.store (-100.0f);
        smooth.fill (-100.0);
    }

    // Centre frequency of display band b (20 Hz .. 20 kHz, log spaced)
    static double bandFreq (int b) { return 20.0 * std::pow (1000.0, (b + 0.5) / kBands); }

    inline void push (double x)
    {
        ring[(size_t) pos] = x;
        pos = (pos + 1) & (kN - 1);
        if (++cnt >= kHop) { cnt = 0; analyse(); }
    }

    std::array<std::atomic<float>, kBands> display;   // dBFS (sine amplitude), +2.5 dB/oct tilt for a flat-looking music display

private:
    void analyse()
    {
        for (int n = 0; n < kN; ++n)
        {
            re[(size_t) n] = ring[(size_t) ((pos + n) & (kN - 1))] * win[(size_t) n];
            im[(size_t) n] = 0.0;
        }
        fft.forward (re.data(), im.data());

        const double binHz = fs / kN;
        const double norm = 1.0 / (kN / 4.0);                       // coherent gain of a periodic Hann window
        const double ratio = std::pow (1000.0, 1.0 / kBands);
        for (int b = 0; b < kBands; ++b)
        {
            const double fc = bandFreq (b);
            const double lo = fc / std::sqrt (ratio), hi = fc * std::sqrt (ratio);
            double mag = 0.0;
            if (fc > 0.48 * fs) { smooth[(size_t) b] = -100.0; display[(size_t) b].store (-100.0f); continue; }
            const int k0 = (int) std::ceil (lo / binHz), k1 = (int) std::floor (hi / binHz);
            if (k1 >= k0)
            {
                for (int k = std::max (1, k0); k <= std::min (kN / 2 - 1, k1); ++k)
                    mag = std::max (mag, std::hypot (re[(size_t) k], im[(size_t) k]));
            }
            else
            {
                const double kf = fc / binHz;
                const int k = std::max (1, std::min (kN / 2 - 2, (int) std::floor (kf)));
                const double t = kf - k;
                const double m0 = std::hypot (re[(size_t) k], im[(size_t) k]);
                const double m1 = std::hypot (re[(size_t) k + 1], im[(size_t) k + 1]);
                mag = m0 + t * (m1 - m0);
            }
            double db = linToDb (mag * norm) + 2.5 * std::log2 (fc / 1000.0);
            db = clampd (db, -100.0, 6.0);
            double& s = smooth[(size_t) b];
            s = db > s ? db : s + 0.25 * (db - s);
            display[(size_t) b].store ((float) s);
        }
    }

    double fs = 44100.0;
    Fft fft;
    std::vector<double> win, ring, re, im;
    std::array<double, kBands> smooth {};
    int pos = 0, cnt = 0;
};

//==============================================================================
struct TuningResult
{
    static constexpr int kBands = 4;              // 150-400, 400-1k, 1k-2.5k, 2.5k-6k Hz
    double offsetCents[kBands + 1] {};            // index kBands = whole 150 Hz - 5 kHz range
    double confidence[kBands + 1] {};             // 0..1 (how consistently the partials agree)
    int    peaks[kBands + 1] {};
    bool   valid = false;

    // sub-bass
    bool   subNowValid = false;
    double subNowHz = 0, subNowCents = 0; int subNowMidi = 0;
    int    subHoldCount = 0;
    double subHoldHz[2] {}, subHoldCents[2] {}; int subHoldMidi[2] {};
    double subDeltaSemis = 0;                     // between the two strongest sustained sub tones
    double subBeatHz = 0;                         // their frequency difference (beating = low-end phasing)
};

inline const char* noteName (int midi)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((midi % 12) + 12) % 12];
}

inline int noteOctave (int midi) { return (int) std::floor (midi / 12.0) - 1; }

class TuningAnalyzer
{
public:
    void prepare (double sampleRate, double refA = 440.0)
    {
        fs = sampleRate; refHz = refA;
        N = 1 << (int) std::lround (std::log2 (fs * 0.37));
        fft.prepare (N);
        win.resize ((size_t) N);
        for (int n = 0; n < N; ++n) win[(size_t) n] = 0.5 - 0.5 * std::cos (2.0 * kPi * n / N);
        ring.assign ((size_t) N, 0.0);
        re.assign ((size_t) N, 0.0); im.assign ((size_t) N, 0.0); mag.assign ((size_t) N / 2 + 1, 0.0);
        pos = 0; hopCount = 0; hop = (int) (fs * 0.5);

        decim = std::max (1, (int) std::lround (fs / 1000.0));
        fsd = fs / decim;
        lp1.c = lp2.c = makeLowpass (fs, 200.0, 0.7071);
        lp1.reset(); lp2.reset();
        fftSub.prepare (kSubFft);
        subRing.assign ((size_t) kSubLong, 0.0);
        sre.assign ((size_t) kSubFft, 0.0); sim.assign ((size_t) kSubFft, 0.0); smag.assign ((size_t) kSubFft / 2 + 1, 0.0);
        subPos = 0; decCount = 0; subHopCount = 0;
        have = false;
        result = TuningResult();
    }

    void setReferenceA (double hz) { refHz = clampd (hz, 400.0, 480.0); }

    inline void push (double x)
    {
        ring[(size_t) pos] = x;
        pos = (pos + 1) & (N - 1);
        if (++hopCount >= hop) { hopCount = 0; analyseTonal(); }

        const double y = lp2.process (lp1.process (x));
        if (++decCount >= decim)
        {
            decCount = 0;
            subRing[(size_t) subPos] = y;
            subPos = (subPos + 1) % kSubLong;
            if (++subHopCount >= 250) { subHopCount = 0; analyseSub(); }
        }
    }

    // true once per new result
    bool consume (TuningResult& out)
    {
        if (! have) return false;
        out = result;
        have = false;
        return true;
    }

    // exposed for tests
    static double cents (double hz, double refA, int* midiOut = nullptr)
    {
        const double m = 69.0 + 12.0 * std::log2 (hz / refA);
        const int mi = (int) std::lround (m);
        if (midiOut) *midiOut = mi;
        return (m - mi) * 100.0;
    }

private:
    static constexpr int kSubLong = 2048, kSubShort = 400, kSubFft = 4096;

    void analyseTonal()
    {
        for (int n = 0; n < N; ++n)
        {
            re[(size_t) n] = ring[(size_t) ((pos + n) & (N - 1))] * win[(size_t) n];
            im[(size_t) n] = 0.0;
        }
        fft.forward (re.data(), im.data());
        const int half = N / 2;
        double maxMag = 0.0;
        for (int k = 0; k <= half; ++k) { mag[(size_t) k] = std::hypot (re[(size_t) k], im[(size_t) k]); maxMag = std::max (maxMag, mag[(size_t) k]); }

        const double binHz = fs / N;
        const int kLo = std::max (8, (int) std::ceil (150.0 / binHz));
        const int kHi = std::min (half - 10, (int) std::floor (6000.0 / binHz));

        struct Peak { double f, m; };
        std::vector<Peak> peaks;
        const double floorMag = maxMag * 0.0056;      // -45 dB below the strongest component
        for (int k = kLo; k <= kHi; ++k)
        {
            const double m = mag[(size_t) k];
            if (m < floorMag || ! (m > mag[(size_t) k - 1] && m >= mag[(size_t) k + 1])) continue;
            // A real tone fills a narrow Hann main lobe (+/-2 bins) and leaves its surroundings empty.
            // Noise does not: its "peaks" have about as much energy in the surroundings as in the lobe.
            double nb = 0.0, lobe = 0.0;
            for (int j = 4; j <= 7; ++j) { const double a1 = mag[(size_t) (k - j)], a2 = mag[(size_t) (k + j)]; nb += a1 * a1 + a2 * a2; }
            nb /= 8.0;
            for (int j = -2; j <= 2; ++j) { const double a1 = mag[(size_t) (k + j)]; lobe += a1 * a1; }
            if (lobe < 25.0 * 5.0 * nb) continue;       // main lobe must hold 14 dB more power than the same width of surroundings
            const double a = std::log (mag[(size_t) k - 1] + 1e-30), b = std::log (m), cc = std::log (mag[(size_t) k + 1] + 1e-30);
            const double den = a - 2.0 * b + cc;
            const double d = std::fabs (den) > 1e-12 ? 0.5 * (a - cc) / den : 0.0;
            peaks.push_back ({ (k + clampd (d, -0.5, 0.5)) * binHz, m });
        }
        std::sort (peaks.begin(), peaks.end(), [] (const Peak& x, const Peak& y) { return x.m > y.m; });
        if (peaks.size() > 80) peaks.resize (80);

        static const double edges[TuningResult::kBands + 1] = { 150.0, 400.0, 1000.0, 2500.0, 6000.0 };
        double zr[TuningResult::kBands + 1] = {}, zi[TuningResult::kBands + 1] = {}, ws[TuningResult::kBands + 1] = {};
        int cnt[TuningResult::kBands + 1] = {};
        for (const auto& p : peaks)
        {
            const double c = cents (p.f, refHz);
            const double ang = 2.0 * kPi * c / 100.0;
            auto add = [&] (int i) { zr[i] += p.m * std::cos (ang); zi[i] += p.m * std::sin (ang); ws[i] += p.m; ++cnt[i]; };
            for (int b = 0; b < TuningResult::kBands; ++b)
                if (p.f >= edges[b] && p.f < edges[b + 1]) { add (b); break; }
            if (p.f >= 150.0 && p.f < 5000.0) add (TuningResult::kBands);
        }
        for (int i = 0; i <= TuningResult::kBands; ++i)
        {
            result.peaks[i] = cnt[i];
            if (cnt[i] >= 3 && ws[i] > 0.0)
            {
                result.offsetCents[i] = std::atan2 (zi[i], zr[i]) / (2.0 * kPi) * 100.0;
                result.confidence[i] = std::hypot (zr[i], zi[i]) / ws[i] * std::min (1.0, cnt[i] / 4.0);
            }
            else { result.offsetCents[i] = 0.0; result.confidence[i] = 0.0; }
        }
        result.valid = cnt[TuningResult::kBands] >= 3;
        have = true;
    }

    // strongest peaks in 28..140 Hz of a Hann-windowed segment of the decimated signal
    int subPeaks (int windowLen, double* hz, double* m, int wanted)
    {
        for (int n = 0; n < kSubFft; ++n) { sre[(size_t) n] = 0.0; sim[(size_t) n] = 0.0; }
        for (int n = 0; n < windowLen; ++n)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (n + 0.5) / windowLen);
            sre[(size_t) n] = subRing[(size_t) ((subPos - windowLen + n + 2 * kSubLong) % kSubLong)] * w;
        }
        fftSub.forward (sre.data(), sim.data());
        const int half = kSubFft / 2;
        double mean = 0.0; int cn = 0;
        const double binHz = fsd / kSubFft;
        const int kLo = std::max (2, (int) std::ceil (28.0 / binHz)), kHi = std::min (half - 2, (int) std::floor (140.0 / binHz));
        for (int k = 0; k <= half; ++k) smag[(size_t) k] = std::hypot (sre[(size_t) k], sim[(size_t) k]);
        for (int k = kLo; k <= kHi; ++k) { mean += smag[(size_t) k]; ++cn; }
        mean = cn ? mean / cn : 0.0;

        int found = 0;
        for (int w = 0; w < wanted; ++w)
        {
            int best = -1; double bm = 0.0;
            for (int k = kLo; k <= kHi; ++k)
            {
                const double v = smag[(size_t) k];
                if (v < 3.0 * mean || ! (v > smag[(size_t) k - 1] && v >= smag[(size_t) k + 1])) continue;
                bool apart = true;
                for (int j = 0; j < found; ++j) if (std::fabs (k * binHz - hz[j]) < 2.2) apart = false;   // ~ the resolution of a 2 s window
                if (w > 0 && v < 0.25 * m[0]) apart = false;
                if (apart && v > bm) { bm = v; best = k; }
            }
            if (best < 0) break;
            const double a = std::log (smag[(size_t) best - 1] + 1e-30), b = std::log (smag[(size_t) best]), c = std::log (smag[(size_t) best + 1] + 1e-30);
            const double den = a - 2.0 * b + c;
            const double d = std::fabs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
            hz[found] = (best + clampd (d, -0.5, 0.5)) * binHz;
            m[found] = bm;
            ++found;
        }
        return found;
    }

    void analyseSub()
    {
        double hz[2] = {}, m[2] = {};
        int n = subPeaks (kSubShort, hz, m, 1);
        result.subNowValid = n > 0;
        if (n > 0)
        {
            result.subNowHz = hz[0];
            result.subNowCents = cents (hz[0], refHz, &result.subNowMidi);
        }
        n = subPeaks (kSubLong, hz, m, 2);
        result.subHoldCount = n;
        for (int i = 0; i < 2; ++i) { result.subHoldHz[i] = 0.0; result.subHoldCents[i] = 0.0; result.subHoldMidi[i] = 0; }
        for (int i = 0; i < n; ++i)
        {
            result.subHoldHz[i] = hz[i];
            result.subHoldCents[i] = cents (hz[i], refHz, &result.subHoldMidi[i]);
        }
        result.subDeltaSemis = n == 2 ? 12.0 * std::log2 (hz[1] / hz[0]) : 0.0;
        result.subBeatHz = n == 2 ? std::fabs (hz[1] - hz[0]) : 0.0;
        have = true;
    }

    double fs = 44100.0, refHz = 440.0, fsd = 1000.0;
    int N = 16384, pos = 0, hopCount = 0, hop = 22050, decim = 44, decCount = 0, subPos = 0, subHopCount = 0;
    Fft fft, fftSub;
    Biquad lp1, lp2;
    std::vector<double> win, ring, re, im, mag, subRing, sre, sim, smag;
    TuningResult result;
    bool have = false;
};
} // namespace bb
