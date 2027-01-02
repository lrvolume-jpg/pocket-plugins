#include "Plugin.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto choice = [&] (const char* id, const char* name, StringArray c, int d)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, d)); };
    auto knob = [&] (const char* id, const char* name, float lo, float hi, float d, const char* unit)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 1.0f), d,
          AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); }))); };
    choice ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    choice ("scale", "Scale", { "Chromatic", "Major", "Minor", "Harmonic minor", "Major pentatonic", "Minor pentatonic" }, 0);
    knob ("retune", "Retune time", 0, 200, 25, "ms");
    knob ("amount", "Amount", 0, 100, 100, "%");
    knob ("tighten", "Tighten", 0, 100, 0, "%");
    choice ("grid", "Grid", { "1/4", "1/8", "1/8 triplet", "1/16" }, 1);
    knob ("feel", "Feel", -40, 40, 0, "ms");
    knob ("polish", "Polish", 0, 100, 0, "%");
    knob ("echo", "Echo", 0, 100, 0, "%");
    return l;
}

FireballTune::FireballTune()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "FireballTune", layout())
{
    auto g = [this] (const char* id) { return params.getRawParameterValue (id); };
    pKey = g ("key"); pScale = g ("scale"); pRetune = g ("retune"); pAmount = g ("amount"); pTighten = g ("tighten");
    pGrid = g ("grid"); pFeel = g ("feel"); pPolish = g ("polish"); pEcho = g ("echo");
}

pt::Settings FireballTune::settings() const
{
    static constexpr double grids[] { 1.0, 0.5, 1.0 / 3.0, 0.25 };
    pt::Settings s;
    s.key = (int) *pKey; s.scale = (int) *pScale; s.retuneMs = *pRetune; s.amount = *pAmount * 0.01f;
    s.tighten = *pTighten * 0.01f; s.gridBeats = grids[juce::jlimit (0, 3, (int) *pGrid)]; s.feelMs = *pFeel;
    s.polish = *pPolish * 0.01f; s.echo = *pEcho * 0.01f;
    return s;
}

void FireballTune::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    wantedLatency = pt::Engine::latencyFor (sr, settings().tighten > 0.001f);
    setLatencySamples (wantedLatency);
}

bool FireballTune::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

void FireballTune::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)         { run (b, false); }
void FireballTune::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, true); }

void FireballTune::run (juce::AudioBuffer<float>& b, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    if (getTotalNumInputChannels() == 1 && getTotalNumOutputChannels() == 2)
        b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());

    pt::Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto v = pos->getBpm()) t.bpm = *v;
            if (auto v = pos->getPpqPosition()) { t.ppq = *v; t.playing = pos->getIsPlaying(); }
        }

    auto s = settings();
    const bool tightOn = s.tighten > 0.001f;
    if (bypassed)
    {
        // Keep the same delay so the track stays in time with the song.
        s.amount = s.polish = s.echo = 0;
        s.tighten = tightOn ? 0.0011f : 0.0f;
        t.playing = false;
    }
    const int l = pt::Engine::latencyFor (getSampleRate(), tightOn);
    if (wantedLatency.exchange (l) != l) triggerAsyncUpdate();
    engine.process (b.getArrayOfWritePointers(), getTotalNumOutputChannels(), b.getNumSamples(), s, t);
}

void FireballTune::getStateInformation (juce::MemoryBlock& m)
{
    if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, m);
}
void FireballTune::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n))
        if (xml->hasTagName (params.state.getType())) params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballTune(); }
