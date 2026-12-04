// Boom Bap Vinyl: the last plugin in the chain, after the master. It cuts the finished master to a record and plays it back:
//
//   CUT        (the lathe) what a cutting lathe cannot cut: bass is made mono below ~150 Hz (wide bass would throw the needle out),
//              and loud S sounds / harsh highs are limited (the cutter head cannot follow them)
//   WARP       the record is never perfectly centred or flat: a tiny once-per-turn wobble in pitch and level (0.55 Hz at 33 1/3 rpm)
//   SEPARATION a groove cannot keep left and right apart (cartridge and groove-wall coupling), worse in the highs: narrower, slightly blurred image
//   GROOVE     the stylus tip cannot trace very fast wiggles: loud highs (S, hats, snares) get a soft fuzzy distortion that grows with level
//              (2nd harmonic + intermodulation) and soft-limits when the needle loses the groove. "Inside of record" = shorter wavelengths: worse.
//   CARTRIDGE  small presence bump in the upper mids, rounded top end
//   RUMBLE     low turntable / bearing rumble, slowly breathing once per turn
//   CRACKLE    dust ticks (clumpy), pops (with the low thump of the arm), scratches that repeat once per turn, groove "frying" and rustle.
//              Stereo behaviour of a 45/45 groove: lateral bumps hit both channels in phase, vertical bumps out of phase, some hit one wall only.
//              It reacts a little to the music: louder, wider groove modulation = more noise and more mistracking pops.
//   then a -1 dBTP safety limiter (noise and distortion are added after the master).
// JUCE-free.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>
#include "DSP.h"

namespace bbw
{
using namespace bb;

enum Condition { kMint = 0, kPlayed = 1, kWorn = 2, kBeatUp = 3 };
enum Speed { k33 = 0, k45 = 1 };

struct Params
{
    bool   monoOn = true;     double monoHz = 150.0;                                  // lathe: bass to mono below this
    bool   essOn = true;      double essAmt = 0.5;                                    // lathe: loud sibilance / harsh highs limited
    bool   sepOn = true;      double sepAmt = 0.5;
    bool   grooveOn = true;   double grooveAmt = 0.5;   double groovePos = 0.35;     // 0 = outer groove, 1 = inner groove
    bool   cartOn = true;     double cartTop = 14000.0; double cartBump = 1.2;       // top-end corner Hz, presence bump dB
    bool   rumbleOn = true;   double rumbleAmt = 0.4;
    bool   warpOn = true;     double warpAmt = 0.4;
    bool   crackOn = true;    int    crackCond = kPlayed;  double crackAmt = 0.5;  double crackPops = 0.5;
                              double crackSurface = 0.5;   double crackReact = 0.5; int crackSpeed = k33;
    double record = 1.0;      // 1..99: which record (where its scratches are, how its dust falls)
    double outGainDb = 0.0;   double ceilingDb = -1.0;
    double dustScale = 1.0;   // internal (tests): scales the random dust only, not the scratches
};

// --------------------------------------------------------------------------------------------------------------------
// One channel's "needle output" for clicks: every click type is an impulse into a small filter bank.
struct ClickVoice
{
    struct OnePole { double a = 0.3, s = 0, g = 1.0; inline double run (double x) { s += a * (x - s); return s * g; } };

    OnePole bright, dull, body;               // click bodies
    Biquad ring[3];  double ringG[3] = { 1, 1, 1 };      // stylus / cantilever ring
    Biquad low[2];   double lowG[2] = { 1, 1 };          // arm and cartridge thump
    double dc = 0, dcA = 0.01;
    // excitation for the current sample
    double uBright = 0, uDull = 0, uBody = 0, uRing[3] = { 0, 0, 0 }, uLow[2] = { 0, 0 };

    static double peakOf (Biquad b)
    {
        double pk = 0; for (int i = 0; i < 4096; ++i) pk = std::max (pk, std::fabs (b.process (i == 0 ? 1.0 : 0.0)));
        return pk;
    }

