#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballDelay : FireBase
{
    pl::Engine engine; std::atomic<double> bpm { 120 };
    double seconds() const { constexpr double beats[] { 2, 1.5, 1, 0.75, 2.0 / 3, 0.5, 1.0 / 3, 0.25, 0 }; const int i = jlimit (0, 8, (int) value ("time")); return i == 8 ? 0.11 : beats[i] * 60 / jlimit (40.0, 300.0, bpm.load()); }
    static Layout layout()
    {
        Layout l;
        choice (l, "time", "Time", { "1/2", "1/4 dotted", "1/4", "1/8 dotted", "1/4 triplet", "1/8", "1/8 triplet", "1/16", "Slap" }, 2);
        knob (l, "level", "Level", -40, 0, 0.5f, -14, "dB"); knob (l, "repeats", "Repeats", 0, 90, 1, 35, "%");
        knob (l, "tone", "Brightness", 0, 100, 1, 45, "%"); knob (l, "colour", "Dirt", 0, 100, 1, 15, "%");
        knob (l, "width", "Ping-pong", 0, 100, 1, 70, "%"); knob (l, "duck", "Step back", 0, 100, 1, 55, "%");
        return l;
    }
    FireballDelay() : FireBase ("FireballDelay", nullptr, layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override
    {
        if (auto* h = getPlayHead()) if (auto p = h->getPosition()) if (auto t = p->getBpm()) bpm = *t;
        engine.process (io, ch, n, { seconds(), value ("level"), value ("repeats") * 0.01f, value ("tone") * 0.01f, value ("width") * 0.01f, value ("duck") * 0.01f, value ("colour") * 0.01f });
    }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
struct View : Component, Timer
{
    FireballDelay& proc; float glow = 0; explicit View (FireballDelay& p) : proc (p) { startTimerHz (30); setOpaque (true); }
    void timerCallback() override { glow += (std::sqrt (jlimit (0.0f, 1.0f, proc.engine.shownWet.load())) - glow) * 0.4f; repaint(); }
    void side (Graphics& g, String name, String v)
    {
        auto s = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        for (auto [n, t, c] : { std::tuple { name, v, tuned }, std::tuple { String ("Stepping back"), dbText (proc.engine.shownDuckDb), quiet } })
        { auto r = s.removeFromTop (50); g.setColour (quiet); g.setFont (face (12)); g.drawText (n, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (t, r.removeFromTop (24), Justification::centredLeft); }
    }
    void paint (Graphics& g) override // echoes from left to right in time; up is the left speaker, down the right
    {
        g.fillAll (screen); const float W = (float) getWidth() - 140, mid = (float) getHeight() / 2, t = (float) proc.seconds(), span = jmax (1.0f, t * 6.4f), f = proc.value ("repeats") * 0.01f, w = proc.value ("width") * 0.01f;
        g.setColour (line); g.fillRect (0.0f, mid, W, 1.0f); g.setColour (quiet); g.setFont (face (12)); g.drawText ("Left", 10, 8, 60, 16, Justification::centredLeft); g.drawText ("Right", 10, getHeight() - 24, 60, 16, Justification::centredLeft);
        football (g, { 64, mid }, 16, 0.3f); float a = 1;
        for (int i = 1; i <= 7; ++i)
        {
            const float x = 64 + (W - 80) * (float) i * t / span; if (x > W) break;
            const bool left = i % 2 == 1; const float hit = (mid - 22) * std::sqrt (a), other = hit * (1 - w), up = left ? hit : other, dn = left ? other : hit;
            g.setColour (tuned.withAlpha (0.45f + 0.55f * jmin (1.0f, glow * 1.5f))); g.fillRoundedRectangle (x - 5, mid - up, 10, up + dn, 4); a *= i == 1 ? jmax (f, 0.5f * w) : f; if (a < 0.003f) break;
        }
        side (g, "Echo time", String (roundToInt (t * 1000)) + " ms");
    }
};
struct Editor : AudioProcessorEditor, Ticker
{
    FireballDelay& proc; Look look; View view; TooltipWindow tips { this };
    Knob k0 { proc.params, "level", "Level", "dB", "How loud the echo is. The voice never changes." };
    Knob k1 { proc.params, "repeats", "Repeats", "%", "How many times it echoes." };
    Knob k2 { proc.params, "tone", "Brightness", "%", "Darker echoes hide behind the voice." };
    Knob k3 { proc.params, "colour", "Dirt", "%", "Warm, worn sound like an old tape echo." };
    Knob k4 { proc.params, "width", "Ping-pong", "%", "Bounces from side to side." };
    Knob k5 { proc.params, "duck", "Step back", "%", "Turns the echo down while you sing and up in the gaps." };
    Choice time { proc.params, "time", "Time" };
    TextButton b0 { "Slap" }, b1 { "Echo" }, b2 { "Throw" };
    Genre genre { proc.params, { { { "level", -15 }, { "repeats", 25 }, { "tone", 35 }, { "colour", 30 }, { "width", 60 }, { "duck", 70 }, { "time", 2 } }, { { "level", -14 }, { "repeats", 35 }, { "tone", 50 }, { "colour", 15 }, { "width", 80 }, { "duck", 60 }, { "time", 3 } }, { { "level", -13 }, { "repeats", 45 }, { "tone", 55 }, { "colour", 20 }, { "width", 100 }, { "duck", 65 }, { "time", 1 } } } };
    explicit Editor (FireballDelay& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &k0, &k1, &k2, &k3, &k4, &k5, &b0, &b1, &b2, &time }) addAndMakeVisible (k);
        b0.onClick = [this] { style ({ -12, 5, 50, 15, 40, 20, 8 }); }; b1.onClick = [this] { style ({ -14, 35, 45, 15, 70, 55, 2 }); }; b2.onClick = [this] { style ({ -8, 60, 40, 35, 100, 80, 2 }); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~Editor() override { setLookAndFeel (nullptr); }
    void style (std::array<float, 7> v) { auto& q = proc.params; setParam (q, "level", v[0]); setParam (q, "repeats", v[1]); setParam (q, "tone", v[2]); setParam (q, "colour", v[3]); setParam (q, "width", v[4]); setParam (q, "duck", v[5]); setParam (q, "time", v[6]); }
    void paint (Graphics& g) override { paintFrame (g, "FireballDelay", { "Echo", "Sound", "Space" }); }
    void resized() override { place (view, { &b0, &b1, &b2 }, { &k0, &k1, &k2, &k3, &k4, &k5 }); time.setBounds (110, 268, 132, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballDelay::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballDelay(); }
