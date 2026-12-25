// mz_engine.h - Moltenz: a stage-by-stage model of the million-selling metal distortion box.
//
// SPDX-License-Identifier: MIT
//
// Signal flow, per channel (volts in the modelled circuit, 1.0 full scale = kVin volts):
//
//   in -> gate key
//      -> input high-pass 106 Hz -> TIGHT -> the mid hump (gyrator band-pass at 1 kHz; STACK turns it down)
//      -> low-pass 7.2 kHz -> 10k/10k divider
//      -> [4x up] -> high-pass 48 Hz -> gain stage x2..x252 (DIST) with its feedback capacitor (13 kHz at full)
//      -> op-amp rails (8 Vp-p) -> 2.2k into a silicon diode pair to ground   [one table, anti-aliased (ADAA)]
//      -> [4x down] -> post low-pass shelf (-10 dB) -> DC blocker
//      -> the two fixed gyrator peaks (105 Hz thump, 4.9 kHz bite)
//      -> EQ: LOW (105 Hz), MIDDLE (240 Hz..6.3 kHz), HIGH (shelf) -> FIZZ low-pass
//      -> gate -> clean SUB BLEND (distortion high-passed, clean low-passed) -> LEVEL -> BLEND -> Out Trim -> safety knee
//
// Values: docs/DESIGN.md says which are published and which are our reading.
// Nothing here allocates; the tables are fixed arrays filled by build().

#pragma once

#include "mz_params.h"
#include "mz_resample.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mz {

constexpr float kVin = 0.25f;                // volts at the pedal's input for a full-scale sample
constexpr float kPiF = 3.14159265358979f;
constexpr int kChunk = 32;                   // control rate, samples
constexpr int kTab = 4097;                   // points of the clipper table
constexpr float kUmax = 5.f;                 // volts: the range of the table
constexpr float kRailP = 4.2f, kRailN = 3.8f;   // the op-amp's rails (8 Vp-p, a little lopsided)

// the published corners and bands
constexpr float kInHz = 106.f, kPreLpHz = 7200.f, kGainHp = 48.f;
constexpr float kHumpHz = 1000.f, kHumpQ = 0.8f, kHumpDb = 18.f;
constexpr float kPostLpHz = 3000.f, kPostFloor = 0.316f;             // -10 dB
constexpr float kThumpHz = 105.f, kThumpQ = 4.0f, kThumpDb = 14.f;
constexpr float kBiteHz = 4900.f, kBiteQ = 2.2f, kBiteDb = 14.f;
constexpr float kLowHz = 105.f, kLowQ = 3.1f, kEqDb = 20.f;
constexpr float kMidLoHz = 240.f, kMidHiBoost = 4700.f, kMidHiCut = 6300.f, kMidDb = 15.f, kMidQ = 1.0f;
constexpr float kHighHz = 3200.f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float db2a(float v) { return std::pow(10.f, v * 0.05f); }

// knob 0..100 -> the value shown and used
inline float tightHz(float v) { return 20.f * std::pow(30.f, v * 0.01f); }                    // 20 .. 600 Hz
inline float fizzHz(float v) { return 1500.f * std::pow(8.f, v * 0.01f); }                    // 1.5 .. 12 kHz
inline float eqDb(float v) { return (v - 50.f) * (kEqDb / 50.f); }
inline float midDb(float v) { return (v - 50.f) * (kMidDb / 50.f); }
inline float midHz(float freq, bool cut) { return kMidLoHz * std::pow((cut ? kMidHiCut : kMidHiBoost) / kMidLoHz, freq * 0.01f); }
inline float distGain(float d01) { return 2.f * std::pow(126.f, d01); }                       // x2 .. x252
inline float gateDb(float v) { return -74.f + 0.46f * v; }

struct Settings
{
    float trim = 0.f;                        // dB
    float level = 50.f, high = 50.f, low = 50.f, middle = 50.f, midFreq = 50.f, dist = 60.f;
    bool engage = true, custom = false, stack = false;
    float tight = 0.f, gate = 35.f, sub = 0.f, blend = 100.f, fizz = 75.f;
    bool bend = false;
    float howl = 0.f, ring = 0.f, melt = 0.f, wander = 0.f, embers = 0.f, cold = 0.f;
    int clip = 0;
};

