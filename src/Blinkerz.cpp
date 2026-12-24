// Blinkerz.cpp - Blinkerz: eight fixed resonant filters played by animation patterns, a pedal for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/blinkz_engine.h, the parameter table in src/blinkz_params.h, the patterns (our own) in
// src/blinkz_patterns.h. This file only copies parameters and the MPC's tempo / song position into the engine.
//
// Signal: in -> Drive -> 8 parallel filters x pattern envelopes x faders -> Mix with the driven dry -> Output -> Level,
// with Engage crossfading to the untouched input (bit-exact when off).
// No threads, no host calls from process() (the preset report in gc_preset_report.h is the one exception);
// prepare()/reset() may come from the UI thread, so they only leave a note for the audio thread.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "blinkz_engine.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace blp;

class Blinkerz : public mpc::Plugin
{
public:
    Blinkerz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        for (const Def& d : kDefs)
        {
            switch (d.kind)
            {
                case Kind::Float:  addParam(floatParam(d.id, d.name, d.min, d.max, d.def, "", d.digits)); break;
                case Kind::Int:    addParam(intParam(d.id, d.name, (int)d.min, (int)d.max, (int)d.def)); break;
                case Kind::Bool:   addParam(boolParam(d.id, d.name, d.def >= 0.5f)); break;
                case Kind::Choice: addParam(choiceParam(d.id, d.name, std::vector<std::string>(d.choices, d.choices + d.nChoices), (int)d.def)); break;
            }
        }
        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_.prepare(newFs); resetPending_.store(true); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();

