// mz_map.h - Moltenz: parameter values -> engine settings, and the factory programs. Shared with the tests.
//
// SPDX-License-Identifier: MIT

#pragma once

#include "mz_engine.h"
#include "mz_params.h"

#include <vector>

namespace mz {

// plain defaults, in parameter order
constexpr float kDef[kNumParams] = {
    0.f,                                             // Out Trim dB
    50.f, 50.f, 50.f, 50.f, 50.f, 60.f, 1.f,         // Level, High, Low, Middle, Mid Freq, Dist, Engage
    0.f, 35.f, 0.f, 100.f, 0.f, 75.f, 0.f,           // Tight, Gate, Sub Blend, Blend, Mode, Fizz, Stack
    0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f,          // bends, Clip, Bend
};

inline Settings toSettings(const float* v)
{
    Settings s;
    s.trim = v[kTrim]; s.level = v[kLevel]; s.high = v[kHigh]; s.low = v[kLow]; s.middle = v[kMiddle];
    s.midFreq = v[kMidFreq]; s.dist = v[kDist]; s.engage = v[kEngage] >= 0.5f;
    s.tight = v[kTight]; s.gate = v[kGate]; s.sub = v[kSub]; s.blend = v[kBlend]; s.custom = v[kMode] >= 0.5f;
    s.fizz = v[kFizz]; s.stack = v[kStack] >= 0.5f;
    s.howl = v[kBHowl]; s.ring = v[kBRing]; s.melt = v[kBMelt]; s.wander = v[kBWander]; s.embers = v[kBEmbers];
    s.cold = v[kBCold]; s.clip = (int)(v[kBClip] + 0.5f); s.bend = v[kBend] >= 0.5f;
    return s;
}

struct KV { int p; float v; };
struct ProgDef { const char* name; std::vector<KV> kv; };

inline const std::vector<ProgDef>& programs()
{
    static const std::vector<ProgDef> k = {
        { "Init", {} },
        { "Scooped Wall",     { { kLevel, 44 }, { kDist, 85 }, { kLow, 52 }, { kMiddle, 30 }, { kMidFreq, 55 }, { kHigh, 64 }, { kGate, 42 } } },
        { "Honk Lead",        { { kDist, 72 }, { kLow, 42 }, { kMiddle, 80 }, { kMidFreq, 48 }, { kHigh, 48 }, { kTight, 30 } } },
        { "Drum Bus Heat",    { { kLevel, 76 }, { kDist, 22 }, { kLow, 55 }, { kMiddle, 46 }, { kHigh, 52 }, { kSub, 60 }, { kBlend, 55 }, { kGate, 20 }, { kStack, 1 } } },
        { "Melted 808",       { { kDist, 70 }, { kLow, 62 }, { kMiddle, 55 }, { kMidFreq, 40 }, { kHigh, 45 }, { kSub, 100 }, { kGate, 22 }, { kFizz, 55 } } },
        { "Bass Furnace",     { { kLevel, 66 }, { kDist, 45 }, { kLow, 58 }, { kMiddle, 62 }, { kMidFreq, 34 }, { kSub, 85 }, { kBlend, 80 }, { kStack, 1 }, { kFizz, 58 } } },
        { "Synth Lava",       { { kDist, 66 }, { kLow, 46 }, { kMiddle, 62 }, { kMidFreq, 62 }, { kHigh, 58 }, { kGate, 18 }, { kStack, 1 } } },
        { "Keys In Embers",   { { kLevel, 74 }, { kDist, 18 }, { kLow, 46 }, { kMiddle, 56 }, { kSub, 40 }, { kBlend, 62 }, { kStack, 1 }, { kGate, 18 }, { kFizz, 50 } } },
        { "Tight Riff",       { { kMode, 1 }, { kDist, 78 }, { kTight, 55 }, { kGate, 56 }, { kMiddle, 42 }, { kHigh, 56 } } },
        { "Into The Amp",     { { kStack, 1 }, { kDist, 55 }, { kMiddle, 58 }, { kMidFreq, 46 }, { kFizz, 100 } } },
        { "Mud Volcano",      { { kLevel, 40.8 }, { kDist, 90 }, { kLow, 50 }, { kMiddle, 72 }, { kMidFreq, 24 }, { kHigh, 30 }, { kFizz, 30 } } },
        { "Ice Pick",         { { kDist, 80 }, { kLow, 36 }, { kMiddle, 70 }, { kMidFreq, 82 }, { kHigh, 62 }, { kTight, 48 } } },
        { "Warehouse Kick",   { { kLevel, 65.5 }, { kDist, 40 }, { kLow, 72 }, { kMiddle, 28 }, { kHigh, 40 }, { kSub, 55 }, { kBlend, 75 }, { kGate, 30 }, { kFizz, 48 } } },
        { "Bent: Molten Core", { { kLevel, 52 }, { kBend, 1 }, { kDist, 70 }, { kBMelt, 72 }, { kBCold, 35 }, { kMiddle, 62 }, { kMidFreq, 30 }, { kLow, 42 }  } },
        { "Bent: Ember Spit",  { { kBend, 1 }, { kDist, 62 }, { kBEmbers, 80 }, { kBClip, 1 }, { kGate, 30 } } },
        { "Bent: Ringing Iron", { { kBend, 1 }, { kDist, 45 }, { kBRing, 78 }, { kBHowl, 30 }, { kStack, 1 } } },
        { "Bent: Heat Haze",   { { kBend, 1 }, { kDist, 66 }, { kBWander, 85 }, { kMiddle, 76 }, { kBClip, 2 } } },
    };
    return k;
}

inline void programValues(const ProgDef& p, float* v)
{
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    for (const KV& x : p.kv) v[x.p] = x.v;
}

}  // namespace mz
