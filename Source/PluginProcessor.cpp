#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "SwellLang.h"

using swell::tr;

static juce::String fr (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

ThrowAudioProcessor::ThrowAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SwellThrow", createLayout())
{
    pMode   = apvts.getRawParameterValue (ParamID::mode);
    pSize   = apvts.getRawParameterValue (ParamID::size);
    pTime   = apvts.getRawParameterValue (ParamID::time);
    pDecay  = apvts.getRawParameterValue (ParamID::decay);
    pTone   = apvts.getRawParameterValue (ParamID::tone);
    pMix    = apvts.getRawParameterValue (ParamID::mix);
    pDelayMix  = apvts.getRawParameterValue (ParamID::delayMix);
    pReverbMix = apvts.getRawParameterValue (ParamID::reverbMix);
    pDuck   = apvts.getRawParameterValue (ParamID::duck);
    pGap    = apvts.getRawParameterValue (ParamID::gap);
    pWidth  = apvts.getRawParameterValue (ParamID::width);
    pRise   = apvts.getRawParameterValue (ParamID::rise);
    pOutput = apvts.getRawParameterValue (ParamID::output);
    pThrowOnly = apvts.getRawParameterValue (ParamID::throwOnly);
    startTimerHz (20);
}

ThrowAudioProcessor::~ThrowAudioProcessor()
{
    stopTimer();
    renderPool.removeAllJobs (false, 10000);
}

juce::AudioProcessorValueTreeState::ParameterLayout ThrowAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100)) + " %"; };
    auto unit = [] (const char* id, const String& name, float def, std::function<String (float, int)> text)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text)));
    };

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::mode, 1 }, tr ("Mode", "Mode", "Modo"),
                                                         tr ({ { "Reverb", "Reverb", "Reverb" }, { "Delay", "Delay", "Delay" }, { "Both", "Les deux", "Ambos" } }), 2));
    p.push_back (unit (ParamID::size, tr ("Size", "Taille", "Tamaño"), 0.6f, [] (float v, int) { return ThrowEngine::roomName (v); }));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::time, 1 }, tr ("Time", "Temps", "Tiempo"), ThrowEngine::timeNames(), 1));
    p.push_back (unit (ParamID::decay, tr ("Decay", "Decay", "Decay"), 0.55f, [] (float v, int) { return String (ThrowEngine::reverbSeconds (v), 1) + " s"; }));
    p.push_back (unit (ParamID::tone, tr ("Tone", "Timbre", "Tono"), 0.55f, pct));
    p.push_back (unit (ParamID::mix, tr ("Mix", "Mix", "Mezcla"), 0.7f, pct));
    p.push_back (unit (ParamID::delayMix, tr ("Delay mix", "Mix delay", "Mezcla delay"), 0.55f, pct));
    p.push_back (unit (ParamID::reverbMix, tr ("Reverb mix", "Mix reverb", "Mezcla reverb"), 0.7f, pct));
    p.push_back (unit (ParamID::duck, tr ("Duck", "Ducking", "Ducking"), 0.0f, [] (float v, int) { return v < 0.005f ? tr ("Off", "Off", "Off") : String (roundToInt (v * 100)) + " %"; }));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::gap, 1 }, tr ("Gap", "Pause", "Pausa"), NormalisableRange<float> (120.0f, 1000.0f, 1.0f), 300.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (unit (ParamID::width, tr ("Width", "Largeur", "Anchura"), 0.8f, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::rise, 1 }, tr ("Rise", "Montée", "Subida"),
                                                         tr ({ { "Off", "Off", "Off" }, { "Rise", "Montée", "Subida" }, { "Rise + tail", "Montée+queue", "Subida + cola" } }), 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::output, 1 }, tr ("Output", "Sortie", "Salida"),
        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamID::throwOnly, 1 }, tr ("Throw only", "Throw seul", "Solo throw"), false));
    return { p.begin(), p.end() };
}

bool ThrowAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return l.getMainInputChannelSet() == out;
}

void ThrowAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    const int capLen = (int) (maxCaptureSeconds * sampleRate);
    if (captureBuffer.getNumSamples() != capLen)
    {
        captureState.store ((int) CaptureState::idle);
        captureBuffer.setSize (2, capLen);
    }
}

void ThrowAudioProcessor::timerCallback()
{
    if (captureDone.exchange (false))
        finishCapture();

    // Re-rendu automatique quand un réglage, le tempo ou les mots changent (anti-rebond ~150 ms)
    if (lastSource != nullptr && jobsRunning.load() == 0)
    {
        const auto key = renderKey();
        if (key != pendingRenderKey)
        {
            pendingRenderKey = key;
            renderKeyTicks = 0;
        }
        else if (renderKeyTicks >= 0 && ++renderKeyTicks >= 3)
        {
            renderKeyTicks = -1;
            bool upToDate;
            {
                const juce::ScopedLock sl (renderLock);
                upToDate = key == lastRenderedKey;
            }
            if (! upToDate)
                renderFromBuffer (*lastSource, lastSourceRate, lastSourceName);
        }
    }
}

juce::String ThrowAudioProcessor::renderKey() const
{
    const auto s = currentSettings();
    juce::String k;
    k << s.mode << "|" << s.size << "|" << s.time << "|" << s.decay << "|" << s.tone << "|" << s.mix << "|" << s.delayMix << "|" << s.reverbMix << "|" << s.duck << "|"
      << s.gapMs << "|" << s.width << "|" << s.rise << "|" << (int) s.throwOnly << "|" << s.gainDb << "|"
      << juce::roundToInt (s.bpm * 10) << "|" << (int) s.customWords << ":";
    for (int w : s.words) k << w << ",";
    return k;
}

ThrowEngine::Settings ThrowAudioProcessor::currentSettings() const
{
    ThrowEngine::Settings s;
    s.bpm    = juce::jlimit (20.0, 999.0, hostBpm.load());
    s.mode   = (int) pMode->load();
    s.size   = pSize->load();
    s.time   = (int) pTime->load();
    s.decay  = pDecay->load();
    s.tone   = pTone->load();
    s.mix    = pMix->load();
    s.delayMix  = pDelayMix->load();
    s.reverbMix = pReverbMix->load();
    s.duck   = pDuck->load();
    s.gapMs  = pGap->load();
    s.width  = pWidth->load();
    s.rise   = (int) pRise->load();
    s.throwOnly = pThrowOnly->load() > 0.5f;
    s.gainDb = pOutput->load();
    s.customWords = customWords;
    s.words = chosenWords;
    return s;
}

void ThrowAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (! licence->isUnlocked()) { buffer.clear(); return; }
    juce::ScopedNoDenormals noDenormals;

    bool hostPlaying = false, hostKnowsPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                if (*bpm > 0.0)
                    hostBpm.store (*bpm);
            hostPlaying = pos->getIsPlaying();
            hostKnowsPlaying = true;
        }

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numSamples == 0 || numChannels == 0)
        return;

    // --- Capture de l'entrée : démarre au premier son, s'arrête avec la lecture ---
    auto state = (CaptureState) captureState.load (std::memory_order_acquire);
    if (state != CaptureState::idle && captureBuffer.getNumSamples() > 0)
    {
        int start = 0;
        if (state == CaptureState::armed)
        {
            start = numSamples;
            for (int n = 0; n < numSamples && start == numSamples; ++n)
                for (int ch = 0; ch < numChannels; ++ch)
                    if (std::abs (buffer.getSample (ch, n)) > 0.001f) { start = n; break; }
            if (start < numSamples)
            {
                start = juce::jmax (0, start - (int) (0.010 * currentSampleRate));
                state = CaptureState::recording;
                captureState.store ((int) state, std::memory_order_release);
            }
        }
        if (state == CaptureState::recording)
        {
            const int w = captureWrite.load();
            const int n = juce::jmin (numSamples - start, captureBuffer.getNumSamples() - w);
            if (n > 0)
            {
                captureBuffer.copyFrom (0, w, buffer, 0, start, n);
                captureBuffer.copyFrom (1, w, buffer, numChannels > 1 ? 1 : 0, start, n);
                captureWrite.store (w + n);
            }
            const bool full    = captureWrite.load() >= captureBuffer.getNumSamples();
            const bool stopped = hostKnowsPlaying && hostWasPlaying && ! hostPlaying;
            if (full || stopped || captureStopRequest.load())
            {
                captureStopRequest.store (false);
                captureState.store ((int) CaptureState::idle, std::memory_order_release);
                captureDone.store (true);
            }
        }
    }
    hostWasPlaying = hostPlaying;

    // Le son traverse sans changement ; la pré-écoute du clip s'ajoute par-dessus.
    if (previewPlaying.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (previewLock);
        if (lock.isLocked())
        {
            const int len = previewBuffer.getNumSamples();
            const int n = juce::jmin (numSamples, len - previewPos);
            if (n > 0)
                for (int ch = 0; ch < numChannels; ++ch)
                    buffer.addFrom (ch, 0, previewBuffer, numChannels == 1 ? 0 : ch, previewPos, n);
            previewPos += juce::jmax (0, n);
            if (previewPos >= len)
                previewPlaying.store (false);
            previewPosAtomic.store (previewPos);
        }
    }
}