    void prepare (double fs)
    {
        auto pole = [fs] (OnePole& p, double fc) { p.a = 1.0 - std::exp (-2.0 * kPi * fc / fs); p.g = 1.0 / p.a; p.s = 0; };
        pole (bright, std::min (9000.0, 0.4 * fs)); pole (dull, 2200.0); pole (body, 1200.0);
        const double rf[3] = { 2300.0, 3700.0, 5800.0 };
        for (int i = 0; i < 3; ++i) { ring[i].c = makeBandpass (fs, std::min (rf[i], 0.42 * fs), 7.0); ring[i].reset(); ringG[i] = 1.0 / peakOf (ring[i]); ring[i].reset(); }
        const double lf[2] = { 58.0, 96.0 };
        for (int i = 0; i < 2; ++i) { low[i].c = makeBandpass (fs, lf[i], 5.0); low[i].reset(); lowG[i] = 1.0 / peakOf (low[i]); low[i].reset(); }
        dcA = 1.0 - std::exp (-2.0 * kPi * 70.0 / fs);
        dc = 0; clearExcitation();
    }
    void clearExcitation() { uBright = uDull = uBody = 0; for (auto& r : uRing) r = 0; for (auto& l : uLow) l = 0; }

    inline double run()
    {
        double tick = bright.run (uBright) + dull.run (uDull) + body.run (uBody);
        for (int i = 0; i < 3; ++i) tick += ringG[i] * ring[i].process (uRing[i]);
        dc += dcA * (tick - dc);
        double y = tick - dc;                                // ticks have no DC; the thump below is meant to be low
        for (int i = 0; i < 2; ++i) y += lowG[i] * low[i].process (uLow[i]);
        clearExcitation();
        return y;
    }
    void reset() { bright.s = dull.s = body.s = 0; for (auto& b : ring) b.reset(); for (auto& b : low) b.reset(); dc = 0; clearExcitation(); }
};

// --------------------------------------------------------------------------------------------------------------------
class Crackle
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        vL.prepare (fs); vR.prepare (fs);
        // shaped surface noise (rustle): two low-passed whites, so it has more lows than highs, like groove noise after the RIAA curve
        nA = 1.0 - std::exp (-2.0 * kPi * 3500.0 / fs); nB = 1.0 - std::exp (-2.0 * kPi * 450.0 / fs);
        rumHp[0].c = rumHp[1].c = makeHighpass (fs, 6.0, 0.71);
        rumLp[0].c = rumLp[1].c = rumLq[0].c = rumLq[1].c = makeLowpass (fs, 38.0, 0.71);
        modNoise.setup (2.5, fs, 777u);
        reseed (1);
        calibrate();
        reset();
    }

    void reset()
    {
        vL.reset(); vR.reset();
        for (auto* b : { &rumHp[0], &rumHp[1], &rumLp[0], &rumLp[1], &rumLq[0], &rumLq[1] }) b->reset();
        sA[0] = sA[1] = sA[2] = sB[0] = sB[1] = sB[2] = 0;
        cluster = 0; level = 0; revPhase = 0; pendingN = 0; peakNow = 0;
        rumSm.v = 0; crackSm.v = 0;
    }

    void setup (const Params& p)
    {
        P = p;
        const int rec = (int) std::lround (p.record);
        if (rec != seededRecord) reseed (rec);
        static const double dust[4]  = { 1.0, 4.0, 10.0, 22.0 };
        static const double pops[4]  = { 0.08, 0.35, 0.9, 2.0 };
        static const double surf[4]  = { -73.0, -67.0, -61.0, -56.0 };      // rms dBFS of the surface noise at the default knob positions
        static const int    marks[4] = { 0, 1, 3, 5 };
        const int c = std::min (3, std::max (0, p.crackCond));
        const double s = 2.0 * p.crackAmt;
        dustRate = dust[c] * s * p.dustScale;
        popRate = pops[c] * s * 2.0 * p.crackPops;
        surfaceDb = surf[c] + 20.0 * std::log10 (std::max (1.0e-3, 2.0 * p.crackSurface)) * (p.crackSurface > 0.001 ? 1.0 : 0.0);
        surfaceOn = p.crackSurface > 0.001 && p.crackAmt > 0.001;
        numMarks = std::min ((int) marks[c], kMaxMarks);
        marksDb = 20.0 * std::log10 (std::max (1.0e-3, s)) * 0.5;
        revSeconds = p.crackSpeed == k45 ? 60.0 / 45.0 : 60.0 / 33.3333;
        react = p.crackReact;
        surfGain = surfaceOn ? dbToLin (surfaceDb) : 0.0;
        rumGain = dbToLin (-78.0 + 24.0 * p.rumbleAmt) * (p.rumbleAmt > 0.001 ? 1.0 : 0.0);
    }

    // Adds the record noise to l, r. `program` is the instantaneous power of the music (for the "reacts to the music" behaviour).
    inline void process (double inL, double inR, double crackleOn, double rumbleOn, double& outL, double& outR)
    {
        const double dt = 1.0 / fs;
        level += levelA * (0.5 * (inL * inL + inR * inR) - level);
        const double lvDb = 10.0 * std::log10 (level + 1.0e-12);
        const double loud = clampd ((lvDb + 40.0) / 25.0, 0.0, 1.0);          // 0 below -40 dB, 1 at -15 dB
        const double reactRate = 1.0 + 1.5 * react * loud, reactAmp = dbToLin (3.0 * react * loud);

        // ---- revolution: scratches repeat once per turn
        double prev = revPhase;
        revPhase += dt / revSeconds;
        if (revPhase >= 1.0) revPhase -= 1.0;
        for (int k = 0; k < numMarks; ++k)
        {
            const bool crossed = revPhase >= prev ? (marks[k].phase > prev && marks[k].phase <= revPhase)
                                                  : (marks[k].phase > prev || marks[k].phase <= revPhase);
            if (crossed) startMark (marks[k], reactAmp);
        }
        // ---- pending burst ticks
        for (int i = 0; i < pendingN; )
        {
            if (--pending[i].delay <= 0) { fireTick (pending[i].db + marksDb, pending[i].d, pending[i].vertical, pending[i].thump); pending[i] = pending[--pendingN]; }
            else ++i;
        }

        // ---- random events
        cluster *= clusterDecay;
        if (rng.uni() < dustRate * reactRate * (1.0 + 2.5 * cluster) * dt)
        {
            cluster = std::min (3.0, cluster + 0.45);
            double d = rng.bi() * 0.6; if (rng.uni() < 0.15) d = rng.uni() < 0.5 ? -1.0 : 1.0;       // some hit one groove wall only
            fireTick (kTickMedDb + 6.0 * gauss() + 20.0 * std::log10 (reactAmp), d, rng.uni() < 0.4, false);
        }
        if (rng.uni() < popRate * reactRate * dt)
        {
            double d = rng.bi() * 0.5; if (rng.uni() < 0.1) d = rng.uni() < 0.5 ? -1.0 : 1.0;
            fireTick (kPopMedDb + 4.0 * gauss() + 20.0 * std::log10 (reactAmp), d, rng.uni() < 0.35, true);
        }
        // groove "frying": many tiny ticks, and rustle
        double surfL = 0, surfR = 0;
        if (surfaceOn)
        {
            const double fry = fryRate * dt;
            if (rng.uni() < fry)
            {
                const double a = std::min (7.0, -std::log (std::max (1.0e-9, rng.uni())));
                const double d = rng.bi() * 0.7; const bool vert = rng.uni() < 0.4;
                vL.uBright += a * fryGain * surfGain * (1.0 + d); vR.uBright += a * fryGain * surfGain * (1.0 - d) * (vert ? -1.0 : 1.0);
            }
            const double w0 = rng.bi(), w1 = rng.bi(), w2 = rng.bi();
            sA[0] += nA * (w0 - sA[0]); sB[0] += nB * (w0 - sB[0]);                 // shared by both channels (the groove is one groove)
            sA[1] += nA * (w1 - sA[1]); sB[1] += nB * (w1 - sB[1]);
            sA[2] += nA * (w2 - sA[2]); sB[2] += nB * (w2 - sB[2]);
            const double shared = sA[0] + 0.8 * sB[0];
            const double mod = clampd (1.0 + 0.22 * modNoise.next(), 0.4, 1.8);        // grains of the vinyl come and go
            const double rust = surfGain * noiseGain * mod * reactAmp;
            surfL = rust * (0.55 * shared + 0.83 * (sA[1] + 0.8 * sB[1]));
            surfR = rust * (0.55 * shared + 0.83 * (sA[2] + 0.8 * sB[2]));
        }
        const double clL = vL.run() * crackGain, clR = vR.run() * crackGain;
        const double cg = crackSm.next (crackleOn);
        const double outClickL = clL * crackleOn, outClickR = clR * crackleOn;
        outL = outClickL + cg * surfL; outR = outClickR + cg * surfR;
        peakNow = std::max (std::max (std::fabs (outL), std::fabs (outR)), peakNow * 0.99985);

        // ---- rumble
        const double rg = rumSm.next (rumbleOn * rumGain);
        if (rg > 1.0e-9)
        {
            const double sh = rumLq[0].process (rumLp[0].process (rumHp[0].process (rng.bi())));
            const double ind = rumLq[1].process (rumLp[1].process (rumHp[1].process (rng.bi())));
            const double breathe = 1.0 + 0.25 * std::sin (2.0 * kPi * revPhase);
            outL += rg * rumbleNorm * breathe * (0.92 * sh + 0.38 * ind);
            outR += rg * rumbleNorm * breathe * (0.92 * sh - 0.38 * ind);
        }
    }

    double revolutionPhase() const { return revPhase; }
    double recentPeakDb() const { return linToDb (peakNow); }
    double revolutionSeconds() const { return revSeconds; }
    double dustPerSecond() const { return dustRate; }

    static constexpr double kTickMedDb = -46.0, kPopMedDb = -38.0, kMarkMedDb = -41.0;
    static constexpr int kMaxMarks = 6;

