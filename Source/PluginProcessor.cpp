#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout DuressProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;
    auto knob = [&] (const char* id, const char* name, float lo, float def, std::function<String (float)> text)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, 10.0f, 0.01f), def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    };
    auto dbText = [] (float k) { return k <= 0.0f ? String ("-inf dB") : String (duress::knobToDb (k), 1) + " dB"; };
    auto timeText = [] (double s) { return s < 0.001 ? String (s * 1e6, 0) + " us" : s < 1.0 ? String (s * 1000.0, s < 0.01 ? 2 : 1) + " ms" : String (s, 2) + " s"; };
    knob ("input", "Input", 0.0f, 5.0f, dbText);
    knob ("attack", "Attack", 0.0f, 5.0f, [timeText] (float k) { return timeText (duress::attackSeconds (k)); });
    knob ("release", "Release", 0.5f, 5.0f, [timeText] (float k) { return timeText (duress::releaseSeconds (k)); });
    knob ("output", "Output", 0.0f, 5.0f, dbText);

    StringArray ratios;
    for (auto& r : duress::kRatios) ratios.add (r.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "ratio", 1 }, "Ratio", ratios, 3));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "detHp", 1 }, "Detector HP", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "detBand", 1 }, "Detector Band", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Stereo Link", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "dist", 1 }, "Distortion", StringArray { "Off", "Dist 2", "Dist 3" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "audioHp", 1 }, "Audio HP", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "active", 1 }, "In", true));
    return l;
}

DuressProcessor::DuressProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DURESS", createLayout())
{
}

bool DuressProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

duress::Params DuressProcessor::readParams() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    duress::Params p;
    p.input = v ("input"); p.attack = v ("attack"); p.release = v ("release"); p.output = v ("output");
    p.ratio = (int) v ("ratio");
    p.detHp = v ("detHp") > 0.5f; p.detBand = v ("detBand") > 0.5f; p.link = v ("link") > 0.5f;
    const int d = (int) v ("dist");
    p.dist = d == 1 ? 2 : d == 2 ? 3 : 0;
    p.audioHp = v ("audioHp") > 0.5f;
    p.active = v ("active") > 0.5f;
    return p;
}

void DuressProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    engine.setParams (readParams());
    engine.reset();
    setLatencySamples (engine.latency());
}

void DuressProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());
    engine.setParams (readParams());
    engine.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    const float g = engine.takeMeter();
    float cur = meterGr.load();
    while (g > cur && ! meterGr.compare_exchange_weak (cur, g)) {}
}

juce::AudioProcessorEditor* DuressProcessor::createEditor() { return new DuressEditor (*this); }

void DuressProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DuressProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DuressProcessor(); }
