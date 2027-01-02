#pragma once
// FireballAdlib audio engine. Shapes an ad-lib track so it sits around the lead vocal.
#include "../Common/Dsp.h"

namespace pa
{
using namespace dsp0;
struct Settings
{
    float underDb = -6;  // where the ad-libs sit compared with the lead
    float room = 0.6f, width = 0.6f, effect = 0.7f, echo = 0.3f, space = 0.3f;
    int style = 1;       // 0 clean, 1 phone, 2 dark, 3 thin
    double bpm = 120;
};

class Engine
{
public:
    std::atomic<float> shownLead { 0 }, shownOut { 0 }, shownDuckDb { 0 }, shownFitDb { 0 }; std::atomic<bool> leadHeard { false };

    void prepare (double s)
    {
        sr = s; size = 1; while (size < (int64_t) (sr * 0.25)) size <<= 1;
        ring.assign ((size_t) size, 0.0f); for (auto& e : echoBuf) e.assign ((size_t) (sr * 2.1), 0.0f); reset();
    }
    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0f); for (auto& e : echoBuf) std::fill (e.begin(), e.end(), 0.0f);
        now = size; pos = 0; wide[0].start (sr, 4242, (double) now); wide[1].start (sr, 9191, (double) now); room.prepare (sr);
        ch = {}; styleNow = -1;
        for (auto& c : ch) { c.hp.highpass (sr, 110, 0.707); c.eLp.lowpass (sr, 3200, 0.707); c.eHp.highpass (sr, 350, 0.707); for (size_t b = 0; b < 2; ++b) carve (c.cut[b], b == 0 ? 1600 : 3400); }
        for (auto* w : { &wl, &wa }) { w->highpass (sr, 250, 0.707); w->clear(); }
        rHp.highpass (sr, 350, 0.707); rHp.clear(); lead = leadPow = adPow = gate = env = 0; duck = 1; fitDb = 0; fit = 1; talk = 0; leadAge = 1e9; ctl = 0; mL = mO = 0;
    }

    void process (float* const* io, int channels, const float* const* leadIn, int leadChannels, int n, const Settings& s)
    {
        setStyle (s.style);
        const double beat = 60.0 / std::max (40.0, s.bpm) * sr; const int len = (int) echoBuf[0].size();
        const int tapL = std::min (len - 1, (int) (beat * 0.5)), tapR = std::min (len - 1, (int) (beat * 0.75));
        for (int i = 0; i < n; ++i)
        {
            double x[2] {}, m = 0, l = 0;
            for (int c = 0; c < channels; ++c) { double v = io[c][i]; if (! std::isfinite (v)) v = 0; x[c] = ch[(size_t) c].hp.run (v); m += x[c]; }
            m /= channels; for (int c = 0; c < leadChannels; ++c) l += leadIn[c][i];
            if (leadChannels > 0) l /= leadChannels;
            if (! std::isfinite (l)) l = 0;

            // How loud is the lead, is it singing right now, and how loud are the ad-libs?
            const double lw = wl.run (l), aw = wa.run (m), l2 = lw * lw, a2 = aw * aw;
            lead += (l2 - lead) * (l2 > lead ? k (0.004) : k (0.05)); gate += (a2 - gate) * k (0.02);
            const bool leadOn = lead > 1e-5 && lead > leadPow * 0.02, adOn = gate > 4e-7 && gate > adPow * 0.01;
            if (leadOn) { leadPow += (l2 - leadPow) * (leadPow < 1e-8 ? 0.01 : k (1.0)); leadAge = 0; } else ++leadAge;
            if (adOn) adPow += (a2 - adPow) * (adPow < 1e-8 ? 0.01 : k (0.8));
            if ((ctl++ & 31) == 0)
            {
                const double ref = leadPow > 1e-7 ? 10 * std::log10 (leadPow) : -23.0; // sensible level when no lead is picked
                if (adOn && adPow > 1e-8) { const double want = std::max (-15.0, std::min (30.0, ref - 10 * std::log10 (adPow))); fitDb += (want - fitDb) * std::min (1.0, 32 * k (0.25)); }
                fitTo = toGain (fitDb + s.underDb);
                shownDuckDb = (float) toDb (duck); shownFitDb = (float) (fitDb + s.underDb); leadHeard = leadAge < 3 * sr;
            }
            fit += (fitTo - fit) * k (0.05);
            talk += ((leadOn ? 1.0 : 0.0) - talk) * (leadOn ? k (0.015) : k (0.18));
            duck = toGain (-9.0 * s.room * talk);

            // Even out, colour, then step aside for the lead's words.
            env += (std::abs (m) * fit - env) * (std::abs (m) * fit > env ? k (0.003) : k (0.09));
            const double comp = toGain (-0.6 * std::max (0.0, toDb (env) + 16));
            double mid = 0;
            for (int c = 0; c < channels; ++c)
            {
                auto& q = ch[(size_t) c]; double v = x[c] * fit * comp, w = v;
                for (auto& f : q.style) w = f.run (w);
                if (s.style == 1) w = std::tanh (w * 3.0) * 0.45;
                v += (w - v) * s.effect;
                const double cutG = (toGain (-6.0 * s.room * talk) - 1);
                double add = 0; for (auto& f : q.cut) add += cutG * f.run (v);
                x[c] = (v + add) * duck; mid += x[c];
            }
            mid /= channels;

            // Width: two late, slightly detuned copies take over the sides and leave the middle to the lead.
            ring[(size_t) (now & (size - 1))] = (float) mid;
            if (channels == 2)
            {
                const double a = wide[0].run (ring, size - 1, now, 24, 8, 0.2), b = wide[1].run (ring, size - 1, now, 31, -8, 0.2), dry = 1 - 0.75 * s.width, w = 0.95 * s.width;
                x[0] = x[0] * dry + a * w; x[1] = x[1] * dry + b * w;
            }
            // Echo bounces side to side in tempo; the tail also ducks under the lead.
            const double eL = echoBuf[0][(size_t) ((pos - tapL + len) % len)], eR = echoBuf[1][(size_t) ((pos - tapR + len) % len)];
            echoBuf[0][(size_t) pos] = (float) ch[0].eHp.run (ch[0].eLp.run (mid + eR * 0.35)); echoBuf[1][(size_t) pos] = (float) ch[1].eHp.run (ch[1].eLp.run (mid + eL * 0.35)); pos = (pos + 1) % len;
            double rl, rr; room.run (rHp.run (mid + 0.3 * s.echo * (eL + eR)), rl, rr);
            const double tail = 1 - 0.6 * s.room * talk, wetE = 0.7 * s.echo * tail, wetR = 1.1 * s.space * tail;
            if (channels == 1) x[0] += 0.6 * (eL + eR) * wetE + 0.7 * (rl + rr) * wetR; else { x[0] += eL * wetE + rl * wetR; x[1] += eR * wetE + rr * wetR; }

            double o = 0;
            for (int c = 0; c < channels; ++c) { double v = x[c]; if (std::abs (v) > 0.7) v = std::copysign (0.7 + 0.2 * std::tanh ((std::abs (v) - 0.7) / 0.2), v); io[c][i] = (float) v; o = std::max (o, std::abs (v)); } // soft ceiling
            mO = std::max (o, mO * (1 - k (0.12))); mL = std::max (std::abs (l), mL * (1 - k (0.12))); ++now;
        }
        shownOut = (float) mO; shownLead = (float) mL;
    }
