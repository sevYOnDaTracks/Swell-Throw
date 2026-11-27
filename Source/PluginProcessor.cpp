#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace swellthrow
{
using namespace juce;

const std::vector<Preset>& Processor::presets()
{
    // mode, sensibilité, ton, taille/temps, durée/répétitions, mix, reverse, ping-pong
    static const std::vector<Preset> list {
        { "Fin de couplet",       2, 45,  1.0f, 62,  58, 70, false, true },
        { "Écho rap 1/8",         1, 30, -2.0f, 25,  40, 60, false, true },
        { "Grande salle",         0, 50,  2.0f, 85,  75, 65, false, true },
        { "Afro ping-pong",       1, 35,  0.0f, 45,  62, 55, false, true },
        { "Trap 1/4",             1, 30, -1.0f, 55,  50, 55, false, false },
        { "Petite pièce",         0, 35,  0.0f, 20,  25, 55, false, true },
        { "Fantôme",              0, 60, -3.0f, 95,  92, 80, true,  true },
        { "Cathédrale sombre",    2, 55, -5.0f, 98, 100, 75, false, true },
    };
    return list;
}

AudioProcessorValueTreeState::ParameterLayout Processor::layout()
{
    auto pct = [] (const char* id, const String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                                                      AudioParameterFloatAttributes().withLabel ("%")
                                                          .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; }));
    };
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Reverb", "Delay", "Les deux" }, 2));
    l.add (pct ("sens", String::fromUTF8 ("Sensibilité"), 45.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Ton", NormalisableRange<float> (-10.0f, 10.0f, 0.1f), 1.0f));
    l.add (pct ("size", "Taille / Temps", 62.0f));
    l.add (pct ("decay", String::fromUTF8 ("Durée / Répétitions"), 58.0f));
    l.add (pct ("mix", "Mix", 70.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "trigger", 1 }, String::fromUTF8 ("Déclenche"),
                                                   StringArray { "Chaque phrase", "1 phrase sur 2", "Phrases longues" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "reverse", 1 }, "Reverse", StringArray { "Non", "Oui" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "stereo", 1 }, String::fromUTF8 ("Stéréo"), StringArray { "Ping-pong", "Centre" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Sortie", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    return l;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "SwellThrow", layout())
{
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet() == out;
}

void Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    setLatencySamples (0);
}

Settings Processor::currentSettings() const
{
    auto v = [this] (const char* id) { return params.getRawParameterValue (id)->load(); };
    Settings s;
    s.mode = (int) v ("mode");
    s.sens = v ("sens") * 0.01f;
    s.tone = v ("tone") * 0.1f;
    s.size = v ("size") * 0.01f;
    s.decay = v ("decay") * 0.01f;
    s.mix = v ("mix") * 0.01f;
    s.trigger = (int) v ("trigger");
    s.reverse = v ("reverse") > 0.5f;
    s.pingPong = v ("stereo") < 0.5f;
    s.outputDb = v ("output");
    s.bpm = bpm.load();
    return s;
}

void Processor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
    lastBlockMs.store (Time::getMillisecondCounter());

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                if (*b > 20.0) bpm.store (*b);

    if (! licence->isUnlocked()) { buffer.clear(); return; }
    engine.process (buffer, currentSettings());
}

int Processor::getNumPrograms() { return (int) presets().size(); }
const String Processor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String::fromUTF8 (presets()[(size_t) i].name) : String(); }

void Processor::setCurrentProgram (int i)
{
    if (! isPositiveAndBelow (i, getNumPrograms())) return;
    currentPreset = i;
    const auto& p = presets()[(size_t) i];
    auto set = [this] (const char* id, float v)
    {
        auto* prm = params.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    set ("mode", (float) p.mode); set ("sens", p.sens); set ("tone", p.tone); set ("size", p.size);
    set ("decay", p.decay); set ("mix", p.mix); set ("reverse", p.reverse ? 1.0f : 0.0f); set ("stereo", p.pingPong ? 0.0f : 1.0f);
}

void Processor::getStateInformation (MemoryBlock& dest)
{
    auto state = params.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    state.setProperty ("uiWidth", editorWidth, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (params.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            currentPreset = jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("preset", 0));
            editorWidth = (int) tree.getProperty ("uiWidth", 960);
            params.replaceState (tree);
        }
}

AudioProcessorEditor* Processor::createEditor()
{
    return swell::LicenceGuard::attach (new Editor (*this));
}
} // namespace swellthrow

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new swellthrow::Processor(); }