// ============================================================ Pré-écoute
void ThrowAudioProcessor::togglePreview()
{
    if (previewPlaying.load() && ! previewIsWord.load()) { previewPlaying.store (false); return; }
    previewPlaying.store (false);
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        if (previewIsWord.load())
        {
            previewBuffer = clipPreview;
            previewIsWord.store (false);
            previewLength.store (previewBuffer.getNumSamples());
        }
        if (previewBuffer.getNumSamples() == 0)
            return;
        previewPos = 0;
        previewPosAtomic.store (0);
    }
    previewPlaying.store (true);
}

float ThrowAudioProcessor::getPreviewProgress() const
{
    const int len = previewLength.load();
    return len > 0 ? (float) previewPosAtomic.load() / (float) len : 0.0f;
}

static juce::AudioBuffer<float> resampled (const juce::AudioBuffer<float>& b, double from, double to)
{
    if (std::abs (from - to) < 1.0)
        return b;
    const double ratio = from / to;
    const int outLen = juce::jmax (1, (int) std::floor (b.getNumSamples() / ratio));
    juce::AudioBuffer<float> out (2, outLen);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.process (ratio, b.getReadPointer (juce::jmin (ch, b.getNumChannels() - 1)), out.getWritePointer (ch), outLen);
    }
    return out;
}

void ThrowAudioProcessor::buildPreview (const juce::AudioBuffer<float>& clip, double sr)
{
    auto out = resampled (clip, sr, currentSampleRate);
    previewPlaying.store (false);
    const juce::SpinLock::ScopedLockType lock (previewLock);
    clipPreview = out;
    std::swap (previewBuffer, out);
    previewIsWord.store (false);
    previewPos = 0;
    previewPosAtomic.store (0);
    previewLength.store (previewBuffer.getNumSamples());
}

// ============================================================ Choix des mots
void ThrowAudioProcessor::toggleWord (int index)
{
    {
        const juce::ScopedLock sl (renderLock);
        if (index < 0 || index >= (int) lastWords.size())
            return;
        if (! customWords)
        {
            chosenWords = renderInfo.thrown;
            customWords = true;
        }
    }
    auto it = std::find (chosenWords.begin(), chosenWords.end(), index);
    if (it != chosenWords.end()) chosenWords.erase (it);
    else { chosenWords.push_back (index); std::sort (chosenWords.begin(), chosenWords.end()); }
    playWord (index);
}

void ThrowAudioProcessor::resetWords()
{
    customWords = false;
    chosenWords.clear();
}

