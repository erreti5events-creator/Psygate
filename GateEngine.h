#pragma once
// PsyGate DSP: tempo-synced trance gate for long FM notes.
// 32-step sequencer (level, ratchet, tie, probability), swing, directions, musical random
// (drop / add / level / ratchet / fill, all deterministic from a seed and repeatable every N bars),
// stutter repeat, optional gate-controlled low-pass "pluck" filter and a very fast, click-free envelope.
// Header only, no JUCE dependency (unit tested on its own).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace psygate
{
constexpr int kMaxSteps = 32;
constexpr double kPi = 3.14159265358979323846;

struct Step
{
    uint8_t level = 0;      // 0..100, 0 = step is off
    uint8_t ratchet = 1;    // 1..4 hits inside the step
    bool    tie = false;    // glue to the previous step (no gap between the two)
    uint8_t prob = 100;     // 0..100 % chance that the step plays
};

inline double rateQuarters (int i)       // length of one step in quarter notes
{
    static const double q[8] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625 };
    return q[std::max (0, std::min (7, i))];
}
inline const char* rateName (int i)
{
    static const char* n[8] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64" };
    return n[std::max (0, std::min (7, i))];
}
inline double repeatQuarters (int i)
{
    static const double q[4] = { 0.5, 0.25, 0.125, 0.0625 };
    return q[std::max (0, std::min (3, i))];
}
inline int loopBarsFor (int i)  { static const int v[5] = { 0, 1, 2, 4, 8 }; return v[std::max (0, std::min (4, i))]; }
inline int fillBarsFor (int i)  { static const int v[4] = { 0, 2, 4, 8 };    return v[std::max (0, std::min (3, i))]; }

struct Params
{
    bool  on = true;
    int   rate = 3;               // index into rateQuarters
    int   steps = 16;
    int   dir = 0;                // 0 forward, 1 reverse, 2 ping-pong
    float swing = 0.0f;           // 0..0.5
    float length = 0.55f;         // gate length as a fraction of the step
    float depth = 1.0f;           // 0 = no gating, 1 = fully closed between steps
    float attackMs = 0.5f, releaseMs = 3.0f;
    float smooth = 0.5f;          // 0 linear ramps, 1 rounded ramps
    float accent = 0.0f;          // 0..1 lowers the steps that are not on a beat

    int   seed = 1;
    int   loopIdx = 1;            // 0 evolve, 1 / 2 / 4 / 8 bars
    float drop = 0.0f, add = 0.0f, levelRand = 0.0f;
    float ratchetChance = 0.0f;
    int   ratchetMax = 2;         // 2..4
    float ratchetDecay = 0.0f;
    bool  protectBeats = true;
    int   fillIdx = 0;            // 0 off, 1 / 2 / 3 -> every 2 / 4 / 8 bars

    bool  repeatOn = false;
    int   repeatRate = 1;

    float cutoff = 20000.0f, res = 0.2f, envAmt = 0.0f;   // envAmt -1..1 (octaves = 4 * amt)

    float inDb = 0.0f, outDb = 0.0f, mix = 1.0f;

    double barQuarters = 4.0;     // length of a bar in quarter notes (from the host time signature)
    Step step[kMaxSteps];
};

struct Transport { double ppq = 0.0, bpm = 145.0; bool playing = false; };

// ----------------------------------------------------------------------------- deterministic random
inline uint32_t h32 (uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return (uint32_t) (x >> 32);
}
inline float hash01 (int seed, int64_t key, int salt)
{
    const uint64_t x = ((uint64_t) (uint32_t) seed * 0x100000001B3ull) ^ ((uint64_t) key << 8) ^ (uint64_t) (uint32_t) salt;
    return (float) h32 (x) * (1.0f / 4294967296.0f);
}
inline int64_t floorDiv (int64_t a, int64_t b) { int64_t q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) --q; return q; }
inline int64_t posMod (int64_t a, int64_t b) { const int64_t m = a % b; return m < 0 ? m + b : m; }

struct StepState { bool engaged = false; float level = 0.0f; int ratchet = 1; bool tie = false; int patIndex = 0; };

inline int patternIndex (const Params& p, int64_t stepAbs)
{
    const int n = std::max (1, std::min (kMaxSteps, p.steps));
    if (p.dir == 1) return n - 1 - (int) posMod (stepAbs, n);
    if (p.dir == 2 && n > 1)
    {
        const int j = (int) posMod (stepAbs, 2 * n - 2);
        return j < n ? j : 2 * n - 2 - j;
    }
    return (int) posMod (stepAbs, n);
}

