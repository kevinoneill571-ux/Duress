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
    auto timeText = [] (double s) { return s < 0.001 ? String (roundToInt (s * 1e6)) + String::fromUTF8 (" \xc2\xb5s") : s < 1.0 ? String (s * 1000.0, s < 0.01 ? 2 : 1) + " ms" : String (s, 2) + " s"; };
    // Defaults are the "Drum Bus" preset: a little transient through, quick release, detector HP on
    knob ("input", "Input", 0.0f, 5.0f, dbText);
    knob ("attack", "Attack", 0.0f, 6.0f, [timeText] (float k) { return timeText (duress::attackSeconds (k)); });
    knob ("release", "Release", 0.5f, 3.5f, [timeText] (float k) { return timeText (duress::releaseSeconds (k)); });
    knob ("output", "Output", 0.0f, 5.0f, dbText);
    knob ("grit", "Grit", 0.0f, 0.0f, [] (float k) { return k <= 0.0f ? String ("Off") : String (k, 1); });
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "gritType", 1 }, "Grit Type", StringArray { "Drive", "Fuzz", "Crush" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));

    StringArray ratios;
    for (auto& r : duress::kRatios) ratios.add (r.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "ratio", 1 }, "Ratio", ratios, 3));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "detHp", 1 }, "Detector HP", true));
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
    p.grit = v ("grit");
    p.gritType = (int) v ("gritType");
    p.mix = v ("mix");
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

// ---------------------------------------------------------------- drum presets
namespace
{
struct Preset
{
    const char* name;
    float input, attack, release, output; int ratio; bool detHp, detBand, link; int dist; bool audioHp; float grit; int gritType; float mix;
};
// ratio: 0 1:1, 1 2:1, 2 3:1, 3 4:1, 4 6:1, 5 10:1, 6 20:1, 7 NUKE, 8 BRIT · dist: 0 off, 1 Dist 2, 2 Dist 3
// grit type: 0 DRIVE, 1 FUZZ, 2 CRUSH
const Preset kPresets[] = {
    { "Drum Bus",          5.0f, 6.0f, 3.5f, 5.0f, 3, true,  false, true, 0, false, 0.0f, 0, 100.0f },
    { "Kick Punch",        6.0f, 7.0f, 2.5f, 4.5f, 4, false, false, true, 1, false, 2.5f, 0, 100.0f },
    { "Snare Crack",       6.5f, 6.5f, 3.0f, 4.5f, 3, true,  false, true, 2, false, 4.0f, 0, 100.0f },
    { "Room Smash",        8.5f, 1.0f, 2.0f, 3.5f, 7, true,  false, true, 2, false, 4.0f, 1, 100.0f },
    { "Parallel Smash",    8.0f, 3.0f, 2.5f, 5.5f, 6, true,  false, true, 1, false, 5.0f, 0, 40.0f },
    { "Overheads Tame",    5.5f, 4.0f, 4.0f, 5.0f, 2, true,  true,  true, 0, false, 0.0f, 0, 100.0f },
    { "Brit Crush",        7.5f, 2.0f, 1.5f, 4.0f, 8, true,  false, true, 0, false, 3.0f, 1, 60.0f },
    { "Dirty Break",       7.0f, 5.0f, 2.0f, 4.5f, 5, true,  false, true, 2, true,  6.0f, 2, 100.0f },
};
} // namespace

int DuressProcessor::getNumPrograms() { return (int) std::size (kPresets); }
const juce::String DuressProcessor::getProgramName (int i) { return juce::isPositiveAndBelow (i, getNumPrograms()) ? kPresets[i].name : ""; }

void DuressProcessor::setCurrentProgram (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPrograms())) return;
    currentProgram = i;
    presetShown = i;
    const auto& p = kPresets[i];
    auto set = [this] (const char* id, float plain)
    {
        auto* prm = apvts.getParameter (id);
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    };
    set ("input", p.input); set ("attack", p.attack); set ("release", p.release); set ("output", p.output);
    set ("ratio", (float) p.ratio); set ("detHp", p.detHp); set ("detBand", p.detBand); set ("link", p.link);
    set ("dist", (float) p.dist); set ("audioHp", p.audioHp); set ("grit", p.grit); set ("gritType", (float) p.gritType); set ("mix", p.mix);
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
