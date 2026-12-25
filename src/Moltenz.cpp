// Moltenz.cpp - Moltenz: the million-selling metal distortion, stage by stage, for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/mz_engine.h (signal flow at the top), the parameter list in src/mz_params.h, the programs in
// src/mz_map.h. Threads: no host calls, no threads of ours, prepare()/reset() only raise a flag.
// Latency is reported as 0: the resampling filters are allpass pairs (a few samples).

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "mz_engine.h"
#include "mz_map.h"
#include "mz_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace mz;

class Moltenz : public mpc::Plugin
{
public:
    Moltenz() : mpc::Plugin(makeInfo()), engine_(new Engine())
    {
        using namespace mpc;
        auto pot = [&](const char* id, const char* name, int idx) { addParam(floatParam(id, name, 0.0f, 100.0f, kDef[idx], "", 1)); };
        auto sw = [&](const char* id, const char* name, int idx) { addParam(boolParam(id, name, kDef[idx] >= 0.5f)); };
        addParam(floatParam("trim", "Out Trim", -24.0f, 12.0f, kDef[kTrim], "dB", 1));   // output trim (host may nudge it)
        pot("level", "Level", kLevel);           // the pedal's output
        pot("high", "High", kHigh);              // +-20 dB shelf (outer ring of the second knob)
        pot("low", "Low", kLow);                 // +-20 dB at 105 Hz (its inner knob)
        pot("middle", "Middle", kMiddle);        // +-15 dB (outer ring of the third knob)
        pot("midfreq", "Mid Freq", kMidFreq);    // 240 Hz .. 4.7 kHz boosting, .. 6.3 kHz cutting (inner knob)
        pot("dist", "Dist", kDist);              // gain x2 .. x252
        sw("engage", "Engage", kEngage);         // treadle, true bypass
        pot("tight", "Tight", kTight);           // high-pass before the gain
        pot("gate", "Gate", kGate);              // 0 = off
        pot("sub", "Sub Blend", kSub);           // clean low end under the distortion
        pot("blend", "Blend", kBlend);           // dry .. pedal
        addParam(choiceParam("mode", "Mode", { "Stock", "Custom" }, 0));
        pot("fizz", "Fizz", kFizz);              // low-pass after the EQ
        sw("stack", "Stack", kStack);            // smaller mid hump: friendlier into an amp
        pot("b_howl", "Howl", kBHowl);           // output patched back to the input
        pot("b_ring", "Ring", kBRing);           // the pre-gain gyrator pushed towards singing
        pot("b_melt", "Melt", kBMelt);           // a supply that droops as you play
        pot("b_wander", "Wander", kBWander);     // the gyrators drift
        pot("b_embers", "Embers", kBEmbers);     // crackle thrown into the gain stage
        pot("b_cold", "Cold Jt", kBCold);        // cold solder joint: drop-outs
        addParam(choiceParam("b_clip", "Clip", { "Si", "LED", "Ge" }, 0));
        sw("b_bend", "Bend", kBend);
        if (numParams() != kNumParams) mpc::log("Moltenz: parameter count mismatch");
        addPrograms();
    }

    void prepare(double sampleRate, int) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_->prepare((float)newFs); resetPending_.store(true); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = param(i).toPlain(getNormalised(i));
        engine_->set(toSettings(v));
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_->reset();
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_->process(inL, inR, outL, outR, ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        switch (index)
        {
            case kTrim:
                std::snprintf(buf, sizeof buf, "%+.1f", (double)v); out = buf; return true;      // the host adds "dB"
            case kLevel: case kDist:
            {
                const int mins = (int)std::lround(std::clamp(v, 0.0f, 100.0f) * 6.0f);
                int h = 7 + mins / 60;
                const int m = mins % 60;
                if (h > 12) h -= 12;
                std::snprintf(buf, sizeof buf, "%d:%02d", h, m);
                out = buf; return true;
            }
            case kLow: case kHigh: case kMiddle:
            {
                const float d = index == kMiddle ? midDb(v) : eqDb(v);
                if (std::fabs(d) < 0.2f) { out = "Flat"; return true; }
                std::snprintf(buf, sizeof buf, "%+.0f dB", (double)d); out = buf; return true;
            }
            case kMidFreq:
            {
                const float f = midHz(v, param(kMiddle).toPlain(getNormalised(kMiddle)) < 50.f);
                if (f < 1000.f) std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(f));
                else std::snprintf(buf, sizeof buf, "%.2f kHz", (double)(f * 0.001f));
                out = buf; return true;
            }
            case kGate:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d dB", (int)std::lround(gateDb(v))); out = buf; return true;
            case kTight:
                std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(tightHz(v))); out = buf; return true;
            case kSub: case kBlend: case kBHowl: case kBRing: case kBMelt: case kBWander: case kBEmbers: case kBCold:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            case kFizz:
                std::snprintf(buf, sizeof buf, "%.1f kHz", (double)(fizzHz(v) * 0.001f)); out = buf; return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Moltenz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('M', 'l', 't', 'n');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void addPrograms()
    {
        for (const ProgDef& pd : programs())
        {
            float v[kNumParams];
            programValues(pd, v);
            addProgram(pd.name, std::vector<float>(v, v + kNumParams));
        }
    }

    std::unique_ptr<Engine> engine_;          // the diode tables are too big for the stack
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Moltenz)
