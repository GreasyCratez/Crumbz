// crz_programs.h - Crumbz defaults, bit patterns and factory programs (shared with the tests).
//
// SPDX-License-Identifier: MIT
//
// Program 0 "Fresh Crumbz" is a working, engaged box that only needs the six MPC Sample Knob FX knobs (Drive, Clock,
// Naked; SHIFT: Freq, Q, Bit Set). Names and settings are ours.

#pragma once

#include "crz_engine.h"
#include "crz_params.h"

#include <vector>

namespace crz {

struct KV { int p; float v; };
struct ProgDef { const char* name; std::vector<KV> kv; };

constexpr int kNumBitSets = 16;
struct BitSet { const char* name; int b[8]; };      // bit 1 (LSB) .. bit 8 (MSB): 0 muted, 1 on, 2 inverted
inline const BitSet* bitSets()
{
    static const BitSet t[kNumBitSets] = {
        { "Manual",   { 1, 1, 1, 1, 1, 1, 1, 1 } },
        { "All On",   { 1, 1, 1, 1, 1, 1, 1, 1 } },
        { "All Flip", { 2, 2, 2, 2, 2, 2, 2, 2 } },
        { "Sand",     { 2, 2, 2, 1, 1, 1, 1, 1 } },
        { "Grit",     { 1, 1, 1, 2, 2, 1, 1, 1 } },
        { "5 Bit",    { 0, 0, 0, 1, 1, 1, 1, 1 } },
        { "3 Bit",    { 0, 0, 0, 0, 0, 1, 1, 1 } },
        { "1 Bit",    { 0, 0, 0, 0, 0, 0, 0, 1 } },
        { "Fold",     { 1, 1, 1, 1, 1, 2, 1, 1 } },
        { "Tear",     { 1, 1, 1, 1, 1, 1, 2, 1 } },
        { "Split",    { 1, 1, 1, 1, 1, 1, 1, 2 } },
        { "Headless", { 1, 1, 1, 1, 1, 1, 1, 0 } },
        { "Hollow",   { 1, 1, 1, 1, 1, 1, 0, 1 } },
        { "Odd",      { 1, 0, 1, 0, 1, 0, 1, 1 } },
        { "Zip",      { 0, 2, 0, 2, 1, 2, 1, 1 } },
        { "Wreck",    { 2, 0, 1, 2, 2, 0, 2, 1 } },
    };
    return t;
}

struct Defaults
{
    float v[kNumParams];
    Defaults()
    {
        for (float& x : v) x = 0.0f;
        v[kOutput] = 0.5f;
        v[kDrive] = 0.6f; v[kNaked] = 0.0f; v[kDressed] = 1.0f; v[kClock] = 0.80f;
        v[kFreq] = 0.90f; v[kQ] = 0.15f; v[kFilter] = 0; v[kEngage] = 1;
        for (int i = kBit1; i <= kBit8; ++i) v[i] = 1;
        v[kBrain] = 1;
        v[kShape] = 0; v[kBlend] = 1.0f; v[kEnvAmt] = 0.0f;
        v[kTime] = 0.6f; v[kFeedback] = 0.4f; v[kDivision] = 3;                 // 1/8 dotted
        v[kInterval] = 1; v[kSpread] = 0.15f;                                   // octave down
        v[kMode] = kForward; v[kSteps] = 4; v[kSpeed] = 5; v[kHold] = 0; v[kGlide] = 0.12f; v[kSwing] = 0.0f;
        static const float f[8] = { 0.80f, 0.52f, 0.66f, 0.42f, 0.86f, 0.55f, 0.72f, 0.36f };
        for (int i = 0; i < 8; ++i) { v[kSFreq1 + i] = f[i]; v[kSQ1 + i] = 0.35f; v[kSType1 + i] = 0; }
        v[kVibRate] = 0.75f; v[kVibDepth] = 0.35f;
        v[kFolAttack] = 0.25f; v[kFolRelease] = 0.45f; v[kFolAmount] = 0.8f;
        v[kTubeDrive] = 0.45f; v[kTubeHeat] = 0.35f;
        v[kWidth] = 0.15f; v[kMemory] = 0; v[kSync] = 0; v[kTempo] = 120.0f;
        v[kBCore] = kStock;
    }
};
inline const Defaults& defaults() { static const Defaults d; return d; }

inline std::vector<KV> bitsKV(int set)
{
    std::vector<KV> r;
    for (int i = 0; i < 8; ++i) r.push_back({ kBit1 + i, (float)bitSets()[set].b[i] });
    return r;
}
inline std::vector<KV> stepsKV(const float (&f)[8], const float (&q)[8], const int (&t)[8])
{
    std::vector<KV> r;
    for (int i = 0; i < 8; ++i) { r.push_back({ kSFreq1 + i, f[i] }); r.push_back({ kSQ1 + i, q[i] }); r.push_back({ kSType1 + i, (float)t[i] }); }
    return r;
}

inline const std::vector<ProgDef>& programs()
{
    auto join = [](std::vector<KV> a, const std::vector<KV>& b) { a.insert(a.end(), b.begin(), b.end()); return a; };
    static const std::vector<ProgDef> p = {
        { "Fresh Crumbz", {} },
        { "Warm Toast", { { kDrive, 0.72f }, { kClock, 0.92f }, { kFreq, 0.80f }, { kQ, 0.1f }, { kTubeOn, 1 }, { kTubeDrive, 0.5f }, { kNaked, 0.25f } } },
        { "Drum Crust", { { kDrive, 0.8f }, { kClock, 0.74f }, { kFreq, 0.86f }, { kQ, 0.2f }, { kNaked, 0.35f } } },
        { "Step Dance", join({ { kOutput, 0.54f }, { kDrive, 0.62f }, { kStepOn, 1 }, { kFreq, 1.0f }, { kQ, 0.1f }, { kGlide, 0.1f } },
            stepsKV({ 0.80f, 0.45f, 0.70f, 0.40f, 0.92f, 0.50f, 0.62f, 0.35f }, { 0.45f, 0.5f, 0.4f, 0.55f, 0.35f, 0.5f, 0.45f, 0.5f }, { 0, 0, 0, 0, 0, 0, 0, 0 })) },
        { "Three Colours", join({ { kOutput, 0.60f }, { kDrive, 0.66f }, { kClock, 0.86f }, { kStepOn, 1 }, { kMode, kAlternate }, { kFreq, 1.0f }, { kQ, 0.08f }, { kGlide, 0.2f }, { kSwing, 0.25f } },
            stepsKV({ 0.55f, 0.60f, 0.40f, 0.72f, 0.66f, 0.50f, 0.82f, 0.58f }, { 0.4f, 0.45f, 0.2f, 0.5f, 0.45f, 0.35f, 0.4f, 0.5f }, { 0, 1, 2, 0, 1, 2, 0, 1 })) },
        { "Random Oven", join({ { kOutput, 0.64f }, { kDrive, 0.68f }, { kClock, 0.78f }, { kStepOn, 1 }, { kMode, kRandom }, { kSpeed, 5 }, { kFreq, 1.0f }, { kQ, 0.15f }, { kGlide, 0.05f }, { kDelayOn, 0 } },
            stepsKV({ 0.88f, 0.50f, 0.64f, 0.38f, 0.74f, 0.46f, 0.95f, 0.56f }, { 0.4f, 0.6f, 0.5f, 0.5f, 0.6f, 0.5f, 0.2f, 0.6f }, { 0, 0, 1, 0, 1, 0, 0, 1 })) },
        { "Split Skin", join({ { kOutput, 0.64f }, { kDrive, 0.6f }, { kClock, 0.82f }, { kFreq, 0.74f }, { kQ, 0.15f }, { kNaked, 0.45f } }, bitsKV(10)) },
        { "Torn Paper", join({ { kOutput, 0.62f }, { kDrive, 0.68f }, { kClock, 0.80f }, { kFreq, 0.72f }, { kQ, 0.2f }, { kNaked, 0.3f } }, bitsKV(9)) },
        { "Five Bit Arcade", join({ { kOutput, 0.54f }, { kDrive, 0.7f }, { kClock, 0.66f }, { kFreq, 0.85f }, { kQ, 0.15f } }, bitsKV(5)) },
        { "One Bit Wonder", join({ { kOutput, 0.62f }, { kDrive, 0.75f }, { kClock, 0.85f }, { kFreq, 0.68f }, { kQ, 0.3f } }, bitsKV(7)) },
        { "Octave Crust", { { kOutput, 0.70f }, { kWaveOn, 1 }, { kShape, kRectify }, { kBlend, 0.85f }, { kDrive, 0.66f }, { kClock, 0.88f }, { kFreq, 0.80f }, { kQ, 0.25f } } },
        { "Under Crust", { { kOutput, 0.66f }, { kWaveOn, 1 }, { kShape, kAltRect }, { kBlend, 0.8f }, { kDrive, 0.7f }, { kClock, 0.84f }, { kFreq, 0.62f }, { kQ, 0.25f }, { kNaked, 0.3f } } },
        { "Bat Cave", { { kWaveOn, 1 }, { kShape, kBatFuzz }, { kDrive, 0.78f }, { kClock, 0.9f }, { kFreq, 0.74f }, { kQ, 0.3f } } },
        { "Fifth Down", { { kOutput, 0.58f }, { kWaveOn, 1 }, { kShape, kFifth }, { kBlend, 0.75f }, { kDrive, 0.68f }, { kFreq, 0.68f }, { kQ, 0.2f }, { kNaked, 0.3f } } },
        { "Nibble Swap", { { kOutput, 0.54f }, { kWaveOn, 1 }, { kShape, kSwap }, { kBlend, 0.7f }, { kDrive, 0.6f }, { kClock, 0.82f }, { kFreq, 0.70f }, { kQ, 0.3f } } },
        { "Saw Follower", { { kWaveOn, 1 }, { kShape, kSaw }, { kDrive, 0.75f }, { kClock, 0.97f }, { kFreq, 0.46f }, { kQ, 0.45f }, { kEnvAmt, 0.55f } } },
        { "Low Saw Bass", { { kOutput, 0.62f }, { kWaveOn, 1 }, { kShape, kLoSaw }, { kBlend, 0.85f }, { kDrive, 0.75f }, { kClock, 0.95f }, { kFreq, 0.42f }, { kQ, 0.4f }, { kEnvAmt, 0.6f }, { kNaked, 0.25f } } },
        { "Low Square Acid", { { kWaveOn, 1 }, { kShape, kLoSquare }, { kDrive, 0.78f }, { kClock, 0.95f }, { kFreq, 0.36f }, { kQ, 0.68f }, { kEnvAmt, 0.75f } } },
        { "Dotted Dust", { { kDelayOn, 1 }, { kDivision, 3 }, { kFeedback, 0.5f }, { kNaked, 0.8f }, { kDressed, 0.62f }, { kClock, 0.74f }, { kFreq, 0.72f }, { kQ, 0.25f } } },
        { "Starved Echo", { { kDelayOn, 1 }, { kDivision, 1 }, { kFeedback, 0.6f }, { kMemory, 1 }, { kNaked, 0.8f }, { kDressed, 0.66f }, { kClock, 0.8f }, { kFreq, 0.80f }, { kVibOn, 1 }, { kVibDepth, 0.3f }, { kVibRate, 0.5f } } },
        { "Comb Tunnel", { { kDelayOn, 1 }, { kDivision, 0 }, { kTime, 0.02f }, { kFeedback, 0.8f }, { kNaked, 0.5f }, { kDressed, 0.7f }, { kClock, 0.82f }, { kFreq, 0.8f } } },
        { "Octave Cellar", { { kOutput, 0.58f }, { kPitchOn, 1 }, { kInterval, 1 }, { kSpread, 0.15f }, { kNaked, 0.5f }, { kDressed, 0.75f }, { kClock, 0.88f }, { kFreq, 0.66f }, { kQ, 0.2f } } },
        { "Fifth Crumble", { { kPitchOn, 1 }, { kInterval, 6 }, { kNaked, 0.5f }, { kDressed, 0.7f }, { kClock, 0.86f }, { kFreq, 0.78f } } },
        { "Wide Detune", { { kPitchOn, 1 }, { kInterval, 3 }, { kSpread, 0.3f }, { kWidth, 0.5f }, { kNaked, 0.5f }, { kDressed, 0.75f }, { kClock, 0.93f }, { kFreq, 0.86f } } },
        { "Falling Stairs", { { kPitchOn, 1 }, { kInterval, 2 }, { kDelayOn, 1 }, { kDivision, 4 }, { kFeedback, 0.62f }, { kNaked, 0.7f }, { kDressed, 0.66f }, { kClock, 0.82f }, { kFreq, 0.74f }, { kQ, 0.2f } } },
        { "Seasick Tape", { { kVibOn, 1 }, { kVibRate, 0.55f }, { kVibDepth, 0.5f }, { kDrive, 0.62f }, { kClock, 0.76f }, { kFreq, 0.76f }, { kTubeOn, 1 }, { kTubeDrive, 0.4f } } },
        { "Touch Quack", { { kOutput, 0.72f }, { kFolOn, 1 }, { kFolAmount, 0.74f }, { kFolAttack, 0.2f }, { kFolRelease, 0.42f }, { kFilter, 1 }, { kFreq, 0.34f }, { kQ, 0.42f }, { kDrive, 0.7f }, { kClock, 0.9f } } },
        { "Ducked Lowpass", { { kFolOn, 1 }, { kFolAmount, 0.22f }, { kFolAttack, 0.1f }, { kFolRelease, 0.55f }, { kFreq, 0.92f }, { kQ, 0.35f }, { kDrive, 0.66f }, { kClock, 0.8f } } },
        { "Radio Crackers", { { kOutput, 0.60f }, { kFilter, 1 }, { kFreq, 0.62f }, { kQ, 0.35f }, { kDrive, 0.82f }, { kClock, 0.6f }, { kTubeOn, 1 }, { kTubeHeat, 0.7f } } },
        { "Whole Packet", join({ { kOutput, 0.63f }, { kDrive, 0.7f }, { kClock, 0.85f }, { kTubeOn, 1 }, { kPitchOn, 1 }, { kInterval, 1 }, { kSpread, 0.2f }, { kDelayOn, 1 }, { kDivision, 4 }, { kFeedback, 0.45f },
              { kStepOn, 1 }, { kMode, kAlternate }, { kFreq, 1.0f }, { kGlide, 0.3f }, { kNaked, 0.6f }, { kDressed, 0.8f } },
            stepsKV({ 0.60f, 0.72f, 0.50f, 0.82f, 0.55f, 0.66f, 0.45f, 0.90f }, { 0.5f, 0.4f, 0.5f, 0.3f, 0.5f, 0.4f, 0.5f, 0.3f }, { 0, 0, 1, 0, 0, 1, 0, 0 })) },
        { "Bent: Dying Clock", { { kBend, 1 }, { kBXtal, 0.45f }, { kBSag, 0.3f }, { kClock, 0.78f }, { kDrive, 0.66f }, { kFreq, 0.80f } } },
        { "Bent: Crossed Wires", { { kBend, 1 }, { kBCross, 0.7f }, { kBBus, 0.4f }, { kFreq, 0.72f }, { kNaked, 0.3f } } },
        { "Bent: Self Eater", { { kBend, 1 }, { kBLoop, 0.75f }, { kBStick, 0.45f }, { kBCore, kTwin }, { kFreq, 0.7f }, { kQ, 0.3f }, { kClock, 0.76f } } },
    };
    return p;
}

}  // namespace crz
