// Moltenz DSP tests: measurements with limits. Run by tools/run_tests.py. SPDX-License-Identifier: MIT
#include "mz_engine.h"
#include "mz_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace mz;

static int gFail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++gFail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double SR = 44100.0, PI = 3.14159265358979323846;
typedef std::vector<float> Buf;

struct Out { Buf l, r; };

static std::unique_ptr<Engine> make() { std::unique_ptr<Engine> e(new Engine()); e->prepare((float)SR); return e; }

static Out render(const float* v, const Buf& inL, const Buf* inR = nullptr, int block = 128)
{
    static std::unique_ptr<Engine> e = make();   // one engine for all renders: its tables take a while to solve
    e->reset();
    e->set(toSettings(v));
    Out o; o.l.resize(inL.size()); o.r.resize(inL.size());
    const Buf& R = inR ? *inR : inL;
    for (size_t p = 0; p < inL.size(); p += block)
    {
        const int n = (int)std::min((size_t)block, inL.size() - p);
        e->process(&inL[p], &R[p], &o.l[p], &o.r[p], n);
    }
    return o;
}

static void defs(float* v) { for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i]; }

static Buf sine(double f, double amp, double sec)
{
    Buf b((size_t)(sec * SR));
    for (size_t i = 0; i < b.size(); ++i) b[i] = (float)(amp * std::sin(2 * PI * f * i / SR));
    return b;
}

// amplitude of one frequency (Blackman-Harris window)
static double tone(const Buf& x, double f, size_t from, size_t len)
{
    double re = 0, im = 0, ws = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const double t = 2 * PI * i / (len - 1);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        re += w * x[from + i] * std::cos(2 * PI * f * i / SR);
        im += w * x[from + i] * std::sin(2 * PI * f * i / SR);
        ws += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / ws;
}
static double dB(double a) { return 20 * std::log10(a + 1e-12); }
static double rms(const Buf& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return std::sqrt(s / (b - a)); }
static double peak(const Buf& x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }

// ---- level: the same two signals and K-weighting as the family's level_check -------------------------------
static Buf pluckSig()
{
    Buf b((size_t)(8 * SR));
    const double notes[4] = { 110.0, 146.83, 164.81, 98.0 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = i / SR, tn = std::fmod(t, 0.5), f = notes[(int)(t / 0.5) % 4];
        b[i] = (float)(0.5 * std::exp(-tn / 0.12) * (2.0 * std::fmod(tn * f, 1.0) - 1.0));
    }
    return b;
}
static Buf padSig()
{
    Buf b((size_t)(8 * SR));
    const double n[3] = { 220.0, 277.18, 329.63 };
    for (size_t i = 0; i < b.size(); ++i)
    {
        double s = 0;
        for (double f : n) s += 2.0 * std::fmod(i * f / SR, 1.0) - 1.0;
        b[i] = (float)(0.18 * s);
    }
    return b;
}
struct Biquad { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
static double loud(const Buf& x)
{
    Biquad s1, s2;
    { double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan(PI * f0 / SR),
             Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
      s1 = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    { double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan(PI * f0 / SR), a0 = 1 + K / Q + K * K;
      s2 = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 }; }
    double s = 0; size_t n = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double y = s2.run(s1.run(x[i])); if (i >= (size_t)SR) { s += y * y; ++n; } }
    return 10 * std::log10(s / n + 1e-20);
}
static double gPl = 0, gPd = 0;
static double relLevel(const float* v, const Buf& pl, const Buf& pd, double* pk = nullptr)
{
    const Out a = render(v, pl), b = render(v, pd);
    if (pk) *pk = std::max(peak(a.l), peak(b.l));
    gPl = loud(a.l) - loud(pl); gPd = loud(b.l) - loud(pd);
    return 0.5 * (gPl + gPd);
}



static double thd(const Buf& x, double f)
{
    const size_t a = (size_t)SR / 2, n = (size_t)SR / 2;
    const double f0 = tone(x, f, a, n);
    double h = 0; for (int k = 2; k <= 20 && f * k < 20000; ++k) { const double v = tone(x, f * k, a, n); h += v * v; }
    return 100 * std::sqrt(h) / f0;
}
static unsigned gR = 1;
static float white() { gR = gR * 1103515245u + 12345u; return (gR >> 16) / 32768.f - 1.f; }