private:
    struct Chan { Biquad hp, eLp, eHp; std::array<Biquad, 4> style; std::array<Biquad, 2> cut; };
    double sr = 44100; int64_t size = 0, now = 0; std::vector<float> ring; std::array<std::vector<float>, 2> echoBuf; int pos = 0, styleNow = -1; unsigned ctl = 0;
    std::array<Singer, 2> wide; Room room; std::array<Chan, 2> ch; Biquad wl, wa, rHp;
    double lead = 0, leadPow = 0, adPow = 0, gate = 0, env = 0, duck = 1, fitDb = 0, fit = 1, fitTo = 1, talk = 0, leadAge = 1e9, mL = 0, mO = 0;
    double k (double seconds) const { return 1.0 / (1.0 + seconds * sr); }
    void carve (Biquad& f, double hz) const { const double o = Biquad::w (sr, hz), al = std::sin (o) / 1.6; f.set (al, 0, -al, 1 + al, -2 * std::cos (o), 1 - al); }
    void setStyle (int st)
    {
        if (st == styleNow) return;
        styleNow = st;
        for (auto& c : ch)
        {
            auto& f = c.style;
            for (auto& q : f) q.peak (sr, 1000, 1, 0);
            if (st == 1) { f[0].highpass (sr, 480, 0.8); f[1].highpass (sr, 480, 0.8); f[2].lowpass (sr, 3300, 0.8); f[3].peak (sr, 1700, 1.0, 5); }
            if (st == 2) { f[0].lowpass (sr, 2400, 0.7); f[1].peak (sr, 350, 0.8, 1.5); }
            if (st == 3) { f[0].highpass (sr, 900, 0.7); f[1].highpass (sr, 500, 0.7); f[2].highshelf (sr, 7000, 5); }
        }
    }
};
} // namespace pa
