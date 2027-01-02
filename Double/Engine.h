#pragma once
// FireballDouble audio engine. The main voice is passed on sample for sample; doubles are only added.
#include "../Common/Dsp.h"

namespace pd
{
using namespace dsp0;
struct Settings
{
    float levelDb = -9, width = 1, detune = 9, timing = 0.35f, tone = 0.45f, soften = 0.6f; // detune in cents
    int voices = 2; bool doublesOnly = false;
};

class Engine
{
public:
    static constexpr int kMax = 4;
    std::array<Singer, kMax> singers; std::atomic<float> shownLevel { 0 };

    void prepare (double s) { sr = s; size = 1; while (size < (int64_t) (sr * 0.25)) size <<= 1; ring.assign ((size_t) size, 0.0f); reset(); }
    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f); now = size;
        for (size_t i = 0; i < kMax; ++i) { singers[i].start (sr, (uint32_t) (77777 * (i + 3)), (double) now); f[i] = {}; on[i] = 0; }
        toneNow = -1; env = 0; gain = -1;
    }
    static double pan (int i, int voices) { constexpr double two[] { -1, 1, 0, 0 }, four[] { -1, 1, -0.55, 0.55 }; return voices > 2 ? four[i] : two[i]; }
    static double delayMs (int i, double timing) { constexpr double spread[] { 6, 17, 27, 36 }; return 23 + timing * spread[i]; }

    void process (float* const* io, int channels, int n, const Settings& s)
    {
        if (std::abs (s.tone - toneNow) > 1e-4f)
        {
            toneNow = s.tone;
            for (size_t i = 0; i < kMax; ++i)
            {   // A slightly different colour each, like separate takes.
                constexpr double hz[] { 900, 1500, 700, 2100 }, db[] { 1.8, 1.8, -2, -2 };
                f[i].hp.highpass (sr, 170, 0.707); f[i].lp.lowpass (sr, 2500 * std::pow (7.0, (double) s.tone), 0.6); f[i].col.peak (sr, hz[i], 0.9, db[i]);
            }
        }
        const double k = 1 / (0.03 * sr), hiK = 1 - std::exp (-2 * kPi * 4500 / sr);
        const double want = toGain (s.levelDb) * (s.voices > 2 ? 0.72 : 1.0);
        if (gain < 0) gain = want;
        for (int i = 0; i < n; ++i)
        {
            double m = 0; for (int c = 0; c < channels; ++c) m += io[c][i];
            m /= channels; if (! std::isfinite (m)) m = 0;
            ring[(size_t) (now & (size - 1))] = (float) m;
            gain += (want - gain) * k;
            double wet[2] {};
            for (int v = 0; v < kMax; ++v)
            {
                auto& q = f[(size_t) v]; on[(size_t) v] += ((v < s.voices ? 1.0 : 0.0) - on[(size_t) v]) * k;
                if (v >= s.voices && on[(size_t) v] < 1e-4) { if (v >= 2) singers[(size_t) v].read = (double) now - 0.03 * sr; continue; }
                constexpr double sign[] { 1, -1, -0.6, 0.6 };
                double y = singers[(size_t) v].run (ring, size - 1, now, delayMs (v, s.timing), s.detune * sign[v], s.timing);
                y = q.col.run (q.lp.run (q.hp.run (y)));
                q.lo += (y - q.lo) * hiK; const double hi = y - q.lo; // pull the S down so words don't stutter
                q.eh += (std::abs (hi) - q.eh) / (0.004 * sr); q.ef += (std::abs (y) - q.ef) / (0.008 * sr);
                const double g = q.eh > 0.45 * q.ef ? 1 - 0.85 * s.soften : 1; q.g += (g - q.g) / ((g < q.g ? 0.001 : 0.03) * sr);
                y = (y - (1 - q.g) * hi) * on[(size_t) v] * gain;
                if (channels == 1) { wet[0] += y * 0.8; continue; }
                const double a = (pan (v, s.voices) * s.width + 1) * kPi / 4; wet[0] += y * std::cos (a); wet[1] += y * std::sin (a);
            }
            env = std::max (std::abs (wet[0]) + std::abs (wet[1]), env * (1 - 1 / (0.2 * sr)));
            for (int c = 0; c < channels; ++c) io[c][i] = (s.doublesOnly ? 0.0f : io[c][i]) + (float) wet[c];
            ++now;
        }
        shownLevel = (float) env;
    }
private:
    struct Tone { Biquad hp, lp, col; double lo = 0, eh = 0, ef = 0, g = 1; };
    double sr = 44100, env = 0, gain = -1; int64_t size = 0, now = 0; std::vector<float> ring; std::array<Tone, kMax> f; std::array<double, kMax> on {}; float toneNow = -1;
};
} // namespace pd