void ThrowAudioProcessor::playWord (int index)
{
    ThrowEngine::Word w;
    {
        const juce::ScopedLock sl (renderLock);
        if (lastSource == nullptr || index < 0 || index >= (int) lastWords.size())
            return;
        w = lastWords[(size_t) index];
    }
    const int len = juce::jmax (1, juce::jmin (w.end, lastSource->getNumSamples()) - w.start);
    juce::AudioBuffer<float> word (2, len);
    const int chs = lastSource->getNumChannels();
    const int fade = juce::jmin (len / 2, (int) (0.005 * lastSourceRate));
    for (int ch = 0; ch < 2; ++ch)
    {
        word.copyFrom (ch, 0, *lastSource, juce::jmin (ch, chs - 1), w.start, len);
        word.applyGainRamp (ch, len - fade, fade, 1.0f, 0.0f);
    }
    auto out = resampled (word, lastSourceRate, currentSampleRate);
    previewPlaying.store (false);
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        std::swap (previewBuffer, out);
        previewIsWord.store (true);
        previewPos = 0;
        previewPosAtomic.store (0);
        previewLength.store (previewBuffer.getNumSamples());
    }
    previewPlaying.store (true);
}

// ============================================================ Capture + rendu
juce::File ThrowAudioProcessor::getRenderFolder()
{
    // Banc de test : dossier séparé pour ne pas remplir Music/Swell Throw
    const auto overrideDir = juce::SystemStats::getEnvironmentVariable ("SWELL_THROW_FOLDER", {});
    if (overrideDir.isNotEmpty())
        return juce::File (overrideDir);
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Swell Throw");
}

void ThrowAudioProcessor::toggleCapture()
{
    const auto state = getCaptureState();
    if (state == CaptureState::idle)
    {
        if (captureBuffer.getNumSamples() == 0)
        {
            setRenderStatus (tr ("Start playback once before capturing", "Lance la lecture une fois avant de capturer",
                                 "Inicia la reproducción una vez antes de capturar"), false);
            return;
        }
        captureStopRequest.store (false);
        captureDone.store (false);
        captureWrite.store (0);
        captureState.store ((int) CaptureState::armed, std::memory_order_release);
        setRenderStatus (tr ("Capture armed: press play in your DAW", "Capture armée : lance la lecture dans ton DAW",
                             "Captura armada: pulsa play en tu DAW"), false);
    }
    else if (state == CaptureState::armed)
    {
        captureState.store ((int) CaptureState::idle);
        setRenderStatus (tr ("Capture cancelled", "Capture annulée", "Captura cancelada"), false);
    }
    else
        captureStopRequest.store (true);
}

float ThrowAudioProcessor::getCaptureSeconds() const
{
    return (float) (captureWrite.load() / juce::jmax (1.0, currentSampleRate));
}

void ThrowAudioProcessor::finishCapture()
{
    const int n = captureWrite.load();
    if (n < (int) (0.05 * currentSampleRate))
    {
        setRenderStatus (tr ("Capture too short", "Capture trop courte", "Captura demasiado corta"), false);
        return;
    }
    juce::AudioBuffer<float> src (2, n);
    for (int ch = 0; ch < 2; ++ch)
        src.copyFrom (ch, 0, captureBuffer, ch, 0, n);
    lastSourceFile = juce::File();
    lastSource.reset();
    renderFromBuffer (src, currentSampleRate, "vocal");
}

void ThrowAudioProcessor::renderFromFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
    {
        setRenderStatus (tr ("Unsupported format: ", "Format non pris en charge : ", "Formato no compatible: ") + f.getFileName(), false);
        return;
    }
    const int len = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (maxCaptureSeconds * reader->sampleRate));
    juce::AudioBuffer<float> src ((int) juce::jlimit (1u, 2u, reader->numChannels), juce::jmax (1, len));
    reader->read (&src, 0, len, 0, true, true);
    lastSourceFile = f;
    lastSource.reset();
    renderFromBuffer (src, reader->sampleRate, f.getFileNameWithoutExtension());
}

static bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& b, double sr)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (std::make_unique<juce::FileOutputStream> (file));
    if (auto* fos = dynamic_cast<juce::FileOutputStream*> (os.get()); fos == nullptr || ! fos->openedOk())
        return false;
    auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24);
    if (auto writer = wav.createWriterFor (os, opts))
        return writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return false;
}

void ThrowAudioProcessor::renderFromBuffer (const juce::AudioBuffer<float>& source, double sr, const juce::String& name)
{
    const bool newSource = lastSource == nullptr || lastSource.get() != &source;
    if (newSource)
        resetWords();   // nouvelle voix : on repart du dernier mot de chaque phrase

    const auto settings = currentSettings();
    const auto key = renderKey();
    setRenderStatus (tr ("Rendering…", "Rendu en cours…", "Renderizando…"), true);

    auto srcCopy = newSource ? std::make_shared<juce::AudioBuffer<float>> (source) : lastSource;
    lastSource      = srcCopy;
    lastSourceRate  = sr;
    lastSourceName  = name;
    pendingRenderKey = key;
    renderKeyTicks  = -1;
    const bool saveSource = ! lastSourceFile.existsAsFile();

    ++jobsRunning;
    renderPool.addJob ([this, srcCopy, sr, settings, key, name, saveSource]
    {
        auto res = ThrowEngine::render (*srcCopy, sr, settings);
        auto words = ThrowEngine::findWords (*srcCopy, sr, settings.gapMs);
        auto srcPeaks = ThrowEngine::peaks (*srcCopy, 600);

        auto folder = getRenderFolder();
        folder.createDirectory();
        const auto stamp = juce::Time::getCurrentTime().formatted ("%H%M%S")
                         + juce::String (juce::Time::getCurrentTime().getMilliseconds()).paddedLeft ('0', 3);
        const auto safeName = juce::File::createLegalFileName (name).replaceCharacter (' ', '_');

        // La voix d'origine est gardée pour retrouver le clip à la réouverture du projet.
        if (saveSource)
        {
            auto srcFolder = folder.getChildFile ("Sources");
            srcFolder.createDirectory();
            auto f = srcFolder.getChildFile (safeName + "_" + stamp + ".wav");
            if (writeWav (f, *srcCopy, sr))
            {
                const juce::ScopedLock sl (renderLock);
                lastSourceFile = f;
            }
        }

        static const char* modeNames[] { "Reverb", "Delay", "Both" };
        juce::File file;
        bool ok = false;
        if (res.ok)
        {
            file = folder.getChildFile ("Throw_" + safeName + "_" + modeNames[juce::jlimit (0, 2, settings.mode)] + "_"
                                        + juce::String (juce::roundToInt (settings.bpm)) + "bpm_" + stamp + ".wav");
            ok = writeWav (file, res.clip, sr);
            if (ok)
                buildPreview (res.clip, sr);
        }

        {
            const juce::ScopedLock sl (renderLock);
            // L'ancien clip, jamais glissé dans la playlist, ne sert plus : on ne remplit pas le dossier.
            if (ok && renderInfo.file.existsAsFile() && ! lastFileDragged)
                renderInfo.file.deleteFile();
            renderInfo.busy = false;
            lastResult = res;
            if (ok)
            {
                lastFileDragged = false;
                lastRenderedKey = key;
                renderInfo.file = file;
                renderInfo.peaks = ThrowEngine::peaks (res.clip, 1200);
                const float len = (float) juce::jmax (1, res.clip.getNumSamples());
                renderInfo.regions.clear();
                for (auto [a, b] : res.regions)
                    renderInfo.regions.push_back ({ (float) a / len, (float) b / len });
                const float srcLen = (float) juce::jmax (1, srcCopy->getNumSamples());
                renderInfo.sourcePeaks = srcPeaks;
                renderInfo.words.clear();
                renderInfo.wordPhrase.clear();
                for (auto& w : words)
                {
                    renderInfo.words.push_back ({ (float) w.start / srcLen, (float) w.end / srcLen });
                    renderInfo.wordPhrase.push_back (w.phrase);
                }
                renderInfo.thrown = res.thrown;
                lastWords = words;

                juce::String what;
                if (settings.mode == ThrowEngine::delayMode)
                    what << "Delay " << ThrowEngine::timeNames()[settings.time] << fr (" × ") << ThrowEngine::repeatsFor (settings.decay)
                         << tr (" at ", " à ", " a ") << juce::roundToInt (settings.bpm) << " BPM";
                else if (settings.mode == ThrowEngine::reverbMode)
                    what << ThrowEngine::roomName (settings.size) << " " << juce::String (ThrowEngine::reverbSeconds (settings.decay), 1) << " s";
                else
                    what << "Delay " << ThrowEngine::timeNames()[settings.time] << tr (" into ", " dans ", " en ") << ThrowEngine::roomName (settings.size);
                renderInfo.status = juce::String (res.phrases) + (res.phrases > 1 ? tr (" phrases", " phrases", " frases") : tr (" phrase", " phrase", " frase")) + fr ("  ·  ")
                                  + juce::String ((int) res.thrown.size()) + ((int) res.thrown.size() == 1 ? " throw" : " throws")
                                  + fr ("  ·  ") + what;
                if (res.preroll > 0)
                {
                    const int beats = juce::roundToInt (res.preroll / (60.0 / settings.bpm * sr));
                    renderInfo.status << tr ("  ·  Rise: drop the clip ", "  ·  Montée : place le clip ", "  ·  Subida: coloca el clip ") << beats
                                      << (beats > 1 ? tr (" beats early", " temps plus tôt", " tiempos antes") : tr (" beat early", " temps plus tôt", " tiempo antes"));
                }
            }
            else
            {
                renderInfo.file = juce::File();
                renderInfo.peaks.clear();
                renderInfo.regions.clear();
                renderInfo.sourcePeaks.clear();
                renderInfo.words.clear();
                renderInfo.wordPhrase.clear();
                renderInfo.thrown.clear();
                renderInfo.status = res.ok ? tr ("Could not write to Music/Swell Throw", "Impossible d'écrire dans Musique/Swell Throw", "No se pudo escribir en Música/Swell Throw")
                                            : tr ("No voice found in this sound", "Aucune voix trouvée dans ce son", "No se encontró ninguna voz en este sonido");
            }
            ++renderVersion;
        }
        --jobsRunning;
    });
}