// the circuit's linear pieces, run alone with the engine's own filters: pre = in..gain stage, post = clipper..EQ input
static double preDb(double f, bool stack = false)
{
    SvfK h; h.set(kHumpHz, kHumpQ, (float)SR); Svf hs; Lp1 in, lp, hp;
    const Buf x = sine(f, 1.0, 0.5); Buf y(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        float v = x[i]; v -= in.run(lpK(kInHz, (float)SR), v);
        v = gyrator(h, hs, v, db2a(kHumpDb - (stack ? 12.f : 0.f)));
        v = lp.run(lpK(kPreLpHz, (float)SR), v); v -= hp.run(lpK(kGainHp, (float)SR), v);
        y[i] = v;
    }
    return dB(tone(y, f, x.size() / 2, x.size() / 2));
}
static double postDb(double f)
{
    SvfK t, b; t.set(kThumpHz, kThumpQ, (float)SR); b.set(kBiteHz, kBiteQ, (float)SR); Svf ts, bs; Lp1 p, dc;
    const Buf x = sine(f, 1.0, 0.8); Buf y(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        float v = kPostFloor * x[i] + (1.f - kPostFloor) * p.run(lpK(kPostLpHz, (float)SR), x[i]);
        v -= dc.run(lpK(14.f, (float)SR), v);
        v = gyrator(t, ts, v, db2a(kThumpDb)); y[i] = gyrator(b, bs, v, db2a(kBiteDb));
    }
    return dB(tone(y, f, x.size() / 2, x.size() / 2));
}
// the whole engine at a level far below the diodes' knee (linear), gate off
static double smallDb(const float* v0, double f)
{
    float v[kNumParams]; std::memcpy(v, v0, sizeof v); v[kGate] = 0;
    const Buf x = sine(f, 1e-5, 0.8);
    return dB(tone(render(v, x).l, f, (size_t)(0.3 * SR), (size_t)(0.5 * SR)) / 1e-5);
}

