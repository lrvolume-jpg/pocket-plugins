// Runs a finished plugin the way a host does, in every channel setup, and draws its window.
#include "../Common/Ui.h"
#include <iostream>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
struct Head : juce::AudioPlayHead { double ppq = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (120.0); p.setPpqPosition (ppq); p.setIsPlaying (true); return p; } };
int main()
{
    juce::ScopedJuceInitialiser_GUI gui; std::unique_ptr<juce::AudioProcessor> p (createPluginFilter()); Head h; p->setPlayHead (&h); const auto name = p->getName();
    std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditorAndMakeActive()); bool ok = true; const bool master = name == "FireballMaster"; const bool hasSide = p->getBusCount (true) > 1;
    auto shot = [&] (juce::String file) { auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f); auto f = juce::File::getCurrentWorkingDirectory().getChildFile (file); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o); };
    for (auto lay : { std::array { 1, 0, 1 }, { 2, 0, 2 }, { 1, 0, 2 }, { 1, 1, 1 }, { 2, 2, 2 }, { 1, 1, 2 }, { 1, 2, 2 } })
    {
        if (! hasSide && lay[1] > 0) continue;
        juce::AudioProcessor::BusesLayout l; auto set = [] (int n) { return n == 0 ? juce::AudioChannelSet::disabled() : juce::AudioChannelSet::canonicalChannelSet (n); };
        l.inputBuses.add (set (lay[0])); if (hasSide) l.inputBuses.add (set (lay[1])); l.outputBuses.add (set (lay[2])); bool good = p->setBusesLayout (l);
        p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512);
        const int ins = lay[0], total = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()); juce::AudioBuffer<float> b (total, 512); juce::MidiBuffer m; juce::Random r (5); if (lay[0] == 1 && lay[2] == 2) dynamic_cast<ui::Ticker*> (e.get())->demo(); float leak = 0, pk = 0; double t = 0;
        for (int pass = 0; pass < 2; ++pass) for (int n = 0; n < (pass && master ? 3600 : 700); ++n)
        {
            const int len = n % 5 == 4 ? 211 : 512; b.setSize (total, len, false, false, true);
            for (int i = 0; i < len; ++i, t += 1 / 48000.0)
            {
                auto sing = [&] (double f0, double at, double on) { double v = 0; const double w = std::fmod (t + at, 0.5); if (w < on) for (int k = 1; k < 30; ++k) v += std::sin (6.283185 * f0 * k * t + k * k) / k / (1 + std::pow ((k * f0 - 700) / 900, 2)); return v * std::sin (3.14159 * juce::jmin (1.0, w / on)); };
                const float v = pass ? (float) (0.12 * sing (247, 0, 0.3)) : 0.0f, s = (float) (0.2 * (std::fmod (t, 4.0) < 2.4 ? sing (185, 0.2, 0.4) : 0) + 0.004 * (r.nextFloat() - 0.5));
                for (int c = 0; c < ins; ++c) b.setSample (c, i, v);
                for (int c = 0; c < lay[1]; ++c) b.setSample (ins + c, i, s);
            }
            if (pass && n % 97 == 96) p->processBlockBypassed (b, m); else p->processBlock (b, m);
            h.ppq += len / 48000.0 * 2; for (int c = 0; c < lay[2]; ++c) (pass ? pk : leak) = juce::jmax (pass ? pk : leak, b.getMagnitude (c, 0, len));
            if (master && pass && n == 900 && lay[0] == 1 && lay[2] == 2) shot (name + "-listening.png");
            if (n % 2 == 0) dynamic_cast<ui::Ticker*> (e.get())->tick();
        }
        good &= leak < 1e-6f && pk > 0.02f && pk < 1.3f; ok &= good;
        std::cout << name << " " << lay[0] << "+" << lay[1] << " in, " << lay[2] << " out: leak " << leak << ", peak " << pk << (good ? " ok\n" : " BAD\n");
        if (lay == std::array { 2, 0, 2 }) shot (name + "-alone.png");
        if (lay == std::array { 1, hasSide ? 2 : 0, 2 }) shot (name + ".png");
    }
    if (master) { const float g = p->getParameters()[1]->getValue() * 39 - 15; std::cout << "learned loudness knob: " << g << " dB\n"; ok &= g > 5; }
    juce::MemoryBlock st; auto* q = p->getParameters()[0]; q->setValueNotifyingHost (1.0f); p->getStateInformation (st); q->setValueNotifyingHost (0.0f); p->setStateInformation (st.getData(), (int) st.getSize()); ok &= q->getValue() > 0.99f;
    std::cout << name << " latency " << p->getLatencySamples() << (ok ? " PASS\n" : " FAIL\n"); p->editorBeingDeleted (e.get()); return ! ok;
}