void ThrowAudioProcessor::markDragged()
{
    const juce::ScopedLock sl (renderLock);
    lastFileDragged = true;
}

bool ThrowAudioProcessor::waitForRender (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (jobsRunning.load() > 0 && juce::Time::getMillisecondCounter() < end)
        juce::Thread::sleep (5);
    return jobsRunning.load() == 0;
}

ThrowEngine::Result ThrowAudioProcessor::getLastResult() const
{
    const juce::ScopedLock sl (renderLock);
    return lastResult;
}

void ThrowAudioProcessor::setRenderStatus (const juce::String& s, bool busy)
{
    const juce::ScopedLock sl (renderLock);
    renderInfo.status = s;
    renderInfo.busy = busy;
    ++renderVersion;
}

ThrowAudioProcessor::RenderInfo ThrowAudioProcessor::getRenderInfo() const
{
    const juce::ScopedLock sl (renderLock);
    return renderInfo;
}

// ============================================================ Presets
namespace
{
    struct FactoryPreset { const char* name; std::map<juce::String, float> values; };

    // Valeurs « réelles » des réglages (Mode : 0 Reverb, 1 Delay, 2 Both ; Time : 1/16, 1/8, 1/8D, 1/4, 1/4D, 1/2).
    // Ce qui n'est pas cité reprend sa valeur par défaut.
    const std::vector<FactoryPreset>& factoryPresets()
    {
        static const std::vector<FactoryPreset> list {
            { "Default",          {} },
            { "Big hall",         { { ParamID::mode, 0 }, { ParamID::size, 0.85f }, { ParamID::decay, 0.7f }, { ParamID::tone, 0.6f }, { ParamID::mix, 0.65f } } },
            { "Rap echo 1/8",     { { ParamID::mode, 1 }, { ParamID::time, 1 }, { ParamID::decay, 0.45f }, { ParamID::tone, 0.4f }, { ParamID::mix, 0.6f } } },
            { "Dotted ping-pong", { { ParamID::mode, 1 }, { ParamID::time, 2 }, { ParamID::decay, 0.6f }, { ParamID::width, 1.0f }, { ParamID::mix, 0.55f } } },
            { "Trap 1/4",         { { ParamID::mode, 1 }, { ParamID::time, 3 }, { ParamID::decay, 0.5f }, { ParamID::tone, 0.45f }, { ParamID::duck, 0.5f } } },
            { "Small room",       { { ParamID::mode, 0 }, { ParamID::size, 0.2f }, { ParamID::decay, 0.25f }, { ParamID::mix, 0.55f } } },
            { "Ghost rise",       { { ParamID::mode, 0 }, { ParamID::size, 0.95f }, { ParamID::decay, 0.85f }, { ParamID::tone, 0.4f }, { ParamID::rise, 2 }, { ParamID::mix, 0.8f } } },
            { "Dark cathedral",   { { ParamID::mode, 2 }, { ParamID::size, 0.98f }, { ParamID::decay, 1.0f }, { ParamID::tone, 0.25f }, { ParamID::delayMix, 0.56f }, { ParamID::reverbMix, 0.75f } } },
            { "Ducked hook",      { { ParamID::mode, 2 }, { ParamID::time, 1 }, { ParamID::decay, 0.55f }, { ParamID::duck, 0.8f }, { ParamID::delayMix, 0.6f }, { ParamID::reverbMix, 0.8f } } },
        };
        return list;
    }
}

