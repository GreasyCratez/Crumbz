// crz_params.h - Crumbz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin, the Q-Links and the MPC Sample Knob FX mapping
// depend on it). Only ever append.

#pragma once

namespace crz {

enum P
{
    kOutput,                        // master volume (50 % = unity). Param 0: nudged by the host on load
    // --- the face ------------------------------------------------------------------------------------------------
    kDrive,                         // gain into the diode clipper and the 8-bit converter, off .. +15 dB
    kNaked,                         // the dry signal
    kDressed,                       // the 8-bit signal
    kClock,                         // the converters' sample clock, 250 Hz .. 30 kHz
    kFreq,                          // the analog filter's cutoff, 20 Hz .. 15 kHz
    kQ,                             // its resonance
    kFilter,                        // low pass / band pass / high pass
    kEngage,                        // BYPASS (on = effect)
    kBit1, kBit2, kBit3, kBit4, kBit5, kBit6, kBit7, kBit8,   // Muted / On / Inverted; 1 = LSB, 8 = MSB
    kBitSet,                        // sixteen ready-made settings of the eight bits (0 = Manual: the bits as they stand)
    // --- BRAIN: the effects section (any number at once) -----------------------------------------------------------
    kBrain,                         // all of it on / off
    kWaveOn, kShape, kBlend, kEnvAmt,
    kDelayOn, kTime, kFeedback, kDivision,
    kPitchOn, kInterval, kSpread,
    kStepOn, kMode, kSteps, kSpeed, kHold, kGlide, kSwing,
    kSFreq1, kSFreq8 = kSFreq1 + 7,
    kSQ1, kSQ8 = kSQ1 + 7,
    kSType1, kSType8 = kSType1 + 7,
    // --- the later additions: vibrato, envelope filter, tube ------------------------------------------------------
    kVibOn, kVibRate, kVibDepth,
    kFolOn, kFolAttack, kFolRelease, kFolAmount,
    kTubeOn, kTubeDrive, kTubeHeat,
    kWidth,                         // the right channel's clock runs a little off the left's
    kMemory,                        // the delay's memory: as much as it needs, or 3 kB (long times starve the clock)
    kSync, kTempo, kTap,
    // --- display only (written by the plugin) ---------------------------------------------------------------------
    kDStep, kDClip, kDBeat,         // step 0 (off) .. 8, bypass lamp (0 off, 1 green, 2 red), beat
    // --- BENT page: inert while Bend is off ------------------------------------------------------------------------
    kBLoop, kBXtal, kBCross, kBSag, kBStick, kBBus, kBCore, kBend,
    kNumParams
};

inline bool isKey(int i) { return i == kTap; }
inline bool isDisplay(int i) { return i == kDStep || i == kDClip || i == kDBeat; }

}  // namespace crz
