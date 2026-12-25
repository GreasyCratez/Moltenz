// Renders the four Moltenz demos to build/demos/ from sources synthesised here. SPDX-License-Identifier: MIT
// Run: python tools/demos.py
#include "mz_engine.h"
#include "mz_map.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
using namespace mz;
typedef std::vector<float> Buf;
static const double SR = 44100.0, PI = 3.14159265358979323846;
static unsigned gR = 9;
static float white() { gR ^= gR << 13; gR ^= gR >> 17; gR ^= gR << 5; return (gR >> 8) / 8388608.f - 1.f; }
static double saw(double p) { return 2.0 * (p - std::floor(p)) - 1.0; }

static Buf riff()   // palm-muted plucked strings (Karplus-Strong), root and fifth
{
    Buf out((size_t)(8 * SR), 0.f);
    const double step = 0.125;                                  // 16th notes at 120
    const int pat[16] = { 0, 0, 0, 3, 0, 0, 5, 0, 0, 0, 0, 6, 0, 5, 3, -1 };
    for (int n = 0; n < 64; ++n)
    {
        if (pat[n % 16] < 0) continue;
        const bool open = pat[n % 16] != 0;
        for (double mul : { 1.0, 1.498 })
        {
            const double f = 82.41 * std::pow(2.0, pat[n % 16] / 12.0) * mul;
            std::vector<float> d((size_t)(SR / f));
            float lp = 0; for (float& q : d) { lp += 0.5f * (white() - lp); q = lp; }
            const size_t at = (size_t)(n * step * SR), len = (size_t)((open ? 0.24 : 0.11) * SR);
            size_t k = 0;
            for (size_t i = 0; i < len && at + i < out.size(); ++i)
            {
                const float y = d[k], z = d[(k + 1) % d.size()];
                d[k] = (open ? 0.996f : 0.975f) * 0.5f * (y + z);
                k = (k + 1) % d.size();
                out[at + i] += 0.45f * y * (float)std::min(1.0, (len - i) / (0.005 * SR));
            }
        }
    }
    return out;
}

static Buf lead()   // two detuned saws through a falling low-pass
{
    Buf out((size_t)(8 * SR), 0.f);
    const int mel[16] = { 0, 3, 7, 10, 12, 10, 7, 3, -2, 2, 5, 9, 10, 9, 5, 2 };
    double p1 = 0, p2 = 0, lp = 0, f = 220;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = i / SR, tn = std::fmod(t, 0.5);
        const double want = 220.0 * std::pow(2.0, mel[(int)(t / 0.5) % 16] / 12.0);
        f += 0.002 * (want - f);
        p1 += f / SR; p2 += f * 1.007 / SR;
        const double fc = 600 + 5000 * std::exp(-tn / 0.18);
        lp += (1.0 - std::exp(-2 * PI * fc / SR)) * (0.25 * (saw(p1) + saw(p2)) - lp);
        out[i] = (float)(lp * std::min(1.0, tn / 0.004) * std::min(1.0, (0.5 - tn) / 0.02));
    }
    return out;
}

static Buf bass808()
{
    Buf out((size_t)(8 * SR), 0.f);
    const double notes[4] = { 43.65, 43.65, 58.27, 49.0 };
    double p = 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = i / SR, tn = std::fmod(t, 1.0), f = notes[(int)(t / 2.0) % 4];
        if (tn < 1.0 / SR) p = 0;
        p += (f + 90.0 * std::exp(-tn / 0.025)) / SR;
        out[i] = (float)(0.6 * std::sin(2 * PI * p) * std::exp(-tn / 0.6) * std::min(1.0, tn / 0.002) * std::min(1.0, (1.0 - tn) / 0.01));
    }
    return out;
}

static Buf drums()  // kick on the beat, snare on 2 and 4, hats on the eighths
{
    Buf out((size_t)(8 * SR), 0.f);
    double kp = 0, prev = 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = i / SR, b = std::fmod(t, 0.5), s = std::fmod(t + 0.5, 1.0), h = std::fmod(t, 0.25);
        if (b < 1.0 / SR) kp = 0;
        kp += (50.0 + 110.0 * std::exp(-b / 0.03)) / SR;
        const double w = white(), hp = w - prev; prev = w;
        out[i] = (float)(0.55 * std::sin(2 * PI * kp) * std::exp(-b / 0.12)
                       + std::exp(-s / 0.09) * (0.22 * w + 0.2 * std::sin(2 * PI * 190 * s))
                       + 0.09 * hp * std::exp(-h / 0.025));
    }
    return out;
}

static void put(std::FILE* f, uint32_t v, int n) { for (int i = 0; i < n; ++i) std::fputc((v >> (8 * i)) & 255, f); }

static int demo(const std::string& path, const char* prog, const Buf& in)
{
    float v[kNumParams];
    bool found = false;
    for (const ProgDef& p : programs()) if (!std::strcmp(p.name, prog)) { programValues(p, v); found = true; }
    if (!found) { std::printf("no program %s\n", prog); return 1; }
    std::unique_ptr<Engine> e(new Engine());
    e->prepare((float)SR); e->reset(); e->set(toSettings(v));
    Buf l(in.size()), r(in.size());
    for (size_t p = 0; p < in.size(); p += 128)
        e->process(&in[p], &in[p], &l[p], &r[p], (int)std::min<size_t>(128, in.size() - p));
    float peak = 0;
    for (size_t i = 0; i < l.size(); ++i) peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return 1;
    const uint32_t bytes = (uint32_t)l.size() * 4;
    std::fputs("RIFF", f); put(f, 36 + bytes, 4); std::fputs("WAVEfmt ", f); put(f, 16, 4); put(f, 1, 2); put(f, 2, 2);
    put(f, 44100, 4); put(f, 44100 * 4, 4); put(f, 4, 2); put(f, 16, 2); std::fputs("data", f); put(f, bytes, 4);
    for (size_t i = 0; i < l.size(); ++i)
        for (float x : { l[i], r[i] }) put(f, (uint32_t)(uint16_t)(int16_t)std::lround(std::max(-1.f, std::min(1.f, x)) * 32767), 2);
    std::fclose(f);
    std::printf("%-24s %-14s peak %.3f\n", path.substr(path.find_last_of('/') + 1).c_str(), prog, peak);
    return peak < 0.95f ? 0 : 1;
}

int main(int argc, char** argv)
{
    const std::string d = std::string(argc > 1 ? argv[1] : "build/demos") + "/";
    return demo(d + "1-palm-mute-riff.wav", "Tight Riff", riff())
         + demo(d + "2-saw-lead.wav", "Synth Lava", lead())
         + demo(d + "3-808-sub-blend.wav", "Melted 808", bass808())
         + demo(d + "4-drum-bus.wav", "Drum Bus Heat", drums());
}