// ----- the clipper, solved once: rails, then R into a diode pair: (v - y) / R = i(y) --------------------------------
struct DiodeTables
{
    float f[kNumClips][kTab];
    double F[kNumClips][kTab];               // antiderivative of the piecewise-linear f
    static double shunt(double v, int kind)
    {
        static const double is[kNumClips] = { 2.5e-9, 3.0e-18, 2.0e-7 }, nvt[kNumClips] = { 0.045, 0.050, 0.034 };
        const double R = 2.2e3, av = std::fabs(v);
        double lo = 0.0, hi = av;
        for (int i = 0; i < 48; ++i)
        {
            const double y = 0.5 * (lo + hi);
            (y + R * 2.0 * is[kind] * std::sinh(std::min(y / nvt[kind], 60.0)) > av ? hi : lo) = y;
        }
        return v < 0 ? -lo : lo;
    }
    static double stepV() { return 2.0 * kUmax / (kTab - 1); }
    void build()
    {
        const double h = stepV();
        for (int k = 0; k < kNumClips; ++k)
        {
            for (int i = 0; i < kTab; ++i) f[k][i] = (float)shunt(std::clamp(-(double)kUmax + h * i, -(double)kRailN, (double)kRailP), k);
            double s = 0.0;
            for (int i = 0; i < kTab; ++i)
            {
                F[k][i] = s;
                if (i + 1 < kTab) s += 0.5 * h * ((double)f[k][i] + (double)f[k][i + 1]);
            }
            const double mid = F[k][kTab / 2];
            for (int i = 0; i < kTab; ++i) F[k][i] -= mid;
        }
    }
    float at(int k, float v) const
    {
        const float p = (clampf(v, -kUmax, kUmax) + kUmax) * ((kTab - 1) / (2.f * kUmax));
        const int i = std::min(kTab - 2, (int)p);
        return f[k][i] + (p - (float)i) * (f[k][i + 1] - f[k][i]);
    }
    double integral(int k, float v) const    // beyond the table the curve is flat, so the antiderivative is a line
    {
        const float c = clampf(v, -kUmax, kUmax);
        const float p = (c + kUmax) * ((kTab - 1) / (2.f * kUmax));
        const int i = std::min(kTab - 2, (int)p);
        const float t = p - (float)i;
        const double h = 2.0 * kUmax / (kTab - 1);
        double y = F[k][i] + h * t * ((double)f[k][i] + 0.5 * t * ((double)f[k][i + 1] - (double)f[k][i]));
        if (v != c) y += ((double)v - c) * (v > 0.f ? f[k][kTab - 1] : f[k][0]);
        return y;
    }
};

// ----- small filters ---------------------------------------------------------------------------------------------
struct Lp1 { float z = 0.f; inline float run(float k, float x) { z += k * (x - z); return z; } };
inline float lpK(float f, float fs) { return 1.f - std::exp(-2.f * kPiF * std::min(f, 0.45f * fs) / fs); }

