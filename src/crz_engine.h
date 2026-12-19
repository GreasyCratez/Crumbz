// crz_engine.h - Crumbz audio: an 8-bit converter pair with a hand on every bit, an analog filter, and a small brain.
//
// SPDX-License-Identifier: MIT
//
// Signal flow (per channel):
//
//  in --+-- dry, 11 samples late --------------------------------------------------------------> NAKED --+
//       |                                                                                               |
//       +-> HP -> [VIBRATO: the sampling moment moves] -> DRIVE -> [TUBE] -> diode clipper -> 8-bit ADC  |
//                                                                                              |        |
//            ===== from here on everything happens once per tick of CLOCK (250 Hz .. 30 kHz) ==|        |
//                 WAVE (8 shapers) -> BITS (mute / invert each) -> PITCH -> DELAY (8-bit RAM) -+        |
//                                                                                              |        |
//            ===== back at the host rate ============= 8-bit DAC (band-limited steps) <--------+        |
//       DC block -> analog multimode filter (STEP / ENV / ENVELOPE FILTER move it) -> governor -> DRESSED +
//                                                                                                       |
//                                                       OUTPUT -> BYPASS -> knee -> out  <--------------+
//
// Why it sounds like a converter and not like a plug-in bit crusher: a usual crusher repeats host samples, so its steps
// can only fall on the host's own sample grid, and every clock rate that does not divide 48 kHz adds jitter and a second
// layer of aliasing that no hardware has. Here the clock ticks at its exact moment between two host samples. The input is
// read at that moment with an 8-point windowed sinc (no anti-alias filter in front: folding is the sound), clipped and
// rounded to 8 bits there, and the DAC's step is written back at the same moment as a band-limited step (16 points of
// an integrated windowed sinc). What you hear is the clock's own aliasing and its staircase, and nothing else. The
// clipper, tube and shapers run on the ticks too, so they fold exactly where the hardware's would.
//
// Filter: a zero-delay-feedback state variable filter, 12 dB/oct, whose damping rises with its own band-pass level
// (diodes round the resonance): it sings and never barks.
//
// No allocation after alloc(); no locks, no I/O.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace crz {

constexpr float kPi = 3.14159265358979f;
constexpr int kTick = 8;                 // control rate: every 8 samples
constexpr int kLat = 11;                 // the wet path's delay (3 to read the input + 8 for the step); the dry waits
constexpr int kPh = 128;                 // phases of the two kernels
constexpr int kITap = 8, kSTap = 16;
constexpr uint32_t kInRing = 4096;       // input history (vibrato reaches back up to 9 ms)
constexpr uint32_t kDlRing = 131072;     // delay memory, in clock ticks (4.3 s at 30 kHz)
constexpr uint32_t kPsRing = 4096;       // pitch memory