const juce::StringArray& ThrowAudioProcessor::presetParamIds()
{
    static const juce::StringArray ids { ParamID::mode, ParamID::size, ParamID::time, ParamID::decay, ParamID::tone, ParamID::mix, ParamID::delayMix, ParamID::reverbMix,
                                         ParamID::duck, ParamID::gap, ParamID::width, ParamID::rise, ParamID::output, ParamID::throwOnly };
    return ids;
}

juce::File ThrowAudioProcessor::getPresetFolder() { return getRenderFolder().getChildFile ("Presets"); }

std::vector<ThrowAudioProcessor::Preset> ThrowAudioProcessor::getPresets() const
{
    std::vector<Preset> list;
    for (auto& f : factoryPresets())
        list.push_back ({ f.name, true, {} });
    auto files = getPresetFolder().findChildFiles (juce::File::findFiles, false, "*.preset");
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    for (auto& f : files)
        list.push_back ({ f.getFileNameWithoutExtension(), false, f });
    return list;
}

std::map<juce::String, float> ThrowAudioProcessor::currentPresetValues() const
{
    std::map<juce::String, float> v;
    for (auto& id : presetParamIds())
        if (auto* raw = apvts.getRawParameterValue (id))
            v[id] = raw->load();
    return v;
}

void ThrowAudioProcessor::applyPresetValues (const std::map<juce::String, float>& values, const juce::String& name)
{
    for (auto& id : presetParamIds())
        if (auto* param = apvts.getParameter (id))
        {
            const auto it = values.find (id);
            const float norm = it != values.end() ? param->convertTo0to1 (it->second) : param->getDefaultValue();
            param->beginChangeGesture();
            param->setValueNotifyingHost (norm);
            param->endChangeGesture();
        }
    apvts.state.setProperty ("preset", name, nullptr);
    loadedPresetValues = currentPresetValues();
}