struct Svf { float ic1 = 0.f, ic2 = 0.f; };               // trapezoidal state variable filter
struct SvfK
{
    float g = 0.f, k = 1.f, a1 = 1.f, a2 = 0.f, a3 = 0.f;
    void set(float f, float q, float fs)
    {
        g = std::tan(kPiF * std::min(f, 0.45f * fs) / fs); k = 1.f / q;
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick(Svf& s, float x, float& bp, float& lp) const
    {
        const float v3 = x - s.ic2;
        bp = a1 * s.ic1 + a2 * v3;
        lp = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = 2.f * bp - s.ic1 + 1e-18f; s.ic2 = 2.f * lp - s.ic2;
    }
    inline float low(Svf& s, float x) const { float bp, lp; tick(s, x, bp, lp); return lp; }
    inline float high(Svf& s, float x) const { float bp, lp; tick(s, x, bp, lp); return x - k * bp - lp; }
};

// a gyrator band: boost = x + (G-1) BP(x) with a unity-peak band-pass; cut is its exact inverse (no delayed loop)
inline float gyrator(const SvfK& c, Svf& s, float x, float gain)
{
    float bp, lp;
    if (gain >= 1.f) { c.tick(s, x, bp, lp); return x + (gain - 1.f) * c.k * bp; }
    const float m = 1.f / gain - 1.f;
    const float y = (x - m * c.k * (c.a1 * s.ic1 - c.a2 * s.ic2)) / (1.f + m * c.k * c.a2);
    c.tick(s, y, bp, lp);
    return y;
}

// high shelf (the standard cookbook form), for the HIGH control
struct Shelf { float z1 = 0.f, z2 = 0.f; };
struct ShelfK
{
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f;
    void set(float f, float gainDb, float fs)
    {
        const float A = std::pow(10.f, gainDb / 40.f), w = 2.f * kPiF * std::min(f, 0.45f * fs) / fs;
        const float cw = std::cos(w), al = std::sin(w) * 0.5f * 1.2f, sa = 2.f * std::sqrt(A) * al;
        const float a0 = (A + 1) - (A - 1) * cw + sa;
        b0 = A * ((A + 1) + (A - 1) * cw + sa) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * cw) / a0;
        b2 = A * ((A + 1) + (A - 1) * cw - sa) / a0; a1 = 2 * ((A - 1) - (A + 1) * cw) / a0; a2 = ((A + 1) - (A - 1) * cw - sa) / a0;
    }
    inline float run(Shelf& s, float x) const
    {
        const float y = b0 * x + s.z1;
        s.z1 = b1 * x - a1 * y + s.z2 + 1e-18f; s.z2 = b2 * x - a2 * y;
        return y;
    }
};

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.f / 16777216.f); }
};

// ----- the engine -----------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine() : rng_(0x51f7a3u)
    {
        tables_.build();
        c1_.design(0.04);
        c2_.design(0.24);
        {   // the resamplers' low-frequency group delay: the centroid of their impulse response, for the clean paths
            Resampler r; double m0 = 0.0, m1 = 0.0;
            for (int n = 0; n < 512; ++n)
            {
                float u[4];
                r.up4(c1_.c, c2_.c, n ? 0.f : 1.f, u);
                const double h = r.down4(c1_.c, c2_.c, u);
                m0 += h; m1 += h * n;
            }
            dryDelay_ = clampf((float)(m1 / m0), 0.f, 30.f);
        }
        prepare(44100.f);
    }

    void prepare(float fs)
    {
        fs_ = fs > 8000.f ? fs : 44100.f;
        os_ = fs_ > 60000.f ? 2 : 4;
        fsOs_ = fs_ * (float)os_;
        kHp48_ = lpK(kGainHp, fsOs_);
        kPreLp_ = lpK(kPreLpHz, fs_); kPost_ = lpK(kPostLpHz, fs_); kDc_ = lpK(14.f, fs_);
        envA_ = 1.f - std::exp(-1.f / (0.0002f * fs_));
        envR_ = 1.f - std::exp(-1.f / (0.012f * fs_));
        gUp_ = 1.f - std::exp(-1.f / (0.0005f * fs_));
        gDown_ = 1.f - std::exp(-1.f / (0.018f * fs_));
        holdN_ = (int)(0.030f * fs_);
        reset();
    }

    void reset()
    {
        for (Channel& c : ch_) c.reset();
        first_ = true;
        env_ = 0.f; gateGain_ = 0.f; open_ = false; hold_ = 0;
        coldN_ = 0; coldGain_ = 1.f; coldTarget_ = 1.f;
        wanderN_ = 0; wanderNow_ = 1.f; wanderTo_ = 1.f; duck_ = 1.f; fbPos_ = 0; dryPos_ = 0;
        rng_ = Rng(0x51f7a3u);
    }

    void set(const Settings& s) { set_ = s; }
    bool gateOpen() const { return open_; }
    float dryDelay() const { return dryDelay_; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        int done = 0;
        while (done < n)
        {
            const int m = std::min(kChunk, n - done);
            chunk(inL + done, inR + done, outL + done, outR + done, m);
            done += m;
        }
    }

