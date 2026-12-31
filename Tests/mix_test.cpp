// Measures the engine on synthetic singing and beats. Build: c++ -O3 -std=c++17 engine_test.cpp
#include "../Mix/Engine.h"
#include <chrono>
#include <cstdio>
#include <random>
using V = std::vector<float>;
static int fails = 0;
static void check (bool ok, const char* n, double v) { printf ("%s %-58s %.3f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
// Sung words (0.35 s on, 0.1 s off), optional "s" noise in the last 0.08 s of each word
static V voice (double sr, double sec, double level, bool ess = false, double noise = 0)
{
    std::mt19937 g (3); std::normal_distribution<double> nd; V x ((size_t) (sr * sec)); double ph = 0; pm::Biquad h; h.highpass (sr, 5500, .7);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double t = i / sr, w = fmod (t, .45), f0 = 190 + 25 * sin (t * 2.1), y = 0; ph += f0 / sr;
        double a = w < .35 ? std::min (1., w / .01) * std::min (1., (.35 - w) / .02) : 0;
        for (int k = 1; k * f0 < 9000; ++k) { double f = k * f0; y += (1 / (1 + pow ((f - 600) / 200, 2)) + .4 / (1 + pow ((f - 1300) / 250, 2)) + .12 / (1 + pow ((f - 2700) / 300, 2)) + .01) * sin (2 * pm::kPi * k * ph); }
        double s = h.run (nd (g)); bool in = ess && w > .27 && w < .35; if (in) y = s * 1.2;
        x[i] = (float) (level * (y * a) + noise * nd (g));
    }
    return x;
}
static V beatOf (double sr, double sec, double level)
{
    std::mt19937 g (9); std::normal_distribution<double> nd; V x ((size_t) (sr * sec)); pm::Biquad b; b.lowpass (sr, 3000, .7);
    for (size_t i = 0; i < x.size(); ++i) { double t = i / sr, q = fmod (t, .5); x[i] = (float) (level * (1.2 * sin (2 * pm::kPi * 55 * t) * exp (-q * 6) + b.run (nd (g)) * (.5 + exp (-fmod (t + .25, .5) * 12)) + .2 * sin (2 * pm::kPi * 330 * t))); }
    return x;
}
static V run (V x, const V* beat, double sr, pm::Settings s, int block = 256, pm::Engine* keep = nullptr)
{
    pm::Engine own; pm::Engine& e = keep ? *keep : own; e.prepare (sr); V r = x;
    for (size_t i = 0; i < x.size(); i += block) { int n = (int) std::min<size_t> (block, x.size() - i); float* p[2] { x.data() + i, r.data() + i }; const float* b[1] { beat ? beat->data() + i : nullptr }; e.process (p, 2, b, beat ? 1 : 0, n, s); }
    return x;
}
static double rms (const V& v, double sr, double a, double b) { double q = 0; size_t n = 0; for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr); ++i, ++n) q += v[i] * v[i]; return 10 * log10 (q / n + 1e-14); }
static double band (const V& v, double sr, double lo, double hi, double a, double b) { pm::Biquad h[2], l[2]; V o (v.size()); for (auto& f : h) f.highpass (sr, lo, .7); for (auto& f : l) f.lowpass (sr, hi, .7); for (size_t i = 0; i < v.size(); ++i) { double x = v[i]; for (auto& f : h) x = f.run (x); for (auto& f : l) x = f.run (x); o[i] = (float) x; } return rms (o, sr, a, b); }
int main()
{
    const pm::Settings off { 0, 0, 0, 0, 0, 0 };
    for (double sr : { 44100., 48000., 96000. })
    {
        printf ("-- %.0f Hz\n", sr);
        V v = voice (sr, 8, .15), o = run (v, nullptr, sr, off); double e = 0; int L = pm::Engine::latencyFor (sr);
        double d = std::abs (rms (o, sr, 2, 8) - rms (v, sr, 2, 8)); check (d < .3, "all knobs at 0: level change (dB)", d); (void) e; (void) L;
        pm::Settings c = off; c.crisp = .5f; V k = run (v, nullptr, sr, c);
        double top = band (k, sr, 3000, 12000, 2, 8) - band (o, sr, 3000, 12000, 2, 8), mud = band (k, sr, 200, 400, 2, 8) - band (o, sr, 200, 400, 2, 8);
        check (top > 1.2 && top < 6, "crisp 50: top end (dB)", top); check (mud < -1, "crisp 50: mud (dB)", mud);
        V vs = voice (sr, 8, .15, true); pm::Settings q = off; q.crisp = .5f; V a = run (vs, nullptr, sr, q); q.soften = .6f; V b = run (vs, nullptr, sr, q);
        auto part = [&] (const V& z, double from, double to) { double s = 0; int n = 0; for (int w = 4; w < 17; ++w, ++n) s += rms (z, sr, w * .45 + from, w * .45 + to); return s / n; };
        double es = part (b, .285, .345) - part (a, .285, .345), vo = part (b, .05, .25) - part (a, .05, .25);
        check (es < -4, "soften S 60: S sounds (dB)", es); check (vo > -.7, "soften S 60: vowels (dB)", vo);
        V dyn = voice (sr, 12, .15); for (size_t i = 0; i < dyn.size(); ++i) dyn[i] *= (int) (i / sr / 1.8) % 2 ? .25f : 1.f; // 12 dB swings
        pm::Settings t = off; t.steady = .7f; V z = run (dyn, nullptr, sr, t); double s0 = std::abs (rms (dyn, sr, 5.4, 7.2) - rms (dyn, sr, 7.2, 9)), s1 = std::abs (rms (z, sr, 5.4, 7.2) - rms (z, sr, 7.2, 9)); check (s1 < s0 * .55, "steady 70: 12 dB loud/quiet gap becomes (dB)", s1);
    }
    double sr = 48000; V v = voice (sr, 14, .12); pm::Settings s = off; s.blend = 1; double lo = 0, hi = 0;
    for (double lv : { .05, .25 }) { V b = beatOf (sr, 14, lv); pm::Engine e; V o = run (v, &b, sr, s, 256, &e); (lv < .1 ? lo : hi) = rms (o, sr, 9, 14); printf ("     beat %.1f dB: vocal %.1f -> %.1f dB, ride %.1f, lifts %.1f %.1f %.1f %.1f\n", rms (b, sr, 9, 14), rms (v, sr, 9, 14), rms (o, sr, 9, 14), e.shownRideDb.load(), e.shownLiftDb[0].load(), e.shownLiftDb[1].load(), e.shownLiftDb[2].load(), e.shownLiftDb[3].load()); }
    check (hi - lo > 6, "blend 100: vocal rises with a 14 dB louder beat (dB)", hi - lo);
    pm::Settings all; { V b = beatOf (sr, 4, .5), z (b.size(), 0.f), o = run (z, &b, sr, all); double m = 0; for (float x : o) m = std::max (m, (double) std::abs (x)); check (m < 1e-9, "beat only, silent vocal: anything leaking out", m); }
    { V x = voice (sr, 6, 1.5, true); pm::Settings h { 1, 0, 1, 1, 1, 6 }; V b = beatOf (sr, 6, .6), o = run (x, &b, sr, h); double m = 0; for (float y : o) m = std::max (m, (double) std::abs (y)); check (m <= .8913, "everything maxed, hot input: peak (limit 0.891)", m); }
    { V x = voice (sr, 8, .1, false, .0005), y = run (x, nullptr, sr, all); double sn = rms (x, sr, 3.6 + .05, 3.6 + .3) - rms (x, sr, 3.6 + .40, 3.6 + .445), so = rms (y, sr, 3.6 + .05, 3.6 + .3) - rms (y, sr, 3.6 + .40, 3.6 + .445); pm::Settings dry = all; dry.space = 0; y = run (x, nullptr, sr, dry); so = rms (y, sr, 3.65, 3.9) - rms (y, sr, 4.0, 4.045); check (so > sn - 12, "voice-to-hiss distance lost to boosting (dB)", sn - so); }
    { V x = voice (sr, 5, .2), b = beatOf (sr, 5, .2), p = run (x, &b, sr, all, 64), q = run (x, &b, sr, all, 1021); double m = 0; for (size_t i = 0; i < p.size(); ++i) m = std::max (m, (double) std::abs (p[i] - q[i])); check (m < 1e-6, "same result at different buffer sizes", m); }
    { V x = voice (sr, 20, .2), b = beatOf (sr, 20, .2); auto t = std::chrono::steady_clock::now(); run (x, &b, sr, all); double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * 5; check (c < 20, "CPU, percent of one core", c); }
    printf ("%d failed\n", fails); return fails;
}
