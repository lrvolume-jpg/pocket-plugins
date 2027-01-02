#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballVerb : FireBase
{
    pv::Engine engine;
    static Layout layout()
    {
        Layout l;
        choice (l, "type", "Type", { "Room", "Plate", "Hall" }, 1);
        knob (l, "level", "Level", -40, 0, 0.5f, -15, "dB"); knob (l, "decay", "Length", 0.3f, 6, 0.1f, 1.6f, "s");
        knob (l, "pre", "Pre-delay", 0, 120, 1, 25, "ms"); knob (l, "duck", "Step back", 0, 100, 1, 40, "%");
        knob (l, "tone", "Brightness", 0, 100, 1, 50, "%"); knob (l, "lowcut", "Low cut", 50, 800, 5, 250, "Hz");
        return l;
    }
    FireballVerb() : FireBase ("FireballVerb", nullptr, layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override { engine.process (io, ch, n, { value ("level"), value ("decay"), value ("pre"), value ("tone") * 0.01f, value ("lowcut"), value ("duck") * 0.01f, (int) value ("type") }); }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
struct View : Component, Timer
{
    FireballVerb& proc; float glow = 0; explicit View (FireballVerb& p) : proc (p) { startTimerHz (30); setOpaque (true); }
    void timerCallback() override { glow += (std::sqrt (jlimit (0.0f, 1.0f, proc.engine.shownWet.load())) - glow) * 0.4f; repaint(); }
    void side (Graphics& g, String name, String v)
    {
        auto s = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        for (auto [n, t, c] : { std::tuple { name, v, tuned }, std::tuple { String ("Stepping back"), dbText (proc.engine.shownDuckDb), quiet } })
        { auto r = s.removeFromTop (50); g.setColour (quiet); g.setFont (face (12)); g.drawText (n, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (t, r.removeFromTop (24), Justification::centredLeft); }
    }
    void paint (Graphics& g) override // the voice first, then the tail fading out over time
    {
        g.fillAll (screen); const float W = (float) getWidth() - 140, H = (float) getHeight() - 20, d = proc.value ("decay"), pre = proc.value ("pre") * 0.001f, span = 6.2f; g.setFont (face (12));
        for (int s = 1; s <= 6; ++s) { const float x = 64 + (W - 70) * (float) s / span; g.setColour (line); g.fillRect (x, 0.0f, 1.0f, H); g.setColour (quiet); g.drawText (String (s) + " s", Rectangle<float> (x - 20, H + 2, 40, 16), Justification::centred); }
        Path p; const float x0 = 64 + (W - 70) * pre / span; p.startNewSubPath (x0, H); for (int i = 0; i <= 120; ++i) { const float t = (float) i / 120 * (span - pre); p.lineTo (x0 + (W - 70) * t / span, H - (H - 16) * jmax (0.0f, 1 - t / d)); } p.lineTo (W, H); p.closeSubPath();
        g.setGradientFill (ColourGradient (tuned.withAlpha (0.55f + 0.45f * jmin (1.0f, glow * 1.5f)), x0, 0, accent.withAlpha (0.5f), x0 + (W - 70) * d / span, H, false)); g.fillPath (p);
        football (g, { 36, H - 18 }, 16, 0.3f); side (g, "Length", String (d, 1) + " s");
    }
};
struct Editor : AudioProcessorEditor, Ticker
{
    FireballVerb& proc; Look look; View view; TooltipWindow tips { this };
    Knob k0 { proc.params, "level", "Level", "dB", "How loud the reverb is. The voice never changes." };
    Knob k1 { proc.params, "decay", "Length", "s", "How long it rings out." };
    Knob k2 { proc.params, "pre", "Pre-delay", "ms", "A short wait that keeps the words clear." };
    Knob k3 { proc.params, "duck", "Step back", "%", "Turns the reverb down while you sing and up in the gaps." };
    Knob k4 { proc.params, "tone", "Brightness", "%", "Darker sounds warmer and further back." };
    Knob k5 { proc.params, "lowcut", "Low cut", "Hz", "Keeps mud out of the reverb." };
    Choice type { proc.params, "type", "Type" };
    TextButton b0 { "Close" }, b1 { "Smooth" }, b2 { "Big" };
    Genre genre { proc.params, { { { "level", -20 }, { "decay", 0.7f }, { "pre", 15 }, { "duck", 60 }, { "tone", 40 }, { "lowcut", 350 }, { "type", 0 } }, { { "level", -15 }, { "decay", 1.9f }, { "pre", 35 }, { "duck", 45 }, { "tone", 60 }, { "lowcut", 250 }, { "type", 1 } }, { { "level", -14 }, { "decay", 2.8f }, { "pre", 40 }, { "duck", 60 }, { "tone", 55 }, { "lowcut", 350 }, { "type", 2 } } } };
    explicit Editor (FireballVerb& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &k0, &k1, &k2, &k3, &k4, &k5, &b0, &b1, &b2, &type }) addAndMakeVisible (k);
        b0.onClick = [this] { style ({ -18, 0.6f, 10, 30, 50, 300, 0 }); }; b1.onClick = [this] { style ({ -15, 1.6f, 25, 40, 50, 250, 1 }); }; b2.onClick = [this] { style ({ -12, 3.2f, 45, 55, 50, 300, 2 }); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~Editor() override { setLookAndFeel (nullptr); }
    void style (std::array<float, 7> v) { auto& q = proc.params; setParam (q, "level", v[0]); setParam (q, "decay", v[1]); setParam (q, "pre", v[2]); setParam (q, "duck", v[3]); setParam (q, "tone", v[4]); setParam (q, "lowcut", v[5]); setParam (q, "type", v[6]); }
    void paint (Graphics& g) override { paintFrame (g, "FireballVerb", { "Reverb", "Clear words", "Tone" }); }
    void resized() override { place (view, { &b0, &b1, &b2 }, { &k0, &k1, &k2, &k3, &k4, &k5 }); type.setBounds (130, 268, 112, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballVerb::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballVerb(); }