private:
    struct Mark { double phase = 0, db = -47.0, d = 0, spreadMs = 4.0; int ticks = 5; bool vertical = false, thump = false; };
    struct Pending { int delay = 0; double db = 0, d = 0; bool vertical = false, thump = false; };

    double gauss() { return rng.bi() + rng.bi() + rng.bi(); }          // roughly N(0,1)

    void reseed (int rec)
    {
        seededRecord = rec;
        rng.seed ((uint32_t) (rec * 2654435761u + 977u));
        for (int i = 0; i < 8; ++i) rng.nextU();
        Rng m; m.seed ((uint32_t) (rec * 40503u + 12345u)); for (int i = 0; i < 6; ++i) m.nextU();
        for (int k = 0; k < kMaxMarks; ++k)
        {
            marks[k].phase = 0.05 + 0.9 * m.uni();
            marks[k].db = kMarkMedDb + 5.0 * (m.uni() - 0.5) * 2.0;
            marks[k].d = (m.uni() - 0.5) * 1.2;
            marks[k].spreadMs = 2.0 + 9.0 * m.uni();
            marks[k].ticks = 4 + (int) (m.uni() * 7.0);
            marks[k].vertical = m.uni() < 0.35;
            marks[k].thump = m.uni() < 0.6;
        }
        std::sort (std::begin (marks), std::end (marks), [] (const Mark& a, const Mark& b) { return a.phase < b.phase; });
    }

    // A mark = the stylus riding over one scratch: a burst of ticks, a little different every turn.
    void startMark (const Mark& m, double reactAmp)
    {
        const double jitterDb = 1.5 * rng.bi() + 20.0 * std::log10 (reactAmp);
        const int n = std::max (2, m.ticks + (rng.uni() < 0.5 ? -1 : 1) * (rng.uni() < 0.5 ? 1 : 0));
        for (int i = 0; i < n && pendingN < kMaxPending; ++i)
        {
            Pending& p = pending[pendingN++];
            const double t = (i == 0 ? 0.0 : m.spreadMs * (0.15 + 0.85 * rng.uni()) * (double) i / (double) n + 0.0008 * rng.bi());
            p.delay = 1 + (int) std::lround (std::max (0.0, t) * 0.001 * fs);
            p.db = m.db + jitterDb - 3.0 * (double) i / (double) n + 2.0 * rng.bi();
            p.d = clampd (m.d + 0.08 * rng.bi(), -1.0, 1.0);
            p.vertical = m.vertical;
            p.thump = (i == 0) && m.thump;
        }
    }

    // One click: level in dBFS (peak), where it lands (d = -1 left wall only .. +1 right wall only), lateral or vertical bump, with or without the arm's thump.
    void fireTick (double peakDb, double d, bool vertical, bool thump)
    {
        const double a = dbToLin (std::min (peakDb, -30.0)) * crackGain;
        const double wl = a * (1.0 + d), wr = a * (1.0 - d) * (vertical ? -1.0 : 1.0);
        const double b = rng.uni();                          // how sharp this one is
        const int rIdx = (int) (rng.uni() * 3.0) % 3;
        const bool ringIt = rng.uni() < (thump ? 0.3 : 0.5);
        const int lIdx = (int) (rng.uni() * 2.0) % 2;
        for (int ch = 0; ch < 2; ++ch)
        {
            ClickVoice& v = ch == 0 ? vL : vR;
            const double w = ch == 0 ? wl : wr;
            v.uBright += w * b * 1.0;
            v.uDull += w * (1.0 - b) * 0.9;
            if (ringIt) v.uRing[rIdx] += w * 0.5;
            if (thump) { v.uBody += w * 0.8; v.uDull += w * 0.5; v.uLow[lIdx] += w * 1.5; }
        }
    }

    // Measures the real filter chain once, so that "dB" means what it says (rms of the surface noise, rms of the rumble).
    void calibrate()
    {
        crackGain = 1.0;
        // rustle
        {
            double s0 = 0, s1 = 0, e = 0; Rng r; r.seed (99);
            const int n = (int) (1.0 * fs); for (int i = 0; i < n + 2000; ++i)
            {
                const double w = r.bi(); s0 += nA * (w - s0); s1 += nB * (w - s1);
                const double y = s0 + 0.8 * s1; if (i >= 2000) e += y * y;
            }
            const double rmsShared = std::sqrt (e / n);
            // two independent noises of equal weight: L = 0.55 shared + 0.83 own -> variance (0.55^2 + 0.83^2) = ~1.0 x rmsShared^2
            noiseGain = 1.0 / (rmsShared * std::sqrt (0.55 * 0.55 + 0.83 * 0.83)) * 0.80;        // the rustle carries about 80 % of the rms, the frying the rest
        }
        // frying
        {
            ClickVoice v; v.prepare (fs); Rng r; r.seed (5); double e = 0; const int n = (int) (2.0 * fs);
            fryRate = 650.0;
            for (int i = 0; i < n; ++i)
            {
                if (r.uni() < fryRate / fs) v.uBright += -std::log (std::max (1.0e-9, r.uni()));
                const double y = v.run(); if (i > 2000) e += y * y;
            }
            fryGain = 0.55 / std::sqrt (e / n);
        }
        // rumble
        {
            Biquad h, l, l2; h.c = makeHighpass (fs, 6.0, 0.71); l.c = l2.c = makeLowpass (fs, 38.0, 0.71);
            Rng r; r.seed (3); double e = 0; const int n = (int) (20.0 * fs);
            for (int i = 0; i < n; ++i) { const double y = l2.process (l.process (h.process (r.bi()))); if (i > (int) (2 * fs)) e += y * y; }
            rumbleNorm = 1.0 / std::sqrt (e / (n - 2 * fs));
        }
        levelA = 1.0 - std::exp (-1.0 / (0.15 * fs));
        clusterDecay = std::exp (-1.0 / (0.12 * fs));
    }

    double fs = 44100.0;
    Params P;
    Rng rng;
    ClickVoice vL, vR;
    Mark marks[kMaxMarks];
    static constexpr int kMaxPending = 64;
    Pending pending[kMaxPending];
    int pendingN = 0, seededRecord = -1, numMarks = 0;
    double dustRate = 0, popRate = 0, surfaceDb = -70, marksDb = 0, revSeconds = 1.8, revPhase = 0, react = 0.5;
    double surfGain = 0, rumGain = 0, noiseGain = 1.0, fryGain = 1.0, fryRate = 650.0, rumbleNorm = 1.0, crackGain = 1.0;
    double nA = 0.3, nB = 0.05, sA[3] = { 0, 0, 0 }, sB[3] = { 0, 0, 0 };
    double cluster = 0, clusterDecay = 0.999, level = 0, levelA = 0.0001;
    bool surfaceOn = true;
    double peakNow = 0;
    Biquad rumHp[2], rumLp[2], rumLq[2];
    NoiseLP modNoise;
    Smooth rumSm, crackSm;
