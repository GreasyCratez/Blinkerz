// blinkz_params.h - Blinkerz's parameter table: index order, ids, names, ranges and defaults.
// Shared by the plugin (src/Blinkerz.cpp) and the tests. The order is permanent once released (append only).
//
// SPDX-License-Identifier: MIT
#pragma once

namespace blp
{
enum Id
{
    kLevel = 0,                                  // ours: output trim (harmless; the host nudges parameter 0 on load)
    // the face, in panel order
    kDrive, kMix, kOutput,                       // top row
    kLfo, kFreq,                                 // the two slide switches
    kEnvelope, kPattern, kRate,                  // middle row
    kF1, kF2, kF3, kF4, kF5, kF6, kF7, kF8,      // the eight filter faders
    kEngage,                                     // footswitch
    // ours (the deck)
    kSync, kDivision, kSwing, kSweep, kSweepRate, kSpread, kReson,
    // BENT (the 8 bends, always last)
    kBStumble, kBRot, kBAddr, kBStarve, kBSquealz, kBCross, kBCaps, kBend,
    kNumParams
};

enum class Kind { Float, Int, Bool, Choice };

struct Def { const char* id; const char* name; Kind kind; float min, max, def; int digits; const char* const* choices; int nChoices; };

static const char* const kFreqNames[] = { "Bass", "Mids" };
static const char* const kDivNames[] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
static const char* const kCapNames[] = { "Stock", "Big", "Tiny" };
static const float kDivQuarters[] = { 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };

#define BLK_F(id, name, lo, hi, def, dg) { id, name, Kind::Float, lo, hi, def, dg, nullptr, 0 }
#define BLK_B(id, name, def) { id, name, Kind::Bool, 0.0f, 1.0f, def, 0, nullptr, 0 }
#define BLK_C(id, name, names, n, def) { id, name, Kind::Choice, 0.0f, (float)((n) - 1), def, 0, names, n }

static const Def kDefs[kNumParams] = {
    BLK_F("level", "Level", -12.0f, 12.0f, 0.0f, 1),
    BLK_F("drive", "Drive", 0.0f, 10.0f, 3.0f, 1),
    BLK_F("mix", "Mix", 0.0f, 10.0f, 8.0f, 1),
    BLK_F("output", "Output", 0.0f, 10.0f, 5.25f, 2),
    BLK_B("lfo", "LFO", 0.0f),
    BLK_C("freq", "Freq", kFreqNames, 2, 1.0f),
    BLK_F("envelope", "Envelope", 0.0f, 10.0f, 4.0f, 1),
    { "pattern", "Pattern", Kind::Int, 1.0f, 12.0f, 3.0f, 0, nullptr, 0 },
    BLK_F("rate", "Rate", 0.0f, 10.0f, 6.0f, 1),
    BLK_F("f1", "Filter 1", 0.0f, 10.0f, 10.0f, 1), BLK_F("f2", "Filter 2", 0.0f, 10.0f, 10.0f, 1),
    BLK_F("f3", "Filter 3", 0.0f, 10.0f, 10.0f, 1), BLK_F("f4", "Filter 4", 0.0f, 10.0f, 10.0f, 1),
    BLK_F("f5", "Filter 5", 0.0f, 10.0f, 10.0f, 1), BLK_F("f6", "Filter 6", 0.0f, 10.0f, 10.0f, 1),
    BLK_F("f7", "Filter 7", 0.0f, 10.0f, 10.0f, 1), BLK_F("f8", "Filter 8", 0.0f, 10.0f, 10.0f, 1),
    BLK_B("engage", "Engage", 1.0f),
    BLK_B("sync", "Sync", 0.0f),
    BLK_C("division", "Division", kDivNames, 6, 3.0f),
    BLK_F("swing", "Swing", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("sweep", "Sweep", 0.0f, 100.0f, 40.0f, 0),
    BLK_F("sweeprate", "Sweep Rate", 0.0f, 10.0f, 3.0f, 1),
    BLK_F("spread", "Spread", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("reson", "Resonance", 0.0f, 100.0f, 40.0f, 0),
    BLK_F("b_stumble", "Stumble", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("b_rot", "Bit Rot", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("b_addr", "Addr", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("b_starve", "Starve", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("b_squeal", "Squeal", 0.0f, 100.0f, 0.0f, 0),
    BLK_F("b_cross", "Cross", 0.0f, 100.0f, 0.0f, 0),
    BLK_C("b_caps", "Caps", kCapNames, 3, 0.0f),
    BLK_B("b_bend", "Bend", 0.0f),
};

#undef BLK_F
#undef BLK_B
#undef BLK_C
}