private:
    struct Smoothed
    {
        float level, high, low, middle, midFreq, dist, tight, sub, blend, custom, fizz, stack, trim;
        float howl, ring, melt, wander, embers, cold;
    };
    struct Ramp
    {
        float v = 0.f, d = 0.f;
        void to(float from, float target, int m) { v = from; d = (target - from) / (float)m; }
        float next() { v += d; return v; }
    };
    struct Channel
    {
        Resampler wet;
        float dryLine[32] = {};
        Lp1 hpIn, hpTight, hpTight2, preLp, hpGain, fbLp, post, dc;
        float x1 = 0.f; double F1 = 0.0;
        Svf hump, thump, bite, low, mid, fizz, subLp1, subLp2, wetHp1, wetHp2;
        Shelf high;
        float fb[128] = {};
        void reset()
        {
            wet.reset();
            for (float& v : dryLine) v = 0.f;
            hpIn = hpTight = hpTight2 = preLp = hpGain = fbLp = post = dc = Lp1{};
            x1 = 0.f; F1 = 0.0;
            hump = thump = bite = low = mid = fizz = subLp1 = subLp2 = wetHp1 = wetHp2 = Svf{};
            high = Shelf{};
            for (float& v : fb) v = 0.f;
        }
    };

    // loudness make-up, fitted to measurements (tests/dsp_test.cpp "level")
    static float makeupDb(const Smoothed& t)
    {
        const float lo = eqDb(t.low), hi = eqDb(t.high), md = midDb(t.middle), d = t.dist * 0.01f;
        return -0.30f * std::max(0.f, lo) - 0.12f * std::min(0.f, lo)
               - 0.42f * std::max(0.f, md) - 0.20f * std::min(0.f, md)
               - 0.56f * std::max(0.f, hi) - 0.06f * std::min(0.f, hi)
               + 1.5f * (1.f - d) * (1.f - d) - 1.0f * t.custom + t.stack * (2.0f + 5.0f * (1.f - d) * (1.f - d));
    }

    void chunk(const float* inL, const float* inR, float* outL, float* outR, int m)
    {
        const Settings& s = set_;
        const bool bent = s.bend;
        const int wantClip = bent ? std::clamp(s.clip, 0, kNumClips - 1) : 0;

        Smoothed t;
        t.level = s.level * 0.01f; t.high = s.high; t.low = s.low; t.middle = s.middle; t.midFreq = s.midFreq; t.dist = s.dist;
        t.tight = s.tight; t.sub = s.sub * 0.01f; t.blend = s.blend * 0.01f; t.custom = s.custom ? 1.f : 0.f; t.fizz = s.fizz;
        t.stack = s.stack ? 1.f : 0.f; t.trim = s.trim;
        t.howl = bent ? s.howl * 0.01f : 0.f; t.ring = bent ? s.ring * 0.01f : 0.f; t.melt = bent ? s.melt * 0.01f : 0.f;
        t.wander = bent ? s.wander * 0.01f : 0.f; t.embers = bent ? s.embers * 0.01f : 0.f; t.cold = bent ? s.cold * 0.01f : 0.f;

        if (first_) { cur_ = t; clip_ = wantClip; duck_ = 1.f; engageG_ = s.engage ? 1.f : 0.f; }
        const float k = first_ ? 1.f : 1.f - std::exp(-(float)m / (0.014f * fs_));
        float* c = &cur_.level;
        const float* tg = &t.level;
        for (int i = 0; i < (int)(sizeof(Smoothed) / sizeof(float)); ++i)
        {
            c[i] += k * (tg[i] - c[i]);
            if (std::fabs(tg[i] - c[i]) < 1e-3f) c[i] = tg[i];
        }

        // a diode swap happens behind a short fade so it never clicks
        float duckTo = 1.f;
        if (wantClip != clip_)
        {
            if (duck_ <= 0.001f) { clip_ = wantClip; for (Channel& ch : ch_) ch.F1 = tables_.integral(clip_, ch.x1); }
            else duckTo = 0.f;
        }
        const float duckStep = (float)m / (0.006f * fs_);
        const float duckNext = duckTo >= duck_ ? std::min(1.f, duck_ + duckStep) : std::max(0.f, duck_ - duckStep);

        // bends that move the filters
        float wander = 1.f;
        if (cur_.wander > 0.f)
        {
            if (wanderN_ <= 0) { wanderTo_ = std::pow(2.f, cur_.wander * 2.0f * (rng_.next() - 0.5f)); wanderN_ = (int)(fs_ * (0.05f + 0.25f * rng_.next())); }
            wanderN_ -= m;
            wanderNow_ += 0.04f * (wanderTo_ - wanderNow_);
            wander = wanderNow_;
        }
        else { wanderNow_ = wanderTo_ = 1.f; wanderN_ = 0; }

        const float cu = cur_.custom, st = cur_.stack;
        const float g = distGain(cur_.dist * 0.01f);
        const float kIn = lpK(kInHz + cu * 74.f, fs_);
        const float kTight = lpK(tightHz(cur_.tight), fs_);
        const float kFb = lpK(1.f / (2.f * kPiF * (g - 1.f) * 1e3f * 47e-12f), fsOs_);     // the capacitor across the gain pot
        const float ringR = cur_.ring * cur_.ring;
        const float hump = db2a(kHumpDb - 3.f * cu - 12.f * st + 8.f * ringR);
        const float head = 1.f + 0.6f * cu;                       // Custom: more headroom at the diodes
        const float md = midDb(cur_.middle);

        SvfK cHump, cThump, cBite, cLow, cMid, cFizz, cSub;
        ShelfK cHigh;
        cHump.set(kHumpHz, kHumpQ + 30.f * ringR, fs_);
        cThump.set(kThumpHz / wander, kThumpQ, fs_);
        cBite.set(kBiteHz * wander, kBiteQ, fs_);
        cLow.set(kLowHz, kLowQ, fs_);
        cMid.set(midHz(cur_.midFreq, cur_.middle < 50.f) * wander, kMidQ, fs_);
        cHigh.set(kHighHz, eqDb(cur_.high), fs_);
        cFizz.set(fizzHz(cur_.fizz), 0.707f, fs_);
        cSub.set(120.f, 0.707f, fs_);
        const float gThump = db2a(kThumpDb - 2.f * cu), gBite = db2a(kBiteDb - 2.f * cu), gLow = db2a(eqDb(cur_.low)), gMid = db2a(md);

        static const float kClipTrim[kNumClips] = { 1.f, 0.42f, 1.9f };
        const float outScale = 0.22f * db2a(makeupDb(cur_)) * kClipTrim[clip_];
        const float vol = 4.f * cur_.level * cur_.level;
        const float trim = db2a(cur_.trim);
        const float sub = cur_.sub, blend = cur_.blend;

        const float thr = db2a(gateDb(s.gate));
        const bool gateOn = s.gate >= 0.5f;

        Ramp rOut, rVol, rTrim, rEng, rDuck, rBlend;
        if (first_) { outG_ = outScale; volG_ = vol; trimG_ = trim; blendG_ = blend; gainG_ = g; }
        rOut.to(outG_, outScale, m); outG_ = outScale;
        rVol.to(volG_, vol, m); volG_ = vol;
        rTrim.to(trimG_, trim, m); trimG_ = trim;
        rBlend.to(blendG_, blend, m); blendG_ = blend;
        Ramp rGain; rGain.to(gainG_, g, m); gainG_ = g;
        const float eStep = (float)m / (0.008f * fs_);
        const float eNext = s.engage ? std::min(1.f, engageG_ + eStep) : std::max(0.f, engageG_ - eStep);
        rEng.to(engageG_, eNext, m); engageG_ = eNext;
        rDuck.to(duck_, duckNext, m); duck_ = duckNext;

        if (bent && cur_.cold > 0.f)
        {
            if (coldN_ <= 0)
            {
                const bool drop = rng_.next() < cur_.cold * 0.45f;
                coldTarget_ = drop ? 0.08f * rng_.next() : 1.f;
                coldN_ = (int)(fs_ * (drop ? 0.008f + 0.05f * rng_.next() : 0.03f + 0.12f * rng_.next()));
            }
            coldN_ -= m;
        }
        else { coldTarget_ = 1.f; coldN_ = 0; if (!bent) coldGain_ = 1.f; }
        const float coldK = 1.f - std::exp(-1.f / (0.002f * fs_));
        const int fbDelay = 89;

        const bool needSub = sub > 0.f;
        const float* ins[2] = { inL, inR };
        float* outs[2] = { outL, outR };
        const int os = os_;
        const int d0 = (int)dryDelay_;
        const float fr = dryDelay_ - (float)d0;
        for (int i = 0; i < m; ++i)
        {
            float x[2] = { ins[0][i], ins[1][i] };
            const float dryOut[2] = { x[0], x[1] };
            for (int ch = 0; ch < 2; ++ch) if (!(std::fabs(x[ch]) < 100.f)) x[ch] = 0.f;      // NaN / inf guard

            const float key = std::max(std::fabs(x[0]), std::fabs(x[1]));
            env_ += (key > env_ ? envA_ : envR_) * (key - env_);
            if (env_ < 1e-12f) env_ = 0.f;
            // the gate: opens above the threshold, closes 6 dB below it after a short hold
            if (env_ > thr) { open_ = true; hold_ = holdN_; }
            else if (env_ < 0.5f * thr) { if (hold_ > 0) --hold_; else open_ = false; }
            const float gTo = (open_ || !gateOn) ? 1.f : 0.f;
            if (first_ && i == 0) gateGain_ = gateOn ? 0.f : 1.f;
            gateGain_ += (gTo > gateGain_ ? gUp_ : gDown_) * (gTo - gateGain_);
            if (gateGain_ < 1e-5f) gateGain_ = 0.f;

            const float oc = rOut.next(), vl = rVol.next(), tr = rTrim.next(), eng = rEng.next(), dk = rDuck.next();
            const float bl = rBlend.next(), gn = rGain.next();

            float sag = 1.f, ember = 0.f;
            if (bent)
            {
                sag = 1.f - cur_.melt * (0.30f + 0.45f * std::min(1.f, env_ * 4.f));       // the supply droops as you play
                if (cur_.embers > 0.f && rng_.next() < cur_.embers * cur_.embers * (0.0008f + 0.012f * env_) && env_ > 0.003f)
                    ember = (rng_.next() - 0.5f) * 0.9f;                                    // a crackle in the fire
                coldGain_ += coldK * (coldTarget_ - coldGain_);
            }
            const float rail = head * sag, inv = 1.f / rail;
            const float droop = bent ? 1.f + 0.6f * cur_.melt : 1.f;

            float up[2][4] = {}, dn[2][4] = {};
            const float dith = (i & 1) ? 1e-18f : -1e-18f;
            for (int ch = 0; ch < 2; ++ch)
            {
                Channel& C = ch_[ch];
                float v = x[ch] * kVin;
                if (bent && cur_.howl > 0.f)
                {
                    const float f = C.fb[(fbPos_ - fbDelay) & 127];
                    v += cur_.howl * cur_.howl * 0.02f * f / (1.f + std::fabs(f));
                }
                v -= C.hpIn.run(kIn, v);
                v -= C.hpTight.run(kTight, v);
                v -= C.hpTight2.run(kTight, v);
                v = gyrator(cHump, C.hump, v, hump);
                v = 0.5f * C.preLp.run(kPreLp_, v) + ember * 0.1f;
                if (os == 4) C.wet.up4(c1_.c, c2_.c, v + dith, up[ch]);
                else C.wet.u1.up(c1_.c, v + dith, up[ch][0], up[ch][1]);
            }
            // both channels are stepped together: their recursions are independent, so the processor can overlap them
            for (int j = 0; j < os; ++j)
                for (int ch = 0; ch < 2; ++ch)
                {
                    Channel& C = ch_[ch];
                    float v = up[ch][j] - C.hpGain.run(kHp48_, up[ch][j]);
                    v += (gn - 1.f) * C.fbLp.run(kFb, v);                       // 1 + Rf / 1k, the capacitor rolling Rf off
                    const float u = clampf(v * inv, -200.f, 200.f);
                    const double F = tables_.integral(clip_, u);
                    const float du = u - C.x1;
                    dn[ch][j] = rail * (std::fabs(du) > 1e-3f ? (float)((F - C.F1) / (double)du) : tables_.at(clip_, 0.5f * (u + C.x1)));
                    C.x1 = u; C.F1 = F;
                }

            for (int ch = 0; ch < 2; ++ch)
            {
                Channel& C = ch_[ch];
                float y = os == 4 ? C.wet.down4(c1_.c, c2_.c, dn[ch]) : C.wet.d1.down(c1_.c, dn[ch][0], dn[ch][1]);
                y = kPostFloor * y + (1.f - kPostFloor) * C.post.run(kPost_, y);
                y -= C.dc.run(kDc_, y);
                y = gyrator(cThump, C.thump, y, gThump);
                y = gyrator(cBite, C.bite, y, gBite);
                y = gyrator(cLow, C.low, y, gLow);
                y = gyrator(cMid, C.mid, y, gMid);
                y = cHigh.run(C.high, y);
                y = cFizz.low(C.fizz, y);
                y *= oc * droop;
                C.fb[fbPos_ & 127] = y * 4.f;
                float wet = y * gateGain_;
                if (bent) wet *= coldGain_;

                // the clean signal, delayed to stay in step with the resampling filters
                C.dryLine[dryPos_] = x[ch];
                const float cl = C.dryLine[(dryPos_ - d0) & 31] * (1.f - fr) + C.dryLine[(dryPos_ - d0 - 1) & 31] * fr;
                if (needSub)        // SUB BLEND: the distortion gives up its lows to the clean signal
                {
                    const float lo = cSub.low(C.subLp2, cSub.low(C.subLp1, cl));
                    const float hi = cSub.high(C.wetHp2, cSub.high(C.wetHp1, wet));
                    wet += sub * (hi - wet) + sub * lo;
                }
                float v = wet * vl;
                v = cl + bl * (v - cl);                                                        // BLEND: dry .. pedal
                v *= tr;
                const float av = std::fabs(v);
                if (av > 0.74f) { const float e = av - 0.74f; v = (v > 0.f ? 1.f : -1.f) * (0.74f + 0.15f * e / (e + 0.15f)); }
                v *= dk;
                if (eng >= 0.9999f) outs[ch][i] = v;
                else if (eng <= 0.0001f) outs[ch][i] = dryOut[ch];                      // bypass: the input, bit for bit
                else { const float dr = std::fabs(dryOut[ch]) < 100.f ? dryOut[ch] : 0.f; outs[ch][i] = dr + eng * (v - dr); }
            }
            fbPos_ = (fbPos_ + 1) & 127;
            dryPos_ = (dryPos_ + 1) & 31;
        }
        if (!needSub) for (Channel& C : ch_) { C.subLp1 = C.subLp2 = C.wetHp1 = C.wetHp2 = Svf{}; }
        first_ = false;
    }

    DiodeTables tables_;
    HalfBandCoefs<kN1> c1_;
    HalfBandCoefs<kN2> c2_;
    Channel ch_[2];
    Settings set_;
    Smoothed cur_{};
    bool first_ = true, open_ = false;
    int clip_ = 0, os_ = 4, fbPos_ = 0, coldN_ = 0, wanderN_ = 0, dryPos_ = 0, hold_ = 0, holdN_ = 1300;
    float dryDelay_ = 0.f;
    float fs_ = 44100.f, fsOs_ = 176400.f;
    float kHp48_ = 0.f, kPreLp_ = 0.f, kPost_ = 0.f, kDc_ = 0.f;
    float envA_ = 0.1f, envR_ = 0.002f, gUp_ = 0.04f, gDown_ = 0.001f;
    float env_ = 0.f, gateGain_ = 0.f, coldGain_ = 1.f, coldTarget_ = 1.f, duck_ = 1.f;
    float wanderNow_ = 1.f, wanderTo_ = 1.f;
    float outG_ = 0.f, volG_ = 0.f, trimG_ = 1.f, engageG_ = 1.f, blendG_ = 1.f, gainG_ = 2.f;
    Rng rng_;
};

}  // namespace mz
