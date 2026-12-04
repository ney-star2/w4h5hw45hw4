// Synthetic rap-like voice for tests: words (voiced vowel + optional hot "S"), different loudness per word, pauses.
// Additive harmonics with formants at 700 / 1200 / 2600 / 3300 Hz (the last one is the "harsh" region), a slow pitch contour,
// and band-limited noise for the sibilant. It is a stand-in for a real vocal: the numbers prove the processing, not the taste.
#pragma once
#include <vector>
#include <cmath>
#include "DSP.h"

namespace vg
{
using namespace bb;

constexpr double kCycle = 0.55;      // seconds per word
constexpr double kVoiced = 0.26;     // voiced part
constexpr double kSib = 0.12;        // sibilant part (after the voiced part)

struct Opts
{
    double sibHz = 7500.0;           // centre of the S
    double sibDb = -2.0;             // S level relative to the vowel of the same word (hot)
    bool   withS = true;             // S on every second word
    double scaleDb = 0.0;
    uint32_t seed = 1;
    double f0 = 118.0;
    double harshGain = 3.5;          // strength of the 3.3 kHz formant
};

static const double kWordDb[] = { 0, 2, -3, 0, 9, -2, 1, -4, 0, 11, -1, 2 };

inline double formantGain (double f, double harshGain)
{
    static const double F[4] = { 700, 1200, 2600, 3300 }, B[4] = { 90, 110, 160, 200 };
    double G[4] = { 6.0, 4.0, 3.5, harshGain };
    double g = 1.0;
    for (int j = 0; j < 4; ++j) { const double x = (f - F[j]) / B[j]; g += G[j] / (1.0 + x * x); }
    return g;
}

inline std::vector<double> make (double fs, double secs, const Opts& o = {})
{
    const size_t n = (size_t) (fs * secs);
    std::vector<double> x (n, 0.0);
    Rng rng; rng.seed (o.seed);
    const int H = 70;
    std::vector<double> ph (H, 0.0), amp (H, 0.0);
    // fixed unit scale: the average RMS of a 0 dB word's voiced part is -20 dBFS
    const double scale = 0.1 * dbToLin (o.scaleDb) * 3.2;

    Biquad sb1, sb2; sb1.c = sb2.c = makeBandpass (fs, std::min (o.sibHz, 0.45 * fs), 1.1);
    const int nWords = (int) (secs / kCycle);
    const double voicedNorm = 1.0;
    // pre-compute reference RMS for the voiced signal (amplitude 1) so word loudness is predictable
    double refRms2 = 0.0;
    {
        double a2 = 0.0;
        for (int k = 1; k <= H; ++k) { const double f = k * o.f0; if (f > 0.45 * fs) break; const double a = formantGain (f, o.harshGain) / std::pow ((double) k, 1.05); a2 += 0.5 * a * a; }
        refRms2 = a2;
    }
    const double norm = 1.0 / std::sqrt (refRms2 + 1e-12) * dbToLin (-20.0) * dbToLin (o.scaleDb) * voicedNorm;
    (void) scale;

    for (int w = 0; w < nWords; ++w)
    {
        const double wdb = kWordDb[w % 12];
        const double g = norm * dbToLin (wdb);
        const size_t s0 = (size_t) ((double) w * kCycle * fs), nv = (size_t) (kVoiced * fs), ns = (size_t) (kSib * fs);
        for (size_t i = 0; i < nv && s0 + i < n; ++i)
        {
            const double t = (double) i / fs;
            double env = std::min (1.0, t / 0.012) * std::min (1.0, ((double) (nv - i) / fs) / 0.025);
            const double f0 = o.f0 * (1.0 + 0.10 * std::sin (2 * kPi * 1.7 * (t + w * 0.3)) + 0.03 * ((w % 3) - 1));
            double s = 0.0;
            for (int k = 1; k <= H; ++k)
            {
                const double f = k * f0; if (f > 0.45 * fs) break;
                ph[(size_t) k - 1] += 2 * kPi * f / fs;
                const double a = formantGain (f, o.harshGain) / std::pow ((double) k, 1.05);
                s += a * std::sin (ph[(size_t) k - 1]);
            }
            x[s0 + i] = g * env * s;
        }
        if (o.withS && (w & 1))
        {
            const double sg = g * dbToLin (o.sibDb) * 6.3;            // noise band RMS calibrated below by the filter gain
            for (size_t i = 0; i < ns && s0 + nv + i < n; ++i)
            {
                const double t = (double) i / fs;
                const double env = std::min (1.0, t / 0.01) * std::min (1.0, ((double) (ns - i) / fs) / 0.02);
                x[s0 + nv + i] += sg * env * sb2.process (sb1.process (rng.bi())) * 1.0;
            }
        }
    }
    return x;
}

// segment helpers
inline size_t wordStart (int w, double fs) { return (size_t) ((double) w * kCycle * fs); }
} // namespace vg
