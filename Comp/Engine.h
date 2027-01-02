#pragma once
// FireballComp audio engine: a compressor that adapts to how loud the take was recorded and keeps its loudness, so you judge the sound, not the volume.
#include "../Common/Dsp.h"
namespace pc
{
using namespace dsp0;
struct Settings { float threshold = -24, ratio = 4, attackMs = 8, releaseMs = 120, mix = 1, outDb = 0; bool adapt = true; };
class Engine
{
public:
    std::atomic<float> shownIn { 0 }, shownCutDb { 0 }, shownThreshold { -24 };
    void prepare (double s) { sr = s; reset(); }
    void reset() { for (auto& f : hp) { f.highpass (sr, 90, 0.707); f.clear(); } env = pow = gate = cut = avg = m = 0; lowest = 0; out = -1; }
    void process (float* const* io, int ch, int n, const Settings& s)
    {
        const double a = 1 - std::exp (-1 / (0.001 * std::max (0.1f, s.attackMs) * sr)), r = 1 - std::exp (-1 / (0.001 * std::max (5.0f, s.releaseMs) * sr)), slope = 1 - 1 / std::max (1.0f, s.ratio), wantOut = toGain (s.outDb);
        if (out < 0) out = wantOut;
        for (int i = 0; i < n; ++i)
        {
            double k = 0, p = 0; for (int c = 0; c < ch; ++c) { double v = io[c][i]; if (! std::isfinite (v)) { v = 0; io[c][i] = 0; } p = std::max (p, std::abs (v)); k = std::max (k, std::abs (hp[(size_t) c].run (v))); }
            gate += (k * k - gate) / (0.02 * sr); const bool on = gate > 4e-7 && gate > pow * 0.01;
            if (on) pow += (k * k - pow) / ((pow < 1e-9 ? 0.005 : gate > pow * 6 ? 0.05 : 1.2) * sr);
            const double shift = s.adapt && pow > 1e-9 ? std::max (-15.0, std::min (35.0, -21 - 10 * std::log10 (pow))) : 0;
            env = std::max (k, env * (1 - 1 / (0.008 * sr)));
            const double over = toDb (env) + shift - s.threshold, knee = 6, want = over <= -knee / 2 ? 0 : over >= knee / 2 ? over * slope : slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
            cut += (want - cut) * (want > cut ? a : r); lowest = std::max (lowest, cut);
            const double g = (1 - s.mix) + s.mix * toGain (-cut);
            if (on) avg += (-toDb (g) - avg) / (1.0 * sr); // gives back what was taken, on average
            out += (wantOut - out) / (0.03 * sr); const double go = g * toGain (avg) * out;
            for (int c = 0; c < ch; ++c) io[c][i] = (float) (io[c][i] * go);
            m = std::max (p, m * (1 - 1 / (0.08 * sr)));
            if ((i & 63) == 0) shownThreshold = (float) (s.threshold - shift);
        }
        shownIn = (float) m; shownCutDb = (float) -lowest; lowest = 0;
    }
private: double sr = 44100, env = 0, pow = 0, gate = 0, cut = 0, avg = 0, m = 0, lowest = 0, out = -1; std::array<Biquad, 2> hp;
};
} // namespace pc
