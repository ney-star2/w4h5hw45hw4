// Boom Bap Vinyl tests: bypass, lathe cut (mono bass, highs limiter), separation, groove distortion, cartridge, rumble, warp, crackle behaviour, ceiling, clicks, CPU, every parameter.
// Build: g++ -std=c++17 -O2 -I../Source -I. VinylTest.cpp -o vinyltest
#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include "TestUtil.h"
#include "VinylParamTable.h"
#include "VoiceGen.h"
using namespace tu;

struct Stereo { std::vector<double> l, r; };

static bbw::Params allOff()
{
    bbw::Params p; p.monoOn = p.essOn = p.sepOn = p.grooveOn = p.cartOn = p.rumbleOn = p.warpOn = p.crackOn = false; return p;
}
static Stereo run (const bbw::Params& p, double fs, const std::vector<double>& inL, const std::vector<double>& inR, int* latency = nullptr)
{
    std::unique_ptr<bbw::VinylChain> c (new bbw::VinylChain());
    c->prepare (fs); c->setParams (p); c->reset();
    if (latency) *latency = c->latencySamples();
    Stereo o; o.l.resize (inL.size()); o.r.resize (inL.size());
    for (size_t i = 0; i < inL.size(); ++i) { double l = inL[i], r = inR[i]; c->processFrame (l, r); o.l[i] = l; o.r[i] = r; }
    return o;
}
static double rmsDb (const std::vector<double>& x, size_t s, size_t n)
{
    double e = 0; size_t c = 0; for (size_t i = 0; i < n && s + i < x.size(); ++i, ++c) e += x[s + i] * x[s + i];
    return 10.0 * std::log10 (e / (double) std::max<size_t> (1, c) + 1e-20);
}
static double diffDb (const std::vector<double>& a, const std::vector<double>& b, size_t s0)
{
    double e = 0, r = 0; for (size_t i = s0; i < a.size(); ++i) { const double d = a[i] - b[i]; e += d * d; r += b[i] * b[i]; }
    return 10.0 * std::log10 ((e + 1e-30) / (r + 1e-30));
}
static double harmonic (const std::vector<double>& x, size_t s, size_t n, double f, double fs)
{
    double a = 0, b = 0;
    for (size_t i = 0; i < n; ++i) { const double ph = 2.0 * kPi * f * (double) i / fs; a += x[s + i] * std::cos (ph); b += x[s + i] * std::sin (ph); }
    return 2.0 * std::hypot (a, b) / (double) n;
}
static std::vector<double> sine (double fs, double f, double dbfs, double secs)
{
    std::vector<double> x ((size_t) (secs * fs));
    for (size_t i = 0; i < x.size(); ++i) x[i] = dbToLin (dbfs) * std::sin (2.0 * kPi * f * (double) i / fs);
    return x;
}
// band energy (dB) of a signal between two frequencies, from a plain DFT-free biquad pair
static double bandRmsDb (const std::vector<double>& x, double fs, double lo, double hi, size_t from)
{
    Biquad h, l; h.c = makeHighpass (fs, lo, 0.707); l.c = makeLowpass (fs, hi, 0.707);
    Biquad h2 = h, l2 = l; double e = 0; size_t n = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double y = l2.process (l.process (h2.process (h.process (x[i])))); if (i >= from) { e += y * y; ++n; } }
    return 10.0 * std::log10 (e / (double) std::max<size_t> (1, n) + 1e-30);
}