inline float u01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
inline float dbg(float db) { return std::pow(10.0f, db * 0.05f); }
inline float flush(float x) { return std::fabs(x) < 1.0e-15f ? 0.0f : x; }
inline float tanhF(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
inline float softKnee(float x, float k, float top)
{
    const float a = std::fabs(x);
    if (a <= k) return x;
    const float r = top - k, y = k + r * tanhF((a - k) / r);
    return x < 0.0f ? -y : y;
}

// ---- knob laws (shared with formatValue and the tests) ----
inline float driveDb(float k)
{
    k = u01(k);
    return k < 0.5f ? -48.0f * (1.0f - 2.0f * k) * (1.0f - 2.0f * k) : 30.0f * (k - 0.5f);
}
inline float driveGain(float k) { return k <= 0.004f ? 0.0f : dbg(driveDb(k)); }
inline float mixGain(float k) { k = u01(k); return k * k * (3.0f - 2.0f * k); }               // off .. 0 dB
inline float clockHz(float k) { return 250.0f * std::pow(120.0f, u01(k)); }                    // 250 Hz .. 30 kHz
inline float clockKnob(float hz) { return std::log(hz / 250.0f) / std::log(120.0f); }
inline float freqHz(float p) { return 20.0f * std::pow(750.0f, u01(p)); }                      // 20 Hz .. 15 kHz
inline float freqKnob(float hz) { return std::log(hz / 20.0f) / std::log(750.0f); }
inline float qOf(float k) { return 0.55f * std::pow(18.0f / 0.55f, u01(k)); }                  // 0.55 .. 18
inline float timeSec(float k) { return 0.02f * std::pow(100.0f, u01(k)); }                     // 20 ms .. 2 s
inline float vibHz(float k) { return 0.15f * std::pow(60.0f, u01(k)); }                        // 0.15 .. 9 Hz
inline float folAtkMs(float k) { return 0.5f * std::pow(300.0f, u01(k)); }                     // 0.5 .. 150 ms
inline float folRelMs(float k) { return 15.0f * std::pow(100.0f, u01(k)); }                    // 15 ms .. 1.5 s
constexpr int kNumShapes = 8, kNumIntervals = 8, kNumSpeeds = 9, kNumDivs = 7, kNumStepCounts = 5;
constexpr int kIntervals[kNumIntervals] = { -24, -12, -7, 0, 3, 4, 7, 12 };
constexpr float kSpeedBeats[kNumSpeeds] = { 4.0f, 2.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f, 1.0f / 24.0f };
constexpr float kDivBeats[kNumDivs] = { 0.0f, 1.5f, 1.0f, 0.75f, 0.5f, 0.375f, 0.25f };        // first = free (TIME)
constexpr int kStepCounts[kNumStepCounts] = { 2, 3, 4, 6, 8 };
enum Shape { kRectify, kAltRect, kBatFuzz, kFifth, kSwap, kSaw, kLoSaw, kLoSquare };
enum StepMode { kFreeze, kForward, kAlternate, kRandom };
enum BitState { kMuted, kOn, kInverted };
enum Core { kStock, kNibble, kTwin };

struct Settings
{
    bool engaged = true, brain = true;
    float output = 1.0f, drive = 0.5f, naked = 0.0f, dressed = 1.0f, clock = 0.8f, freq = 1.0f, q = 0.2f;
    int filter = 0;
    int bits[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
    bool waveOn = false; int shape = 0; float blend = 1.0f, envAmt = 0.0f;
    bool delayOn = false; float delaySec = 0.3f, feedback = 0.4f; bool memory3k = false;
    bool pitchOn = false; int interval = 3; float spread = 0.2f;
    bool stepOn = false; int mode = kForward, steps = 8, hold = 0; float stepBeats = 0.25f, glide = 0.0f, swing = 0.0f;
    float sFreq[8] = {}, sQ[8] = {}; int sType[8] = {};
    bool vibOn = false; float vibRate = 0.5f, vibDepth = 0.3f;
    bool folOn = false; float folAtk = 0.2f, folRel = 0.4f, folAmt = 0.5f;
    bool tubeOn = false; float tubeDrive = 0.4f, tubeHeat = 0.3f;
    float width = 0.0f, bpm = 120.0f;
    bool playing = false; double ppq = 0.0;
    bool bend = false;
    float bLoop = 0, bXtal = 0, bCross = 0, bSag = 0, bStick = 0, bBus = 0;
    int bCore = 0;
};

// the two windowed-sinc kernels, built once (at plugin construction)
struct Kernels
{
    float in[kPh + 2][kITap];            // band-limited read between samples
    float st[kPh + 2][kSTap];            // band-limited step minus the finished step
    static const Kernels& get() { static const Kernels k; return k; }
private:
    Kernels()
    {
        const double pi = 3.14159265358979;
        auto sinc = [pi](double x) { return std::fabs(x) < 1e-9 ? 1.0 : std::sin(pi * x) / (pi * x); };
        auto win = [pi](double x, double half) {      // Blackman
            if (std::fabs(x) >= half) return 0.0;
            const double t = pi * x / half;
            return 0.42 + 0.5 * std::cos(t) + 0.08 * std::cos(2.0 * t);
        };
        for (int p = 0; p <= kPh + 1; ++p)
        {
            const double f = (double)p / kPh;
            double sum = 0.0, h[kITap];
            for (int i = 0; i < kITap; ++i) { const double x = i - 3 - f; h[i] = sinc(x) * win(x, 4.6); sum += h[i]; }
            for (int i = 0; i < kITap; ++i) in[p][i] = (float)(h[i] / sum);
        }
        // the step = the running integral of a windowed sinc, half width 8, cut a little under Nyquist
        const int over = 64, n = 2 * 9 * over;
        std::vector<double> integ((size_t)n + 1, 0.0);
        for (int i = 1; i <= n; ++i)
        {
            const double x = ((double)i - 0.5) / over - 9.0;
            integ[(size_t)i] = integ[(size_t)i - 1] + 0.90 * sinc(0.90 * x) * win(x, 8.0) / over;
        }
        const double total = integ[(size_t)n];
        for (int p = 0; p <= kPh + 1; ++p)
            for (int i = 0; i < kSTap; ++i)
            {
                const double x = std::clamp((i + (double)p / kPh - 8.0 + 9.0) * over, 0.0, (double)n);
                const int k = std::min((int)x, n - 1);
                const double fr = x - k;
                st[p][i] = (float)((integ[(size_t)k] * (1.0 - fr) + integ[(size_t)k + 1] * fr) / total - 1.0);
            }
    }
};

class Engine
{
public:
    Engine() : kn_(Kernels::get()) {}

    void alloc()
    {
        for (Ch& h : ch_) { h.in.assign(kInRing, 0.0f); h.dl.assign(kDlRing, 0); h.ps.assign(kPsRing, 0); }
    }

    void prepare(float fs)
    {
        fs_ = fs > 8000.0f ? fs : 48000.0f;
        auto a = [&](float sec) { return 1.0f - std::exp(-1.0f / (sec * fs_)); };
        hpA_ = std::exp(-2.0f * kPi * 14.0f / fs_);
        dcA_ = std::exp(-2.0f * kPi * 9.0f / fs_);
        smA_ = a(0.010f);
        gA_ = a(0.4f); gHold_ = std::exp(-1.0f / (4.0f * fs_)); gAtk_ = a(0.03f); gRel_ = a(0.8f);
        kwA_ = 1.0f - std::exp(-2.0f * kPi * 1500.0f / fs_);
        envAtk_ = a(0.0015f); envRel_ = a(0.09f);
        trgUp_ = a(0.035f); trgDn_ = a(0.006f); trgIn_ = a(0.003f);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            Ch& h = ch_[c];
            std::fill(h.in.begin(), h.in.end(), 0.0f);
            std::fill(h.dl.begin(), h.dl.end(), (int8_t)0);
            std::fill(h.ps.begin(), h.ps.end(), (int8_t)0);
            h.s = Voice{};
        }
        std::memset(dry_, 0, sizeof dry_);
        w_ = 0; sub_ = 0; env_ = fol_ = trig_ = trigLp_ = 0.0f; hit_ = false;
        inP_ = wetP_ = held_ = 0.0f; gov_ = 1.0f;
        for (float& k : kwLp_) k = 0.0f;
        xfade_ = set_.engaged ? 1.0f : 0.0f;
        stepClock_ = 0.0; step_ = 0; vibPh_ = 0.0f; clip_ = 0.0f; xtalLp_ = 0.0f;
        rngB_ = 0x9E3779B9u;
        first_ = true;
        mapBits();
    }

    void set(const Settings& s)
    {
        const bool bitsMoved = std::memcmp(s.bits, set_.bits, sizeof s.bits) != 0;
        set_ = s;
        if (bitsMoved) mapBits();
        if (s.playing && s.stepBeats > 0.0f) stepClock_ = s.ppq / (double)s.stepBeats;
    }

    int step() const { return step_; }                // 0-based, the step the filter is on
    float clip() const { return clip_; }              // how hard the diodes are working, 0 .. 1 (decays)
    float clockNow() const { return clk_; }
    float tracked() const { return ch_[0].s.trkHz; }  // the synth shapers' idea of the pitch
    float levelComp() const { return bitComp_; }

    void render(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (sub_ == 0) control();
            if (++sub_ == kTick) sub_ = 0;
            const float xl = inL[i], xr = inR[i];
            frame(xl, xr, outL[i], outR[i]);
        }
    }

private:
    struct Voice
    {
        float hp = 0, hpX = 0;
        float ph = 0;                             // the converter clock, 0 .. 1
        float held = 0;                           // what the DAC is putting out
        float res[kSTap] = {}; int rw = 0;        // what is left to play of the band-limited steps
        float dc = 0, dcX = 0, ic1 = 0, ic2 = 0;
        // shapers
        float lp = 0; bool pos = false; int half = 0;
        float trkLp = 0, trkLp2 = 0, lastTrk = 0, sinceUp = 0, per[3] = { 0, 0, 0 }, trkHz = 0, oscPh = 0, amp = 0;
        bool tPos = false; int perW = 0;
        // delay / pitch
        uint32_t dw = 0; float dCur = 0, dHp = 0, dHpX = 0; bool dOn = false;
        uint32_t pw = 0; float p0 = 400, p1 = 400; int xf = 0; bool pOn = false;
        // bends
        float loop = 0, twin = 0, twinPh = 0; int lastCode = 128;
    };
    struct Ch
    {
        std::vector<float> in;                    // input history, host rate
        std::vector<int8_t> dl, ps;               // 8-bit memories, clock rate
        Voice s;
    };

    float rnd() { rngB_ ^= rngB_ << 13; rngB_ ^= rngB_ >> 17; rngB_ ^= rngB_ << 5; return (float)(rngB_ >> 8) * (1.0f / 16777216.0f); }

    // ---- BITS: the 256 codes after muting / inverting lines, centred and level-compensated --------------------------
    void mapBits()
    {
        int keep = 0, inv = 0;
        for (int b = 0; b < 8; ++b)
        {
            if (set_.bits[b] != kMuted) keep |= 1 << b;
            if (set_.bits[b] == kInverted) inv |= 1 << b;
        }
        // the level is measured with a programme-like spread of codes (a bell, sigma 40 codes)
        float raw[256];
        double sw = 0, m = 0, p = 0, p0 = 0;
        auto w = [](int c) { const double d = c - 128.0; return std::exp(-0.5 * d * d / 1600.0); };
        for (int c = 0; c < 256; ++c)
        {
            raw[c] = (float)((c & keep) ^ inv);
            sw += w(c); m += w(c) * raw[c]; p0 += w(c) * (c - 128.0) * (c - 128.0);
        }
        m /= sw;
        for (int c = 0; c < 256; ++c) p += w(c) * (raw[c] - m) * (raw[c] - m);
        bitComp_ = p > 1e-6 ? (float)std::clamp(std::sqrt(p0 / p), 0.45, 3.0) : 0.0f;
        if (keep == 255 && (inv == 0 || inv == 255)) bitComp_ = 1.0f;
        for (int c = 0; c < 256; ++c) map_[c] = (raw[c] - raw[128]) * bitComp_ / 127.0f;   // the idle code is the zero line
    }

    // ------------------------------------------------------------------------------------------------ control rate
    void control()
    {
        const Settings& s = set_;
        const bool br = s.brain;
        drv_ = driveGain(s.drive);
        tgtMk_ = drv_ <= 0.0f ? 0.0f : (drv_ > 1.0f ? std::max(0.5f / drv_, 0.26f) : 0.5f * std::min(std::sqrt(1.0f / drv_), 3.0f));
        // CLOCK (with 3 kB of memory a long delay time starves it, as in the hardware)
        float clk = clockHz(s.clock);
        if (br && s.delayOn && s.memory3k) clk = std::min(clk, 3000.0f / std::max(s.delaySec, 0.01f));
        if (s.bend && s.bXtal > 0.0f)
        {
            xtalLp_ += (rnd() * 2.0f - 1.0f - xtalLp_) * 0.02f;
            clk *= std::exp2(s.bXtal * (xtalLp_ * 5.0f + (rnd() - 0.5f) * 0.5f));
        }
        clk_ = std::clamp(clk, 120.0f, 0.92f * fs_);
        inc_[0] = clk_ / fs_;
        inc_[1] = inc_[0] * (1.0f + 0.06f * u01(s.width));

        // ---- the step sequencer
        const float dt = (float)kTick / fs_;
        int st = s.hold;
        if (s.mode != kFreeze)
        {
            // swing: every second step starts late
            const double pair = std::floor(stepClock_ * 0.5) * 2.0, mid = 1.0 + 0.5 * u01(s.swing);
            const long long k = (long long)pair + (stepClock_ - pair >= mid ? 1 : 0);
            const int n = std::clamp(s.steps, 2, 8);
            if (s.mode == kForward) st = (int)(((k % n) + n) % n);
            else if (s.mode == kAlternate) { const int per = 2 * n - 2, q = (int)(((k % per) + per) % per); st = q < n ? q : per - q; }
            else
            {
                // the same "random" order every time, and never the same step twice running
                auto hash = [](long long v) { uint32_t h = (uint32_t)v * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h; };
                const long long phrase = k >= 0 ? k / 2 : (k - 1) / 2;
                const int a = (int)(hash(phrase) % (uint32_t)((n + 1) / 2)) * 2, b = (int)(hash(phrase + 991) % (uint32_t)(n / 2)) * 2 + 1;
                st = (k & 1) ? b : a;
            }
        }
        stepClock_ += (double)s.bpm / 60.0 * dt / std::max((double)s.stepBeats, 0.01);
        step_ = std::clamp(st, 0, 7);

        // ---- where the filter wants to be
        float pos = u01(s.freq), q = u01(s.q), ramp = kRamp(dt, 0.004f);
        int type = s.filter;
        if (br && s.stepOn)
        {
            pos = u01(s.sFreq[step_]) - (1.0f - pos);             // FREQ pulls the whole pattern down from fully open
            q = u01(s.sQ[step_] + q);
            type = s.sType[step_];
            ramp = kRamp(dt, 0.0012f + 0.22f * s.glide * s.glide);
        }
        base_ = first_ ? pos : base_ + (pos - base_) * ramp;
        float mod = 0.0f;                                          // envelopes are not smoothed by the glide
        trig_ *= 1.0f - dt / 0.16f;
        if (br && s.waveOn) mod += 0.8f * s.envAmt * trig_;
        if (br && s.folOn) mod += (2.0f * u01(s.folAmt) - 1.0f) * 1.2f * std::min(1.0f, fol_ * 2.2f);
        const float f = std::clamp(20.0f * std::exp2(9.5507f * std::clamp(base_ + mod, 0.0f, 1.05f)), 16.0f, std::min(19000.0f, 0.42f * fs_));
        const float g = std::tan(kPi * f / fs_);
        if (first_) g_ = g;
        gStep_ = (g - g_) / (float)kTick;
        const float Q = qOf(q), kT = 1.0f / Q, oct = std::log2(std::max(1.0f, Q));
        const float trim = 1.0f / (1.0f + 0.08f * oct * oct);
        fk_ = first_ ? kT : fk_ + (kT - fk_) * 0.25f;
        const float wt[3] = { type == 0 ? trim : 0.0f, type == 1 ? 1.6f * std::sqrt(kT) : 0.0f, type == 2 ? trim : 0.0f };
        for (int i = 0; i < 3; ++i) mixT_[i] = first_ ? wt[i] : mixT_[i] + (wt[i] - mixT_[i]) * 0.2f;

        // ---- vibrato, follower, tube, pitch
        vibPh_ += vibHz(s.vibRate) * dt; vibPh_ -= std::floor(vibPh_);
        for (int c = 0; c < 2; ++c)
        {
            const float want = br && s.vibOn ? s.vibDepth * s.vibDepth * 0.0045f * fs_ * (1.0f + std::sin(2.0f * kPi * (vibPh_ + (c ? 0.13f : 0.0f)))) : 0.0f;
            if (first_) vib_[c] = want;
            vibStep_[c] = (want - vib_[c]) * 0.08f / (float)kTick;
            const float sp = (c ? -0.5f : 0.5f) * s.spread;       // +- 50 cents, opposite ways left and right
            rate_[c] = std::exp2(((float)kIntervals[s.interval] + sp) / 12.0f);
        }
        folA_ = kRamp(1.0f / fs_, 0.001f * folAtkMs(s.folAtk));
        folR_ = kRamp(1.0f / fs_, 0.001f * folRelMs(s.folRel));
        tubeG_ = 1.0f + 14.0f * s.tubeDrive * s.tubeDrive;
        tubeB_ = 0.75f * s.tubeHeat;
        tubeN_ = 1.1f * (0.25f + 1.0f / std::sqrt(tubeG_));
        // NAKED + DRESSED together never add up to more than one of them alone
        const float nk = mixGain(s.naked), dr = mixGain(s.dressed), sum = std::max(1.0f, std::sqrt(nk * nk + dr * dr + nk * dr));
        tgtN_ = nk / sum; tgtD_ = dr / sum;
        if (first_)
        {
            mk_ = tgtMk_; nk_ = tgtN_; dr_ = tgtD_; out_ = s.output; drvS_ = drv_;
            first_ = false;
        }
    }

    static float kRamp(float dt, float sec) { const float x = dt / sec; return x / (1.0f + x); }

    // ------------------------------------------------------------------------------------------------ one frame
    void frame(float xl, float xr, float& yl, float& yr)
    {
        mk_ += (tgtMk_ - mk_) * smA_; nk_ += (tgtN_ - nk_) * smA_; dr_ += (tgtD_ - dr_) * smA_;
        out_ += (set_.output - out_) * smA_; drvS_ += (drv_ - drvS_) * smA_;
        g_ += gStep_;
        vib_[0] += vibStep_[0]; vib_[1] += vibStep_[1];

        // no NaN or infinity ever reaches a memory
        const float x[2] = { std::isfinite(xl) ? std::clamp(xl, -8.0f, 8.0f) : 0.0f, std::isfinite(xr) ? std::clamp(xr, -8.0f, 8.0f) : 0.0f };
        const float a = 0.5f * (std::fabs(x[0]) + std::fabs(x[1]));
        env_ = flush(env_ + (a - env_) * (a > env_ ? envAtk_ : envRel_));
        fol_ = flush(fol_ + (a - fol_) * (a > fol_ ? folA_ : folR_));
        // a new note: the level jumps clear of its own recent past (DRIVE sets how easily)
        trigLp_ = flush(trigLp_ + (env_ - trigLp_) * (env_ > trigLp_ ? trgUp_ : trgDn_));
        if (env_ * std::max(drvS_, 0.25f) > 0.015f && env_ > 1.7f * trigLp_) hit_ = true;
        if (hit_) { trig_ += (1.02f - trig_) * trgIn_; if (trig_ > 0.95f || env_ < 1.15f * trigLp_) hit_ = false; }
        clip_ *= 0.9998f;

        w_ = (w_ + 1) & (kInRing - 1);
        const float e0 = channel(0, x[0]), e1 = channel(1, x[1]);

        dry_[0][w_ & 15] = x[0]; dry_[1][w_ & 15] = x[1];
        const uint32_t dp = (w_ - (uint32_t)kLat) & 15;
        const float dl = dry_[0][dp], dr = dry_[1][dp];

        // the governor (the effect is never louder than what came in): both legs through a K-weighting-like shelf, so
        // the treble a crusher adds counts against it
        {
            const float kil = kw(0, x[0]), kir = kw(1, x[1]), kel = kw(2, e0), ker = kw(3, e1);
            inP_ = flush(inP_ + (0.5f * (kil * kil + kir * kir) - inP_) * gA_);
            wetP_ = flush(wetP_ + (0.5f * (kel * kel + ker * ker) - wetP_) * gA_);
            held_ = std::max(inP_, held_ * gHold_);
            float want = 1.0f;
            if (wetP_ > 1e-11f && held_ * 0.94f < wetP_) want = std::sqrt(held_ * 0.94f / wetP_);
            if (inP_ < 0.02f * held_ || held_ < 1e-9f) want = gov_;          // nothing is played: repeats ring on as they are
            gov_ += (want - gov_) * (want < gov_ ? gAtk_ : gRel_);
        }
        float ol = (dl * nk_ + e0 * gov_ * dr_) * out_, orr = (dr * nk_ + e1 * gov_ * dr_) * out_;

        const float tgt = set_.engaged ? 1.0f : 0.0f;
        if (xfade_ != tgt)
        {
            const float st = 1.0f / (0.01f * fs_);
            xfade_ = xfade_ < tgt ? std::min(tgt, xfade_ + st) : std::max(tgt, xfade_ - st);
        }
        if (xfade_ <= 0.0f) { yl = xl; yr = xr; return; }
        if (xfade_ < 1.0f) { ol = dl + xfade_ * (ol - dl); orr = dr + xfade_ * (orr - dr); }
        yl = softKnee(ol, 0.8f, 0.95f);
        yr = softKnee(orr, 0.8f, 0.95f);
    }

    float channel(int c, float x)
    {
        Ch& h = ch_[c];
        Voice& s = h.s;
        s.hp = flush(hpA_ * (s.hp + x - s.hpX));
        s.hpX = x;
        h.in[w_] = s.hp;
        // the converter clock: a tick falls `d` samples before this one (0 <= d < 1)
        s.ph += inc_[c];
        if (s.ph >= 1.0f)
        {
            s.ph -= 1.0f;
            const float d = std::min(s.ph / inc_[c], 0.99999f);
            const float v = tick(c, h, read(h, d + std::max(vib_[c], 0.0f)));
            const float delta = v - s.held;
            if (delta != 0.0f)
            {
                s.held = v;
                const float p = d * kPh;
                const int i0 = (int)p;
                const float fr = p - (float)i0;
                const float *A = kn_.st[i0], *B = kn_.st[i0 + 1];
                for (int i = 0; i < kSTap; ++i) s.res[(s.rw + i) & (kSTap - 1)] += delta * (A[i] + fr * (B[i] - A[i]));
            }
        }
        const float dac = s.held + s.res[s.rw];
        s.res[s.rw] = 0.0f;
        s.rw = (s.rw + 1) & (kSTap - 1);
        // AC coupling, then the analog filter
        const float y = flush(dac - s.dcX + dcA_ * s.dc);
        s.dcX = dac; s.dc = y;
        const float k = fk_ + 0.10f * std::min(s.ic1 * s.ic1, 6.0f);       // diodes: the resonance damps itself
        const float a1 = 1.0f / (1.0f + g_ * (g_ + k));
        const float v1 = a1 * (s.ic1 + g_ * (y - s.ic2));
        const float v2 = s.ic2 + g_ * v1;
        s.ic1 = flush(2.0f * v1 - s.ic1);
        s.ic2 = flush(2.0f * v2 - s.ic2);
        return (mixT_[0] * v2 + mixT_[1] * v1 + mixT_[2] * (y - k * v1 - v2)) * mk_;
    }

    // the input `back` samples before the newest one, 3 samples late so that the kernel has both sides
    float read(const Ch& h, float back) const
    {
        const float t = back + 3.0f;
        const int whole = (int)t;                      // x(n - whole - fr) = between n - whole - 1 and n - whole
        const float p = (1.0f - (t - (float)whole)) * kPh;
        const int i0 = (int)p;
        const float fr = p - (float)i0;
        const float *A = kn_.in[i0], *B = kn_.in[i0 + 1];
        const uint32_t base = w_ - (uint32_t)whole - 4u;
        float y = 0.0f;
        for (int i = 0; i < kITap; ++i) y += h.in[(base + (uint32_t)i) & (kInRing - 1)] * (A[i] + fr * (B[i] - A[i]));
        return y;
    }

    // ------------------------------------------------------------------------------ one tick of the converter clock
    float tick(int c, Ch& h, float x)
    {
        Voice& s = h.s;
        const bool bend = set_.bend, br = set_.brain;
        float v = x * drvS_ * 2.0f;                                         // DRIVE 0 dB: full scale at -6 dBFS
        if (bend && set_.bLoop > 0.0f) v += 1.35f * set_.bLoop * std::min(1.0f, env_ * 25.0f) * s.loop;
        float sag = 0.0f;
        if (bend && set_.bSag > 0.0f) { sag = set_.bSag * std::min(1.0f, env_ * 3.0f); v *= 1.0f + 4.0f * sag; }
        if (br && set_.tubeOn) v = (tanhF(tubeG_ * v + tubeB_) - tanhF(tubeB_)) * tubeN_;
        const float av = std::fabs(v);
        if (av > 0.85f) clip_ = std::max(clip_, std::min(1.0f, (av - 0.85f) * 2.0f + 0.3f));
        v = softKnee(v, 0.72f, 1.0f);                                       // the diodes in front of the converter
        if (bend && set_.bStick > 0.0f && rnd() < 0.93f * set_.bStick * (0.4f + 0.6f * set_.bStick)) return s.held;

        int code = 128 + (int)std::lrint(v * 127.0f);                       // the ADC
        if (bend && set_.bCore == kNibble) code = std::clamp(128 + (int)std::lrint(v * 7.0f) * 18, 1, 255);
        if (br && set_.waveOn) code = wave(s, code, v);
        if (bend && set_.bCross > 0.0f)                                     // data lines 8 - 5 and 7 - 3 crossed
        {
            const int o = code ^ 128;                                       // round the idle code, so silence stays silent
            const int sw = (o & ~0xD4) | ((o >> 7) & 1) << 4 | ((o >> 4) & 1) << 7 | ((o >> 6) & 1) << 2 | ((o >> 2) & 1) << 6;
            code = std::clamp(code + (int)std::lrint(set_.bCross * (float)((sw ^ 128) - code)), 0, 255);
        }
        if (bend && set_.bBus > 0.0f)                                       // the last code is still on the bus
        {
            const int fight = code > 128 ? (code | (s.lastCode & 0x7F)) : (code & (s.lastCode | 0x80));
            s.lastCode = code;
            if (code != 128) code = std::clamp(code + (int)std::lrint(set_.bBus * (float)(fight - code)), 0, 255);
        }
        float y = map_[code];                                               // BITS
        if (br && set_.pitchOn) y = pitch(c, h, y);
        else if (s.pOn) { s.pOn = false; std::fill(h.ps.begin(), h.ps.end(), (int8_t)0); }
        if (br && set_.delayOn) y = delay(c, h, y);
        else if (s.dOn) { s.dOn = false; std::fill(h.dl.begin(), h.dl.end(), (int8_t)0); }
        if (bend && set_.bCore == kTwin)                                    // a second converter at 0.37 of the clock
        {
            s.twinPh += 0.37f;
            if (s.twinPh >= 1.0f) { s.twinPh -= 1.0f; s.twin = y; }
            y = 0.5f * (y + s.twin);
        }
        s.loop = y;
        return y * (1.0f - 0.6f * sag);
    }

    // WAVE: the eight shapers. All of them see the 8-bit code, and give one back.
    int wave(Voice& s, int code, float v)
    {
        const float x = (float)(code - 128) / 127.0f, dt = 1.0f / clk_;
        // which half wave are we in: the sign of the sample, armed by a low-passed copy so that hiss does not count
        s.lp = flush(s.lp + (x - s.lp) * std::min(1.0f, 2.0f * kPi * 900.0f * dt));
        const float hy = 0.015f;
        if (s.pos ? (s.lp < -hy && x < 0.0f) : (s.lp > hy && x > 0.0f)) { s.pos = !s.pos; s.half = (s.half + 1) % 12; }
        float y = 0.0f;
        switch (set_.shape)
        {
            case kRectify: y = 2.1f * std::fabs(x); break;                                          // an octave up
            case kAltRect: y = (s.half & 2) && x > 0.0f ? 2.4f * x : 0.0f; break;                   // every second positive half
            case kBatFuzz:
            {
                const float th = 0.34f;
                float m = std::fmod(std::fabs(x * 1.5f) + th, 4.0f * th) - th;                      // mirror, and mirror again
                if (m > th) m = 2.0f * th - m;
                y = (x < 0.0f ? -m : m) * (0.85f / th);
                break;
            }
            case kFifth:                                                                            // 3 half waves make 1 cycle: 2/3 of the pitch
            {
                static const float sg[3] = { 1.0f, -1.0f, 0.0f };
                y = tanhF(3.2f * std::fabs(x)) * sg[s.half % 3];
                break;
            }
            case kSwap:
            {
                const int u = (code - 128) & 255;                                                   // two's complement, so 0 stays 0
                y = (float)(int8_t)(uint8_t)(((u << 4) | (u >> 4)) & 255) / 127.0f;
                break;
            }
            default: y = synth(s, v, dt); break;
        }
        y = x + set_.blend * (y - x);
        return 128 + (int)std::lrint(softKnee(y, 0.8f, 1.0f) * 127.0f);
    }

    // shapers 6 - 8: an oscillator that follows the input's pitch and level
    float synth(Voice& s, float v, float dt)
    {
        // two low passes that close in on the note, then the time between its upward crossings
        const float fc = s.trkHz > 20.0f ? std::clamp(s.trkHz * 1.4f, 90.0f, 900.0f) : 260.0f;
        const float a = std::min(0.9f, 2.0f * kPi * fc * dt);
        s.trkLp = flush(s.trkLp + (v - s.trkLp) * a);
        s.trkLp2 = flush(s.trkLp2 + (s.trkLp - s.trkLp2) * a);
        const float av = std::fabs(v);
        s.amp = flush(s.amp + (av - s.amp) * std::min(1.0f, dt / (av > s.amp ? 0.0012f : 0.06f)));
        const float hy = 0.12f * s.amp + 0.004f;
        s.sinceUp = std::min(s.sinceUp + 1.0f, 1.0e6f);
        if (!s.tPos && s.trkLp2 > hy)
        {
            s.tPos = true;
            const float den = s.trkLp2 - s.lastTrk;                         // the exact moment, between two ticks
            const float fr = den > 1e-9f ? std::clamp((s.trkLp2 - hy) / den, 0.0f, 1.0f) : 0.0f;
            const float hz = 1.0f / (std::max(s.sinceUp - fr, 1.0f) * dt);
            s.sinceUp = fr;
            if (hz > 24.0f && hz < 1400.0f)
            {
                s.per[s.perW] = hz; s.perW = (s.perW + 1) % 3;
                const float lo = std::min(s.per[0], s.per[1]), hi = std::max(s.per[0], s.per[1]);
                const float med = std::max(lo, std::min(hi, s.per[2]));
                if (med > 0.0f) s.trkHz = s.trkHz <= 0.0f ? med : s.trkHz + (med - s.trkHz) * (std::fabs(med - s.trkHz) > 0.06f * s.trkHz ? 0.85f : 0.3f);
            }
        }
        else if (s.tPos && s.trkLp2 < -hy) s.tPos = false;
        s.lastTrk = s.trkLp2;
        const float inc = std::min(s.trkHz * (set_.shape == kSaw ? 1.0f : 0.5f) * dt, 0.45f);
        s.oscPh += inc;
        if (s.oscPh >= 1.0f) s.oscPh -= 1.0f;
        auto blep = [inc](float p) {
            if (inc <= 0.0f) return 0.0f;
            if (p < inc) { p /= inc; return p + p - p * p - 1.0f; }
            if (p > 1.0f - inc) { p = (p - 1.0f) / inc; return p * p + p + p + 1.0f; }
            return 0.0f;
        };
        float o;
        if (set_.shape == kLoSquare)
        {
            const float p2 = s.oscPh < 0.5f ? s.oscPh + 0.5f : s.oscPh - 0.5f;
            o = 0.8f * ((s.oscPh < 0.5f ? 1.0f : -1.0f) + blep(s.oscPh) - blep(p2));
        }
        else o = 2.0f * s.oscPh - 1.0f - blep(s.oscPh);
        return o * (s.amp < 0.012f ? 0.0f : std::min(1.0f, 1.7f * (s.amp - 0.012f)));
    }

    // PITCH: a read head that runs at another speed; when it runs out of memory it jumps to the place that matches best
    float pitch(int c, Ch& h, float x)
    {
        Voice& s = h.s;
        constexpr uint32_t m = kPsRing - 1;
        constexpr int kXf = 160, kWin = 48, kLook = 620;
        if (!s.pOn) { s.pOn = true; s.p0 = 400.0f; s.xf = 0; }
        ++s.pw;
        h.ps[s.pw & m] = (int8_t)std::lrint(std::clamp(x, -1.0f, 1.0f) * 127.0f);
        const float r = rate_[c];
        auto at = [&](float d) {
            const int i = (int)d; const float f = d - (float)i;
            const float a = h.ps[(s.pw - (uint32_t)i) & m], b = h.ps[(s.pw - (uint32_t)i - 1) & m];
            return a + f * (b - a);
        };
        s.p0 += 1.0f - r;
        if (s.xf > 0) s.p1 += 1.0f - r;
        const float lo = 4.0f + (r > 1.0f ? (r - 1.0f) * (float)(kXf + 4) : 0.0f), hi = 1500.0f;
        if (s.xf == 0 && (s.p0 < lo || s.p0 > hi))
        {
            const float from = r > 1.0f ? std::max(lo, s.p0) + 120.0f : 8.0f;
            auto score = [&](float cand) {
                float xy = 0, yy = 1.0f;
                for (int j = 0; j < kWin; ++j)
                {
                    const uint32_t k = (uint32_t)j * 7u;
                    const float a = h.ps[(s.pw - (uint32_t)s.p0 - k) & m], b = h.ps[(s.pw - (uint32_t)cand - k) & m];
                    xy += a * b; yy += b * b;
                }
                return xy > 0.0f ? xy * xy / yy : 0.0f;
            };
            float best = -1.0f, pick = from;
            for (int o = 0; o < kLook; o += 4) { const float sc = score(from + (float)o); if (sc > best) { best = sc; pick = from + (float)o; } }
            const float mid = pick;
            for (int o = -3; o <= 3; ++o) { if (o == 0 || mid + (float)o < 5.0f) continue; const float sc = score(mid + (float)o); if (sc > best) { best = sc; pick = mid + (float)o; } }
            s.p1 = pick + (s.p0 - std::floor(s.p0));
            s.xf = kXf;
        }
        float y = at(std::clamp(s.p0, 1.0f, 3500.0f));
        if (s.xf > 0)
        {
            const float w = (float)s.xf / (float)kXf, ww = w * w * (3.0f - 2.0f * w);
            y = y * ww + at(std::clamp(s.p1, 1.0f, 3500.0f)) * (1.0f - ww);
            if (--s.xf == 0) s.p0 = s.p1;
        }
        return (float)std::lrint(y) * (1.0f / 127.0f);
    }

    // DELAY: 8-bit memory. Only the repeats come out (NAKED is the direct sound). Every pass is rounded again.
    float delay(int c, Ch& h, float x)
    {
        Voice& s = h.s;
        constexpr uint32_t m = kDlRing - 1;
        const float clk = inc_[c] * fs_;
        const float want = std::clamp(set_.delaySec * clk, 2.0f, (float)(kDlRing - 8));
        if (!s.dOn) { s.dOn = true; s.dCur = want; s.dHp = s.dHpX = 0.0f; }
        const float diff = want - s.dCur;                                    // a moved TIME bends the pitch, then settles
        s.dCur = std::fabs(diff) < 0.02f ? want : s.dCur + std::clamp(diff * std::min(0.5f, 12.0f / clk), -0.75f, 0.75f);
        const int i = (int)s.dCur;
        const float f = s.dCur - (float)i;
        // the head reads before this tick is written, so `i` ticks back is dw - i + 1
        const float a = h.dl[(s.dw - (uint32_t)i + 1u) & m], b = h.dl[(s.dw - (uint32_t)i) & m];
        const float y = std::fabs(diff) < 0.02f ? a : a + f * (b - a);       // in codes
        // feedback: rounded towards zero, so a tail ends in silence and not on a stuck bit; open at 100 %
        const bool endless = set_.feedback >= 0.995f;
        const float back = endless ? std::round(y) : std::trunc(y * set_.feedback);
        const float in = x * 127.0f;                                          // what goes in carries no DC, so none builds up
        const float hp = in - s.dHpX + (1.0f - std::min(0.5f, 2.0f * kPi * 18.0f / clk)) * s.dHp;
        s.dHpX = in; s.dHp = flush(hp);
        const float sum = (std::fabs(hp) < 0.75f ? 0.0f : hp) + back;
        ++s.dw;
        h.dl[s.dw & m] = (int8_t)std::lrint(softKnee(sum * (1.0f / 127.0f), 0.85f, 1.0f) * 127.0f);
        return (float)std::lrint(y) * (1.0f / 127.0f);
    }

    float kw(int i, float x) { kwLp_[i] = flush(kwLp_[i] + (x - kwLp_[i]) * kwA_); return x + 0.585f * (x - kwLp_[i]); }

    const Kernels& kn_;
    Ch ch_[2];
    Settings set_;
    float fs_ = 48000.0f;
    float map_[256] = {}, bitComp_ = 1.0f;
    float dry_[2][16] = {};
    uint32_t w_ = 0, rngB_ = 1;
    int sub_ = 0, step_ = 0;
    bool first_ = true, hit_ = false;
    double stepClock_ = 0.0;
    float clk_ = 30000.0f, inc_[2] = { 0.5f, 0.5f }, rate_[2] = { 1.0f, 1.0f };
    float drv_ = 1, drvS_ = 1, mk_ = 0.5f, tgtMk_ = 0.5f, nk_ = 0, tgtN_ = 0, dr_ = 1, tgtD_ = 1, out_ = 1;
    float base_ = 1, g_ = 1, gStep_ = 0, fk_ = 1, mixT_[3] = { 1, 0, 0 };
    float vibPh_ = 0, vib_[2] = {}, vibStep_[2] = {}, tubeG_ = 1, tubeB_ = 0, tubeN_ = 1;
    float env_ = 0, fol_ = 0, trig_ = 0, trigLp_ = 0, clip_ = 0, folA_ = 0.01f, folR_ = 0.001f, xtalLp_ = 0;
    float hpA_ = 0.998f, dcA_ = 0.999f, smA_ = 0.002f, envAtk_ = 0.01f, envRel_ = 0.001f, trgUp_ = 1e-3f, trgDn_ = 1e-3f, trgIn_ = 0.01f;
    float kwLp_[4] = {}, kwA_ = 0.18f, inP_ = 0, wetP_ = 0, held_ = 0, gov_ = 1, gA_ = 1e-4f, gHold_ = 0.99999f, gAtk_ = 1e-3f, gRel_ = 1e-4f;
    float xfade_ = 1.0f;
};

}  // namespace crz