public:
    void setupSmoothers() { rumSm.setup (40.0, fs); crackSm.setup (40.0, fs); }
};

// --------------------------------------------------------------------------------------------------------------------
class VinylChain
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        crackle.prepare (fs); crackle.setupSmoothers();
        warpBase = (int) (0.00045 * fs) + 8;
        int sz = 1; while (sz < warpBase * 2 + 64) sz <<= 1;
        warpL.prepare (sz); warpR.prepare (sz);
        xtDelay = std::max (1, (int) std::lround (0.00012 * fs));
        xbL.assign (64, 0.0); xbR.assign (64, 0.0); xw = 0;
        xtHpA = 1.0 - std::exp (-2.0 * kPi * 3000.0 / fs);
        for (int c = 0; c < 2; ++c) { gHp[c].c = makeHighpass (fs, 2200.0, 0.707); }
        envAtk = 1.0 - std::exp (-1.0 / (0.0005 * fs)); envRel = 1.0 - std::exp (-1.0 / (0.020 * fs));
        dcA = 1.0 - std::exp (-2.0 * kPi * 300.0 / fs);
        limiter.prepare (fs); limiter.setCeilingDb (-1.0);
        essAtk = 1.0 - std::exp (-1.0 / (0.0003 * fs)); essRel = 1.0 - std::exp (-1.0 / (0.030 * fs));
        for (auto& b : essLp) b.c = makeLowpass (fs, std::min (4500.0, 0.3 * fs), 0.707);
        lastMonoHz = -1.0;
        for (auto* s : { &monoSm, &essSm, &sepSm, &grooveSm, &cartSm, &warpSm, &crackSm, &rumbleSm, &gAmtSm, &gPosSm, &sepAmtSm, &topSm }) s->setup (25.0, fs);
        reset();
        setParams (P);
    }

    void reset()
    {
        warpL.reset(); warpR.reset(); std::fill (xbL.begin(), xbL.end(), 0.0); std::fill (xbR.begin(), xbR.end(), 0.0); xw = 0;
        xhL = xhR = 0;
        for (auto& h : gHp) h.reset();
        for (auto& b : sideHp) b.reset();
        for (auto& b : essLp) b.reset();
        essEnv = 0; essGr = 0; monoSm.v = P.monoOn ? 1.0 : 0.0; essSm.v = P.essOn ? 1.0 : 0.0;
        envL = envRr = 0; dcL = dcR = 0;
        for (auto* b : { &cpL, &cpR, &clL, &clR }) b->reset();
        crackle.reset(); limiter.reset();
        t = 0; grL = grR = 0;
        sepSm.v = P.sepOn ? 1.0 : 0.0; grooveSm.v = P.grooveOn ? 1.0 : 0.0; cartSm.v = P.cartOn ? 1.0 : 0.0; warpSm.v = P.warpOn ? 1.0 : 0.0;
        crackSm.v = P.crackOn ? 1.0 : 0.0; rumbleSm.v = P.rumbleOn ? 1.0 : 0.0; gAmtSm.v = P.grooveAmt; gPosSm.v = P.groovePos; sepAmtSm.v = P.sepAmt;
        topSm.v = std::min (0.45 * fs, std::max (3000.0, P.cartTop)); lastTop = 0.0;
    }

    void setParams (const Params& p)
    {
        P = p;
        crackle.setup (p);
        revHz = 1.0 / crackle.revolutionSeconds();
        // warp: peak pitch deviation 0.06 % and 0.09 dB level at full amount
        warpAmpSamples = std::min ((double) (warpBase - 4), 0.0006 / (2.0 * kPi * revHz) * fs);
        const double top = std::min (std::max (p.cartTop, 6000.0), 0.45 * fs);
        cartTopHz = top;
        bumpDb = p.cartBump;
        cpL.c = cpR.c = makePeak (fs, 4200.0, 0.9, p.cartBump);
        if (std::fabs (p.monoHz - lastMonoHz) > 0.01) { for (auto& b : sideHp) b.c = makeHighpass (fs, clampd (p.monoHz, 40.0, 400.0), 0.707); lastMonoHz = p.monoHz; }
        outLin = dbToLin (p.outGainDb);
        limiter.setCeilingDb (p.ceilingDb);
    }

    inline void processFrame (double& l, double& r)
    {
        // ---- the lathe: what the cutter cannot cut (always running, so switching never clicks)
        {
            const double mm = monoSm.next (P.monoOn ? 1.0 : 0.0), es = essSm.next (P.essOn ? 1.0 : 0.0);
            // bass to mono: the side signal is high-passed (24 dB/oct), the middle is untouched
            const double m = 0.5 * (l + r), sd = 0.5 * (l - r);
            const double sh = sideHp[1].process (sideHp[0].process (sd));
            const double so = sd + mm * (sh - sd);
            l = m + so; r = m - so;
            // loud sibilance and harsh highs: the part above ~4.5 kHz is brought down when it gets too loud (stereo-linked, so the image does not move)
            const double hl = l - essLp[0].process (l), hr = r - essLp[1].process (r);      // high band = input minus low band, so the bands add back exactly
            const double a = std::max (std::fabs (hl), std::fabs (hr));
            essEnv += (a > essEnv ? essAtk : essRel) * (a - essEnv);
            const double over = std::max (0.0, linToDb (essEnv + 1.0e-9) - (-4.4 - 9.0 * P.essAmt));
            const double grDb = -0.667 * over;                                                     // 3:1 above the threshold
            essGr = grDb;
            const double take = es * std::min (1.0, P.essAmt * 10.0) * (1.0 - dbToLin (grDb));
            l -= hl * take; r -= hr * take;
        }

        const double dl = l, dr = r;

        // ---- warp: once per turn, a hair of pitch and level movement (the delay is always there, so on/off never clicks)
        {
            const double wa = warpSm.next (P.warpOn ? P.warpAmt : 0.0);
            t += 1.0 / fs; if (t > 1.0e6) t = 0.0;
            const double ph = 2.0 * kPi * revHz * t;
            const double mod = std::sin (ph) + 0.3 * std::sin (2.0 * ph + 1.1);
            const double d = (double) warpBase + wa * warpAmpSamples * mod;
            const double g = 1.0 + wa * 0.01 * std::sin (ph + 0.7);
            l = warpL.process (l, d) * g; r = warpR.process (r, d) * g;
        }

        // ---- separation: left and right leak into each other, more in the highs, a touch late
        {
            const double a = sepAmtSm.next (P.sepAmt) * sepSm.next (P.sepOn ? 1.0 : 0.0);
            const double amt = P.sepAmt > 0.0 ? a : 0.0;
            xbL[(size_t) (xw & 63)] = l; xbR[(size_t) (xw & 63)] = r;
            const double lD = xbL[(size_t) ((xw - xtDelay) & 63)], rD = xbR[(size_t) ((xw - xtDelay) & 63)];
            ++xw;
            xhL += xtHpA * (lD - xhL); xhR += xtHpA * (rD - xhR);
            const double hpL = lD - xhL, hpR = rD - xhR;
            const double klo = dbToLin (-34.0 + 12.0 * amt) * std::min (1.0, amt * 10.0);
            const double khi = dbToLin (-26.0 + 14.0 * amt) * std::min (1.0, amt * 10.0);
            const double nl = l + klo * rD + khi * hpR, nr = r + klo * lD + khi * hpL;
            l = nl; r = nr;
        }

        // ---- groove: the needle can't follow fast wiggles
        {
            const double on = grooveSm.next (P.grooveOn ? 1.0 : 0.0);
            const double amt = gAmtSm.next (P.grooveAmt), pos = gPosSm.next (P.groovePos);
            const double ae = amt * (1.0 + 0.8 * pos);
            const double thr = -30.0 - 8.0 * pos;
            const double lim = dbToLin (-14.0 + (1.0 - amt) * 8.0 - 4.0 * pos);
            // always running, so that switching it on finds the filters and envelope already settled
            const double gl = groove (l, gHp[0], envL, dcL, ae, amt, thr, lim), gr = groove (r, gHp[1], envRr, dcR, ae, amt, thr, lim);
            l += on * gl; r += on * gr;
        }

        // ---- cartridge
        {
            const double cm = cartSm.next (P.cartOn ? 1.0 : 0.0);
            const double pos = P.grooveOn ? P.groovePos * P.grooveAmt : 0.0;
            const double top = topSm.next (std::min (0.45 * fs, std::max (3000.0, cartTopHz * (1.0 - 0.3 * pos))));
            if (std::fabs (top - lastTop) > 0.002 * top) { clL.c = clR.c = makeLowpass (fs, top, 0.62); lastTop = top; }      // small steps only: no glitch
            const double wl = clL.process (cpL.process (l)), wr = clR.process (cpR.process (r));
            l += cm * (wl - l); r += cm * (wr - r);
        }

        // ---- record noise, then the safety limiter
        {
            double nl = 0, nr = 0;
            crackle.process (dl, dr, crackSm.next (P.crackOn ? 1.0 : 0.0), rumbleSm.next (P.rumbleOn ? 1.0 : 0.0), nl, nr);
            l += nl; r += nr;
        }
        l *= outLin; r *= outLin;
        limiter.process (l, r);
    }

    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i) { double l = L[i], r = R[i]; processFrame (l, r); L[i] = (float) l; R[i] = (float) r; }
    }

    int latencySamples() const { return warpBase + limiter.latency(); }
    double revolutionPhase() const { return crackle.revolutionPhase(); }
    double limiterGainDb() const { return limiter.lastGainDb(); }
    double cutReductionDb() const { return essGr; }                       // how far the lathe is holding the highs down (<= 0)
    double grooveStress() const { return stress; }                       // 0..~0.5: how hard the needle is working
    double crackleLevelDb() const { return crackle.recentPeakDb(); }

