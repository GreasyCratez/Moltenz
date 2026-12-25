// mz_resample.h - half-band allpass resampler (our own, from GreasyCratez's fuzz). SPDX-License-Identifier: MIT
#pragma once

#include <cmath>
#include <cstring>

namespace mz {

// ----- half-band polyphase allpass pairs (elliptic design; the standard closed formulas) -------------------------
template <int N> struct HalfBandCoefs
{
    float c[N];
    void design(double tbw)
    {
        const double pi = 3.14159265358979323846;
        double k = std::tan((1.0 - 2.0 * tbw) * pi / 4.0);
        k *= k;
        const double kk = std::pow(1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const int order = 2 * N + 1;
        for (int i = 0; i < N; ++i)
        {
            const int ci = i + 1;
            double num = 0.0, den = 0.0, sign = 1.0;
            for (int m = 0; m < 12; ++m) { num += sign * std::pow(q, m * (m + 1)) * std::sin((2 * m + 1) * ci * pi / order); sign = -sign; }
            sign = -1.0;
            for (int m = 1; m < 12; ++m) { den += sign * std::pow(q, m * m) * std::cos(2 * m * ci * pi / order); sign = -sign; }
            const double ww = num * std::pow(q, 0.25) / (den + 0.5);
            const double ww2 = ww * ww;
            const double x = std::sqrt((1.0 - ww2 * k) * (1.0 - ww2 / k)) / (1.0 + ww2);
            c[i] = (float)((1.0 - x) / (1.0 + x));
        }
    }
};

template <int N> struct HalfBand
{
    float x[N] = {}, y[N] = {};
    void reset() { std::memset(x, 0, sizeof x); std::memset(y, 0, sizeof y); }
    inline float run(const float* c, float in, int first)
    {
        for (int i = first; i < N; i += 2)
        {
            const float out = c[i] * (in - y[i]) + x[i];
            x[i] = in; y[i] = out; in = out;
        }
        return in;
    }
    void up(const float* c, float in, float& a, float& b) { a = run(c, in, 0); b = run(c, in, 1); }
    float down(const float* c, float a, float b) { return 0.5f * (run(c, b, 0) + run(c, a, 1)); }
};

constexpr int kN1 = 8, kN2 = 3;
struct Resampler
{
    HalfBand<kN1> u1, d1;
    HalfBand<kN2> u2, d2;
    void reset() { u1.reset(); d1.reset(); u2.reset(); d2.reset(); }
    void up4(const float* c1, const float* c2, float in, float* o)
    {
        float a, b;
        u1.up(c1, in, a, b);
        u2.up(c2, a, o[0], o[1]);
        u2.up(c2, b, o[2], o[3]);
    }
    float down4(const float* c1, const float* c2, const float* s)
    {
        const float a = d2.down(c2, s[0], s[1]);
        const float b = d2.down(c2, s[2], s[3]);
        return d1.down(c1, a, b);
    }
};

}  // namespace mz
