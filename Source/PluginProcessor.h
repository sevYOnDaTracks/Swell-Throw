#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Licence/SwellLicence.h"
#include "ThrowEngine.h"
#include <map>

namespace ParamID
{
    static constexpr const char* mode   = "mode";
    static constexpr const char* size   = "size";
    static constexpr const char* time   = "time";
    static constexpr const char* decay  = "decay";
    static constexpr const char* tone   = "tone";
    static constexpr const char* mix    = "mix";
    static constexpr const char* delayMix  = "delaymix";
    static constexpr const char* reverbMix = "reverbmix";
    static constexpr const char* duck   = "duck";
    static constexpr const char* gap    = "gap";
    static constexpr const char* width  = "width";
    static constexpr const char* rise   = "rise";
    static constexpr const char* output = "output";
    static constexpr const char* throwOnly = "throwonly";
}

#ifndef SWELL_VERSION
 #define SWELL_VERSION "1.0.0"
#endif

// Swell Throw : on capture une voix (ou on dépose un sample), le plugin trouve le dernier mot de chaque phrase,
// l'envoie dans une reverb, un delay ou les deux, et on glisse le clip « voix + throw » dans la playlist.
// Le son qui traverse le plugin n'est pas modifié.
class ThrowAudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    juce::SharedResourcePointer<swell::Licence> licence;

    ThrowAudioProcessor();
    ~ThrowAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Swell Throw"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Les presets d'usine sont aussi visibles comme « programmes » dans le DAW.
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    // --- Presets : d'usine, puis ceux de l'utilisateur (Music/Swell Throw/Presets).
    // Un preset ne change que les réglages du son : jamais la voix capturée ni les mots choisis.
    struct Preset { juce::String name; bool factory = true; juce::File file; };
    std::vector<Preset> getPresets() const;
    bool loadPreset (int index);
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (int index);
    juce::String getPresetName() const;
    bool isPresetModified() const;
    static juce::File getPresetFolder();
    static const juce::StringArray& presetParamIds();

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    double getHostBpm() const { return hostBpm.load(); }
    int getMode() const { return (int) pMode->load(); }

    // --- Capture ---
    enum class CaptureState { idle = 0, armed, recording };
    void toggleCapture();
    CaptureState getCaptureState() const { return (CaptureState) captureState.load(); }
    float getCaptureSeconds() const;

    // --- Rendu du clip ---
    void renderFromFile (const juce::File& f);
    void renderFromBuffer (const juce::AudioBuffer<float>& src, double sr, const juce::String& name);
    ThrowEngine::Settings currentSettings() const;

    struct RenderInfo
    {
        juce::File file;
        std::vector<float> peaks;                        // le clip, (min, max) par colonne
        std::vector<std::pair<float, float>> regions;    // throws dans le clip (fractions)
        std::vector<float> sourcePeaks;                  // toute la voix capturée
        std::vector<std::pair<float, float>> words;      // début / fin de chaque mot (fractions de la voix)
        std::vector<int> wordPhrase;                     // phrase de chaque mot
        std::vector<int> thrown;                         // mots envoyés dans le throw
        juce::String status;
        bool busy = false;
    };
    RenderInfo getRenderInfo() const;
    int getRenderVersion() const { return renderVersion.load(); }
    static juce::File getRenderFolder();
    void markDragged();

    // --- Choix des mots (clic sur la voix) : on l'ajoute ou on le retire du throw, et on l'entend seul ---
    void toggleWord (int index);
    void resetWords();          // revient au dernier mot de chaque phrase
    bool hasCustomWords() const { return customWords; }
    void playWord (int index);
    bool isWordPlaying() const { return previewPlaying.load() && previewIsWord.load(); }

    // --- Pré-écoute ---
    void togglePreview();
    void stopPreview()            { previewPlaying.store (false); }
    bool isPreviewPlaying() const { return previewPlaying.load(); }
    float getPreviewProgress() const;

    // --- Banc de test ---
    void finishCaptureNow() { finishCapture(); }
    bool waitForRender (int timeoutMs);
    ThrowEngine::Result getLastResult() const;

private:
    void finishCapture();
    void setRenderStatus (const juce::String& s, bool busy);
    void timerCallback() override;
    juce::String renderKey() const;
    void buildPreview (const juce::AudioBuffer<float>& clip, double sr);
    void applyPresetValues (const std::map<juce::String, float>& values, const juce::String& name);
    std::map<juce::String, float> currentPresetValues() const;

    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pSize = nullptr;
    std::atomic<float>* pTime = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pDelayMix = nullptr;
    std::atomic<float>* pReverbMix = nullptr;
    std::atomic<float>* pDuck = nullptr;
    std::atomic<float>* pGap = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pRise = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pThrowOnly = nullptr;
    std::map<juce::String, float> loadedPresetValues;

    // mots de la voix courante et mots choisis (thread des messages)
    std::vector<ThrowEngine::Word> lastWords;
    std::vector<int> chosenWords;
    bool customWords = false;

    double currentSampleRate = 44100.0;
    std::atomic<double> hostBpm { 120.0 };

    // Capture
    juce::AudioBuffer<float> captureBuffer;
    std::atomic<int>  captureState { 0 };
    std::atomic<int>  captureWrite { 0 };
    std::atomic<bool> captureDone { false };
    std::atomic<bool> captureStopRequest { false };
    bool hostWasPlaying = false;
    static constexpr double maxCaptureSeconds = 60.0;

    // Rendu
    mutable juce::CriticalSection renderLock;
    RenderInfo renderInfo;
    ThrowEngine::Result lastResult;
    std::atomic<int> renderVersion { 0 };
    std::atomic<int> jobsRunning { 0 };
    std::shared_ptr<juce::AudioBuffer<float>> lastSource;
    double       lastSourceRate = 44100.0;
    juce::String lastSourceName;
    juce::File   lastSourceFile;
    juce::String lastRenderedKey;
    bool         lastFileDragged = false;
    juce::String pendingRenderKey;
    int          renderKeyTicks = 0;

    JUCE_DECLARE_WEAK_REFERENCEABLE (ThrowAudioProcessor)

    // Pré-écoute
    juce::SpinLock previewLock;
    juce::AudioBuffer<float> previewBuffer;
    int previewPos = 0;
    std::atomic<int>  previewLength { 0 };
    std::atomic<int>  previewPosAtomic { 0 };
    std::atomic<bool> previewPlaying { false };
    std::atomic<bool> previewIsWord { false };
    juce::AudioBuffer<float> clipPreview;

    juce::ThreadPool renderPool { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Swell Throw render") };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThrowAudioProcessor)
};
