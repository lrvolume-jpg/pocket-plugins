#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballMaster : FireBase, Timer
{
    pf::Engine engine; double lastPpq = 0; bool wasPlaying = false;
    static constexpr float targets[] { -14, -11, -9 };
    static String bandId (size_t b) { return "band" + String (b + 1); }
    static Layout layout()
    {
        Layout l;
        choice (l, "target", "Target", { "Streaming -14", "Balanced -11", "Loud -9" }, 1);
        knob (l, "gain", "Loudness", -15, 24, 0.1f, 0, "dB"); knob (l, "glue", "Glue", 0, 100, 1, 45, "%");
        knob (l, "balance", "Balance", 0, 100, 1, 60, "%"); knob (l, "bright", "Brightness", -4, 4, 0.1f, 0, "dB");
        knob (l, "warmth", "Warmth", 0, 100, 1, 20, "%"); knob (l, "width", "Width", 0, 150, 1, 100, "%");
        for (size_t b = 0; b < pf::kBands; ++b) knob (l, bandId (b).toRawUTF8(), ("Learned " + String (pf::Engine::hz (b)) + " Hz").toRawUTF8(), -3, 3, 0.1f, 0, "dB");
        return l;
    }
    FireballMaster() : FireBase ("FireballMaster", nullptr, layout())
    { for (size_t b = 0; b < pf::kBands; ++b) bands[b] = params.getRawParameterValue (bandId (b)); startTimerHz (20); }

    void prepareEngine (double sr) override { engine.prepare (sr); setLatencySamples (pf::Engine::latencyFor (sr)); }
    void reset() override { engine.reset(); }
    float target() const { return targets[jlimit (0, 2, (int) value ("target"))]; }

    void render (float* const* io, int ch, const float*, int n) override
    {
        if (auto* h = getPlayHead()) if (auto p = h->getPosition())
        {
            const double ppq = p->getPpqPosition().orFallback (0.0); const bool on = p->getIsPlaying();
            if (on && (! wasPlaying || ppq < lastPpq - 0.01)) engine.songRestarted();
            wasPlaying = on; lastPpq = ppq;
        }
        pf::Settings s; s.glue = value ("glue") * 0.01f; s.balance = value ("balance") * 0.01f; s.bright = value ("bright"); s.warmth = value ("warmth") * 0.01f; s.width = value ("width") * 0.01f; s.targetLufs = target();
        const bool fresh = engine.learned; // use new values at once, before the knobs catch up
        s.gainDb = fresh ? engine.learnedGain.load() : value ("gain");
        for (size_t b = 0; b < pf::kBands; ++b) s.eqDb[b] = fresh ? engine.learnedEq[b].load() : bands[b]->load();
        engine.process (io, ch, n, s);
    }
    void renderBypassed (float* const* io, int ch, int n) override { engine.bypass (io, ch, n); }

    void timerCallback() override
    {
        if (! engine.learned) return;
        setParam (params, "gain", engine.learnedGain);
        for (size_t b = 0; b < pf::kBands; ++b) setParam (params, bandId (b).toRawUTF8(), engine.learnedEq[b]);
        params.state.setProperty ("heardFor", target(), nullptr);
        engine.learned = false;
    }
    bool heard() const { return params.state.hasProperty ("heardFor"); }
    bool stale() const { return heard() && std::abs ((float) params.state["heardFor"] - target()) > 0.1f; }
    AudioProcessorEditor* createEditor() override;
private:
    std::array<std::atomic<float>*, pf::kBands> bands {};
};

