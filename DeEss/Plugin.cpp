#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballDeEss : FireBase
{
    ps::Engine engine;
    static Layout layout()
    {
        Layout l;
        knob (l, "amount", "Amount", 0, 100, 1, 60, "%"); knob (l, "range", "Max cut", 0, 18, 0.5f, 9, "dB");
        knob (l, "freq", "Frequency", 3000, 10000, 50, 5500, "Hz"); knob (l, "sense", "Sensitivity", 0, 100, 1, 50, "%");
        knob (l, "release", "Release", 10, 200, 1, 50, "ms"); knob (l, "mix", "Mix", 0, 100, 1, 100, "%");
        choice (l, "listen", "Listen", { "Voice", "Only the S" }, 0);
        return l;
    }
    FireballDeEss() : FireBase ("FireballDeEss", nullptr, layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override { engine.process (io, ch, n, { value ("amount") * 0.01f, value ("range"), value ("freq"), value ("sense") * 0.01f, value ("release"), value ("mix") * 0.01f, value ("listen") > 0.5f }); }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
struct View : Scroll, Timer
{
    FireballDeEss& proc; float hold = 0; explicit View (FireballDeEss& p) : proc (p) { bigName = "S turned down"; smallName = "Most so far"; startTimerHz (40); }
    void timerCallback() override { const float c = proc.engine.shownCutDb; hold = jmin (c, hold * 0.995f); big = dbText (c); small = dbText (hold); push (proc.engine.shownIn, proc.engine.shownTop, c); }
};
struct Editor : AudioProcessorEditor, Ticker
{
    FireballDeEss& proc; Look look; View view; TooltipWindow tips { this };
    Knob k0 { proc.params, "amount", "Amount", "%", "How strongly S sounds are turned down." };
    Knob k1 { proc.params, "range", "Max cut", "dB", "Never turns down more than this." };
    Knob k2 { proc.params, "freq", "Frequency", "Hz", "Where the sharp sound starts. Lower voices need lower values." };
    Knob k3 { proc.params, "sense", "Sensitivity", "%", "How easily a sound counts as an S." };
    Knob k4 { proc.params, "release", "Release", "ms", "How fast the brightness comes back." };
    Knob k5 { proc.params, "mix", "Mix", "%", "Blend in the original." };
    Choice listen { proc.params, "listen", "Listen" };
    TextButton b0 { "Light" }, b1 { "Normal" }, b2 { "Strong" };
    Genre genre { proc.params, { { { "amount", 65 }, { "range", 9 }, { "freq", 6000 }, { "sense", 50 }, { "release", 45 }, { "mix", 100 } }, { { "amount", 60 }, { "range", 8 }, { "freq", 6500 }, { "sense", 50 }, { "release", 60 }, { "mix", 100 } }, { { "amount", 75 }, { "range", 11 }, { "freq", 6000 }, { "sense", 55 }, { "release", 40 }, { "mix", 100 } } } };
    explicit Editor (FireballDeEss& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &k0, &k1, &k2, &k3, &k4, &k5, &b0, &b1, &b2, &listen }) addAndMakeVisible (k);
        b0.onClick = [this] { style ({ 35, 5, 6500, 40, 60, 100 }); }; b1.onClick = [this] { style ({ 60, 9, 5500, 50, 50, 100 }); }; b2.onClick = [this] { style ({ 85, 14, 5000, 60, 50, 100 }); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~Editor() override { setLookAndFeel (nullptr); }
    void style (std::array<float, 6> v) { auto& q = proc.params; setParam (q, "amount", v[0]); setParam (q, "range", v[1]); setParam (q, "freq", v[2]); setParam (q, "sense", v[3]); setParam (q, "release", v[4]); setParam (q, "mix", v[5]); }
    void paint (Graphics& g) override { paintFrame (g, "FireballDeEss", { "Strength", "Target", "Feel" }); }
    void resized() override { place (view, { &b0, &b1, &b2 }, { &k0, &k1, &k2, &k3, &k4, &k5 }); listen.setBounds (350, 14, 120, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballDeEss::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballDeEss(); }
