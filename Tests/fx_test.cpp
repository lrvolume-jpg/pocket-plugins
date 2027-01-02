// Measures FireballDelay, FireballDeEss, FireballComp and FireballVerb.
#include "../Comp/Engine.h"
#include "../DeEss/Engine.h"
#include "../Delay/Engine.h"
#include "../Verb/Engine.h"
#include <chrono>
#include <cstdio>
#include <random>
using V = std::vector<float>; static int fails = 0; static void check (bool ok, const char* n, double v) { printf ("%s %-60s %.3f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
static double rms (const V& v, double sr, double a, double b) { double q = 0; size_t n = 0; for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr); ++i, ++n) q += v[i] * v[i]; return 10 * log10 (q / n + 1e-14); }
template <class E, class S> static std::array<V, 2> run (V x, double sr, S s, int ch = 2) { E e; e.prepare (sr); std::array<V, 2> o { x, x }; for (size_t i = 0; i < x.size(); i += 256) { float* p[2] { &o[0][i], &o[1][i] }; e.process (p, ch, (int) std::min<size_t> (256, x.size() - i), s); } return o; }
static V sine (double sr, double sec, double hz, double a) { V v ((size_t) (sr * sec)); for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * sin (2 * dsp0::kPi * hz * i / sr)); return v; }
int main()
{
    for (double sr : { 44100., 48000., 96000. })
    {
        printf ("-- %.0f Hz\n", sr);
        { V x ((size_t) (sr * 3), 0.f); for (int i = 0; i < 200; ++i) x[i] = (float) (.5 * sin (i * .2)); pl::Settings s; s.seconds = .5; s.levelDb = 0; s.duck = s.colour = 0; s.width = 1; s.tone = 1; auto o = run<pl::Engine> (x, sr, s); auto at = [&] (const V& v, double t) { double m = 0; for (size_t i = (size_t) ((t - .002) * sr); i < (size_t) ((t + .012) * sr); ++i) m = std::max (m, (double) std::abs (v[i])); return m; };
          check (at (o[0], .5) > .25 && at (o[1], .5) < .01, "delay: first echo on time, left", at (o[0], .5)); check (at (o[1], 1) > .1 && at (o[0], 1) < .01, "delay: second echo on time, right", at (o[1], 1)); double d = 0; for (size_t i = 0; i < (size_t) (.4 * sr); ++i) d = std::max (d, (double) std::abs (o[0][i] - x[i])); check (d < 1e-7, "delay: voice itself changed by", d); s.repeats = 1; s.width = .5; s.levelDb = 0; auto q = run<pl::Engine> (sine (sr, 20, 300, .9), sr, s); double m = 0; for (float v : q[0]) m = std::max (m, std::isfinite (v) ? (double) std::abs (v) : 99.); check (m < 4, "delay: full repeats never run away, peak", m); }
        { std::mt19937 g (3); std::normal_distribution<double> nd; dsp0::Biquad h; h.highpass (sr, 6000, .7); V x ((size_t) (sr * 4)); double ph = 0; for (size_t i = 0; i < x.size(); ++i) { double w = fmod (i / sr, .5), y = 0; ph += 200 / sr; double n = h.run (nd (g)); if (w < .35) for (int k = 1; k < 25; ++k) y += sin (2 * dsp0::kPi * ph * k) / k / (1 + pow ((k * 200 - 600) / 600., 2)); else if (w < .45) y = n * .5; x[i] = (float) (y * .2); }
          auto part = [&] (const V& v, double a, double b) { double q = 0; for (int k = 2; k < 8; ++k) q += rms (v, sr, k * .5 + a, k * .5 + b); return q / 6; }; for (double lv : { 1., .03 }) { V z = x; for (auto& v : z) v *= (float) lv; auto o = run<ps::Engine> (z, sr, ps::Settings {}); double s = part (o[0], .37, .44) - part (z, .37, .44), v = part (o[0], .05, .33) - part (z, .05, .33); check (s < -5, lv == 1 ? "de-ess: S sounds (dB)" : "de-ess: S sounds, 30 dB quieter take (dB)", s); check (std::abs (v) < .4, "de-ess: vowels (dB)", v); } }
        { V x = sine (sr, 16, 400, 1); for (size_t i = 0; i < x.size(); ++i) x[i] *= fmod (i / sr, 1) < .5 ? .3f : .075f; for (double lv : { 1., .05 }) { V z = x; for (auto& v : z) v *= (float) lv; auto o = run<pc::Engine> (z, sr, pc::Settings {}); double a = 0, b = 0; for (int k = 9; k < 15; ++k) { a += rms (o[0], sr, k + .2, k + .45) / 6; b += rms (o[0], sr, k + .8, k + .98) / 6; } check (a - b < 8 && a - b > 2, lv == 1 ? "comp: 12 dB loud/quiet gap becomes (dB)" : "comp: same for a take 26 dB quieter (dB)", a - b); double l = rms (o[0], sr, 9, 15) - rms (z, sr, 9, 15); check (std::abs (l) < 3, "comp: overall loudness change (dB)", l); } pc::Settings s; s.ratio = 1; auto o = run<pc::Engine> (x, sr, s); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, (double) std::abs (o[0][i] - x[i])); check (d < 1e-5, "comp: ratio 1 leaves the sound alone", d); }
        for (int type = 0; type < 3; ++type) { V x ((size_t) (sr * 5), 0.f); for (int i = 0; i < 400; ++i) x[i] = (float) sin (i * .12) * .8f; pv::Settings s; s.levelDb = 0; s.duck = 0; s.decay = 2; s.type = type; s.tone = 1; auto o = run<pv::Engine> (x, sr, s); double a = rms (o[0], sr, .4, .6), b = rms (o[0], sr, 1.4, 1.6), t = 60 / (a - b); check (t > 1.3 && t < 2.5, "verb: decay set to 2.0 s, measured (s)", t); double xy = 0, xx = 0, yy = 0; for (size_t i = (size_t) (.3 * sr); i < (size_t) (2 * sr); ++i) { xy += o[0][i] * o[1][i]; xx += o[0][i] * o[0][i]; yy += o[1][i] * o[1][i]; } check (std::abs (xy / sqrt (xx * yy)) < .4, "verb: left/right likeness (0 = wide)", xy / sqrt (xx * yy)); }
        { pv::Settings s; s.decay = 6; s.levelDb = 0; auto o = run<pv::Engine> (sine (sr, 12, 440, .5), sr, s); double m = 0; for (float v : o[0]) m = std::max (m, std::isfinite (v) ? (double) std::abs (v) : 99.); check (m < 6, "verb: longest decay stays stable, peak", m); }
    }
    double sr = 48000; V x = sine (sr, 20, 300, .2); auto cpu = [&] (auto f, const char* n) { auto t = std::chrono::steady_clock::now(); f(); double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * 5; check (c < 12, n, c); };
    cpu ([&] { run<pl::Engine> (x, sr, pl::Settings {}); }, "delay: CPU, percent of one core"); cpu ([&] { run<ps::Engine> (x, sr, ps::Settings {}); }, "de-ess: CPU"); cpu ([&] { run<pc::Engine> (x, sr, pc::Settings {}); }, "comp: CPU"); cpu ([&] { run<pv::Engine> (x, sr, pv::Settings {}); }, "verb: CPU");
    printf ("%d failed\n", fails); return fails;
}
