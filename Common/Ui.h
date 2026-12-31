#pragma once
// Look and controls shared by all the Pocket plugins.
#include <juce_audio_utils/juce_audio_utils.h>

namespace ui
{
using namespace juce;
const Colour paper { 0xfff3efe6 }, ink { 0xff24211d }, faint { 0xffd9d2c3 }, soft { 0xff6f685c }, screen { 0xff1d2a26 },
             line { 0xff33443e }, beatCol { 0xff5f8576 }, quiet { 0xff9db0a8 }, tuned { 0xffffb545 }, accent { 0xffc8432b };

// Lets the tests advance the display without a running message loop.
struct Ticker { virtual ~Ticker() = default; virtual void tick() = 0; virtual void demo() {} };

inline Font face (float h, bool bold = false)
{
   #if JUCE_MAC
    return Font (FontOptions ("Avenir Next", bold ? "Demi Bold" : "Medium", h));
   #else
    return Font (FontOptions (h, bold ? Font::bold : Font::plain));
   #endif
}

struct Look : LookAndFeel_V4
{
    Look()
    {
        setColour (ComboBox::backgroundColourId, Colours::white.withAlpha (0.6f)); setColour (ComboBox::textColourId, ink);
        setColour (ComboBox::outlineColourId, faint); setColour (ComboBox::arrowColourId, soft);
        setColour (PopupMenu::backgroundColourId, paper); setColour (PopupMenu::textColourId, ink);
        setColour (PopupMenu::highlightedBackgroundColourId, accent); setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Label::textColourId, ink); setColour (TextButton::buttonColourId, paper);
        setColour (TextButton::textColourOffId, ink); setColour (ComboBox::buttonColourId, faint);
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, Colours::white); setColour (TextEditor::highlightColourId, tuned);
        setColour (CaretComponent::caretColourId, ink);
    }
    Font getComboBoxFont (ComboBox&) override { return face (15); }
    Font getPopupMenuFont() override { return face (15); }
    Font getLabelFont (Label&) override { return face (14); }
    Font getTextButtonFont (TextButton&, int) override { return face (14, true); }
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        auto r = Rectangle<int> (x, y, w, h).toFloat().withSizeKeepingCentre ((float) jmin (w, h) - 6, (float) jmin (w, h) - 6);
        const auto c = r.getCentre(); const float rad = r.getWidth() / 2, a = a0 + pos * (a1 - a0);
        const float zero = a0 + (float) s.valueToProportionOfLength (jlimit (s.getMinimum(), s.getMaximum(), 0.0)) * (a1 - a0);
        Path track, val; track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true); val.addCentredArc (c.x, c.y, rad, rad, 0, jmin (zero, a), jmax (zero, a), true);
        g.setColour (faint); g.strokePath (track, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (accent); g.strokePath (val, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (ink); g.fillEllipse (r.reduced (8));
        g.setColour (paper); g.drawLine (Line<float> (c.getPointOnCircumference (rad - 22, a), c.getPointOnCircumference (rad - 12, a)), 3);
    }
    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1);
        g.setColour (down ? faint : over ? Colours::white : Colours::white.withAlpha (0.6f)); g.fillRoundedRectangle (r, 5);
        g.setColour (faint.darker (0.1f)); g.drawRoundedRectangle (r, 5, 1);
    }
};

struct Knob : Component
{
    Slider s { Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow }; Label l; AudioProcessorValueTreeState::SliderAttachment a;
    Knob (AudioProcessorValueTreeState& v, const char* id, const char* text, const char* unit, const char* tip) : a (v, id, s)
    {
        s.setColour (Slider::textBoxTextColourId, ink); s.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); s.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        s.setTextValueSuffix (String (" ") + unit); s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 18); s.setTooltip (tip);
        s.setDoubleClickReturnValue (true, v.getParameterRange (id).convertFrom0to1 (v.getParameter (id)->getDefaultValue()));
        s.updateText();
        l.setText (text, dontSendNotification); l.setJustificationType (Justification::centred); addAndMakeVisible (s); addAndMakeVisible (l);
    }
    void resized() override { auto r = getLocalBounds(); l.setBounds (r.removeFromTop (20)); s.setBounds (r); }
};

struct Choice : ComboBox
{
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> a;
    Choice (AudioProcessorValueTreeState& v, const char* id, const char* title)
    { addItemList (dynamic_cast<AudioParameterChoice*> (v.getParameter (id))->choices, 1); setTitle (title); a = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (v, id, *this); }
};

inline void setParam (AudioProcessorValueTreeState& v, const char* id, float x)
{ auto* q = v.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (x)); q->endChangeGesture(); }

inline String dbText (float v) { return (v > 0.05f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; }

// Title, preset buttons, display on top and three groups of two knobs.
inline void paintFrame (Graphics& g, const char* title, std::initializer_list<const char*> groups)
{
    g.fillAll (paper);
    g.setColour (ink); g.setFont (face (22, true)); g.drawText (title, 20, 12, 200, 32, Justification::centredLeft);
    int x = 20;
    for (auto* t : groups)
    {
        g.setColour (ink); g.setFont (face (16, true)); g.drawText (t, x, 268, 200, 28, Justification::centredLeft);
        if (x > 20) { g.setColour (faint); g.fillRect (x - 14, 268, 1, 182); }
        x += 246;
    }
}
inline void place (Component& view, std::array<Component*, 3> presets, std::array<Component*, 6> knobs)
{
    view.setBounds (0, 56, 760, 196);
    for (int i = 0; i < 3; ++i) presets[(size_t) i]->setBounds (482 + i * 88, 14, 82, 28);
    for (int i = 0; i < 6; ++i) knobs[(size_t) i]->setBounds (20 + (i / 2) * 246 + (i % 2) * 114, 312, 108, 138);
}
} // namespace ui
