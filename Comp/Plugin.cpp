#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballComp : FireBase
{
    pc::Engine engine;
    static Layout layout()
    {
        Layout l;
        knob (l, "thr", "Threshold", -50, 0, 0.5f, -24, "dB"); knob (l, "ratio", "Ratio", 1, 12, 0.1f, 4, ": 1");
        knob (l, "attack", "Attack", 0.1f, 100, 0.1f, 8, "ms"); knob (l, "release", "Release", 20, 600, 1, 120, "ms");
        knob (l, "mix", "Mix", 0, 100, 1, 100, "%"); knob (l, "out", "Output", -12, 18, 0.1f, 0, "dB");
        choice (l, "adapt", "Level", { "Adapts to take", "Fixed" }, 0);
        return l;
    }
    FireballComp() : FireBase ("FireballComp", nullptr, layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override { engine.process (io, ch, n, { value ("thr"), value ("ratio"), value ("attack"), value ("release"), value ("mix") * 0.01f, value ("out"), value ("adapt") < 0.5f }); }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
struct View : Scroll, Timer
{
    FireballComp& proc; explicit View (FireballComp& p) : proc (p) { bigName = "Turning down"; startTimerHz (40); }
    void timerCallback() override { const float c = proc.engine.shownCutDb; mark = jmin (-0.1f, proc.engine.shownThreshold.load()); big = dbText (c); push (proc.engine.shownIn, 0, c); }
};
struct Editor : AudioProcessorEditor, Ticker
{
    FireballComp& proc; Look look; View view; TooltipWindow tips { this };
    Knob k0 { proc.params, "thr", "Threshold", "dB", "Everything louder than this is turned down." };
    Knob k1 { proc.params, "ratio", "Ratio", ": 1", "How firmly loud words are held back." };
    Knob k2 { proc.params, "attack", "Attack", "ms", "Longer lets the punch of each word through." };
    Knob k3 { proc.params, "release", "Release", "ms", "How fast it lets go again." };
    Knob k4 { proc.params, "mix", "Mix", "%", "Blend in the original for a more natural sound." };
    Knob k5 { proc.params, "out", "Output", "dB", "Loudness is matched for you. Use this for more or less." };
    Choice adapt { proc.params, "adapt", "Level" };
    TextButton b0 { "Gentle" }, b1 { "Vocal" }, b2 { "Punch" };
    Genre genre { proc.params, { { { "thr", -26 }, { "ratio", 5 }, { "attack", 4 }, { "release", 90 }, { "mix", 100 }, { "out", 0 } }, { { "thr", -24 }, { "ratio", 3.5f }, { "attack", 10 }, { "release", 130 }, { "mix", 100 }, { "out", 0 } }, { { "thr", -28 }, { "ratio", 6 }, { "attack", 3 }, { "release", 70 }, { "mix", 90 }, { "out", 0 } } } };
    explicit Editor (FireballComp& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &k0, &k1, &k2, &k3, &k4, &k5, &b0, &b1, &b2, &adapt }) addAndMakeVisible (k);
        b0.onClick = [this] { style ({ -20, 2.5f, 20, 180, 100, 0 }); }; b1.onClick = [this] { style ({ -24, 4, 8, 120, 100, 0 }); }; b2.onClick = [this] { style ({ -28, 6, 15, 80, 85, 0 }); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~Editor() override { setLookAndFeel (nullptr); }
    void style (std::array<float, 6> v) { auto& q = proc.params; setParam (q, "thr", v[0]); setParam (q, "ratio", v[1]); setParam (q, "attack", v[2]); setParam (q, "release", v[3]); setParam (q, "mix", v[4]); setParam (q, "out", v[5]); }
    void paint (Graphics& g) override { paintFrame (g, "FireballComp", { "Squeeze", "Speed", "Output" }); }
    void resized() override { place (view, { &b0, &b1, &b2 }, { &k0, &k1, &k2, &k3, &k4, &k5 }); adapt.setBounds (110, 268, 132, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballComp::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballComp(); }
