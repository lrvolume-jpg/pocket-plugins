// Measures the engine on synthetic singing. Build: c++ -O3 -std=c++17 engine_test.cpp
#include "../Tune/Engine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
using V = std::vector<float>;
static int fails = 0;
static void check (bool ok, const char* n, double v) { printf ("%s %-46s %.3f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
static V voice (double sr, double sec, std::function<double(double)> f, std::function<double(double)> amp)
{
    V x ((size_t) (sr * sec)); double ph = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        double t = i / sr, f0 = f (t); ph += f0 / sr; double y = 0;
        for (int h = 1; h * f0 < 9000 && h < 40; ++h)
        { double fr = h * f0, g = 1 / (1 + pow ((fr - 650) / 200, 2)) + .5 / (1 + pow ((fr - 1200) / 250, 2)) + .15 / (1 + pow ((fr - 2700) / 300, 2)) + .02; y += g * sin (2 * pt::kPi * h * ph); }
        x[i] = (float) (y * .15 * amp (t));
    }
    return x;
}
static V run (V x, double sr, pt::Settings s, int block = 256, double bpm = 120)
{
    pt::Engine e; e.prepare (sr); V r = x;
    for (size_t i = 0; i < x.size(); i += block)
    { int n = (int) std::min<size_t> (block, x.size() - i); float* p[2] { x.data() + i, r.data() + i }; e.process (p, 2, n, s, { true, bpm, i / sr * bpm / 60 }); }
    return x;
}
// Independent pitch reading: autocorrelation at full rate with a long window.
static double pitch (const V& x, double sr, double t, double guess)
{
    size_t a = (size_t) (t * sr); int W = (int) (.05 * sr); double best = -1; int bl = 0; auto ac = [&] (int l) { double xy = 0, xx = 0, yy = 0; for (int j = 0; j < W; ++j) { double p = x[a + j], q = x[a + j + l]; xy += p * q; xx += p * p; yy += q * q; } return xy / sqrt (xx * yy + 1e-12); };
    for (int l = (int) (sr / guess / 1.3); l < sr / guess * 1.3; ++l) { double v = ac (l); if (v > best) best = v, bl = l; }
    double p = ac (bl - 1), q = ac (bl + 1); return sr / (bl + .5 * (p - q) / (p - 2 * best + q));
}
static double cents (double a, double b) { return 1200 * log2 (a / b); }
int main()
{
    auto one = [] (double) { return 1.; };
    for (double sr : { 44100., 48000., 96000. })
        for (double f : { 98., 220., 440., 698.46 })
            for (double off : { -40., 35. })
            {
                double in = f * pow (2, off / 1200), worst = 0; pt::Settings s; s.retuneMs = 0;
                V y = run (voice (sr, 1.5, [=] (double) { return in; }, one), sr, s);
                for (double t = .3; t < 1.3; t += .05) worst = std::max (worst, std::abs (cents (pitch (y, sr, t, f), f)));
                char n[80]; snprintf (n, 80, "%.0f kHz %.0f Hz %+.0fc -> worst cents off", sr / 1000, f, off); check (worst < 5, n, worst);
            }
    double sr = 48000;
    { // D#4 in C major must go to D or E
        pt::Settings s; s.scale = 1; s.retuneMs = 0; V y = run (voice (sr, 1, [] (double) { return 315.; }, one), sr, s);
        double p = pitch (y, sr, .5, 330); check (std::abs (cents (p, 329.63)) < 5, "C major: 315 Hz lands on E4 (329.6)", p); }
    { // vibrato is kept when gentle, removed when hard
        auto vib = [] (double t) { return 220 * pow (2, (10 + 35 * sin (2 * pt::kPi * 5.5 * t)) / 1200); };
        for (float ms : { 0.f, 200.f }) { pt::Settings s; s.retuneMs = ms; V y = run (voice (sr, 2, vib, one), sr, s); double lo = 1e9, hi = -1e9; for (double t = .8; t < 1.7; t += .01) { double c = cents (pitch (y, sr, t, 220), 220); lo = std::min (lo, c); hi = std::max (hi, c); }
            check (ms == 0 ? hi - lo < 16 : hi - lo > 45, ms == 0 ? "hard tune: 70c vibrato left (cents)" : "gentle: 70c vibrato left (cents)", hi - lo); } }
    { // untouched when off
        pt::Settings s; s.amount = 0; V x = voice (sr, 1, [] (double) { return 233.; }, one), y = run (x, sr, s); int L = pt::Engine::latencyFor (sr, false); double e = 0; for (size_t i = 9600; i + L < x.size(); ++i) e = std::max (e, (double) std::abs (y[i + L] - x[i])); check (e < 1e-4, "amount 0: difference from the original", e); }
    { // clicks: biggest sample step after vs before
        pt::Settings s; s.retuneMs = 0; V x = voice (sr, 2, [] (double t) { return 200 * pow (2, t * .4); }, one), y = run (x, sr, s); auto st = [] (const V& v) { double m = 0; for (size_t i = 9600; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - v[i - 1])); return m; }; check (st (y) / st (x) < 1.25, "sweep: largest step vs original (clicks)", st (y) / st (x)); }
    for (double bpm : { 90., 120., 140. })
    { // sloppy syllables on eighths
        std::mt19937 rng (7); std::uniform_real_distribution<double> u (-.06, .06); std::vector<double> grid, at; double e8 = 30 / bpm;
        for (int k = 2; k < 26; ++k) { grid.push_back (k * e8); at.push_back (k * e8 + u (rng)); }
        auto amp = [&] (double t) { double a = 0; for (double o : at) if (t >= o && t < o + e8 * .6) a = std::max (a, std::min (1., (t - o) / .008) * std::min (1., (o + e8 * .6 - t) / .03)); return a; };
        pt::Settings s; s.tighten = 1; s.retuneMs = 30; V x = voice (sr, 27 * e8 + .4, [] (double t) { return 200 + 15 * sin (t * 3); }, amp), y = run (x, sr, s, 256, bpm);
        auto starts = [&] (const V& v, double lat) { std::vector<double> r; for (double g : grid) { size_t a = (size_t) ((g + lat - .1) * sr), b = std::min (v.size(), a + (size_t) (.2 * sr)); double q = 0, w = 1e9; // rising crossing after the quietest point
                size_t mi = a; V ev; double en = 0; for (size_t i = a; i < b; ++i) { en = std::max (std::abs ((double) v[i]), en * .998); ev.push_back ((float) en); } (void) q; for (size_t i = 0; i < ev.size() * 3 / 4; ++i) if (ev[i] < w) w = ev[i], mi = i; size_t i = mi; while (i < ev.size() && ev[i] < .05) ++i; r.push_back (a / sr + i / sr - lat - g); } return r; };
        // Median, because a word's start is sometimes mistaken for the end of the one before.
        auto rms = [] (std::vector<double> v) { for (auto& d : v) d = std::abs (d); std::sort (v.begin(), v.end()); return 1000 * v[v.size() / 2]; };
        double lat = pt::Engine::latencyFor (sr, true) / sr, b = rms (starts (x, 0)), a = rms (starts (y, lat));
        printf ("     %.0f bpm: typical timing error %.1f ms -> %.1f ms\n", bpm, b, a); check (a < 10 && a < b / 2.5, "tighten: remaining timing error (ms)", a); }
    { // rough input stays finite, at several block sizes
        std::mt19937 rng (1); std::uniform_real_distribution<float> u (-1, 1); V x ((size_t) sr * 3); for (auto& v : x) v = u (rng); pt::Settings s; s.tighten = s.polish = s.echo = 1; double m = 0; for (int b : { 1, 64, 1021 }) for (float v : run (x, sr, s, b)) m = std::max (m, std::isfinite (v) ? (double) std::abs (v) : 1e9); check (m < 8, "full-scale noise, all on: peak level", m);
        s = {}; s.tighten = .7f; V z = voice (sr, 2, [] (double) { return 150.; }, one), p = run (z, sr, s, 64), q = run (z, sr, s, 1021); double d = 0; for (size_t i = 0; i < p.size(); ++i) d = std::max (d, (double) std::abs (p[i] - q[i])); check (d < .02, "same result at different buffer sizes", d); }
    { V x = voice (sr, 20, [] (double) { return 180.; }, one); pt::Settings s; s.tighten = s.polish = s.echo = 1; auto t = std::chrono::steady_clock::now(); run (x, sr, s); double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 20 * 100; check (c < 25, "CPU, percent of one core", c); }
    printf ("%d failed\n", fails); return fails;
}