namespace
{
// The song's loudness over the last half minute, with the target as a line and limiting hanging from the top.
struct Meter : Component, Timer
{
    FireballMaster& proc; static constexpr int N = 260; std::array<float, N> loud {}, lim {}; int head = 0; std::function<void()> onTick;
    explicit Meter (FireballMaster& p) : proc (p) { loud.fill (-90); startTimerHz (10); setOpaque (true); }
    void timerCallback() override { loud[(size_t) head] = proc.engine.shownNow; lim[(size_t) head] = proc.engine.shownLimitDb; head = (head + 1) % N; if (onTick) onTick(); repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (screen); const auto b = getLocalBounds().toFloat().withTrimmedRight (130); const float w = b.getWidth() / N, H = b.getHeight();
        auto y = [&] (float l) { return jmap (jlimit (-36.0f, -4.0f, l), -36.0f, -4.0f, H, 12.0f); };
        for (int i = 0; i < N; ++i)
        {
            const size_t k = (size_t) ((head + i) % N); const float x = (float) i * w, t = y (loud[k]);
            g.setColour (beatCol); g.fillRect (x, t, w - 0.6f, H - t);
            g.setColour (accent.brighter (0.2f)); g.fillRect (x, 0.0f, w - 0.6f, jlimit (0.0f, H * 0.4f, -lim[k] * 6));
        }
        const float ty = y (proc.target()); g.setColour (tuned); g.fillRect (0.0f, ty - 1, b.getWidth(), 2.0f);
        g.setFont (face (12)); g.drawText ("Target " + String (roundToInt (proc.target())) + " LUFS", 12, (int) ty - 20, 140, 16, Justification::centredLeft);

        const bool on = proc.engine.listening;
        const String msg = on ? "Listening. Keep the loudest part playing." : ! proc.heard() ? "Press Listen, then play the loudest part of the song." : proc.stale() ? "Target changed. Press Listen again." : String();
        if (msg.isNotEmpty())
        {
            auto box = Rectangle<float> (380, 44).withCentre ({ b.getCentreX(), H - 46 }); g.setColour (night.withAlpha (0.94f)); g.fillRoundedRectangle (box, 6);
            if (on) { g.setColour (tuned); g.fillRect (box.getX() + 12, box.getBottom() - 9, (box.getWidth() - 24) * jlimit (0.0f, 1.0f, proc.engine.progress.load()), 3.0f); }
            g.setColour (Colours::white); g.setFont (face (14)); g.drawText (msg, on ? box.withTrimmedBottom (8) : box, Justification::centred);
        }
        auto side = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        auto row = [&] (const char* n, String v, Colour c) { auto r = side.removeFromTop (46); g.setColour (quiet); g.setFont (face (12)); g.drawText (n, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (v, r.removeFromTop (24), Justification::centredLeft); };
        auto lufs = [] (float v) { return v < -60 ? String ("--") : String (v, 1) + " LUFS"; };
        row ("Now", lufs (proc.engine.shownNow), tuned); row ("Whole song", lufs (proc.engine.shownSong), Colours::white); row ("Limiting", dbText (proc.engine.shownLimitDb), quiet);
    }
};
struct MasterEditor : AudioProcessorEditor, Ticker
{
    FireballMaster& proc; Look look; Meter view; TooltipWindow tips { this };
    Knob gain { proc.params, "gain", "Loudness", "dB", "Set by Listen. Turn it by hand if you want more or less." }, glue { proc.params, "glue", "Glue", "%", "Gently holds the song together." };
    Knob balance { proc.params, "balance", "Balance", "%", "How much of the learned tone correction to use." }, bright { proc.params, "bright", "Brightness", "dB", "Left is darker, right is brighter." };
    Knob warmth { proc.params, "warmth", "Warmth", "%", "Adds a little body and colour." }, width { proc.params, "width", "Width", "%", "How wide the song is. Bass always stays in the middle." };
    Choice target { proc.params, "target", "Target" }; TextButton listen { "Listen" }, a { "Clean" }, b { "Warm" }, c { "Bright" };
    Genre genre { proc.params, { { { "glue", 45 }, { "bright", 0 }, { "warmth", 30 }, { "width", 100 } }, { { "glue", 45 }, { "bright", 0.6f }, { "warmth", 20 }, { "width", 105 } }, { { "glue", 35 }, { "bright", 0.5f }, { "warmth", 15 }, { "width", 105 } } } };
    explicit MasterEditor (FireballMaster& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &gain, &glue, &balance, &bright, &warmth, &width, &target, &listen, &a, &b, &c }) addAndMakeVisible (k);
        a.onClick = [this] { style (30, 0, 5); }; b.onClick = [this] { style (50, -0.8f, 55); }; c.onClick = [this] { style (45, 1.2f, 20); };
        listen.setTooltip ("Play the loudest part for about 20 seconds. Loudness and balance are set for you.");
        listen.onClick = [this] { proc.engine.listening = ! proc.engine.listening; view.repaint(); };
        view.onTick = [this] { listen.setButtonText (proc.engine.listening ? "Stop" : "Listen"); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~MasterEditor() override { setLookAndFeel (nullptr); }
    void style (float g, float br, float w) { auto& q = proc.params; setParam (q, "glue", g); setParam (q, "bright", br); setParam (q, "warmth", w); }
    void paint (Graphics& g) override { paintFrame (g, "FireballMaster", { "Level", "Tone", "Finish" }); }
    void resized() override { place (view, { &a, &b, &c }, { &gain, &glue, &balance, &bright, &warmth, &width }); target.setBounds (90, 268, 152, 28); listen.setBounds (356, 14, 112, 28); }
    void tick() override { proc.timerCallback(); static int n = 0; if (++n % 4 == 0) view.timerCallback(); }
    void demo() override { proc.engine.listening = true; }
};
} // namespace

AudioProcessorEditor* FireballMaster::createEditor() { return new MasterEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballMaster(); }