private:
    // distortion made by the part of the signal above ~2.2 kHz: 2nd harmonic and difference tones that grow with its level,
    // plus a soft limit when the needle loses the groove
    inline double groove (double x, Biquad& hpf, double& env, double& dc, double ae, double amt, double thrDb, double lim)
    {
        const double hf = hpf.process (x);
        const double a = std::fabs (hf);
        env += (a > env ? envAtk : envRel) * (a - env);
        const double eDb = linToDb (env + 1.0e-9);
        const double u = clampd ((eDb - thrDb) / 24.0, 0.0, 1.0);
        const double r = 0.30 * ae * u * u * (3.0 - 2.0 * u);
        stress = std::max (r, stress * 0.9995);
        const double sq = hf * hf / (env + 1.0e-6);
        dc += dcA * (sq - dc);
        const double d = r * (sq - dc);
        const double q = std::fabs (hf) / lim;
        const double soft = hf / std::pow (1.0 + q * q * q * q, 0.25);
        return d + (soft - hf) * clampd (amt * 8.0, 0.0, 1.0);
    }

    double fs = 44100.0;
    Params P;
    int warpBase = 28, xtDelay = 5, xw = 0;
    double warpAmpSamples = 0, revHz = 0.5556, t = 0, xtHpA = 0.3, xhL = 0, xhR = 0, envAtk = 0.1, envRel = 0.001, dcA = 0.01;
    double stress = 0, envL = 0, envRr = 0, dcL = 0, dcR = 0, grL = 0, grR = 0, outLin = 1.0, cartTopHz = 14000.0, bumpDb = 1.2, lastTop = 0.0;
    DelayLine warpL, warpR;
    std::vector<double> xbL, xbR;
    Biquad gHp[2], cpL, cpR, clL, clR;
    Biquad sideHp[2], essLp[2];
    double essEnv = 0, essGr = 0, essAtk = 0.1, essRel = 0.001, lastMonoHz = -1.0;
    Smooth monoSm, essSm;
    Smooth sepSm, grooveSm, cartSm, warpSm, crackSm, rumbleSm, gAmtSm, gPosSm, sepAmtSm, topSm;
    Crackle crackle;
    TruePeakLimiter limiter;
};
} // namespace bbw