// everything that decides what a step does; a pure function of (params, absolute step number)
inline StepState evalStep (const Params& p, int64_t stepAbs)
{
    StepState s;
    const double stepQ = rateQuarters (p.rate);
    const int perBeat = std::max (1, (int) std::lround (1.0 / stepQ));
    const int perBar  = std::max (perBeat, (int) std::lround (p.barQuarters / stepQ));
    const int64_t inBar = posMod (stepAbs, perBar), bar = floorDiv (stepAbs, perBar);
    const bool onBeat = (inBar % perBeat) == 0;

    const int loopBars = loopBarsFor (p.loopIdx);
    const int64_t key = loopBars > 0 ? posMod (stepAbs, (int64_t) loopBars * perBar) : stepAbs;

    s.patIndex = patternIndex (p, stepAbs);
    const Step& st = p.step[s.patIndex];
    s.ratchet = std::max (1, std::min (4, (int) st.ratchet));
    s.tie = st.tie;

    bool engaged = st.level > 0;
    float level = (float) st.level * 0.01f;

    if (engaged && st.prob < 100 && hash01 (p.seed, key, 1) * 100.0f >= (float) st.prob) engaged = false;
    if (engaged && p.drop > 0.0f && ! (p.protectBeats && onBeat) && hash01 (p.seed, key, 2) < p.drop) engaged = false;
    if (! engaged && st.level == 0 && p.add > 0.0f && ! onBeat && hash01 (p.seed, key, 3) < p.add)
    {
        engaged = true;
        level = 0.55f + 0.45f * hash01 (p.seed, key, 7);
    }
    if (engaged && p.levelRand > 0.0f) level *= 1.0f - p.levelRand * hash01 (p.seed, key, 6);
    if (engaged && p.ratchetChance > 0.0f && s.ratchet == 1 && hash01 (p.seed, key, 4) < p.ratchetChance)
        s.ratchet = 2 + (int) std::floor (hash01 (p.seed, key, 5) * (float) std::max (1, std::min (3, p.ratchetMax - 1)));
    s.ratchet = std::min (s.ratchet, 4);

    const int fillEvery = fillBarsFor (p.fillIdx);
    if (fillEvery > 0 && posMod (bar, fillEvery) == fillEvery - 1 && inBar >= perBar - perBeat)
    {
        engaged = true;
        level = std::max (level, 0.85f);
        s.ratchet = inBar >= perBar - std::max (1, perBeat / 2) ? 4 : 2;
        s.tie = false;
    }

    if (engaged && p.accent > 0.0f && ! onBeat) level *= 1.0f - 0.6f * p.accent;
    s.engaged = engaged;
    s.level = std::max (0.0f, std::min (1.0f, level));
    return s;
}

