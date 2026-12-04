// Shared helpers for the DSP tests.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "Analysis.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } else { std::printf("ok:   "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace tu
{
using namespace bb;

// Peak frequency of x[start .. start+len) (len must be a power of two), parabolic-interpolated on log magnitude.
inline double estimateFreq (const std::vector<double>& x, size_t start, int len, double fs)
{
    Fft f; f.prepare (len);
    std::vector<double> re ((size_t) len), im ((size_t) len, 0.0);
    for (int n = 0; n < len; ++n) re[(size_t) n] = x[start + (size_t) n] * (0.5 - 0.5 * std::cos (2.0 * kPi * n / len));
    f.forward (re.data(), im.data());
    int best = 1; double bm = 0;
    for (int k = 1; k < len / 2 - 1; ++k) { const double m = std::hypot (re[(size_t) k], im[(size_t) k]); if (m > bm) { bm = m; best = k; } }
    const double a = std::log (std::hypot (re[(size_t) best - 1], im[(size_t) best - 1]) + 1e-30);
    const double b = std::log (bm);
    const double c = std::log (std::hypot (re[(size_t) best + 1], im[(size_t) best + 1]) + 1e-30);
    const double d = 0.5 * (a - c) / (a - 2 * b + c);
    return (best + d) * fs / len;
}

inline double centsBetween (double f, double ref) { return 1200.0 * std::log2 (f / ref); }

inline double rms (const std::vector<double>& x, size_t from, size_t to)
{
    double s = 0; for (size_t i = from; i < to; ++i) s += x[i] * x[i];
    return std::sqrt (s / (double) (to - from));
}

// crude boom-bap-ish test signal: kick/snare/hat + sustained sample chord + bass
inline void makeBeat (std::vector<double>& L, std::vector<double>& R, double fs, double seconds, double peakScale)
{
    const size_t n = (size_t) (fs * seconds);
    L.assign (n, 0.0); R.assign (n, 0.0);
    Rng rng; rng.seed (99);
    const double bpm = 90.0, beat = 60.0 / bpm;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / fs;
        const double bt = std::fmod (t, beat * 4.0);
        double s = 0;
        auto env = [&] (double at, double tau) { const double d = bt - at; return d >= 0 ? std::exp (-d / tau) : 0.0; };
        const double kd = bt - 0.0, kd2 = bt - beat * 2.5;
        if (kd >= 0 && kd < 0.4)   s += 0.9 * std::sin (2 * kPi * (50 + 90 * std::exp (-kd * 40)) * kd) * std::exp (-kd / 0.12);
        if (kd2 >= 0 && kd2 < 0.4) s += 0.9 * std::sin (2 * kPi * (50 + 90 * std::exp (-kd2 * 40)) * kd2) * std::exp (-kd2 / 0.12);
        s += 0.8 * rng.bi() * (env (beat, 0.06) + env (beat * 3, 0.06));
        s += 0.15 * rng.bi() * env (std::floor (bt / (beat * 0.5)) * beat * 0.5, 0.01);
        s += 0.20 * (std::sin (2 * kPi * 261.6 * t) + std::sin (2 * kPi * 329.6 * t) + std::sin (2 * kPi * 392.0 * t));
        s += 0.30 * std::sin (2 * kPi * 55.0 * t);
        L[i] = s * peakScale;
        R[i] = (s + 0.1 * std::sin (2 * kPi * 523.0 * t)) * peakScale;
    }
}

// independent reference true-peak: 16x oversampling, +/-32 tap Kaiser sinc (beta 10)
inline double measureTruePeakDb (const std::vector<double>& x, size_t from)
{
    const int H = 32, OS = 16;
    static std::vector<std::vector<double>> tap;
    if (tap.empty())
    {
        tap.assign ((size_t) OS, std::vector<double> ((size_t) (2 * H), 0.0));
        const double i0b = besselI0 (10.0);
        for (int ph = 1; ph < OS; ++ph)
        {
            double sum = 0;
            for (int k = -(H - 1); k <= H; ++k)
            {
                const double t = k - (double) ph / OS, u = t / H;
                const double w = std::fabs (u) < 1.0 ? besselI0 (10.0 * std::sqrt (1.0 - u * u)) / i0b : 0.0;
                const double v = std::sin (kPi * t) / (kPi * t) * w;
                tap[(size_t) ph][(size_t) (k + H - 1)] = v; sum += v;
            }
            for (double& v : tap[(size_t) ph]) v /= sum;
        }
    }
    double sp = 0;
    for (size_t i = from; i < x.size(); ++i) sp = std::max (sp, std::fabs (x[i]));
    double mx = sp;
    for (size_t i = from + (size_t) H; i + (size_t) H + 1 < x.size(); ++i)
    {
        if (std::fabs (x[i]) < 0.4 * sp && std::fabs (x[i + 1]) < 0.4 * sp) continue;
        for (int ph = 1; ph < OS; ++ph)
        {
            double y = 0;
            for (int k = -(H - 1); k <= H; ++k) y += x[(size_t) ((long long) i + k)] * tap[(size_t) ph][(size_t) (k + H - 1)];
            mx = std::max (mx, std::fabs (y));
        }
    }
    return linToDb (mx);
}
} // namespace tu

namespace tu
{
// Peak frequency of x[start .. start+len) searched only within +/- 'span' (relative) of f0. Also returns the bin's complex value.
inline double estimateFreqNear (const std::vector<double>& x, size_t start, int len, double fs, double f0, double span,
                                double* re0 = nullptr, double* im0 = nullptr)
{
    Fft f; f.prepare (len);
    std::vector<double> re ((size_t) len), im ((size_t) len, 0.0);
    for (int n = 0; n < len; ++n) re[(size_t) n] = x[start + (size_t) n] * (0.5 - 0.5 * std::cos (2.0 * kPi * n / len));
    f.forward (re.data(), im.data());
    const double binHz = fs / len;
    const int kLo = std::max (2, (int) std::floor (f0 * (1 - span) / binHz)), kHi = std::min (len / 2 - 3, (int) std::ceil (f0 * (1 + span) / binHz));
    int best = kLo; double bm = 0;
    for (int k = kLo; k <= kHi; ++k) { const double m = std::hypot (re[(size_t) k], im[(size_t) k]); if (m > bm) { bm = m; best = k; } }
    const double a = std::log (std::hypot (re[(size_t) best - 1], im[(size_t) best - 1]) + 1e-30);
    const double b = std::log (bm + 1e-30);
    const double c = std::log (std::hypot (re[(size_t) best + 1], im[(size_t) best + 1]) + 1e-30);
    const double d = 0.5 * (a - c) / (a - 2 * b + c);
    if (re0) *re0 = re[(size_t) best];
    if (im0) *im0 = im[(size_t) best];
    return (best + d) * fs / len;
}
} // namespace tu