bool ThrowAudioProcessor::loadPreset (int index)
{
    const auto list = getPresets();
    if (! juce::isPositiveAndBelow (index, (int) list.size()))
        return false;
    const auto& p = list[(size_t) index];
    if (p.factory)
    {
        applyPresetValues (factoryPresets()[(size_t) index].values, p.name);
        return true;
    }
    const auto xml = juce::parseXML (p.file);
    if (xml == nullptr || ! xml->hasTagName ("SwellThrowPreset"))
        return false;
    std::map<juce::String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        if (presetParamIds().contains (e->getStringAttribute ("id")))
            values[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    for (auto& [id, v] : currentPresetValues())
        values.emplace (id, v);
    applyPresetValues (values, p.name);
    return true;
}

bool ThrowAudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return false;
    juce::XmlElement xml ("SwellThrowPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", SWELL_VERSION);
    for (auto& [id, v] : currentPresetValues())
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", v);
    }
    auto folder = getPresetFolder();
    folder.createDirectory();
    if (! xml.writeTo (folder.getChildFile (name + ".preset")))
        return false;
    apvts.state.setProperty ("preset", name, nullptr);
    loadedPresetValues = currentPresetValues();
    return true;
}

bool ThrowAudioProcessor::deleteUserPreset (int index)
{
    const auto list = getPresets();
    if (! juce::isPositiveAndBelow (index, (int) list.size()) || list[(size_t) index].factory)
        return false;
    if (getPresetName() == list[(size_t) index].name)
    {
        apvts.state.setProperty ("preset", juce::String(), nullptr);
        loadedPresetValues.clear();
    }
    return list[(size_t) index].file.moveToTrash() || list[(size_t) index].file.deleteFile();
}

juce::String ThrowAudioProcessor::getPresetName() const { return apvts.state.getProperty ("preset").toString(); }

bool ThrowAudioProcessor::isPresetModified() const
{
    if (loadedPresetValues.empty())
        return false;
    for (auto& [id, v] : currentPresetValues())
    {
        const auto it = loadedPresetValues.find (id);
        if (it == loadedPresetValues.end() || std::abs (it->second - v) > 1.0e-4f)
            return true;
    }
    return false;
}

int ThrowAudioProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

int ThrowAudioProcessor::getCurrentProgram()
{
    const auto name = getPresetName();
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
        if (name == factoryPresets()[(size_t) i].name)
            return i;
    return 0;
}

void ThrowAudioProcessor::setCurrentProgram (int i)
{
    // Certains DAW rappellent le programme courant à l'ouverture d'un projet : on ne touche alors à rien.
    if (i == getCurrentProgram())
        return;
    if (juce::isPositiveAndBelow (i, (int) factoryPresets().size()))
        loadPreset (i);
}

const juce::String ThrowAudioProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, (int) factoryPresets().size()) ? juce::String (factoryPresets()[(size_t) i].name) : juce::String();
}

// ============================================================ État
void ThrowAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock sl (renderLock);
        state.setProperty ("source", lastSourceFile.getFullPathName(), nullptr);
        state.setProperty ("sourceName", lastSourceName, nullptr);
    }
    juce::StringArray w;
    for (int i : chosenWords) w.add (juce::String (i));
    state.setProperty ("customWords", customWords, nullptr);
    state.setProperty ("words", w.joinIntoString (","), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ThrowAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            const juce::File src (tree.getProperty ("source").toString());
            const bool custom = tree.getProperty ("customWords", false);
            std::vector<int> words;
            for (auto& s : juce::StringArray::fromTokens (tree.getProperty ("words").toString(), ",", ""))
                if (s.isNotEmpty()) words.push_back (s.getIntValue());
            apvts.replaceState (tree);
            loadedPresetValues.clear();
            if (src.existsAsFile())
                juce::MessageManager::callAsync ([this, src, custom, words, safe = juce::WeakReference<ThrowAudioProcessor> (this)]
                {
                    if (safe == nullptr) return;
                    renderFromFile (src);
                    // les mots choisis reviennent avec le projet (renderFromFile les a remis à zéro)
                    customWords = custom;
                    chosenWords = words;
                });
        }
}

juce::AudioProcessorEditor* ThrowAudioProcessor::createEditor()
{
    return swell::LicenceGuard::attach (new ThrowAudioProcessorEditor (*this));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThrowAudioProcessor();
}