        blz::Settings s;
        for (int i = 0; i < kNumParams; ++i) s.v[i] = get(i);
        const mpc::Transport& t = ctx.transport;
        s.playing = t.valid && t.playing;
        s.tempoValid = t.valid && t.tempoValid;
        s.ppqValid = t.valid && t.ppqValid;
        s.bpm = t.bpm;
        s.ppq = t.ppqPos;
        engine_.set(s);

        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(inL, inR, outL, outR, ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[32];
        switch (index)
        {
            case kLevel:
                std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); break;
            case kOutput:
            {
                const float g = blz::outputGain(v * 0.1f);
                if (g < 0.001f) std::snprintf(buf, sizeof buf, "Off");
                else std::snprintf(buf, sizeof buf, "%+.1f dB", (double)(20.0f * std::log10(g)));
                break;
            }
            case kPattern:
            {
                const int i = std::clamp((int)std::lround(v), 1, blpat::kPatterns);
                const auto& p = (get(kFreq) >= 0.5f ? blpat::kMids : blpat::kBass)[i - 1];
                std::snprintf(buf, sizeof buf, "%d %s", i, p.name);
                break;
            }
            case kRate:
                if (get(kSync) >= 0.5f) std::snprintf(buf, sizeof buf, "Sync");
                else std::snprintf(buf, sizeof buf, "%.1f /s", (double)blz::freeStepsPerSec(v * 0.1f));
                break;
            case kSweepRate:
                std::snprintf(buf, sizeof buf, "%.2f Hz", (double)blz::sweepHz(v * 0.1f)); break;
            case kF1: case kF2: case kF3: case kF4: case kF5: case kF6: case kF7: case kF8:
            case kDrive: case kMix: case kEnvelope:
                std::snprintf(buf, sizeof buf, "%.1f", (double)v); break;
            case kReson:
                std::snprintf(buf, sizeof buf, "Q %.1f", (double)blz::resonQ(v * 0.01f)); break;
            case kSwing: case kSweep: case kSpread:
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); break;
            case kBStumble: case kBRot: case kBAddr: case kBStarve: case kBSquealz: case kBCross:
                if (v < 0.5f) std::snprintf(buf, sizeof buf, "Off");
                else std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v));
                break;
            default: return false;
        }
        out = buf;
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Blinkerz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('B', 'l', 'n', 'k');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    // ----- factory programs ----------------------------------------------------------------------------------------
    void addPrograms()
    {
        std::vector<float> def((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) def[(size_t)i] = param(i).def;
        struct KV { int p; float v; };
        auto prog = [&](const char* name, std::initializer_list<KV> kv, std::initializer_list<float> filters = {}) {
            std::vector<float> v = def;
            int b = 0;
            for (float f : filters) v[(size_t)(kF1 + b++)] = f;
            for (const KV& x : kv) v[(size_t)x.p] = x.v;
            addProgram(name, v);
        };
        prog("Init", {});
        prog("Break Chopper", { { kOutput, 5.30f }, { kPattern, 8 }, { kEnvelope, 1.5f }, { kSync, 1 }, { kMix, 9 }, { kDrive, 4.5f } });
        prog("Slow Bloom", { { kOutput, 4.65f }, { kPattern, 3 }, { kEnvelope, 6 }, { kSync, 1 }, { kDivision, 1 }, { kMix, 8.5f }, { kSpread, 70 } });
        prog("Dub Ladder", { { kOutput, 5.70f }, { kFreq, 0 }, { kPattern, 3 }, { kEnvelope, 3 }, { kSync, 1 }, { kSwing, 30 }, { kMix, 7.5f }, { kDrive, 5 } },
             { 10, 9, 9, 8, 7, 5, 4, 3 });
        prog("Glass Keys", { { kOutput, 5.20f }, { kPattern, 10 }, { kEnvelope, 5 }, { kRate, 4.5f }, { kMix, 7 }, { kReson, 62 }, { kSpread, 100 } },
             { 0, 3, 5, 7, 9, 10, 10, 10 });
        prog("Bass Walker", { { kOutput, 5.50f }, { kFreq, 0 }, { kPattern, 7 }, { kEnvelope, 2.5f }, { kSync, 1 }, { kMix, 7 }, { kDrive, 4 } },
             { 10, 10, 9, 9, 8, 6, 4, 2 });
        prog("Reverse Tide", { { kOutput, 4.90f }, { kPattern, 4 }, { kEnvelope, 8.6f }, { kRate, 4.2f }, { kMix, 10 }, { kSpread, 60 } });
        prog("Talking Sweep", { { kOutput, 4.55f }, { kPattern, 1 }, { kLfo, 1 }, { kSweep, 70 }, { kSweepRate, 4.5f }, { kReson, 70 }, { kMix, 10 }, { kDrive, 4 } },
             { 0, 7, 10, 3, 9, 10, 4, 0 });
        prog("Three Against", { { kOutput, 5.00f }, { kPattern, 5 }, { kEnvelope, 3 }, { kSync, 1 }, { kMix, 9 }, { kSpread, 80 } });
        prog("Fixed Vowels", { { kOutput, 5.00f }, { kPattern, 1 }, { kMix, 10 }, { kReson, 75 }, { kDrive, 4 } }, { 0, 10, 2, 9, 3, 0, 8, 1 });
        prog("Tremolo Pad", { { kOutput, 4.35f }, { kPattern, 2 }, { kEnvelope, 5 }, { kSync, 1 }, { kDivision, 1 }, { kLfo, 1 }, { kSweep, 20 }, { kSweepRate, 1.5f }, { kSpread, 90 } });
        prog("Sub Pump", { { kOutput, 5.45f }, { kFreq, 0 }, { kPattern, 6 }, { kEnvelope, 3.5f }, { kSync, 1 }, { kDrive, 5.5f }, { kMix, 8 } });
        prog("Bent: Stumbling", { { kOutput, 5.30f }, { kPattern, 8 }, { kEnvelope, 2 }, { kSync, 1 }, { kBend, 1 }, { kBStumble, 75 }, { kBAddr, 30 } });
        prog("Bent: Rotten Steps", { { kOutput, 4.60f }, { kPattern, 3 }, { kEnvelope, 4 }, { kBend, 1 }, { kBRot, 60 }, { kBAddr, 70 }, { kSpread, 80 } });
        prog("Bent: Dying Supply", { { kOutput, 4.80f }, { kPattern, 2 }, { kEnvelope, 5 }, { kBend, 1 }, { kBStarve, 70 }, { kDrive, 6 } });
        prog("Bent: Howl Box", { { kOutput, 5.00f }, { kPattern, 11 }, { kEnvelope, 6 }, { kRate, 4 }, { kBend, 1 }, { kBSquealz, 80 }, { kBCross, 35 }, { kBCaps, 1 } });
    }

    blz::Engine engine_;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Blinkerz)
