#pragma once
// FireballEQ audio engine: five musical bands plus one that only cuts harshness while it is there. No delay.
#include "../Common/Dsp.h"

namespace pe
{
using namespace dsp0;
struct Settings { float lowCut = 80, body = 0, mud = -2, presence = 2, smooth = 0.3f, air = 2; };

constexpr int kFilters = 6;
inline void design (std::array<Biquad, kFilters>& f, double sr, const Settings& s)
{
    f[0].highpass (sr, s.lowCut, 0.541); f[1].highpass (sr, s.lowCut, 1.307);
    f[2].peak (sr, 180, 0.8, s.body); f[3].peak (sr, 350, 1.0, s.mud); f[4].peak (sr, 3000, 0.7, s.presence); f[5].highshelf (sr, 9000, s.air);
}
// Level change in dB at one frequency, for the curve on screen.
inline double response (const std::array<Biquad, kFilters>& f, double sr, double hz)
{
    const double w = 2 * kPi * std::min (hz, sr * 0.49) / sr, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w); double db = 0;
    for (auto& q : f) { const double a = q.b0 + q.b1 * c1 + q.b2 * c2, b = q.b1 * s1 + q.b2 * s2, c = 1 + q.a1 * c1 + q.a2 * c2, d = q.a1 * s1 + q.a2 * s2; db += 10 * std::log10 ((a * a + b * b + 1e-18) / (c * c + d * d + 1e-18)); }
    return db;
}

class Engine
{
public:
    std::atomic<float> shownSmoothDb { 0 };
    void prepare (double s) { sr = s; reset(); }
    void reset()
    {
        ch = {}; now = target = {}; fresh = true; full = harsh = 0; gain = 1; ctl = 0;
        for (auto& c : ch) { const double o = Biquad::w (sr, 4800), al = std::sin (o) / 1.6; c.band.set (al, 0, -al, 1 + al, -2 * std::cos (o), 1 - al); }
    }
    void process (float* const* io, int channels, int n, const Settings& s)
    {
        target = s;
        for (int i = 0; i < n; ++i)
        {
            if ((ctl++ & 7) == 0) glide();
            double x[2] {}, b[2] {}, f = 0, h = 0;
            for (int c = 0; c < channels; ++c)
            { double v = io[c][i]; if (! std::isfinite (v)) v = 0; for (auto& q : ch[(size_t) c].f) v = q.run (v); x[c] = v; b[c] = ch[(size_t) c].band.run (v); f = std::max (f, std::abs (v)); h = std::max (h, std::abs (b[c])); }
            full += (f - full) / (0.012 * sr); harsh += (h - harsh) / (0.006 * sr);
            double want = 1; const double over = toDb (harsh / (full + 1e-5)) + 11; // harsh only when this band stands out
            if (over > 0 && harsh > 1e-4) want = toGain (-std::min (9.0, over * 1.4) * now.smooth);
            gain += (want - gain) / ((want < gain ? 0.003 : 0.06) * sr);
            for (int c = 0; c < channels; ++c) io[c][i] = (float) (x[c] - (1 - gain) * b[c]);
        }
        shownSmoothDb = (float) toDb (gain);
    }
private:
    struct Chan { std::array<Biquad, kFilters> f; Biquad band; };
    double sr = 44100, full = 0, harsh = 0, gain = 1; std::array<Chan, 2> ch; Settings now, target; bool fresh = true; unsigned ctl = 0;
    void glide() // knobs move smoothly, without clicks
    {
        const float k = fresh ? 1.0f : (float) (8 / (0.05 * sr)); bool moved = fresh; fresh = false;
        auto go = [&] (float& a, float b) { if (std::abs (a - b) > 1e-3f) { a += (b - a) * k; moved = true; } };
        go (now.lowCut, target.lowCut); go (now.body, target.body); go (now.mud, target.mud); go (now.presence, target.presence); go (now.smooth, target.smooth); go (now.air, target.air);
        if (! moved) return;
        for (auto& c : ch) design (c.f, sr, now);
    }
};
} // namespace pe
