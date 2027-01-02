// Measures FireballMaster on a made-up song. Build: c++ -O3 -std=c++17 master_test.cpp
#include "../Master/Engine.h"
#include <chrono>
#include <cstdio>
#include <random>
using V = std::vector<float>; static int fails = 0;
static void check (bool ok, const char* n, double v) { printf ("%s %-58s %.2f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
struct St { V l, r; };
// Quiet verse, loud chorus, repeated. Kick, bass, noise hats, chords and a voice-like lead.
static St song (double sr, double sec, double level, double dull = 0)
{
    std::mt19937 g (4); std::normal_distribution<double> nd; St s { V ((size_t) (sr * sec)), V ((size_t) (sr * sec)) }; dsp0::Biquad h; h.highpass (sr, 6000, .7); dsp0::Biquad hs[2]; for (auto& q : hs) q.highshelf (sr, 3000, -dull);
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        double t = i / sr, q = fmod (t, .5), ch = fmod (t, 40) >= 20 ? 1 : .45, k = sin (2 * dsp0::kPi * (50 * q + 6 * (1 - exp (-q * 30)))) * exp (-q * 9), b = .35 * sin (2 * dsp0::kPi * 55 * t), n = h.run (nd (g)) * .5 * exp (-fmod (t, .125) * 40), v = 0, p = 0;
        for (int m = 1; m < 14; ++m) { v += sin (2 * dsp0::kPi * 220 * m * t + m) / m * .16; p += sin (2 * dsp0::kPi * 164.8 * m * t + m * m) / m * .09; }
        v *= fmod (t, .4) < .3; s.l[i] = (float) (hs[0].run (level * ch * (k + b + n + v + p))); s.r[i] = (float) (hs[1].run (level * ch * (k + b + n * .7 + v - p * .6)));
    }
    return s;
}
static St run (St s, double sr, pf::Engine& e, pf::Settings set, bool fresh = true, int block = 512)
{ if (fresh) e.prepare (sr); for (size_t i = 0; i < s.l.size(); i += block) { float* p[2] { &s.l[i], &s.r[i] }; e.process (p, 2, (int) std::min<size_t> (block, s.l.size() - i), set); } return s; }
static St cut (const St& s, double sr, double a, double b) { return { V (s.l.begin() + (long) (a * sr), s.l.begin() + (long) (b * sr)), V (s.r.begin() + (long) (a * sr), s.r.begin() + (long) (b * sr)) }; }
static double lufs (const St& s, double sr) { pf::Loudness m; m.prepare (sr); for (size_t i = 0; i < s.l.size(); ++i) { double x[2] { s.l[i], s.r[i] }; m.push (x, 2); } return m.integrated; }
// 8x oversampled peak with a long filter, separate from the one in the engine.
static double truePeak (const V& v) { double m = 0; const int H = 32; for (size_t i = H; i + H < v.size(); ++i) { if (std::abs (v[i]) < .6) continue; for (int p = 0; p < 8; ++p) { double y = 0; for (int k = -H + 1; k <= H; ++k) { double x = k - p / 8.; double w = std::abs (x) < 1e-9 ? 1 : sin (dsp0::kPi * x) / (dsp0::kPi * x) * (.5 + .5 * cos (dsp0::kPi * x / (H + 1))); y += v[i + k] * w; } m = std::max (m, std::abs (y)); } } return dsp0::toDb (m); }
int main()
{
    { V a (48000 * 10); for (size_t i = 0; i < a.size(); ++i) a[i] = (float) (pow (10, -23 / 20.) * sin (2 * dsp0::kPi * 997 * i / 48000.)); double l = lufs ({ a, a }, 48000); check (std::abs (l + 23) < .1, "meter: -23 dBFS stereo 1 kHz tone reads (LUFS, should be -23)", l); }
    for (double sr : { 44100., 48000., 96000. }) for (float target : { -14.f, -11.f, -9.f })
    {
        St s = song (sr, sr > 90000 ? 40 : 80, .12); pf::Engine e; e.prepare (sr); pf::Settings q; q.targetLufs = target; e.listening = true; St chorus = cut (s, sr, 20, 40); run (chorus, sr, e, q, false);
        if (! e.learned) { check (false, "listen finished", 0); continue; }
        q.gainDb = e.learnedGain; for (size_t b = 0; b < pf::kBands; ++b) q.eqDb[b] = e.learnedEq[b];
        St o = run (s, sr, e, q); double c = lufs (cut (o, sr, 22, 39), sr), ver = lufs (cut (o, sr, 2, 19), sr), before = lufs (cut (s, sr, 22, 39), sr) - lufs (cut (s, sr, 2, 19), sr);
        printf ("-- %.0f Hz, target %.0f: gain %.1f dB, balance %.1f %.1f %.1f %.1f %.1f, song %.1f LUFS\n", sr, target, q.gainDb, q.eqDb[0], q.eqDb[1], q.eqDb[2], q.eqDb[3], q.eqDb[4], lufs (o, sr));
        check (std::abs (c - target) < .8, "loudest part lands at (LUFS)", c); check (c - ver > before * (target < -10 ? .5 : .35), "chorus still louder than verse by (dB)", c - ver);
        double tp = std::max (truePeak (o.l), truePeak (o.r)); check (tp < -.9 && tp > -4, "true peak (dBTP, limit -1)", tp);
    }
    double sr = 48000; { St s = song (sr, 40, .12, 18); pf::Engine e; e.prepare (sr); e.listening = true; run (cut (s, sr, 20, 40), sr, e, {}, false); check (e.learnedEq[4] > .5, "dull mix: top lifted by (dB)", e.learnedEq[4]); }
    { St s = song (sr, 20, .3); for (auto& v : s.r) v = -v; pf::Engine e; pf::Settings q; q.gainDb = 24; q.warmth = q.glue = 1; q.width = 1.5f; q.bright = 4; St o = run (s, sr, e, q); double tp = std::max (truePeak (o.l), truePeak (o.r)); check (tp < -.85, "pushed far too hard: true peak (dBTP)", tp); }
    { St s = song (sr, 6, .3); pf::Engine e, f; pf::Settings q; q.gainDb = 6; St a = run (s, sr, e, q, true, 64), b = run (s, sr, f, q, true, 1024); double m = 0; for (size_t i = 0; i < a.l.size(); ++i) m = std::max (m, (double) std::abs (a.l[i] - b.l[i])); check (m < 1e-3, "same result at different buffer sizes", m); }
    { St s = song (sr, 20, .3); auto t = std::chrono::steady_clock::now(); pf::Engine e; run (s, sr, e, {}); double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * 5; check (c < 25, "CPU, percent of one core", c); }
    { V a (4800, 0.f), b; a[100] = b.empty() ? .5f : 0; V r = a; pf::Engine e; e.prepare (sr); float* p[2] { a.data(), r.data() }; e.bypass (p, 2, 4800); int at = (int) (std::max_element (a.begin(), a.end()) - a.begin()); check (at - 100 == pf::Engine::latencyFor (sr), "bypass delay matches reported latency (samples)", at - 100); }
    printf ("%d failed\n", fails); return fails;
}
