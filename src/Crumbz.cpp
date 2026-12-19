// Crumbz.cpp - Crumbz: an 8-bit box for standalone MPCs. Drive into a diode clipper and an 8-bit converter whose clock
// runs from 30 kHz down to 250 Hz, eight switches that mute or invert each bit, an analog-style multimode filter, and a
// BRAIN: eight wave shapers, an 8-bit delay, an 8-bit pitch shifter, a step filter, vibrato, an envelope filter and a
// tube, any of them together. Modelled on the OTO Biscuit; all DSP and artwork is our own.
//
// SPDX-License-Identifier: MIT
//
// Files: src/crz_engine.h (the audio; signal flow at its top), src/crz_params.h (the parameter list),
// src/crz_programs.h (defaults, bit patterns, programs).
//
// This file reads the parameters every block and hands them to the engine, turns TAP into a tempo, writes the eight
// bits when a BIT SET is picked (and puts BIT SET back to Manual when a bit is moved by hand), and lights the step,
// clip and beat lamps (display-only parameters, reported at most 12 times a second and never in the 2 s after a load).
// No threads, no allocation, no locks or I/O in process(); prepare() / reset() only raise flags.

#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "crz_engine.h"
#include "crz_params.h"
#include "crz_programs.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace crz;

class Crumbz : public mpc::Plugin
{
public:
    Crumbz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        const float* d = defaults().v;
        auto knob = [&](const char* id, const char* name, int i) { addParam(floatParam(id, name, 0.0f, 1.0f, d[i], "", 3)); };
        auto sw = [&](const char* id, const char* name, int i) { addParam(boolParam(id, name, d[i] >= 0.5f)); };
        auto pick = [&](const std::string& id, const std::string& name, const std::vector<std::string>& c, int i) { addParam(choiceParam(id.c_str(), name.c_str(), c, (int)d[i])); };
        const std::vector<std::string> types = { "Low Pass", "Band Pass", "High Pass" };
        knob("output", "Output", kOutput);              // master volume, 50 % = unity
        knob("drive", "Drive", kDrive);
        knob("naked", "Naked", kNaked);                 // the dry signal
        knob("dressed", "Dressed", kDressed);           // the 8-bit signal
        knob("clock", "Clock", kClock);
        knob("freq", "Freq", kFreq);
        knob("q", "Q", kQ);
        pick("filter", "Filter", types, kFilter);
        sw("engage", "Engage", kEngage);
        for (int i = 0; i < 8; ++i) pick("bit" + std::to_string(i + 1), "Bit " + std::to_string(i + 1), { "Mute", "On", "Flip" }, kBit1 + i);
        {
            std::vector<std::string> n;
            for (int i = 0; i < kNumBitSets; ++i) n.push_back(bitSets()[i].name);
            pick("bitset", "Bit Set", n, kBitSet);
        }
        sw("brain", "Brain", kBrain);
        sw("wave_on", "Wave On", kWaveOn);
        pick("shape", "Shape", { "Rectify", "Alt Rect", "Bat Fuzz", "Fifth", "Swap", "Saw", "Lo Saw", "Lo Square" }, kShape);
        knob("blend", "Blend", kBlend);
        knob("env_amt", "Env Amount", kEnvAmt);
        sw("delay_on", "Delay On", kDelayOn);
        knob("time", "Time", kTime);
        knob("feedback", "Feedback", kFeedback);
        pick("division", "Division", { "Free", "1/4 dot", "1/4", "1/8 dot", "1/8", "1/16 dot", "1/16" }, kDivision);
        sw("pitch_on", "Pitch On", kPitchOn);
        pick("interval", "Interval", { "-2 Oct", "-1 Oct", "-Fifth", "Detune", "+Minor 3", "+Major 3", "+Fifth", "+1 Oct" }, kInterval);
        knob("spread", "Spread", kSpread);
        sw("step_on", "Step On", kStepOn);
        pick("mode", "Mode", { "Freeze", "Forward", "Alternate", "Random" }, kMode);
        pick("steps", "Steps", { "2", "3", "4", "6", "8" }, kSteps);
        pick("speed", "Speed", { "1 bar", "1/2", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/96" }, kSpeed);
        addParam(intParam("hold", "Hold Step", 1, 8, 1));
        knob("glide", "Glide", kGlide);
        knob("swing", "Swing", kSwing);
        for (int i = 0; i < 8; ++i) { const std::string n = std::to_string(i + 1); addParam(floatParam(("s_freq" + n).c_str(), ("Step " + n + " Freq").c_str(), 0.0f, 1.0f, d[kSFreq1 + i], "", 3)); }
        for (int i = 0; i < 8; ++i) { const std::string n = std::to_string(i + 1); addParam(floatParam(("s_q" + n).c_str(), ("Step " + n + " Q").c_str(), 0.0f, 1.0f, d[kSQ1 + i], "", 3)); }
        for (int i = 0; i < 8; ++i) pick("s_type" + std::to_string(i + 1), "Step " + std::to_string(i + 1) + " Type", types, kSType1 + i);
        sw("vib_on", "Vibrato On", kVibOn);
        knob("vib_rate", "Vib Rate", kVibRate);
        knob("vib_depth", "Vib Depth", kVibDepth);
        sw("fol_on", "Touch On", kFolOn);               // the envelope filter
        knob("fol_attack", "Attack", kFolAttack);
        knob("fol_release", "Release", kFolRelease);
        knob("fol_amount", "Touch Amount", kFolAmount);
        sw("tube_on", "Tube On", kTubeOn);
        knob("tube_drive", "Tube Drive", kTubeDrive);
        knob("tube_heat", "Heat", kTubeHeat);
        knob("width", "Width", kWidth);
        addParam(choiceParam("memory", "Memory", { "Big", "3 kB" }, 0));
        addParam(choiceParam("sync", "Sync", { "MPC", "Tap" }, 0));
        addParam(floatParam("tempo", "Tempo", 40.0f, 240.0f, d[kTempo], "", 1));
        addParam(boolParam("tap", "Tap", false));
        { Param p = intParam("d_step", "Step Lamp", 0, 8, 0); p.automatable = false; addParam(p); }
        { Param p = intParam("d_clip", "Clip Lamp", 0, 2, 1); p.automatable = false; addParam(p); }
        { Param p = intParam("d_beat", "Beat Lamp", 0, 1, 0); p.automatable = false; addParam(p); }
        // BENT page: the converter board after a circuit bender got to it. Plugin-only; inert while Bend is off.
        knob("b_loop", "Loop", kBLoop);         // the DAC jumpered back into the ADC
        knob("b_xtal", "Crystal", kBXtal);      // the clock crystal swapped for a drifting RC
        knob("b_cross", "Cross", kBCross);      // data lines 8 - 5 and 7 - 3 crossed
        knob("b_sag", "Sag", kBSag);            // the supply starves under load
        knob("b_stick", "Stick", kBStick);      // the latch misses ticks
        knob("b_bus", "Bus", kBBus);            // the previous code still on the bus
        addParam(choiceParam("b_core", "Core", { "Stock", "Nibble", "Twin" }, 0));
        addParam(boolParam("b_bend", "Bend", false));   // the master toggle: off = stock, bit for bit
        if (numParams() != kNumParams) mpc::log("Crumbz: parameter count mismatch");
        engine_.alloc();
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
        if (newFs > 0.0) { fs_ = (float)newFs; engine_.prepare(fs_); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = get(i);
        if (resetPending_.exchange(false, std::memory_order_acq_rel) || first_) { resync(); for (int i = 0; i < kNumParams; ++i) last_[i] = v[i]; }
        const int prog = currentProgram();
        if (prog != lastProg_) { lastProg_ = prog; for (int i = 0; i < kNumParams; ++i) last_[i] = v[i]; }   // a pick presses nothing
        const int n = ctx.numFrames;

        // ---- tempo ----
        const auto& t = ctx.transport;
        const bool tapSync = v[kSync] >= 0.5f;
        const bool hostTempo = !tapSync && t.valid && t.tempoValid && t.bpm > 1.0;
        float bpm = hostTempo ? (float)std::clamp(t.bpm, 30.0, 300.0) : std::clamp(v[kTempo], 40.0f, 240.0f);

        // TAP: every flip is a tap; two taps set the tempo and switch to it; the step filter starts over
        if (std::fabs(v[kTap] - last_[kTap]) > 0.25f)
        {
            const double now = (double)clock_ / (double)fs_, gap = now - lastTap_;
            if (gap > 0.2 && gap < 1.6)
            {
                tapAvg_ = tapAvg_ > 0.0 && std::fabs(gap - tapAvg_) < 0.25 * tapAvg_ ? 0.5 * (tapAvg_ + gap) : gap;
                bpm = (float)std::clamp(60.0 / tapAvg_, 40.0, 240.0);
                change(v, kTempo, bpm);
                if (!tapSync) change(v, kSync, 1.0f);
                beat_ = 0.0;
            }
            lastTap_ = now;
        }

        // BIT SET writes the eight bits; a bit moved by hand makes it Manual again
        const int bs = choice(v[kBitSet], kNumBitSets);
        if (bs != choice(last_[kBitSet], kNumBitSets))
        {
            if (bs > 0) for (int i = 0; i < 8; ++i) change(v, kBit1 + i, (float)bitSets()[bs].b[i]);
        }
        else if (bs > 0)
        {
            bool moved = false;
            for (int i = 0; i < 8; ++i) moved = moved || choice(v[kBit1 + i], 3) != choice(last_[kBit1 + i], 3);
            if (moved) change(v, kBitSet, 0.0f);
        }
        for (int i = 0; i < kNumParams; ++i) last_[i] = v[i];
        flushReports();

        // ---- settings ----
        auto on = [&](int i) { return v[i] >= 0.5f; };
        Settings s;
        s.engaged = on(kEngage); s.brain = on(kBrain);
        s.output = outGain(v[kOutput]);
        s.drive = u01(v[kDrive]); s.naked = u01(v[kNaked]); s.dressed = u01(v[kDressed]);
        s.clock = u01(v[kClock]); s.freq = u01(v[kFreq]); s.q = u01(v[kQ]); s.filter = choice(v[kFilter], 3);
        for (int i = 0; i < 8; ++i) s.bits[i] = choice(v[kBit1 + i], 3);
        s.waveOn = on(kWaveOn); s.shape = choice(v[kShape], kNumShapes); s.blend = u01(v[kBlend]); s.envAmt = u01(v[kEnvAmt]);
        s.delayOn = on(kDelayOn); s.feedback = u01(v[kFeedback]); s.memory3k = on(kMemory);
        const float beats = kDivBeats[choice(v[kDivision], kNumDivs)];
        s.delaySec = beats > 0.0f ? beats * 60.0f / bpm : timeSec(v[kTime]);
        s.pitchOn = on(kPitchOn); s.interval = choice(v[kInterval], kNumIntervals); s.spread = u01(v[kSpread]);
        s.stepOn = on(kStepOn); s.mode = choice(v[kMode], 4); s.steps = kStepCounts[choice(v[kSteps], kNumStepCounts)];
        s.stepBeats = kSpeedBeats[choice(v[kSpeed], kNumSpeeds)];
        s.hold = std::clamp((int)std::lround(v[kHold]) - 1, 0, 7);
        s.glide = u01(v[kGlide]); s.swing = u01(v[kSwing]);
        for (int i = 0; i < 8; ++i) { s.sFreq[i] = u01(v[kSFreq1 + i]); s.sQ[i] = u01(v[kSQ1 + i]); s.sType[i] = choice(v[kSType1 + i], 3); }
        s.vibOn = on(kVibOn); s.vibRate = u01(v[kVibRate]); s.vibDepth = u01(v[kVibDepth]);
        s.folOn = on(kFolOn); s.folAtk = u01(v[kFolAttack]); s.folRel = u01(v[kFolRelease]); s.folAmt = u01(v[kFolAmount]);
        s.tubeOn = on(kTubeOn); s.tubeDrive = u01(v[kTubeDrive]); s.tubeHeat = u01(v[kTubeHeat]);
        s.width = u01(v[kWidth]); s.bpm = bpm;
        s.playing = hostTempo && t.playing && t.ppqValid; s.ppq = t.ppqPos;
        s.bend = on(kBend);
        s.bLoop = u01(v[kBLoop]); s.bXtal = u01(v[kBXtal]); s.bCross = u01(v[kBCross]);
        s.bSag = u01(v[kBSag]); s.bStick = u01(v[kBStick]); s.bBus = u01(v[kBBus]); s.bCore = choice(v[kBCore], 3);
        engine_.set(s);

        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.render(inL, inR, outL, outR, n);

        if (s.playing) beat_ = t.ppqPos;
        beat_ += (double)bpm / 60.0 * (double)n / (double)fs_;
        beat_ -= std::floor(beat_);
        clock_ += (uint64_t)n;
        lamps(s, n);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[48];
        auto pct = [&](float x) { std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(u01(x) * 100.0f)); return std::string(buf); };
        auto hz = [&](float f) {
            if (f >= 1000.0f) std::snprintf(buf, sizeof buf, "%.1f kHz", (double)f / 1000.0);
            else std::snprintf(buf, sizeof buf, f < 10.0f ? "%.1f Hz" : "%.0f Hz", (double)f);
            return std::string(buf);
        };
        auto ms = [&](float m) {
            if (m >= 1000.0f) std::snprintf(buf, sizeof buf, "%.2f s", (double)m / 1000.0);
            else std::snprintf(buf, sizeof buf, m < 10.0f ? "%.1f ms" : "%.0f ms", (double)m);
            return std::string(buf);
        };
        if (index >= kSFreq1 && index <= kSFreq8) { out = hz(freqHz(v)); return true; }
        if (index >= kSQ1 && index <= kSQ8) { std::snprintf(buf, sizeof buf, "Q %.1f", (double)qOf(v)); out = buf; return true; }
        switch (index)
        {
            case kOutput: case kDrive:
            {
                const float d = index == kOutput ? (u01(v) - 0.5f) * 24.0f : driveDb(v);
                if (index == kDrive && v <= 0.004f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%+.1f dB", (double)d); out = buf; return true;
            }
            case kNaked: case kDressed:
            {
                const float g = mixGain(v);
                if (g < 0.001f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%.1f dB", (double)(20.0f * std::log10(g))); out = buf; return true;
            }
            case kClock: out = hz(clockHz(v)); return true;
            case kFreq: out = hz(freqHz(v)); return true;
            case kQ: std::snprintf(buf, sizeof buf, "Q %.1f", (double)qOf(v)); out = buf; return true;
            case kTime: out = ms(1000.0f * timeSec(v)); return true;
            case kFeedback: out = v >= 0.995f ? "Endless" : pct(v); return true;
            case kSpread: std::snprintf(buf, sizeof buf, "%.0f cents", (double)(50.0f * u01(v))); out = buf; return true;
            case kVibRate: out = hz(vibHz(v)); return true;
            case kFolAttack: out = ms(folAtkMs(v)); return true;
            case kFolRelease: out = ms(folRelMs(v)); return true;
            case kFolAmount: { const int a = (int)std::lround((2.0f * u01(v) - 1.0f) * 100.0f); std::snprintf(buf, sizeof buf, a == 0 ? "Off" : a > 0 ? "Up %d" : "Down %d", std::abs(a)); out = buf; return true; }
            case kTempo: std::snprintf(buf, sizeof buf, "%.1f BPM", (double)v); out = buf; return true;
            case kBLoop: case kBXtal: case kBCross: case kBSag: case kBStick: case kBBus: case kWidth: case kEnvAmt: case kSwing:
                out = v <= 0.004f ? "Off" : pct(v); return true;
            default: break;
        }
        if (isKey(index)) { out = "Press"; return true; }
        if (index < kNumParams && param(index).kind == mpc::Param::Kind::Float) { out = pct(v); return true; }
        return false;
    }

    const Engine& engine() const { return engine_; }      // for the tests

private:
    static float outGain(float v) { return dbg((u01(v) - 0.5f) * 24.0f); }
    static int choice(float v, int n) { return std::clamp((int)std::lround(v), 0, n - 1); }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Crumbz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('C', 'r', 'm', 'b');   // == "uid" in plugin.json
        i.version = 1000;                               // 0.1.0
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
            std::vector<float> pv((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) pv[(size_t)i] = param(i).def;
            for (const KV& x : pd.kv) pv[(size_t)x.p] = x.v;
            addProgram(pd.name, pv);
        }
    }

    // after a resume, a state load or a program pick: every value is the new baseline (no key is pressed by a load)
    void resync()
    {
        if (first_) engine_.prepare(fs_);
        engine_.reset();
        quietUntil_ = clock_ + (uint64_t)(2.0f * fs_);
        dispWait_ = 0;
        for (int& x : shown_) x = -1;
        nReports_ = 0;
        lastProg_ = currentProgram();
        first_ = false;
    }

    void change(float* v, int p, float plain) { if (v[p] == plain) return; set(p, plain); v[p] = plain; report(p); }

    // values the plugin itself changed (tempo, sync, bits, bit set): reported in the same block, not after a load
    void report(int p) { if (nReports_ < 16) pend_[nReports_++] = p; }
    void flushReports()
    {
        if (nReports_ == 0) return;
        if (clock_ >= quietUntil_)
        {
            for (int i = 0; i < nReports_; ++i) notifyHostParameterChanged(pend_[i]);
            requestDisplayUpdate();
        }
        nReports_ = 0;
    }

    void lamps(const Settings& s, int n)
    {
        dispWait_ -= n;
        if (clock_ < quietUntil_ || dispWait_ > 0) return;
        const int want[3] = { s.engaged && s.brain && s.stepOn ? engine_.step() + 1 : 0,
                              !s.engaged ? 0 : engine_.clip() > 0.25f ? 2 : 1,
                              beat_ < 0.2 ? 1 : 0 };
        bool any = false;
        for (int i = 0; i < 3; ++i)
        {
            const int p = kDStep + i;
            if (want[i] == shown_[i] && want[i] == getInt(p)) continue;
            shown_[i] = want[i];
            set(p, (float)want[i]);
            notifyHostParameterChanged(p);
            any = true;
        }
        if (any) dispWait_ = (int)(fs_ / 12.0f);
    }

    Engine engine_;
    float fs_ = 48000.0f;
    uint64_t clock_ = 0, quietUntil_ = 0;
    int dispWait_ = 0;
    int shown_[3] = { -1, -1, -1 };
    bool first_ = true;
    float last_[kNumParams] = {};
    int lastProg_ = 0;
    double lastTap_ = -10.0, tapAvg_ = 0.0, beat_ = 0.0;
    int pend_[16] = {};
    int nReports_ = 0;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Crumbz)
