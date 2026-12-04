// Small radix-2 complex FFT (double precision), no allocation after prepare().
#pragma once

#include <cmath>
#include <utility>
#include <vector>
#include "DSP.h"

namespace bb
{
class Fft
{
public:
    void prepare (int n)
    {
        N = n;
        logN = 0;
        while ((1 << logN) < n) ++logN;
        cosT.assign ((size_t) N / 2, 0.0);
        sinT.assign ((size_t) N / 2, 0.0);
        rev.assign ((size_t) N, 0);
        for (int i = 0; i < N / 2; ++i)
        {
            cosT[(size_t) i] = std::cos (2.0 * kPi * i / N);
            sinT[(size_t) i] = std::sin (2.0 * kPi * i / N);
        }
        for (int i = 0; i < N; ++i)
        {
            int r = 0;
            for (int b = 0; b < logN; ++b)
                if (i & (1 << b)) r |= 1 << (logN - 1 - b);
            rev[(size_t) i] = r;
        }
    }

    int size() const { return N; }
    void forward (double* re, double* im) const { run (re, im, false); }
    void inverse (double* re, double* im) const { run (re, im, true); }   // scaled by 1/N

private:
    void run (double* re, double* im, bool inv) const
    {
        for (int i = 0; i < N; ++i)
        {
            const int j = rev[(size_t) i];
            if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        const double sgn = inv ? 1.0 : -1.0;
        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len >> 1, step = N / len;
            for (int i = 0; i < N; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    const double wr = cosT[(size_t) (k * step)], wi = sgn * sinT[(size_t) (k * step)];
                    const int a = i + k, b = a + half;
                    const double tr = re[b] * wr - im[b] * wi;
                    const double ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr;        im[a] += ti;
                }
            }
        }
        if (inv)
        {
            const double s = 1.0 / N;
            for (int i = 0; i < N; ++i) { re[i] *= s; im[i] *= s; }
        }
    }

    int N = 0, logN = 0;
    std::vector<double> cosT, sinT;
    std::vector<int> rev;
};
} // namespace bb