// ----------------------------------------------------------------------------- engine
class GateEngine
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }

    void reset()
    {
        slew = smoothed = 0.0f;
        for (auto& f : flt) f = Svf();
        enable = 1.0f;
        gainsInit = false;
        curAbs = INT64_MIN;
        counter = 0;
        free = 0.0;
        wasPlaying = false;
        stepIndex = 0;
    }

    int  currentPatternIndex() const { return stepIndex; }
    float gateLevel() const { return smoothed; }

    void process (float* L, float* R, int n, const Params& p, const Transport& t)
    {
        const double stepQ = rateQuarters (p.rate);
        const double bpm = std::max (10.0, std::min (400.0, t.bpm));
        const double dq = bpm / 60.0 / sr;                      // quarters per sample
        double q;
        if (t.playing) { q = t.ppq + 1.0e-6; wasPlaying = true; free = q; }
        else { q = free; wasPlaying = false; }
        curAbs = INT64_MIN;

        const float inT = std::pow (10.0f, p.inDb / 20.0f), outT = std::pow (10.0f, p.outDb / 20.0f);
        const float aStep = 1.0f / std::max (1.0f, p.attackMs * 0.001f * (float) sr);
        const float rStep = 1.0f / std::max (1.0f, p.releaseMs * 0.001f * (float) sr);
        const float tau = std::max (0.00002f, p.smooth * 0.5f * std::min (p.attackMs, p.releaseMs) * 0.001f);
        const float sc = 1.0f - std::exp (-1.0f / (tau * (float) sr));
        const float floorT = 1.0f - std::max (0.0f, std::min (1.0f, p.depth));
        const float mixT = std::max (0.0f, std::min (1.0f, p.mix));
        if (! gainsInit) { inG = inT; outG = outT; floorG = floorT; mixG = mixT; gainsInit = true; }
        const bool filterOn = p.cutoff < 19000.0f || p.envAmt != 0.0f;
        const float k = 1.5f * (1.0f - std::max (0.0f, std::min (0.97f, p.res))) + 0.1f;
        const float swing = std::max (0.0f, std::min (0.5f, p.swing));

        for (int i = 0; i < n; ++i, q += dq, ++counter)
        {
            // ---- where are we in the pattern
            const double pos = q / stepQ;
            const double pair = std::floor (pos / 2.0);
            const double u = pos - 2.0 * pair;
            int inPair; double frac;
            if (u < 1.0 + swing) { inPair = 0; frac = u / (1.0 + swing); }
            else                 { inPair = 1; frac = (u - (1.0 + swing)) / (1.0 - swing); }
            const int64_t stepAbs = (int64_t) pair * 2 + inPair;
            if (stepAbs != curAbs)
            {
                curAbs = stepAbs;
                cur = evalStep (p, stepAbs);
                nxt = evalStep (p, stepAbs + 1);
                stepIndex = cur.patIndex;
            }

            // ---- gate target
            float target = 0.0f;
            if (p.repeatOn)
            {
                const double rp = q / repeatQuarters (p.repeatRate);
                target = (rp - std::floor (rp)) < (double) p.length ? 1.0f : 0.0f;
            }
            else if (cur.engaged)
            {
                const int r = cur.ratchet;
                const double sub = frac * (double) r;
                const int si = std::min (r - 1, (int) std::floor (sub));
                const double sf = sub - (double) si;
                const bool glue = r == 1 && nxt.engaged && nxt.tie;
                if (glue || sf < (double) p.length)
                    target = cur.level * std::pow (1.0f - std::max (0.0f, std::min (0.95f, p.ratchetDecay)), (float) si);
            }

            // ---- envelope: linear slew limiter followed by a short one-pole (rounded corners)
            if (target > slew) slew = std::min (target, slew + aStep);
            else               slew = std::max (target, slew - rStep);
            smoothed += (slew - smoothed) * sc;
            inG += (inT - inG) * 0.003f; outG += (outT - outG) * 0.003f;      // automation never zippers or clicks
            floorG += (floorT - floorG) * 0.003f; mixG += (mixT - mixG) * 0.003f;
            const float g = floorG + (1.0f - floorG) * smoothed;

            // ---- filter (before the gate) and output
            if ((counter & 7u) == 0 && filterOn)
            {
                const float oct = p.envAmt * 4.0f * smoothed;
                const float fc = std::max (20.0f, std::min (0.45f * (float) sr, p.cutoff * std::exp2 (oct)));
                const float gg = std::tan ((float) kPi * fc / (float) sr);
                a1 = 1.0f / (1.0f + gg * (gg + k)); a2 = gg * a1; a3 = gg * a2;
            }
            const float en = enable += ((p.on ? 1.0f : 0.0f) - enable) * 0.004f;
            float dry[2] = { L[i], R[i] }, out[2];
            for (int c = 0; c < 2; ++c)
            {
                float x = dry[c] * inG;
                if (filterOn) x = flt[c].lp (x, a1, a2, a3, k);
                float y = x * g * outG;
                y = dry[c] * (1.0f - mixG) + y * mixG;
                out[c] = dry[c] * (1.0f - en) + y * en;
                if (! std::isfinite (out[c])) out[c] = 0.0f;
            }
            L[i] = out[0]; R[i] = out[1];
        }
        if (! t.playing) free = q;
    }

private:
    struct Svf
    {
        float ic1 = 0, ic2 = 0;
        inline float lp (float x, float a1, float a2, float a3, float)
        {
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            return v2;
        }
    };

    double sr = 48000.0, free = 0.0;
    bool wasPlaying = false;
    int64_t curAbs = INT64_MIN;
    StepState cur, nxt;
    int stepIndex = 0;
    float slew = 0.0f, smoothed = 0.0f, enable = 1.0f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f;
    float inG = 1.0f, outG = 1.0f, floorG = 0.0f, mixG = 1.0f;
    bool gainsInit = false;
    Svf flt[2];
    uint32_t counter = 0;
};
}
