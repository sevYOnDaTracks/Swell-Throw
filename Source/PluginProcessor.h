#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ThrowEngine.h"
#include "Licence/SwellLicence.h"

namespace swellthrow
{
struct Preset
{
    const char* name;
    int mode;                                // 0 Reverb, 1 Delay, 2 Les deux
    float sens, tone, size, decay, mix;      // en % sauf tone (-10..10)
    bool reverse, pingPong;
};

class Processor final : public juce::AudioProcessor
{
public:
    Processor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Swell Throw"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static const std::vector<Preset>& presets();

    juce::AudioProcessorValueTreeState params;
    juce::SharedResourcePointer<swell::Licence> licence;

    Settings currentSettings() const;
    ThrowEngine& getEngine() noexcept { return engine; }
    bool audioIsRunning() const noexcept { return juce::Time::getMillisecondCounter() - lastBlockMs.load() < 250u; }
    double hostBpm() const noexcept { return bpm.load(); }
    int editorWidth = 960; // taille de fenêtre retenue avec le projet

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();

    ThrowEngine engine;
    int currentPreset = 0;
    std::atomic<juce::uint32> lastBlockMs { 0 };
    std::atomic<double> bpm { 120.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace swellthrow