int main (int argc, char** argv)
{
    const double fs = argc > 1 ? std::atof (argv[1]) : 44100.0;
    size_t n = 0;
    const bwp::Def* defs = bwp::defs (n);

    // ---------------------------------------------------------------- table
    {
        std::vector<std::string> ids; bool uniq = true;
        for (size_t i = 0; i < n; ++i) { for (auto& s : ids) uniq &= s != defs[i].id; ids.push_back (defs[i].id); }
        CHECK (uniq, "parameter ids are unique (%zu parameters)", n);
        const bbw::Params def; int bad = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const auto& d = defs[i];
            if (((d.d != nullptr) + (d.b != nullptr) + (d.i != nullptr)) != 1) { ++bad; continue; }
            float v = 0; if (d.d) v = (float) (def.*(d.d)); else if (d.b) v = (def.*(d.b)) ? 1.f : 0.f; else v = (float) (def.*(d.i));
            if (d.kind == bwp::kFloat) { if (std::fabs (v - d.def) > 1e-4f || d.def < d.lo || d.def > d.hi) { std::printf ("  %s default\n", d.id); ++bad; } }
            else if (d.kind == bwp::kBool) { if ((v > 0.5f) != (d.def > 0.5f)) ++bad; }
            else if ((int) v != (int) d.def || (int) d.def >= bwp::choiceCount (d.choices)) ++bad;
        }
        CHECK (bad == 0, "every table default equals the Params default and lies inside its range");
    }

    vg::Opts vo; vo.scaleDb = -8.0;
    const auto mono = vg::make (fs, 14.0, vo);
    std::vector<double> L = mono, R (mono.size());
    for (size_t i = 0; i < mono.size(); ++i) R[i] = 0.85 * mono[(i + 9) % mono.size()];
    const size_t s0 = (size_t) (2.0 * fs);
    std::vector<double> zero (L.size(), 0.0);

    // ---------------------------------------------------------------- bypass and latency
    {
        int lat = 0;
        const auto out = run (allOff(), fs, L, R, &lat);
        double mx = 0; for (size_t i = (size_t) lat; i < L.size(); ++i) mx = std::max (mx, std::max (std::fabs (out.l[i] - L[i - (size_t) lat]), std::fabs (out.r[i] - R[i - (size_t) lat])));
        CHECK (mx < 1e-6, "everything off: output equals the input, delayed by the reported latency of %d samples (%.1f ms), max error %.2e", lat, 1000.0 * lat / fs, mx);
        CHECK (lat > 0 && 1000.0 * lat / fs < 6.0, "latency stays small (%.1f ms)", 1000.0 * lat / fs);
    }

    // ---------------------------------------------------------------- separation
    {
        auto xt = [&] (double f, double amt)
        {
            bbw::Params p = allOff(); p.sepOn = true; p.sepAmt = amt;
            const auto a = sine (fs, f, -12.0, 3.0); std::vector<double> z (a.size(), 0.0);
            const auto o = run (p, fs, a, z);
            return rmsDb (o.r, (size_t) fs, (size_t) fs) - rmsDb (o.l, (size_t) fs, (size_t) fs);
        };
        const double lo = xt (1000.0, 0.5), hi = xt (8000.0, 0.5), off0 = xt (1000.0, 0.0), full = xt (8000.0, 1.0);
        std::printf ("  separation at 50 %%: %.1f dB at 1 kHz, %.1f dB at 8 kHz; at 100 %%: %.1f dB at 8 kHz\n", lo, hi, full);
        CHECK (lo < -22.0 && lo > -34.0, "1 kHz crosstalk %.1f dB (normal cartridge range)", lo);
        CHECK (hi > lo + 4.0 && hi < -12.0, "highs separate worse than mids: 8 kHz %.1f dB vs 1 kHz %.1f dB", hi, lo);
        CHECK (full > hi + 3.0 && full < -8.0, "100 %% is clearly narrower (%.1f dB) but never mono", full);
        CHECK (off0 < -90.0, "amount 0: no leakage (%.0f dB)", off0);
    }

    // ---------------------------------------------------------------- groove distortion
    {
        auto thd = [&] (double f, double lvl, double amt, double pos, double* h2o = nullptr, double* h3o = nullptr)
        {
            bbw::Params p = allOff(); p.grooveOn = true; p.grooveAmt = amt; p.groovePos = pos;
            const auto a = sine (fs, f, lvl, 3.0); const auto o = run (p, fs, a, a);
            const size_t st = (size_t) fs, N = (size_t) fs;
            const double f1 = harmonic (o.l, st, N, f, fs), h2 = harmonic (o.l, st, N, 2 * f, fs), h3 = harmonic (o.l, st, N, 3 * f, fs);
            if (h2o) { *h2o = h2 / f1; }
            if (h3o) { *h3o = h3 / f1; }
            return 100.0 * std::sqrt (h2 * h2 + h3 * h3) / f1;
        };
        double h2 = 0, h3 = 0;
        const double q = thd (5000.0, -34.0, 0.5, 0.35), m = thd (5000.0, -22.0, 0.5, 0.35, &h2, &h3), l = thd (5000.0, -12.0, 0.5, 0.35);
        std::printf ("  groove distortion, 5 kHz: %.2f %% at -34 dBFS, %.2f %% at -22, %.2f %% at -12\n", q, m, l);
        CHECK (q < 0.3, "quiet highs stay clean (%.2f %%)", q);
        CHECK (l > 1.0 && l < 12.0 && l > 3.0 * q, "loud highs distort, in a realistic range (%.2f %%), and it grows with level", l);
        CHECK (h2 > 1.5 * h3, "mostly 2nd harmonic, like tracing distortion (%.3f vs %.3f)", h2, h3);
        const double low = thd (200.0, -10.0, 1.0, 1.0);
        CHECK (low < 0.1, "bass and mids stay clean even at full settings (%.3f %%)", low);
        const double outer = thd (5000.0, -18.0, 0.6, 0.0), inner = thd (5000.0, -18.0, 0.6, 1.0);
        CHECK (inner > 1.6 * outer, "inside of the record distorts more: %.2f %% vs %.2f %%", inner, outer);
        CHECK (thd (5000.0, -12.0, 0.0, 0.35) < 0.05, "amount 0: no distortion");

        // two bright tones: difference tone = the fuzz
        bbw::Params p = allOff(); p.grooveOn = true; p.grooveAmt = 0.8; p.groovePos = 0.5;
        auto a = sine (fs, 5000.0, -18.0, 3.0); const auto b = sine (fs, 6500.0, -18.0, 3.0);
        for (size_t i = 0; i < a.size(); ++i) a[i] += b[i];
        const auto o = run (p, fs, a, a);
        const double dtone = harmonic (o.l, (size_t) fs, (size_t) fs, 1500.0, fs) / harmonic (o.l, (size_t) fs, (size_t) fs, 5000.0, fs);
        CHECK (dtone > 0.002, "two bright tones make a difference tone (the grit): %.2f %%", 100.0 * dtone);
    }

    // ---------------------------------------------------------------- cartridge
    {
        auto gain = [&] (double f, const bbw::Params& p)
        {
            const auto a = sine (fs, f, -20.0, 2.0); const auto o = run (p, fs, a, a);
            return rmsDb (o.l, (size_t) fs, (size_t) (0.5 * fs)) - rmsDb (a, (size_t) fs, (size_t) (0.5 * fs));
        };
        bbw::Params p = allOff(); p.cartOn = true;
        const double g1 = gain (1000.0, p), g4 = gain (4200.0, p), g16 = gain (std::min (16000.0, 0.4 * fs), p);
        std::printf ("  cartridge: 1 kHz %.2f dB, 4.2 kHz %.2f dB, top %.2f dB\n", g1, g4, g16);
        CHECK (g4 - g1 > 0.6 && g4 - g1 < 2.4, "presence bump of about 1.2 dB at 4 kHz (%.2f dB)", g4 - g1);
        if (fs > 40000.0) CHECK (g16 - g1 < -2.0, "top end is rounded off above 14 kHz (%.2f dB)", g16 - g1);
        bbw::Params q = p; q.cartTop = 9000.0; bbw::Params w = p; w.cartTop = 18000.0;
        const double gq = gain (std::min (12000.0, 0.4 * fs), q), gw = gain (std::min (12000.0, 0.4 * fs), w);
        CHECK (gq < gw - 3.0, "the Top end knob moves the roll-off (9 kHz setting %.1f dB vs 18 kHz setting %.1f dB at 12 kHz)", gq, gw);
        p.cartBump = 0.0; const double g0 = gain (4200.0, p) - gain (1000.0, p);
        CHECK (std::fabs (g0) < 0.5, "presence 0 = flat mids (%.2f dB)", g0);
    }

    // ---------------------------------------------------------------- rumble and warp
    {
        bbw::Params p = allOff(); p.rumbleOn = true; p.rumbleAmt = 0.5;
        std::vector<double> z ((size_t) (20.0 * fs), 0.0);
        const auto o = run (p, fs, z, z);
        const double all = rmsDb (o.l, (size_t) (2 * fs), (size_t) (18 * fs));
        const double lowB = bandRmsDb (o.l, fs, 5.0, 50.0, (size_t) (2 * fs)), highB = bandRmsDb (o.l, fs, 100.0, 0.4 * fs, (size_t) (2 * fs));
        std::printf ("  rumble 50 %%: %.1f dBFS rms, below 50 Hz %.1f dB, above 100 Hz %.1f dB\n", all, lowB, highB);
        CHECK (all < -55.0 && all > -75.0, "rumble level is very low (%.1f dBFS)", all);
        CHECK (lowB > highB + 18.0, "rumble sits below 50 Hz (%.1f dB above the rest)", lowB - highB);
        p.rumbleAmt = 0.0; const auto o2 = run (p, fs, z, z);
        CHECK (rmsDb (o2.l, (size_t) (2 * fs), (size_t) (10 * fs)) < -150.0, "rumble 0: nothing");
    }
    {
        // warp: measure the pitch movement of a pure tone, one cycle at a time
        auto pitchDev = [&] (double amt, int speed, double* explained)
        {
            bbw::Params p = allOff(); p.warpOn = true; p.warpAmt = amt; p.crackSpeed = speed;
            const double f0 = 1000.0; const auto a = sine (fs, f0, -12.0, 30.0); const auto o = run (p, fs, a, a);
            std::vector<double> t, dev; double last = -1.0;
            for (size_t i = (size_t) fs; i + 1 < o.l.size(); ++i)
                if (o.l[i] <= 0.0 && o.l[i + 1] > 0.0)
                {
                    const double x = (double) i + (-o.l[i]) / (o.l[i + 1] - o.l[i]);
                    if (last > 0.0) { const double per = x - last; t.push_back (x / fs); dev.push_back (fs / per / f0 - 1.0); }
                    last = x;
                }
            double mn = 1e9, mx = -1e9, mean = 0; for (double d : dev) { mean += d; } mean /= (double) dev.size();
            for (double d : dev) { mn = std::min (mn, d - mean); mx = std::max (mx, d - mean); }
            if (explained)
            {
                const double fr = speed == bbw::k45 ? 0.75 : 1.0 / (60.0 / 33.3333);
                double sc = 0, ss = 0, var = 0; for (size_t i = 0; i < dev.size(); ++i) { const double d = dev[i] - mean; sc += d * std::cos (2 * kPi * fr * t[i]); ss += d * std::sin (2 * kPi * fr * t[i]); var += d * d; }
                // fraction of the variance carried by the once-per-turn component
                *explained = (2.0 * (sc * sc + ss * ss) / (double) dev.size()) / (var + 1e-30);
            }
            return std::max (mx, -mn);
        };
        double ex = 0, ex45 = 0;
        const double full = pitchDev (1.0, bbw::k33, &ex), none = pitchDev (0.0, bbw::k33, nullptr), full45 = pitchDev (1.0, bbw::k45, &ex45);
        std::printf ("  warp: +/-%.3f %% pitch at 100 %%, once-per-turn share %.2f (33), %.2f (45)\n", 100.0 * full, ex, ex45);
        CHECK (full > 0.0003 && full < 0.0012, "warp at 100 %% moves the pitch by about 0.06 %% (+/-%.3f %%)", 100.0 * full);
        CHECK (none < 0.00005, "warp 0: pitch is steady (%.4f %%)", 100.0 * none);
        CHECK (ex > 0.5 && ex45 > 0.5, "the movement repeats once per turn (33 rpm %.2f, 45 rpm %.2f of the variance)", ex, ex45);
        (void) full45;
    }

    // ---------------------------------------------------------------- lathe cut: mono bass and highs limiter
    {
        const size_t s0 = (size_t) (1.0 * fs), cnt = (size_t) (0.5 * fs);
        auto amp = [&] (const std::vector<double>& x, double f)
        {
            double a = 0, b = 0; for (size_t i = 0; i < cnt; ++i) { const double ph = 2.0 * kPi * f * (double) (s0 + i) / fs; a += x[s0 + i] * std::cos (ph); b += x[s0 + i] * std::sin (ph); }
            return 2.0 * std::hypot (a, b) / (double) cnt;
        };
        // side-only tones (left and right in opposite phase)
        auto sideLoss = [&] (const bbw::Params& p, double f)
        {
            const auto x = sine (fs, f, -14.0, 2.0); std::vector<double> nx (x.size()); for (size_t i = 0; i < x.size(); ++i) nx[i] = -x[i];
            const Stereo o = run (p, fs, x, nx);
            return 20.0 * std::log10 (amp (o.l, f) / amp (x, f) + 1e-12);
        };
        bbw::Params p = allOff(); p.monoOn = true; p.monoHz = 150.0;
        const double s50 = sideLoss (p, 50.0), s1k = sideLoss (p, 1000.0), s300 = sideLoss (p, 300.0);
        CHECK (s50 < -20.0, "mono bass: stereo difference at 50 Hz removed (%.1f dB)", s50);
        CHECK (std::fabs (s1k) < 0.3, "mono bass: stereo width at 1 kHz untouched (%.2f dB)", s1k);
        CHECK (s300 > -3.0, "mono bass: stereo width an octave above the corner mostly kept (%.1f dB at 300 Hz)", s300);
        p.monoHz = 300.0; const double s150b = sideLoss (p, 150.0);
        p.monoHz = 60.0;  const double s150c = sideLoss (p, 150.0);
        CHECK (s150b < s150c - 6.0, "the Below knob moves the corner (150 Hz side: %.1f dB at 300, %.1f dB at 60)", s150b, s150c);
        // mono content (left = right) passes unchanged
        { const auto x = sine (fs, 60.0, -14.0, 2.0); bbw::Params q = allOff(); q.monoOn = true; const Stereo o = run (q, fs, x, x);
          CHECK (std::fabs (20.0 * std::log10 (amp (o.l, 60.0) / amp (x, 60.0))) < 0.05, "mono bass: a mono kick/bass passes unchanged"); }
        // off = exact bypass
        { std::vector<double> L, R; makeBeat (L, R, fs, 2.0, 0.2); const Stereo o = run (allOff(), fs, L, R); int lat = 0; run (allOff(), fs, L, R, &lat);
          double err = 0; for (size_t i = (size_t) lat; i < L.size(); ++i) err = std::max (err, std::fabs (o.l[i] - L[i - (size_t) lat]));
          CHECK (err < 1.0e-6, "lathe off: still an exact delayed copy (error %.2e)", err); }

        // highs limiter
        auto gainHi = [&] (const bbw::Params& q, double f, double db)
        {
            const auto x = sine (fs, f, db, 1.5); const Stereo o = run (q, fs, x, x);
            return 20.0 * std::log10 (amp (o.l, f) / amp (x, f) + 1e-12);
        };
        bbw::Params e = allOff(); e.essOn = true; e.essAmt = 0.5;
        const double loud = gainHi (e, 7000.0, -6.0), quiet = gainHi (e, 7000.0, -30.0), mid = gainHi (e, 1000.0, -6.0);
        CHECK (loud < -2.0, "highs limiter: a loud 7 kHz sibilant is held down (%.1f dB at -6 dBFS)", loud);
        CHECK (std::fabs (quiet) < 0.3, "highs limiter: a quiet 7 kHz is untouched (%.2f dB)", quiet);
        CHECK (std::fabs (mid) < 0.3, "highs limiter: loud 1 kHz is untouched (%.2f dB)", mid);
        e.essAmt = 1.0; const double more = gainHi (e, 7000.0, -6.0);
        e.essAmt = 0.0; const double zero = gainHi (e, 7000.0, -6.0);
        CHECK (more < loud - 1.0, "Amount: more amount holds loud highs down more (%.1f dB at 100 %% vs %.1f dB at 50 %%)", more, loud);
        CHECK (std::fabs (zero) < 0.05, "Amount at 0 %% does nothing (%.3f dB)", zero);
        // does not move the image: left and right get the same reduction
        { e.essAmt = 0.8; const auto x = sine (fs, 7000.0, -6.0, 1.5); std::vector<double> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = 0.5 * x[i];
          const Stereo o = run (e, fs, x, y); const double rl = amp (o.l, 7000.0) / amp (x, 7000.0), rr = amp (o.r, 7000.0) / amp (y, 7000.0);
          CHECK (std::fabs (20.0 * std::log10 (rl / rr)) < 0.3, "highs limiter is linked: the stereo image does not move (%.2f dB)", 20.0 * std::log10 (rl / rr)); }
        // no clicks when switching either part
        for (int part = 0; part < 2; ++part)
        {
            const auto x = sine (fs, 220.0, -14.0, 3.0); const double nat = 2.0 * kPi * 220.0 / fs * dbToLin (-14.0);
            std::unique_ptr<bbw::VinylChain> c (new bbw::VinylChain()); bbw::Params q = allOff(); c->prepare (fs); c->setParams (q); c->reset();
            std::vector<double> nx (x.size()); for (size_t i = 0; i < x.size(); ++i) nx[i] = 0.3 * x[i];
            double prev = 0, worst = 0; const size_t blk = (size_t) (0.25 * fs);
            for (size_t i = 0; i < x.size(); ++i)
            {
                if (i % blk == 0) { const bool on = (i / blk) % 2 == 1; if (part == 0) q.monoOn = on; else q.essOn = on; c->setParams (q); }
                double l = x[i], r = nx[i]; c->processFrame (l, r); if (i > blk) worst = std::max (worst, std::fabs (l - prev)); prev = l;
            }
            CHECK (worst < nat * 2.2, "switching the %s on/off makes no click (largest step %.4f, natural %.4f)", part == 0 ? "mono bass" : "highs limiter", worst, nat);
        }
    }

    // ---------------------------------------------------------------- crackle
    {
        auto crack = [&] (int cond, double amt, double pops, double surf, double react, int speed, double rec, double secs, double dustScale = 1.0)
        {
            bbw::Params p = allOff(); p.crackOn = true; p.crackCond = cond; p.crackAmt = amt; p.crackPops = pops; p.crackSurface = surf;
            p.crackReact = react; p.crackSpeed = speed; p.record = rec; p.dustScale = dustScale;
            std::vector<double> z ((size_t) (secs * fs), 0.0);
            return run (p, fs, z, z);
        };
        double prev = -200.0; bool inc = true; double rmsP = 0;
        for (int c = 0; c < 4; ++c)
        {
            const auto o = crack (c, 0.5, 0.5, 0.5, 0.5, bbw::k33, 1.0, 20.0);
            const double r = rmsDb (o.l, (size_t) (2 * fs), (size_t) (18 * fs));
            double pk = 0; for (double v : o.l) pk = std::max (pk, std::fabs (v));
            std::printf ("  condition %d: %.1f dBFS rms, peak %.1f dBFS\n", c, r, linToDb (pk));
            if (c > 0 && r < prev + 2.0) inc = false;
            if (c == 1) rmsP = r;
            CHECK (linToDb (pk) < -15.0, "condition %d: the loudest pop stays far below the music (%.1f dBFS)", c, linToDb (pk));
            prev = r;
        }
        CHECK (inc, "each condition (Mint, Played, Worn, Beat up) is clearly noisier than the one before");
        CHECK (rmsP < -52.0 && rmsP > -66.0, "Played at default: surface noise level is realistic (%.1f dBFS rms)", rmsP);

        // thumps: pops carry the low "thump" of the arm
        const auto withPops = crack (bbw::kWorn, 0.5, 1.0, 0.0, 0.0, bbw::k33, 3.0, 60.0, 0.0);
        const auto noPops = crack (bbw::kMint, 0.5, 0.0, 0.0, 0.0, bbw::k33, 3.0, 60.0, 0.0);
        const auto onlyPops = crack (bbw::kMint, 1.0, 1.0, 0.0, 0.0, bbw::k33, 3.0, 120.0, 0.0);
        const double thumpA = bandRmsDb (withPops.l, fs, 30.0, 130.0, (size_t) (2 * fs)), thumpB = bandRmsDb (noPops.l, fs, 30.0, 130.0, (size_t) (2 * fs));
        (void) thumpA;
        const double thumpC = bandRmsDb (onlyPops.l, fs, 30.0, 130.0, (size_t) (2 * fs)), highC = bandRmsDb (onlyPops.l, fs, 1000.0, 0.45 * fs, (size_t) (2 * fs));
        CHECK (thumpC > thumpB + 20.0 && thumpC > highC - 12.0, "pops add a low thump: below 130 Hz the pops are only %.1f dB under their own highs (silent record: %.0f dB)", highC - thumpC, thumpB);

        // pops and dust hit both channels, some in phase (lateral bump) and some out of phase (vertical bump)
        {
            const auto& o = withPops; double rmsL = 0; size_t cnt = 0; for (size_t i = (size_t) fs; i < o.l.size(); ++i) { rmsL += o.l[i] * o.l[i]; ++cnt; }
            rmsL = std::sqrt (rmsL / (double) cnt);
            int events = 0, both = 0, neg = 0, pos = 0; size_t last = 0;
            for (size_t i = (size_t) fs; i < o.l.size(); ++i)
                if (std::fabs (o.l[i]) > 6.0 * rmsL && i > last + (size_t) (0.02 * fs))
                {
                    last = i; ++events;
                    double bestL = 0, bestR = 0; for (size_t k = i; k < i + (size_t) (0.004 * fs) && k < o.l.size(); ++k) { if (std::fabs (o.l[k]) > std::fabs (bestL)) { bestL = o.l[k]; bestR = o.r[k]; } }
                    if (std::fabs (bestR) > 0.25 * std::fabs (bestL)) { ++both; if (bestL * bestR < 0) ++neg; else ++pos; }
                }
            std::printf ("  %d events: %d hit both channels (%d in phase, %d out of phase)\n", events, both, pos, neg);
            CHECK (events > 20 && both > 0.6 * events, "most clicks reach both channels, like one groove (%d of %d)", both, events);
            CHECK (neg >= 0.1 * both && pos >= 0.3 * both, "both lateral (in phase) and vertical (out of phase) bumps happen (%d / %d)", pos, neg);
        }

        // scratches repeat once per turn
        for (int sp = 0; sp < 2; ++sp)
        {
            const double T = sp == bbw::k45 ? 60.0 / 45.0 : 60.0 / 33.3333;
            const auto o = crack (bbw::kBeatUp, 0.5, 0.0, 0.0, 0.0, sp, 5.0, 90.0, 0.0);      // dust off: only the scratches are left
            // energy of ticks above a threshold, in 4 ms bins
            const size_t bin = (size_t) (0.004 * fs), nb = o.l.size() / bin; std::vector<double> e (nb, 0.0);
            for (size_t b = 0; b < nb; ++b) { double m = 0; for (size_t k = 0; k < bin; ++k) m = std::max (m, std::fabs (o.l[b * bin + k])); e[b] = m > dbToLin (-60.0) ? 1.0 : 0.0; }
            auto ac = [&] (double lagS) { const int lag = (int) std::lround (lagS / (0.004)); double best = 0; for (int dl = -3; dl <= 3; ++dl) { double s = 0; for (size_t b = 0; b + (size_t) (lag + dl) < nb; ++b) s += e[b] * e[b + (size_t) (lag + dl)]; best = std::max (best, s); } return best; };
            const double atRev = ac (T), atTwo = ac (2 * T);
            double off = 0; int cnt = 0; for (double f : { 0.37, 0.61, 0.83, 1.13, 1.37 }) { off += ac (T * f * 1.0 + 0.0); ++cnt; }
            off /= cnt;
            std::printf ("  scratches (%s): overlap at 1 turn %.1f, at 2 turns %.1f, at other lags %.1f\n", sp ? "45 rpm" : "33 rpm", atRev, atTwo, off);
            CHECK (atRev > 2.5 * off && atTwo > 2.5 * off, "scratch marks come back exactly once per turn (%s): %.1f / %.1f vs %.1f elsewhere", sp ? "45 rpm" : "33 rpm", atRev, atTwo, off);
        }

        // different records are different, the same record is the same
        const auto r1 = crack (bbw::kWorn, 0.5, 0.5, 0.5, 0.5, bbw::k33, 7.0, 6.0), r1b = crack (bbw::kWorn, 0.5, 0.5, 0.5, 0.5, bbw::k33, 7.0, 6.0), r2 = crack (bbw::kWorn, 0.5, 0.5, 0.5, 0.5, bbw::k33, 8.0, 6.0);
        CHECK (diffDb (r1.l, r1b.l, 100) < -120.0, "the same record number always crackles the same way");
        CHECK (diffDb (r1.l, r2.l, 100) > -10.0, "a different record number gives different dust and scratches");

        // dust comes in clumps
        {
            const auto o = crack (bbw::kMint, 1.0, 0.0, 0.0, 0.0, bbw::k33, 9.0, 300.0);
            std::vector<int> bins ((size_t) (300.0 / 0.5), 0); size_t last = 0; bool any = false;
            for (size_t i = 0; i < o.l.size(); ++i) if (std::fabs (o.l[i]) > dbToLin (-75.0) && (!any || i > last + (size_t) (0.01 * fs))) { last = i; any = true; ++bins[std::min (bins.size() - 1, (size_t) ((double) i / fs / 0.5))]; }
            double mean = 0, var = 0; for (int b : bins) mean += b; mean /= (double) bins.size(); for (int b : bins) var += (b - mean) * (b - mean); var /= (double) bins.size();
            std::printf ("  dust: %.2f events per half second, dispersion %.2f\n", mean, var / mean);
            CHECK (mean > 0.5 && var / mean > 1.2, "dust arrives in clumps, not evenly (dispersion %.2f > 1.2)", var / mean);
        }

        // reacts to the music
        {
            auto noiseWith = [&] (double progDb, double react)
            {
                bbw::Params p = allOff(); p.crackOn = true; p.crackReact = react; p.record = 4.0;
                std::vector<double> a (L.size()); for (size_t i = 0; i < a.size(); ++i) a[i] = mono[i] * dbToLin (progDb);
                std::vector<double> a2 = a; const auto o = run (p, fs, a, a2); const auto ref = run (allOff(), fs, a, a2);
                std::vector<double> d (a.size()); for (size_t i = 0; i < a.size(); ++i) d[i] = o.l[i] - ref.l[i];
                return rmsDb (d, s0, d.size() - s0 - 100);
            };
            const double loud1 = noiseWith (6.0, 1.0), loud0 = noiseWith (6.0, 0.0), quiet1 = noiseWith (-40.0, 1.0), quiet0 = noiseWith (-40.0, 0.0);
            std::printf ("  react: loud music %.1f dB (react 100 %%) vs %.1f dB (0 %%); quiet music %.1f vs %.1f dB\n", loud1, loud0, quiet1, quiet0);
            CHECK (loud1 > loud0 + 1.5, "loud passages make more noise when React is up (+%.1f dB)", loud1 - loud0);
            CHECK (std::fabs (quiet1 - quiet0) < 1.0, "quiet passages are not affected (%.2f dB)", quiet1 - quiet0);
        }
    }

    // ---------------------------------------------------------------- ceiling, silence, clicks, extremes, CPU
    {
        std::vector<double> bL, bR; makeBeat (bL, bR, fs, 8.0, 1.0);
        for (double ceil : { -1.0, -3.0 })
        {
            bbw::Params p; p.ceilingDb = ceil; p.crackAmt = 1.0; p.grooveAmt = 1.0; p.outGainDb = 6.0;
            const auto o = run (p, fs, bL, bR);
            const double tp = std::max (measureTruePeakDb (o.l, 2000), measureTruePeakDb (o.r, 2000));
            CHECK (tp < ceil + 0.12, "ceiling %.1f dBTP holds with everything on and +6 dB in (%.2f dBTP)", ceil, tp);
        }
        const auto sil = run (bbw::Params(), fs, zero, zero);
        double pk = 0; for (double v : sil.l) pk = std::max (pk, std::fabs (v));
        CHECK (linToDb (pk) < -18.0, "silence in, only record noise out, far below music (%.1f dBFS peak)", linToDb (pk));
        bbw::Params x; x.sepAmt = x.grooveAmt = x.crackAmt = x.crackPops = x.crackSurface = x.crackReact = x.rumbleAmt = x.warpAmt = x.groovePos = 1.0; x.crackCond = bbw::kBeatUp; x.outGainDb = 12.0;
        std::vector<double> loud = L; for (auto& v : loud) v *= 6.0;
        const auto hot = run (x, fs, loud, loud);
        bool fin = true; for (double v : hot.l) fin &= std::isfinite (v);
        CHECK (fin, "extreme settings: finite");
    }
    {
        // switching a part on or off in the middle of the music does not click
        const auto a = sine (fs, 220.0, -14.0, 3.0);
        for (int part = 0; part < 6; ++part)
        {
            std::unique_ptr<bbw::VinylChain> c (new bbw::VinylChain());
            bbw::Params p; p.crackAmt = 0.002; p.crackSurface = 0.0; c->prepare (fs); c->setParams (p); c->reset();      // crackle itself is made of clicks, so it stays almost silent here
            std::vector<double> ref (a.size()), out (a.size());
            for (size_t i = 0; i < a.size(); ++i)
            {
                if (i == a.size() / 3 || i == 2 * a.size() / 3)
                {
                    const bool on = i != a.size() / 3;
                    switch (part) { case 0: p.sepOn = on; break; case 1: p.grooveOn = on; break; case 2: p.cartOn = on; break; case 3: p.rumbleOn = on; break; case 4: p.warpOn = on; break; default: p.crackOn = on; }
                    c->setParams (p);
                }
                double l = a[i], r = a[i]; c->processFrame (l, r); out[i] = l;
            }
            double worst = 0; for (size_t i = (size_t) fs; i + 1 < out.size(); ++i) worst = std::max (worst, std::fabs (out[i + 1] - out[i]));
            const double natural = dbToLin (-14.0) * 2.0 * kPi * 220.0 / fs;
            CHECK (worst < natural * 1.5 + 0.003, "switching part %d on and off does not click (largest step %.4f, natural %.4f)", part, worst, natural);
        }
    }
    {
        bbw::Params p; std::unique_ptr<bbw::VinylChain> c (new bbw::VinylChain());
        c->prepare (fs); c->setParams (p); c->reset();
        std::vector<float> a (L.begin(), L.end()), b (R.begin(), R.end());
        const auto t0 = std::chrono::steady_clock::now();
        c->process (a.data(), b.data(), (int) a.size());
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double load = 100.0 * sec / 14.0;
        CHECK (load < 10.0 * std::max (1.0, fs / 44100.0), "CPU load %.2f %% of one core", load);
    }

    // ---------------------------------------------------------------- every parameter changes the sound
    {
        bbw::Params base; base.record = 9;
        std::vector<double> bL, bR; makeBeat (bL, bR, fs, 10.0, 0.4);
        for (size_t i = 0; i < bL.size(); ++i) { const double sb = 0.12 * std::sin (2.0 * kPi * 90.0 * (double) i / fs); bL[i] += sb; bR[i] -= sb; const double tt = (double) i / fs; if (std::fmod (tt, 1.0) < 0.1) { const double hs = 0.5 * std::sin (2.0 * kPi * 7000.0 * tt); bL[i] += hs; bR[i] += hs; } }   // and a loud sibilant burst each second, for the highs limiter   // some stereo bass, for the mono-bass controls
        const auto ref = run (base, fs, bL, bR);
        for (size_t k = 0; k < n; ++k)
        {
            const auto& d = defs[k];
            if (std::string (d.id) == "ceiling") continue;                      // only acts on peaks above it: covered by the ceiling test above
            float cur = 0; if (d.d) cur = (float) (base.*(d.d)); else if (d.b) cur = (base.*(d.b)) ? 1.f : 0.f; else cur = (float) (base.*(d.i));
            std::vector<float> trials;
            if (d.kind == bwp::kBool) trials.push_back (cur > 0.5f ? 0.f : 1.f);
            else if (d.kind == bwp::kChoice) { for (int c = 0; c < bwp::choiceCount (d.choices); ++c) if (c != (int) cur) trials.push_back ((float) c); }
            else { trials.push_back (d.lo); trials.push_back (d.hi); }
            double worst = -300;
            for (float t : trials)
            {
                if (d.kind == bwp::kFloat && std::fabs (t - cur) < 1e-6f) continue;
                bbw::Params p = base; bwp::applyValue (p, d, t);
                worst = std::max (worst, diffDb (run (p, fs, bL, bR).l, ref.l, (size_t) (2 * fs)));
            }
            const bool quietOne = std::string (d.id) == "rumbleAmt" || std::string (d.id) == "rumbleOn" || std::string (d.id) == "crackSpeed";
            CHECK (worst > (quietOne ? -90.0 : -75.0), "%s changes the sound (difference %.1f dB)", d.id, worst);
        }
    }

    std::printf ("%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