int main()
{
    const Buf pl = pluckSig(), pd = padSig();
    float v[kNumParams];

    std::printf("== pre-distortion shaping (in front of the gain)\n");
    {
        double pk = -99, pf = 0;
        for (double f = 500; f < 2500; f *= 1.01) { const double d = preDb(f); if (d > pk) { pk = d; pf = f; } }
        std::printf("  50 %+.1f, 106 %+.1f, 300 %+.1f, peak %+.1f at %.0f Hz, 2k %+.1f, 7.2k %+.1f, 12k %+.1f dB\n",
                    preDb(50), preDb(106), preDb(300), pk, pf, preDb(2000), preDb(7200), preDb(12000));
        std::printf("  Stack: peak %+.1f dB\n", preDb(pf, true));
        CHECK(std::fabs(pf - 1000) < 100 && pk - preDb(106) > 14 && pk - preDb(7200) > 14, "no mid hump");
        CHECK(pk - preDb(pf, true) > 9, "Stack does not lower the hump");
    }

    std::printf("== post-distortion shaping (after the clipper, EQ flat)\n");
    {
        double p1 = -99, f1 = 0, p2 = -99, f2 = 0, dip = 99, fd = 0;
        for (double f = 50; f < 250; f *= 1.01) { const double d = postDb(f); if (d > p1) { p1 = d; f1 = f; } }
        for (double f = 2500; f < 9000; f *= 1.01) { const double d = postDb(f); if (d > p2) { p2 = d; f2 = f; } }
        for (double f = 200; f < 3000; f *= 1.02) { const double d = postDb(f); if (d < dip) { dip = d; fd = f; } }
        std::printf("  thump %+.1f dB at %.0f Hz, bite %+.1f at %.0f Hz, floor %+.1f at %.0f Hz, 16k %+.1f\n", p1, f1, p2, f2, dip, fd, postDb(16000));
        CHECK(std::fabs(f1 - 105) < 6, "thump centre %.0f", f1);
        CHECK(std::fabs(f2 - 4900) < 500, "bite centre %.0f", f2);
        CHECK(p1 - dip > 10 && p2 - dip > 6, "no double hump");
    }

    std::printf("== EQ, measured on the whole engine with a tiny signal (re flat)\n");
    {
        defs(v);
        // re flat, less the same move's effect far from the band (that is the loudness make-up, not the EQ)
        auto rel = [&](int p, float val, double f, double far) { float w[kNumParams]; std::memcpy(w, v, sizeof w); w[p] = val; return smallDb(w, f) - smallDb(v, f) - (smallDb(w, far) - smallDb(v, far)); };
        const double lu = rel(kLow, 100, 105, 8000), ld = rel(kLow, 0, 105, 8000), hu = rel(kHigh, 100, 14000, 60), hd = rel(kHigh, 0, 14000, 60), hm = rel(kHigh, 100, 3200, 60);
        std::printf("  Low at 105 Hz %+.1f / %+.1f dB; High at 14 kHz %+.1f / %+.1f dB, at 3.2 kHz %+.1f\n", lu, ld, hu, hd, hm);
        CHECK(std::fabs(lu - 20) < 1 && std::fabs(ld + 20) < 1, "Low range");
        CHECK(std::fabs(hu - 20) < 1.5 && std::fabs(hd + 20) < 1.5, "High range");
        for (float cut : { 100.f, 0.f })
            for (float fq : { 0.f, 50.f, 100.f })
            {
                v[kMidFreq] = fq;
                double best = 0, bf = 0;
                const double want0 = midHz(fq, cut < 50.f);
                for (double f = want0 / 1.6; f < want0 * 1.6; f *= 1.025) { const double d = rel(kMiddle, cut, f, want0 > 1000 ? 30 : 18000); if (std::fabs(d) > std::fabs(best)) { best = d; bf = f; } }
                const double want = midHz(fq, cut < 50.f);
                std::printf("  Middle %s, Freq %3.0f: %+.1f dB at %.0f Hz (set %.0f)\n", cut < 50 ? "cut  " : "boost", fq, best, bf, want);
                CHECK(std::fabs(std::fabs(best) - 15) < 1.2 && std::fabs(bf / want - 1) < 0.08, "Middle");
            }
        auto q = [&](double f0, double Q) {
            SvfK c; c.set((float)f0, (float)Q, (float)SR);
            double lo = 0, hi = 0;
            for (double f = f0 / 4; f < f0 * 4; f *= 1.002)
            {
                Svf s; const Buf x = sine(f, 1.0, 0.4); Buf y(x.size());
                for (size_t i = 0; i < x.size(); ++i) { float bp, lp; c.tick(s, x[i], bp, lp); y[i] = c.k * bp; }
                if (tone(y, f, x.size() / 2, x.size() / 2) >= std::sqrt(0.5)) { if (lo == 0) lo = f; hi = f; }
            }
            return f0 / (hi - lo);
        };
        const double ql = q(kLowHz, kLowQ), qm = q(1000, kMidQ);
        std::printf("  band-pass Q: Low %.2f, Middle %.2f (the same at any boost: constant Q)\n", ql, qm);
        CHECK(std::fabs(ql - 3.1) < 0.2, "Low Q %.2f", ql);
    }

    std::printf("== THD of 220 Hz at -12 dBFS, EQ flat (Dist 0 / 50 / 100)\n");
    for (float d : { 0.f, 50.f, 100.f })
    {
        defs(v); v[kDist] = d;
        const Out o = render(v, sine(220, 0.25, 1.0));
        const double t = thd(o.l, 220);
        std::printf("  Dist %3.0f: THD %3.0f %%, fundamental %.1f dBFS\n", d, t, dB(tone(o.l, 220, (size_t)SR / 2, (size_t)SR / 2)));
        if (d > 0) CHECK(t > 10, "no distortion at Dist %.0f", d);
        std::printf("            1 kHz (the hump) THD %.0f %%\n", thd(render(v, sine(1000, 0.25, 1.0)).l, 1000));
        if (d == 0) CHECK(thd(render(v, sine(1000, 0.25, 1.0)).l, 1000) > 5, "Dist 0 is clean on the hump");
    }

    std::printf("== aliasing, -6 dBFS tone, Dist 100\n");
    for (double tf : { 2000.0, 5000.0 })
    for (int e = 0; e < 3; ++e)
    {
        defs(v); v[kDist] = 100; v[kFizz] = 100; v[kGate] = 0;
        if (e == 1) { v[kHigh] = 100; v[kMiddle] = 100; }
        if (e == 2) { v[kMode] = 1; v[kStack] = 1; }
        const Out o = render(v, sine(tf, 0.5, 1.5));
        const size_t a = (size_t)SR / 2;
        const double f0 = tone(o.l, tf, a, 16384);
        double worst = 0, wf = 0;
        for (double f = 60; f < 20000; f += 3.0)
        {
            if (std::fabs(f - std::round(f / tf) * tf) < 40.0) continue;
            const double m = tone(o.l, f, a, 16384);
            if (m > worst) { worst = m; wf = f; }
        }
        std::printf("  %.0f Hz, case %d: worst alias %6.1f dB below the tone (at %.0f Hz), peak %.2f\n", tf, e, dB(f0) - dB(worst), wf, peak(o.l));
        CHECK(dB(f0) - dB(worst) > 50, "aliases, %.0f Hz case %d", tf, e);
    }

    std::printf("== chords at Init: difference tones re the strongest note\n");
    for (int c = 0; c < 2; ++c)
    {
        const double f1 = 220.0, f2 = c ? 277.18 : 329.63;
        Buf s((size_t)(1.5 * SR));
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float)(0.15 * (std::sin(2 * PI * f1 * i / SR) + std::sin(2 * PI * f2 * i / SR)));
        defs(v);
        const Out o = render(v, s);
        const size_t a = (size_t)SR / 2, n = (size_t)SR;
        const double top = std::max(tone(o.l, f1, a, n), tone(o.l, f2, a, n));
        const double d = tone(o.l, f2 - f1, a, n), im = tone(o.l, 2 * f1 - f2, a, n);
        std::printf("  %s: f2-f1 %.1f dB, 2f1-f2 %.1f dB\n", c ? "third" : "fifth", dB(d / top), dB(im / top));
    }

    std::printf("== gate (default %.0f = %.0f dB): burst, then silence; chatter on a fade\n", kDef[kGate], gateDb(kDef[kGate]));
    {
        auto e = make(); defs(v); e->set(toSettings(v));
        float o[2];
        double openMs = -1, closeMs = -1;
        const int on = (int)(0.5 * SR);
        for (int i = 0; i < (int)(1.2 * SR); ++i)
        {
            float x = i < on ? (float)(0.1 * std::sin(2 * PI * 196 * i / SR)) : 0.f;
            e->process(&x, &x, &o[0], &o[1], 1);
            if (openMs < 0 && e->gateOpen()) openMs = 1000.0 * i / SR;
            if (i > on && closeMs < 0 && !e->gateOpen()) closeMs = 1000.0 * (i - on) / SR;
        }
        std::printf("  opens after %.2f ms, closes %.0f ms after the note stops\n", openMs, closeMs);
        CHECK(openMs >= 0 && openMs < 3, "slow gate");
        CHECK(closeMs > 20 && closeMs < 160, "gate close %.0f ms", closeMs);
        for (double f : { 45.0, 196.0 })
        {
            auto g = make(); defs(v); g->set(toSettings(v));
            int flips = 0; bool was = false;
            for (int i = 0; i < (int)(4 * SR); ++i)
            {
                const double t = i / SR;
                float x = (float)(0.02 * std::exp(-t / 1.0) * std::sin(2 * PI * f * t) + 0.0001 * white());
                g->process(&x, &x, &o[0], &o[1], 1);
                if (g->gateOpen() != was) { was = g->gateOpen(); ++flips; }
            }
            std::printf("  %.0f Hz fading noisy note: gate changed state %d times\n", f, flips);
            CHECK(flips <= 2, "chatter at %.0f Hz: %d", f, flips);
        }
    }

    std::printf("== bypass, silence, idle noise, DC\n");
    {
        defs(v); v[kEngage] = 0;
        Buf n((size_t)SR); for (size_t i = 0; i < n.size(); ++i) n[i] = (float)(0.7 * std::sin(i * 0.37) * std::sin(i * 0.011));
        const Out o = render(v, n);
        CHECK(std::memcmp(o.l.data(), n.data(), n.size() * sizeof(float)) == 0, "bypass is not bit exact");
        defs(v); v[kDist] = 100; v[kLow] = 100; v[kHigh] = 100; v[kMiddle] = 100;
        Buf z((size_t)SR, 0.f);
        const double pz = peak(render(v, z).l);
        CHECK(pz < 1e-5, "silence comes out at %g", pz);
        Buf q((size_t)(2 * SR)); gR = 9; for (float& s : q) s = 5.5e-5f * white();          // -90 dBFS rms
        Buf r((size_t)(2 * SR)); for (float& s : r) s = 5.5e-4f * white();                  // -70 dBFS rms
        defs(v);
        const double a = dB(rms(render(v, q).l, (size_t)SR, q.size())), b = dB(rms(render(v, r).l, (size_t)SR, r.size()));
        v[kGate] = 0; const double c = dB(rms(render(v, r).l, (size_t)SR, q.size()));
        std::printf("  Init idle: -90 dBFS noise -> %.1f dBFS, -70 -> %.1f; with the gate off -70 -> %.1f dBFS\n", a, b, c);
        CHECK(a < -100 && b < -90, "idle noise audible");
        defs(v);
        const Out od = render(v, pd);
        double dc = 0; for (size_t i = (size_t)SR; i < od.l.size(); ++i) dc += od.l[i];
        dc /= (double)(od.l.size() - (size_t)SR);
        std::printf("  DC %.5f\n", dc);
        CHECK(std::fabs(dc) < 0.002, "DC %f", dc);
    }

    std::printf("== Sub Blend keeps an 808 (45 Hz at -12 dBFS), fundamental re input\n");
    {
        defs(v);
        Buf s = sine(45, 0.25, 1.5);
        auto f45 = [&] { return dB(tone(render(v, s).l, 45, (size_t)SR / 2, (size_t)SR) / 0.25); };
        const double a0 = f45(); v[kSub] = 50; const double a50 = f45(); v[kSub] = 100; const double a100 = f45();
        v[kDist] = 100; v[kLow] = 100; const double d100 = f45();
        std::printf("  sub 0 %.1f dB, 50 %.1f, 100 %.1f, 100 with Dist and Low full %.1f dB\n", a0, a50, a100, d100);
        CHECK(a100 > -1.5 && a100 < 1.5 && d100 > -2.0 && d100 < 2.0, "sub lost or doubled: %.1f %.1f", a100, d100);
        CHECK(a50 > -8.0, "clean and distortion cancel at half: %.1f", a50);
    }

    std::printf("== Tight, Fizz, Blend, Mode\n");
    {
        defs(v);
        auto at = [&](double f) { return smallDb(v, f); };
        const double t0 = at(80); v[kTight] = 100; const double t1 = at(80); v[kTight] = 0;
        std::printf("  Tight: 80 Hz %.1f -> %.1f dB\n", t0, t1); CHECK(t1 < t0 - 12, "Tight");
        v[kFizz] = 100; const double h1 = at(10000); v[kFizz] = 0; const double h0 = at(10000); v[kFizz] = 75;
        std::printf("  Fizz: 10 kHz %.1f -> %.1f dB\n", h1, h0); CHECK(h1 > h0 + 15, "Fizz");
        v[kBlend] = 0; const double b = at(1000); v[kBlend] = 100;
        std::printf("  Blend 0: %.2f dB at 1 kHz\n", b); CHECK(std::fabs(b) < 0.3, "Blend dry");
        v[kGate] = 0; const double s0 = thd(render(v, sine(1000, 0.012, 1.0)).l, 1000); v[kMode] = 1; const double s1 = thd(render(v, sine(1000, 0.012, 1.0)).l, 1000);
        std::printf("  Stock / Custom THD on a -38 dBFS 1 kHz tone: %.0f / %.0f %%\n", s0, s1);
        CHECK(s1 < s0, "Custom has no more headroom");
    }

    std::printf("== clicks: every knob, Engage, Stack, Mode, Clip moved while playing\n");
    {
        Buf s = sine(220, 0.25, 4.0), ol(s.size()), orr(s.size());
        auto moves = [&](int step, float* w) {
            w[kLow] = (float)((step * 37) % 101); w[kHigh] = (float)((step * 61) % 101); w[kDist] = (float)((step * 53) % 101);
            w[kMiddle] = (float)((step * 29) % 101); w[kMidFreq] = (float)((step * 71) % 101); w[kSub] = (float)((step % 3) * 50);
            w[kBClip] = (float)((step / 3) % 3); w[kStack] = (step % 4) == 3; w[kMode] = (step % 5) == 4; w[kBlend] = 100.f - (float)(step % 2) * 40.f;
        };
        defs(v); v[kBend] = 1;
        auto e = make();
        e->set(toSettings(v));
        for (size_t p = 0; p < s.size(); p += 128)
        {
            const int n = (int)std::min((size_t)128, s.size() - p);
            const int step = (int)(p / 8192);
            moves(step, v); v[kEngage] = (step % 7) == 6 ? 0.f : 1.f;
            e->set(toSettings(v));
            e->process(&s[p], &s[p], &ol[p], &orr[p], n);
        }
        double jump = 0; for (size_t i = 100; i < ol.size(); ++i) jump = std::max(jump, (double)std::fabs(ol[i] - ol[i - 1]));
        double ref = 0;                                    // the same settings held still
        for (int step = 0; step < 22; ++step)
        {
            defs(v); v[kBend] = 1; moves(step, v);
            const Buf o2 = render(v, Buf(s.begin(), s.begin() + (size_t)SR)).l;
            for (size_t i = (size_t)SR / 2; i < o2.size(); ++i) ref = std::max(ref, (double)std::fabs(o2[i] - o2[i - 1]));
        }
        std::printf("  largest step %.3f, held still %.3f\n", jump, ref);
        CHECK(jump < std::max(1.4 * ref, 0.15), "a click: %.3f", jump);
    }

    std::printf("== Bend off is bit identical\n");
    {
        defs(v);
        const Out a = render(v, pd);
        for (int i = kBHowl; i <= kBCold; ++i) v[i] = 100;
        v[kBClip] = 2;
        const Out b = render(v, pd);
        CHECK(std::memcmp(a.l.data(), b.l.data(), a.l.size() * 4) == 0, "bends leak with Bend off");
        for (int i = kBHowl; i <= kBClip; ++i)
        {
            defs(v); v[kBend] = 1; v[i] = i == kBClip ? 1.f : 100.f;
            const Out c = render(v, pd);
            double d = 0; for (size_t q = 0; q < c.l.size(); ++q) d = std::max(d, (double)std::fabs(c.l[q] - a.l[q]));
            std::printf("  bend %d: largest difference %.3f, peak %.2f\n", i - kBHowl, d, peak(c.l));
            CHECK(d > 0.005, "bend %d does nothing", i);
            CHECK(peak(c.l) < 0.9 && std::isfinite(rms(c.l, 0, c.l.size())), "bend %d unbounded", i);
        }
    }

    std::printf("== levels and programs (K-weighted re bypass)\n");
    {
        for (const ProgDef& p : programs())
        {
            programValues(p, v);
            double pk;
            const double l = relLevel(v, pl, pd, &pk);
            std::printf("  %-20s mean %+5.2f  pluck %+5.2f  pad %+5.2f dB  peak %.2f\n", p.name, l, gPl, gPd, pk);
            CHECK(l > -4.5 && l < 3.5 && pk < 0.9, "%s level %.2f peak %.2f", p.name, l, pk);
        }
        defs(v); const double l0 = relLevel(v, pl, pd);
        CHECK(l0 > -1.5 && l0 < 2.0, "default level %.2f", l0);
    }

    // one long random run: every control, random block sizes, stereo noise + a sine, inputs never above `top`
    auto stress = [&](Engine& e, float top, bool nans, double sec) {
        unsigned r = 7;
        auto rnd = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 16777216.f; };
        float a[512], b[512], ol[512], orr[512], w[kNumParams];
        double worst = 0; size_t total = 0, k = 0;
        defs(w);
        while (total < (size_t)(sec * SR))
        {
            if (rnd() < 0.3f)
            {
                defs(w);
                w[kTrim] = -24 + 36 * rnd();
                for (int i : { kLevel, kHigh, kLow, kMiddle, kMidFreq, kDist, kTight, kGate, kSub, kBlend, kFizz, kBHowl, kBRing, kBMelt, kBWander, kBEmbers, kBCold }) w[i] = 100 * rnd();
                w[kMode] = rnd() < 0.5f; w[kStack] = rnd() < 0.3f; w[kBClip] = (float)(int)(rnd() * 2.99f);
                w[kEngage] = rnd() < 0.85f; w[kBend] = rnd() < 0.5f;
                e.set(toSettings(w));
            }
            const int n = 1 + (int)(rnd() * 511);
            const float amp = rnd() < 0.05f ? top : top * rnd();
            for (int i = 0; i < n; ++i, ++k) { a[i] = amp * (rnd() * 2 - 1); b[i] = amp * (float)std::sin(k * 0.02); }
            if (nans && rnd() < 0.01f) a[0] = std::nanf("");
            e.process(a, b, ol, orr, n);
            for (int i = 0; i < n; ++i)
            {
                if (w[kEngage] < 0.5f && nans) continue;                  // bypass hands a NaN straight back, as it should
                if (!std::isfinite(ol[i]) || !std::isfinite(orr[i])) worst = 1e9;
                else worst = std::max(worst, (double)std::max(std::fabs(ol[i]), std::fabs(orr[i])));
            }
            total += n;
        }
        return worst;
    };

    std::printf("== loudest output, inputs no higher than 1.0\n");
    {
        auto e = make();
        const double w = stress(*e, 1.f, false, 30.0);
        std::printf("  30 s random settings, engage and bypass included: %.3f\n", w);
        CHECK(w <= 1.001, "random settings: %.3f", w);              // bypass passes a 1.0 input as it is
        // the worst corner, engaged: every boost, Out Trim full, Dist full, Gate off
        double c = 0;
        Buf n((size_t)SR); gR = 21; for (float& q : n) q = white();
        const Buf sq = [] { Buf q((size_t)SR); for (size_t i = 0; i < q.size(); ++i) q[i] = (i / 200) & 1 ? 1.f : -1.f; return q; }();
        const Buf low = sine(105, 1.0, 1.0), bite = sine(4900, 1.0, 1.0);
        for (float fq : { 0.f, 50.f, 100.f })
            for (float blend : { 50.f, 100.f })
                for (float sub : { 0.f, 100.f })
                    for (const Buf* in : { (const Buf*)&n, &sq, &low, &bite, &pl })
                    {
                        defs(v); v[kLevel] = v[kLow] = v[kHigh] = v[kMiddle] = v[kDist] = v[kFizz] = 100; v[kTrim] = 12; v[kGate] = 0;
                        v[kMidFreq] = fq; v[kBlend] = blend; v[kSub] = sub;
                        const Buf x(in->begin(), in->begin() + (size_t)SR);
                        const Out o = render(v, x);
                        c = std::max(c, std::max(peak(o.l), peak(o.r)));
                    }
        std::printf("  worst corner (Level, Low, High, Middle, Dist, Out Trim full): %.3f\n", c);
        CHECK(c <= 0.9, "worst corner: %.3f", c);
    }

    std::printf("== abuse: inputs to 8x full scale and NaNs: finite, and it recovers\n");
    {
        auto e = make();
        const double w = stress(*e, 8.f, true, 30.0);
        std::printf("  largest output while engaged %.2f\n", w);
        CHECK(w < 1e8, "not finite");
        defs(v); e->set(toSettings(v));
        Buf s = sine(220, 0.25, 2.0), ol(s.size()), orr(s.size());
        e->process(s.data(), s.data(), ol.data(), orr.data(), (int)s.size());
        const Out fresh = render(v, s);
        const double after = rms(ol, (size_t)SR, s.size()), want = rms(fresh.l, (size_t)SR, s.size());
        std::printf("  a normal note afterwards: %.2f dB re a fresh instance\n", dB(after / want));
        CHECK(std::isfinite(after) && std::fabs(dB(after / want)) < 0.5, "no recovery: %f %f", after, want);
    }

    std::printf("== load and CPU (stereo, this PC)\n");
    {
        const auto t0 = std::chrono::steady_clock::now();
        auto first = make();
        std::printf("  tables built in %.0f ms\n", 1000.0 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        double worst = 0; const char* wn = "";
        for (const ProgDef& p : programs())
        {
            programValues(p, v);
            double best = 1e9;
            first->reset();
            first->set(toSettings(v));
            Buf ol(pd.size()), orr(pd.size());
            for (int t = 0; t < 40; ++t)          // the quickest of 40 slices of 0.1 s
            {
                const size_t at = (size_t)(t % 79) * 4410;
                const auto s0 = std::chrono::steady_clock::now();
                for (size_t q = at; q < at + 4410; q += 126)
                    first->process(&pd[q], &pl[q], &ol[q], &orr[q], (int)std::min((size_t)126, at + 4410 - q));
                best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count());
                if (ol[at] > 5.f) std::printf("!");
            }
            const double pc = 100.0 * best / 0.1;
            if (pc > worst) { worst = pc; wn = p.name; }
        }
        std::printf("  worst program %s: %.2f %% of one core\n", wn, worst);
        CHECK(worst < 3.0, "CPU %.2f %%", worst);
    }

    std::printf(gFail ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", gFail);
    return gFail ? 1 : 0;
}
