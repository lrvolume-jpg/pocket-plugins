#pragma once
// Building blocks shared by the engines. Plain C++.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dsp0
{
constexpr double kPi = 3.14159265358979323846;
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run (double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    static double w (double sr, double f) { return 2 * kPi * std::min (f, sr * 0.45) / sr; }
    void lowpass (double sr, double f, double q)
    { double o = w (sr, f), c = cos (o), al = sin (o) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double sr, double f, double q)
    { double o = w (sr, f), c = cos (o), al = sin (o) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void peak (double sr, double f, double q, double db)
    { double A = pow (10, db / 40), o = w (sr, f), c = cos (o), al = sin (o) / (2 * q);
      set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void highshelf (double sr, double f, double db)
    { double A = pow (10, db / 40), o = w (sr, f), c = cos (o), s = 2 * sqrt (A) * sin (o) * 0.70710678;
      set (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
           (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s); }
};

inline double toDb (double g) { return 20.0 * std::log10 (g + 1e-9); }
inline double toGain (double db) { return std::pow (10.0, db / 20.0); }

// Eight delay lines in a feedback loop: a short, smooth room.
struct Room
{
    std::array<std::vector<float>, 8> d; std::array<int, 8> pos {}; std::array<double, 8> lp {}, g {}; double damp = 0;
    std::array<std::vector<float>, 3> ap; std::array<int, 3> apPos {};
    void prepare (double sr)
    {
        const double ms[] { 29.7, 33.1, 37.9, 41.3, 45.7, 50.3, 55.9, 61.7 }, am[] { 4.7, 7.3, 11.9 };
        for (size_t i = 0; i < 8; ++i) { d[i].assign ((size_t) (ms[i] * 0.001 * sr) | 1u, 0.0f); pos[i] = 0; lp[i] = 0; g[i] = std::pow (10.0, -3.0 * ms[i] * 0.001 / 0.9); }
        for (size_t i = 0; i < 3; ++i) { ap[i].assign ((size_t) (am[i] * 0.001 * sr) | 1u, 0.0f); apPos[i] = 0; }
        damp = std::exp (-2 * kPi * 5500 / sr);
    }
    void run (double x, double& l, double& r)
    {
        for (size_t i = 0; i < 3; ++i)
        { float& c = ap[i][(size_t) apPos[i]]; const double v = x + 0.6 * c, y = c - 0.6 * v; c = (float) v; x = y; if (++apPos[i] >= (int) ap[i].size()) apPos[i] = 0; }
        double o[8], sum = 0;
        for (size_t i = 0; i < 8; ++i) { o[i] = d[i][(size_t) pos[i]]; lp[i] = o[i] + (lp[i] - o[i]) * damp; o[i] = lp[i] * g[i]; sum += o[i]; }
        l = 0.35 * (o[0] - o[2] + o[4] - o[6]); r = 0.35 * (o[1] - o[3] + o[5] - o[7]);
        for (size_t i = 0; i < 8; ++i) { d[i][(size_t) pos[i]] = (float) (x + o[i] - sum * 0.25); if (++pos[i] >= (int) d[i].size()) pos[i] = 0; }
    }
};

// One extra singer: reads a recording of the voice slightly late and slightly off pitch.
// Jumps between matching wave shapes, so it can stay detuned for ever without drifting away.
struct Singer
{
    double sr = 44100, read = 0, old = 0, ratio = 1; int fade = 0, len = 1; double cents = 0, drift = 0, wander = 0, wanderTo = 0; int timer = 0; uint32_t seed = 1;
    std::atomic<float> shownMs { 0 }, shownCents { 0 };

    void start (double s, uint32_t sd, double now) { sr = s; seed = sd; read = now - 0.03 * sr; fade = 0; drift = wander = wanderTo = 0; timer = 0; len = std::max (8, (int) (0.009 * sr)); }
    double rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 2147483648.0 - 1.0; }

    static double at (const std::vector<float>& r, int64_t mask, double p)
    {
        const int64_t i = (int64_t) std::floor (p); const double t = p - (double) i;
        const double a = r[(size_t) ((i - 1) & mask)], b = r[(size_t) (i & mask)], c = r[(size_t) ((i + 1) & mask)], d = r[(size_t) ((i + 2) & mask)];
        return b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    }
    // delayMs is where this singer sits; looseness 0..1 adds human timing and pitch wander.
    double run (const std::vector<float>& ring, int64_t mask, int64_t now, double delayMs, double detune, double looseness)
    {
        if (--timer <= 0) { timer = (int) (sr * (0.25 + 0.2 * (rnd() + 1))); wanderTo = rnd(); }
        wander += (wanderTo - wander) / (0.15 * sr);
        if ((now & 31) == 0)
        {
            cents = detune + wander * (2 + 7 * looseness) * std::min (1.0, std::abs (detune) / 4);
            ratio = std::pow (2.0, cents / 1200); drift = wander * 5 * looseness;
            shownMs = (float) (((double) now - read) * 1000 / sr); shownCents = (float) cents;
        }
        const double err = (double) now - read - (delayMs + drift) * 0.001 * sr;
        if (fade == 0 && std::abs (err) > 0.006 * sr) jump (ring, mask, now, err);
        double y = at (ring, mask, read); read += ratio;
        if (fade > 0) { const double g = 0.5 - 0.5 * std::cos (kPi * (len - fade + 0.5) / len); y = y * g + at (ring, mask, old) * (1 - g); old += ratio; --fade; }
        return y;
    }
    void jump (const std::vector<float>& ring, int64_t mask, int64_t now, double err)
    {
        const int span = (int) (0.0075 * sr), st = std::max (1, (int) (sr / 24000)); const int64_t a = (int64_t) read; double best = -1e18, to = read + err;
        for (int o = -span; o <= span; ++o)
        {
            const int64_t b = (int64_t) (read + err) + o; if (b + len * 1.05 + 4 >= (double) now) break;
            double xy = 0, yy = 1e-9; for (int j = 0; j < len; j += st) { const float x = ring[(size_t) ((a + j) & mask)], y = ring[(size_t) ((b + j) & mask)]; xy += x * y; yy += y * y; }
            const double s = xy / std::sqrt (yy); if (s > best) { best = s; to = (double) b + (read - (double) a); }
        }
        if (to + len * 1.05 + 4 >= (double) now) return;
        old = read; read = to; fade = len;
    }
};
} // namespace dsp0
