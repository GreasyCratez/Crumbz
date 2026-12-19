// Crumbz tests, through the real plugin's VST2 entry point: bypass exact, Bend Off bit-identical, NAKED = the dry signal,
// the converter's noise and clock images measured, the bit switches, the filter, all eight wave shapers (octave, fifth,
// pitch tracking), the eight intervals, delay time and decay, the endless loop for 90 s, step order and tempo lock,
// BIT SET and TAP logic, clicks, silence, every program, lamps, CPU.
// Build and run: python tools/run_tests.py
#include "../src/Crumbz.cpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double FS = 48000.0;
static VstTimeInfo g_t{};

static VstIntPtr hostCb(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    switch (op)
    {
        case audioMasterVersion: return 2400;
        case audioMasterGetSampleRate: return (VstIntPtr)FS;
        case audioMasterGetTime: return (VstIntPtr)&g_t;
        default: return 0;
    }
}

struct Plug
{
    AEffect* e = nullptr;
    std::vector<float> L, R;
    explicit Plug(int block = 128)
    {
        g_t = VstTimeInfo{};
        g_t.sampleRate = FS; g_t.tempo = 120.0;
        g_t.flags = kVstTempoValid;
        e = VSTPluginMain(&hostCb);
        d(effOpen); d(effSetSampleRate, 0, 0, nullptr, (float)FS); d(effSetBlockSize, 0, block); d(effMainsChanged, 0, 1);
    }
    ~Plug() { d(effMainsChanged, 0, 0); d(effClose); }
    VstIntPtr d(VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0.0f) { return e->dispatcher(e, op, i, v, p, o); }
    Crumbz* pl() const { return static_cast<Crumbz*>(static_cast<mpc::Plugin*>(e->object)); }
    void setPlain(int i, float plain) { e->setParameter(e, i, pl()->param(i).toNormalised(plain)); }
    float plain(int i) const { return pl()->get(i); }
    void press(int key) { setPlain(key, plain(key) >= 0.5f ? 0.0f : 1.0f); }
    void program(int p) { d(effSetProgram, 0, p); }
    void run(int n, const std::function<float(int)>& f, int blk = 128, const std::function<float(int)>& fr = nullptr)
    {
        L.assign((size_t)n, 0.0f); R.assign((size_t)n, 0.0f);
        std::vector<float> a((size_t)blk), b((size_t)blk);
        for (int i = 0; i < n; i += blk)
        {
            const int m = std::min(blk, n - i);
            for (int k = 0; k < m; ++k) { a[(size_t)k] = f(i + k); b[(size_t)k] = fr ? fr(i + k) : a[(size_t)k]; }
            float* ins[2] = { a.data(), b.data() };
            e->processReplacing(e, ins, ins, m);
            for (int k = 0; k < m; ++k) { L[(size_t)(i + k)] = a[(size_t)k]; R[(size_t)(i + k)] = b[(size_t)k]; }
            g_t.samplePos += m;
            g_t.ppqPos += m / FS * g_t.tempo / 60.0;
        }
    }
    void settle(int n = (int)(2.2 * FS)) { run(n, [](int) { return 0.0f; }); }
};

static float noiseAt(int i) { uint32_t x = (uint32_t)i * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (float)(x & 0xFFFF) / 32768.0f - 1.0f; }
static float music(int i)   // a plucked, chord-ish test signal (about -15 dBFS RMS)
{
    static const float f[4] = { 110.0f, 164.8f, 220.0f, 329.6f };
    const int per = (int)(FS * 0.5);
    const float t = (float)(i % per) / (float)FS;
    float s = 0.0f;
    for (int k = 0; k < 4; ++k) s += std::sin(6.2831853f * f[(i / per + k) & 3] * t) * 0.12f;
    return s * (0.4f + 0.6f * std::exp(-t * 3.0f)) + 0.02f * noiseAt(i);
}
static double rms(const std::vector<float>& x, int from, int to) { double s = 0; for (int i = from; i < to; ++i) s += (double)x[(size_t)i] * x[(size_t)i]; return std::sqrt(s / std::max(1, to - from)); }
static double db(double r) { return 20.0 * std::log10(std::max(r, 1e-12)); }

