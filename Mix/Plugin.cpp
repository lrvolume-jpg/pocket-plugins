#include "Plugin.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto knob = [&] (const char* id, const char* name, float lo, float hi, float step, float d, const char* unit)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), d,
          AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([step] (float v, int) { return step < 1 ? String (v, 1) : String (roundToInt (v)); }))); };
    knob ("crisp", "Crisp", 0, 100, 1, 55, "%");
    knob ("soften", "Soften S", 0, 100, 1, 50, "%");
    knob ("steady", "Steady", 0, 100, 1, 60, "%");
    knob ("space", "Space", 0, 100, 1, 15, "%");
    knob ("blend", "Blend", 0, 100, 1, 60, "%");
    knob ("place", "Placement", -6, 6, 0.1f, 0, "dB");
    return l;
}

FireballMix::FireballMix()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                       .withInput ("Beat", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo())),
      params (*this, nullptr, "FireballMix", layout())
{
    auto g = [this] (const char* id) { return params.getRawParameterValue (id); };
    pCrisp = g ("crisp"); pSoften = g ("soften"); pSteady = g ("steady"); pSpace = g ("space"); pBlend = g ("blend"); pPlace = g ("place");
}

pm::Settings FireballMix::settings() const
{
    return { *pCrisp * 0.01f, *pSoften * 0.01f, *pSteady * 0.01f, *pSpace * 0.01f, *pBlend * 0.01f, *pPlace };
}

void FireballMix::prepareToPlay (double sr, int block)
{
    engine.prepare (sr);
    beat.assign ((size_t) juce::jmax (64, block), 0.0f);
    setLatencySamples (pm::Engine::latencyFor (sr));
}

bool FireballMix::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (! ((in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo))) return false;
    if (l.inputBuses.size() < 2) return true;
    const auto side = l.getChannelSet (true, 1);
    return side.isDisabled() || side == mono || side == stereo;
}

void FireballMix::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)         { run (b, false); }
void FireballMix::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, true); }

void FireballMix::run (juce::AudioBuffer<float>& b, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
    if (beat.empty()) return;
    const auto s = settings();
    const int ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
    const int side = getBusCount (true) > 1 ? getChannelCountOfBus (true, 1) : 0;

    for (int at = 0; at < b.getNumSamples();)
    {
        const int n = juce::jmin ((int) beat.size(), b.getNumSamples() - at);
        // Take the beat out first: hosts may share its channel with our output.
        std::fill (beat.begin(), beat.end(), 0.0f);
        for (int c = 0; c < side; ++c)
            juce::FloatVectorOperations::addWithMultiply (beat.data(), b.getReadPointer (getChannelIndexInProcessBlockBuffer (true, 1, c), at), 1.0f / (float) side, n);
        if (ins == 1 && outs == 2) b.copyFrom (1, at, b, 0, at, n);

        float* io[2] { b.getWritePointer (0, at), outs > 1 ? b.getWritePointer (1, at) : nullptr };
        const float* bt[1] { beat.data() };
        if (bypassed) engine.bypass (io, outs, n);
        else          engine.process (io, outs, bt, side > 0 ? 1 : 0, n, s);

        const auto w = fifo.write (n);
        int j = 0;
        w.forEach ([&] (int k) { fifoVocal[(size_t) k] = outs > 1 ? 0.5f * (io[0][j] + io[1][j]) : io[0][j]; fifoBeat[(size_t) k] = beat[(size_t) j]; ++j; });
        at += n;
    }
}

void FireballMix::getStateInformation (juce::MemoryBlock& m)
{
    if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, m);
}
void FireballMix::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n))
        if (xml->hasTagName (params.state.getType())) params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballMix(); }
