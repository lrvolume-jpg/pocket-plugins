#pragma once
// FireballDeEss audio engine: turns down only the sharp top, only while it dominates. Works the same on quiet and loud takes.
#include "../Common/Dsp.h"
namespace ps
{
using namespace dsp0;
struct Settings { float amount = 0.6f, maxCut = 9, freq = 5500, sense = 0.5f, releaseMs = 50, mix = 1; bool listen = false; };
class Engine
{
public:
    std::atomic<float> shownCutDb { 0 }, shownIn { 0 }, shownTop { 0 };
    void prepare (double s) { sr = s; reset(); }
    void reset() { for (auto& f : hp) f.clear(); for (auto& f : shelf) f.clear(); cutNow = 99; freqNow = -1; full = top = peak = 0; gain = 1; mI = mT = 0; low = 1; }
    void process (float* const* io, int ch, int n, const Settings& s)
    {
        if (std::abs (s.freq - freqNow) > 0.5f) { freqNow = s.freq; cutNow = 99; for (auto& f : hp) f.highpass (sr, s.freq, 0.6); }
        const double rel = 1 / (0.001 * std::max (5.0f, s.releaseMs) * sr), lift = 3 + 12 * s.sense;
        for (int i = 0; i < n; ++i)
        {
            double f = 0, t = 0, h; for (int c = 0; c < ch; ++c) { double v = io[c][i]; if (! std::isfinite (v)) { v = 0; io[c][i] = 0; } h = hp[(size_t) c].run (v); f = std::max (f, std::abs (v)); t = std::max (t, std::abs (h)); }
            full += (f - full) / (0.010 * sr); top += (t - top) / (0.003 * sr); peak = std::max (top, peak * (1 - 1 / (4 * sr)));
            const double over = toDb (top / (full + 1e-7)) + lift; double want = 1;
            if (over > 0 && top > peak * 0.06 && top > 3e-5) want = toGain (-std::min ((double) s.maxCut, over * 3 * s.amount)); // ignore hiss between words
            gain += (want - gain) * (want < gain ? 1 / (0.0012 * sr) : rel); low = std::min (low, gain);
            if ((i & 7) == 0) { const double db = toDb (1 - s.mix + s.mix * gain); if (std::abs (db - cutNow) > 0.01) { cutNow = db; for (auto& f : shelf) f.highshelf (sr, s.freq * 0.85, db); } }
            for (int c = 0; c < ch; ++c) { const double v = io[c][i], y = shelf[(size_t) c].run (v); io[c][i] = (float) (s.listen ? v - y : y); }
            mI = std::max (f, mI * (1 - 1 / (0.1 * sr))); mT = std::max (t, mT * (1 - 1 / (0.1 * sr)));
        }
        shownCutDb = (float) toDb (low); low = 1; shownIn = (float) mI; shownTop = (float) mT;
    }
private: double sr = 44100, full = 0, top = 0, peak = 0, gain = 1, low = 1, mI = 0, mT = 0; double cutNow = 99; float freqNow = -1; std::array<Biquad, 2> hp, shelf;
};
} // namespace ps