static double goertzel(const std::vector<float>& x, int from, int to, double hz)
{
    const double w = 2.0 * 3.14159265358979 * hz / FS, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (int i = from; i < to; ++i) { const double s0 = x[(size_t)i] + c * s1 - s2; s2 = s1; s1 = s0; }
    const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return std::sqrt(std::max(p, 0.0)) * 2.0 / (to - from);   // amplitude
}
static float sine(double hz, float a, int i) { return a * (float)std::sin(2.0 * 3.14159265358979 * hz * i / FS); }


// everything off and open: all bits, the fastest clock, filter wide open, DRESSED only, centred clocks
static void neutral(Plug& p)
{
    p.program(0);
    p.setPlain(kDrive, 0.5f); p.setPlain(kClock, 1.0f); p.setPlain(kFreq, 1.0f); p.setPlain(kQ, 0.07f);
    p.setPlain(kNaked, 0); p.setPlain(kDressed, 1); p.setPlain(kWidth, 0);
}
static double peakHz(const std::vector<float>& x, int from, int to, double lo, double hi)   // strongest partial between lo and hi
{
    double best = 0, at = 0;
    for (double f = lo; f <= hi; f *= 1.004) { const double g = goertzel(x, from, to, f); if (g > best) { best = g; at = f; } }
    for (double f = at * 0.996; f <= at * 1.004; f *= 1.0004) { const double g = goertzel(x, from, to, f); if (g > best) { best = g; at = f; } }
    const double c = at;
    for (double f = c * 0.9995; f <= c * 1.0005; f *= 1.00002) { const double g = goertzel(x, from, to, f); if (g > best) { best = g; at = f; } }
    return at;
}
// everything in the signal that is not at `keep` (amplitudes by projection), relative to the total
static double residual(const std::vector<float>& x, int from, int to, const std::vector<double>& keep)
{
    std::vector<double> y(x.begin() + from, x.begin() + to);
    const int n = (int)y.size();
    double tot = 0; for (double v : y) tot += v * v;
    for (double f : keep)
    {
        const double w = 2 * 3.14159265358979 * f / FS;
        double c = 0, s = 0;
        for (int i = 0; i < n; ++i) { c += y[(size_t)i] * std::cos(w * i); s += y[(size_t)i] * std::sin(w * i); }
        c *= 2.0 / n; s *= 2.0 / n;
        for (int i = 0; i < n; ++i) y[(size_t)i] -= c * std::cos(w * i) + s * std::sin(w * i);
    }
    double r = 0; for (double v : y) r += v * v;
    return std::sqrt(r / tot);
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const int sec = (int)FS;
    const auto& progs = programs();
    const int np = (int)progs.size();

    // 1. bypass: the input, bit for bit
    {
        Plug p; p.program(0); p.setPlain(kEngage, 0); p.settle();
        p.run(sec, music);
        bool same = true;
        for (int i = 0; i < sec; ++i) same = same && p.L[(size_t)i] == music(i) && p.R[(size_t)i] == music(i);
        CHECK(same, "bypass is not the dry signal bit for bit");
    }

    // 2. Bend Off: the bend knobs change nothing, sample for sample; Bend On does
    for (int prog : { 0, 3, 15, 19, 29 })
    {
        Plug a, b;
        a.program(prog); b.program(prog);
        b.setPlain(kBLoop, 0.6f); b.setPlain(kBXtal, 0.7f); b.setPlain(kBCross, 0.9f); b.setPlain(kBSag, 0.8f);
        b.setPlain(kBStick, 0.5f); b.setPlain(kBBus, 0.9f); b.setPlain(kBCore, 2);
        a.run(2 * sec, music); const auto refL = a.L, refR = a.R;
        g_t.ppqPos = 0; b.run(2 * sec, music);
        CHECK(refL == b.L && refR == b.R, "Bend Off is not bit-identical (program %d)", prog);
        b.setPlain(kBend, 1); a.run(sec, music); b.run(sec, music);
        CHECK(!(a.L == b.L), "Bend On changes nothing (program %d)", prog);
    }

    // 3. NAKED alone: the input, 11 samples late, exactly
    {
        Plug p; p.program(0); p.setPlain(kNaked, 1); p.setPlain(kDressed, 0); p.settle();
        p.run(sec, music);
        float worst = 0;
        for (int i = 100; i < sec; ++i) worst = std::max(worst, std::fabs(p.L[(size_t)i] - music(i - kLat)));
        CHECK(worst < 1e-6f, "NAKED is not the delayed dry signal (worst %.2g)", worst);
        // and the wet path is aligned with it: at a low frequency the two cancel
        Plug w; neutral(w); w.setPlain(kFreq, 1); w.settle(); w.run(sec, [](int i) { return sine(300.0, 0.2f, i); });
        double best = 1e9; int at = 0;
        for (int d = 0; d < 40; ++d) { double e = 0; for (int i = sec / 2; i < sec; ++i) { const double q = w.L[(size_t)i] - sine(300.0, 0.2f, i - d); e += q * q; } if (e < best) { best = e; at = d; } }
        std::printf("  wet path delay %d samples (dry waits %d)\n", at, kLat);
        CHECK(std::abs(at - kLat) <= 2, "wet and dry are not aligned");
    }

    // 4. the converter, open: level near unity, noise like 8 bits (about -45 dB), no more
    {
        Plug p; neutral(p); p.settle();
        p.run(3 * sec, [](int i) { return sine(997.0, 0.35f, i); });
        const double f1 = goertzel(p.L, sec, 2 * sec, 997.0), nz = residual(p.L, sec, 2 * sec, { 997.0 });
        std::printf("  open converter: 997 Hz at %.3f (in 0.350), everything else %.1f dB\n", f1, db(nz));
        CHECK(f1 > 0.28 && f1 < 0.40, "level through the open converter %.3f", f1);
        CHECK(db(nz) < -32.0 && db(nz) > -60.0, "noise of the open converter %.1f dB", db(nz));
    }

    // 5. the clock: a 300 Hz tone at a 3517 Hz clock has images at k * 3517 +- 300 and nothing else of note
    {
        Plug p; neutral(p); p.setPlain(kClock, clockKnob(3517.0f)); p.settle();
        p.run(3 * sec, [](int i) { return sine(300.0, 0.4f, i); });
        const double clk = p.pl()->engine().clockNow();
        const double f1 = goertzel(p.L, sec, 2 * sec, 300.0), im = goertzel(p.L, sec, 2 * sec, clk - 300.0);
        std::vector<double> keep = { 300.0 };
        for (int k = 1; k * clk + 300.0 < 23000.0; ++k) { keep.push_back(k * clk - 300.0); keep.push_back(k * clk + 300.0); }
        const double rest = residual(p.L, sec, 2 * sec, keep);
        std::printf("  clock %.1f Hz: image %.1f dB (ideal hold %.1f), all that is neither tone nor image %.1f dB\n", clk, db(im / f1), db(300.0 / (clk - 300.0)), db(rest));
        CHECK(std::fabs(clk - 3517.0) < 3.0, "clock law");
        CHECK(std::fabs(db(im / f1) - db(300.0 / (clk - 300.0))) < 2.0, "the first image has the wrong level");
        CHECK(db(rest) < -30.0, "the clock is not clean: %.1f dB of other tones", db(rest));
    }

    // 6. the bit switches: level held within reason by the compensation; all inverted = all on upside down
    {
        Plug p; neutral(p); p.settle(); p.run(2 * sec, music);
        const double ref = db(rms(p.L, sec, 2 * sec));
        const auto on = p.L;
        for (int i = 0; i < 8; ++i) p.setPlain(kBit1 + i, 2);
        p.settle(); g_t.ppqPos = 0; p.run(2 * sec, music);
        double e = 0, t = 0;
        for (int i = sec; i < 2 * sec; ++i) { e += std::pow(p.L[(size_t)i] + on[(size_t)i], 2); t += std::pow(on[(size_t)i], 2); }
        std::printf("  all inverted + all on: %.1f dB left\n", 0.5 * db(e / t) * 1.0);
        CHECK(std::sqrt(e / t) < 0.05, "all inverted is not all on, upside down");
        for (int bs = 2; bs < kNumBitSets; ++bs)
        {
            Plug q; neutral(q); q.settle(); q.setPlain(kBitSet, (float)bs); q.run(4 * sec, music);
            const double l = db(rms(q.L, 3 * sec, 4 * sec));
            std::printf("  bits %-9s %+.1f dB\n", bitSets()[bs].name, l - ref);
            CHECK(l - ref > -8.0 && l - ref < 2.0, "bit set %s is %.1f dB off", bitSets()[bs].name, l - ref);
        }
    }

    // 7. the filter: 12 dB an octave, the corner where the knob says
    {
        auto gain = [&](int type, double hz) {
            Plug p; neutral(p); p.setPlain(kFilter, (float)type); p.setPlain(kFreq, freqKnob(1000.0f)); p.settle();
            p.run(2 * sec, [hz](int i) { return sine(hz, 0.15f, i); });
            return db(goertzel(p.L, sec, 2 * sec, hz) / 0.15);
        };
        const double l0 = gain(0, 200), l2 = gain(0, 4000), l3 = gain(0, 8000), h0 = gain(2, 8000), h2 = gain(2, 250), b1 = gain(1, 1000), b4 = gain(1, 8000);
        std::printf("  filter at 1 kHz: LP 200 Hz %.1f, 4k %.1f, 8k %.1f dB; HP 8k %.1f, 250 %.1f dB; BP 1k %.1f, 8k %.1f dB\n", l0, l2, l3, h0, h2, b1, b4);
        CHECK(std::fabs(l0) < 2.5 && l2 < -18 && l3 - l2 < -9.5 && h2 < -18 && b1 - b4 > 10, "filter curves");
    }

    // 8. WAVE: octave up, octave down, a fifth down, and the oscillators on the right pitch
    {
        struct T { int shape; double in, want; const char* what; };
        for (const T& t : { T{ kRectify, 220, 440, "octave up" }, T{ kAltRect, 220, 110, "octave down" }, T{ kFifth, 220, 146.67, "fifth down" },
                            T{ kSaw, 110, 110, "saw" }, T{ kSaw, 523.25, 523.25, "saw high" }, T{ kLoSaw, 220, 110, "low saw" }, T{ kLoSquare, 146.83, 73.42, "low square" } })
        {
            Plug p; neutral(p); p.setPlain(kWaveOn, 1); p.setPlain(kShape, (float)t.shape); p.setPlain(kBlend, 1); p.settle();
            p.run(2 * sec, [&t](int i) { return sine(t.in, 0.35f, i) + sine(2 * t.in, 0.12f, i); });
            const double f = peakHz(p.L, sec, 2 * sec, t.in * 0.3, t.in * 4);
            const double a = goertzel(p.L, sec, 2 * sec, t.want);
            std::printf("  %-11s %.1f Hz -> strongest %.1f Hz, wanted %.1f (%.3f)\n", t.what, t.in, f, t.want, a);
            if (t.shape >= kSaw) CHECK(std::fabs(1200 * std::log2(f / t.want)) < 12, "%s plays %.1f Hz", t.what, f);
            else CHECK(a > 0.03, "%s: nothing at %.1f Hz", t.what, t.want);
        }
        // envelope to filter: the note opens it
        Plug p; p.program(17); p.settle(); p.setPlain(kEnvAmt, 0); p.run(2 * sec, music); const auto a = p.L;
        p.setPlain(kEnvAmt, 1); p.settle(); p.run(2 * sec, music);
        CHECK(!(a == p.L), "Env Amount does nothing");
    }

    // 9. PITCH: every interval, in tune
    for (int k = 0; k < kNumIntervals; ++k)
    {
        Plug p; neutral(p); p.setPlain(kPitchOn, 1); p.setPlain(kInterval, (float)k); p.setPlain(kSpread, 0); p.settle();
        p.run(3 * sec, [](int i) { return sine(330.0, 0.35f, i); });
        const double want = 330.0 * std::pow(2.0, kIntervals[k] / 12.0), f = peakHz(p.L, sec, 3 * sec, want * 0.7, want * 1.4);
        const double a = goertzel(p.L, sec, 3 * sec, f);
        std::printf("  interval %+3d: %.1f Hz (wanted %.1f), level %.3f, rest %.1f dB\n", kIntervals[k], f, want, a, db(residual(p.L, sec, 3 * sec, { f })));
        CHECK(std::fabs(1200 * std::log2(f / want)) < 12 && a > 0.1, "interval %d", kIntervals[k]);
    }

    // 10. DELAY: the first repeat where the tempo says; repeats die to silence; the endless loop stays in bounds
    {
        Plug p; neutral(p); p.setPlain(kDelayOn, 1); p.setPlain(kDivision, 4); p.setPlain(kFeedback, 0.5f); p.settle();
        p.run(20 * sec, [](int i) { return i < 2400 ? sine(800.0, 0.4f, i) : 0.0f; });
        int first = -1;
        for (int i = 0; i < sec; ++i) if (std::fabs(p.L[(size_t)i]) > 0.05f) { first = i; break; }
        std::printf("  delay 1/8 at 120 BPM: first repeat at %.1f ms (wanted 250); tail after 18 s %.1f dB\n", first / FS * 1000, db(rms(p.L, 18 * sec, 20 * sec)));
        CHECK(std::abs(first - 12000) < 60, "delay time");
        CHECK(rms(p.L, 18 * sec, 20 * sec) < 1e-5, "the delay tail never ends");
        Plug q; neutral(q); q.setPlain(kDelayOn, 1); q.setPlain(kDivision, 6); q.setPlain(kFeedback, 1.0f); q.settle();
        q.run(5 * sec, music);
        q.run(85 * sec, [](int) { return 0.0f; }, 512);
        float pk = 0; for (float x : q.L) pk = std::max(pk, std::fabs(x));
        std::printf("  endless loop: peak over 85 s %.2f, last 5 s %.1f dB RMS\n", pk, db(rms(q.L, 80 * sec, 85 * sec)));
        CHECK(pk < 0.96f && rms(q.L, 80 * sec, 85 * sec) > 1e-3, "endless loop");
    }

    // 11. STEP: the order of each mode, and locked to the MPC's song position
    {
        auto order = [&](int mode, int stepsIdx, bool play) {
            Plug p; neutral(p); p.setPlain(kStepOn, 1); p.setPlain(kMode, (float)mode); p.setPlain(kSteps, (float)stepsIdx); p.setPlain(kSpeed, 5);
            p.run(sec / 10, [](int) { return 0.0f; });
            if (play) { g_t.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying; g_t.ppqPos = 8.0; }
            std::vector<int> o;
            for (int k = 0; k < 16; ++k) { p.run(3000, [](int) { return 0.0f; }, 100); o.push_back(p.pl()->engine().step() + 1); p.run(3000, [](int) { return 0.0f; }, 100); }
            g_t.flags = kVstTempoValid;
            return o;
        };
        const std::vector<int> f = order(kForward, 2, true), a = order(kAlternate, 2, true), r = order(kRandom, 4, true);
        std::printf("  forward 4:"); for (int x : f) std::printf(" %d", x); std::printf("\n  alternate 4:"); for (int x : a) std::printf(" %d", x);
        std::printf("\n  random 8:"); for (int x : r) std::printf(" %d", x); std::printf("\n");
        CHECK((std::vector<int>(f.begin(), f.begin() + 8) == std::vector<int>{ 1, 2, 3, 4, 1, 2, 3, 4 }), "forward order");
        for (size_t i = 1; i < a.size(); ++i) CHECK(std::abs(a[i] - a[i - 1]) == 1, "alternate order");
        for (size_t i = 1; i < r.size(); ++i) CHECK(r[i] != r[i - 1], "random repeats a step");
        CHECK(order(kRandom, 4, true) == r, "random is not the same in every pass of the song");
    }

    // 12. BIT SET writes the bits; a bit moved by hand makes it Manual; a program pick presses nothing
    {
        Plug p; p.program(0); p.run(512, music);
        p.setPlain(kBitSet, 10); p.run(256, music);
        CHECK(p.plain(kBit8) == 2 && p.plain(kBit1) == 1 && p.plain(kBitSet) == 10, "BIT SET does not write the bits");
        p.setPlain(kBit1, 0); p.run(256, music);
        CHECK(p.plain(kBitSet) == 0 && p.plain(kBit8) == 2 && p.plain(kBit1) == 0, "a moved bit leaves BIT SET alone");
        p.program(8); p.run(256, music);
        CHECK(p.plain(kBit1) == 0 && p.plain(kBit4) == 1 && p.plain(kBit8) == 1, "a program's bits were overwritten");
        p.press(kTap); p.run(sec / 2 / 128 * 128, music); p.press(kTap); p.run(128, music);
        std::printf("  two taps 0.5 s apart: %.1f BPM, sync %.0f\n", p.plain(kTempo), p.plain(kSync));
        CHECK(std::fabs(p.plain(kTempo) - 120) < 1.5 && p.plain(kSync) == 1, "TAP");
    }

    // 13. silence in, silence out, on every program
    for (int pr = 0; pr < np; ++pr)
    {
        Plug p; p.program(pr); p.run(sec, music); p.run(14 * sec, [](int) { return 0.0f; }, 512);
        const double r = db(rms(p.L, 13 * sec, 14 * sec));
        CHECK(r < -90.0, "program %d '%s': %.1f dB out of silence", pr, progs[(size_t)pr].name, r);
    }

    // 14. every program: finite, under full scale, both channels alive
    for (int pr = 0; pr < np; ++pr)
    {
        Plug p; p.program(pr); p.run(4 * sec, music);
        bool fin = true; float pk = 0;
        for (int i = 0; i < 4 * sec; ++i) { fin = fin && std::isfinite(p.L[(size_t)i]) && std::isfinite(p.R[(size_t)i]); pk = std::max({ pk, std::fabs(p.L[(size_t)i]), std::fabs(p.R[(size_t)i]) }); }
        const double l = db(rms(p.L, sec, 4 * sec)), r = db(rms(p.R, sec, 4 * sec));
        CHECK(fin && pk < 0.96f, "program %d: finite %d, peak %.2f", pr, (int)fin, pk);
        CHECK(l > -30.0 && r > -30.0 && std::fabs(l - r) < 3.0, "program %d '%s': L %.1f R %.1f dB", pr, progs[(size_t)pr].name, l, r);
    }

    // 15. lamps
    {
        Plug p; p.program(3); p.run(4 * sec, music);
        CHECK(p.plain(kDStep) >= 1 && p.plain(kDClip) >= 1, "lamps dark (%.0f, %.0f)", p.plain(kDStep), p.plain(kDClip));
        p.setPlain(kEngage, 0); p.run(sec, music);
        CHECK(p.plain(kDStep) == 0 && p.plain(kDClip) == 0, "lamps lit in bypass");
    }

    // 16. CPU: everything on at once
    {
        Plug p; p.program(29); p.setPlain(kWaveOn, 1); p.setPlain(kShape, kLoSaw); p.setPlain(kVibOn, 1); p.setPlain(kFolOn, 1); p.setPlain(kClock, 1); p.setPlain(kBend, 1); p.setPlain(kBCross, 0.5f);
        const auto t0 = std::chrono::steady_clock::now();
        p.run(20 * sec, music);
        const double x = 20.0 / std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU: everything on, %.0fx realtime on this machine\n", x);
        CHECK(x > 40.0, "CPU: only %.0fx realtime", x);
    }

    std::printf(fails ? "dsp_test: %d FAILED\n" : "dsp_test: all passed\n", fails);
    return fails ? 1 : 0;
}
