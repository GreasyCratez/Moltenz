// mz_params.h - Moltenz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin and the Q-Links depend on it). Only ever append.

#pragma once

namespace mz {

enum P
{
    kTrim,                                           // ours: output trim in dB (the host nudges parameter 0: harmless)
    // --- the pedal face, left to right (outer ring before inner knob), then the footswitch ---------------------------
    kLevel, kHigh, kLow, kMiddle, kMidFreq, kDist, kEngage,
    // --- the control deck (ours) ------------------------------------------------------------------------------------
    kTight, kGate, kSub, kBlend, kMode, kFizz, kStack,
    // --- BENT --------------------------------------------------------------------------------------------------------
    kBHowl, kBRing, kBMelt, kBWander, kBEmbers, kBCold, kBClip, kBend,
    kNumParams
};

constexpr int kNumClips = 3;                         // Si (stock), LED, Ge

}  // namespace mz
