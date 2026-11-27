// Banc de test hors ligne de Swell Throw, sur une vraie voix (Tests/voix.wav : 3 phrases).
//   - Phrases et mots trouvés ; le dernier mot de chaque phrase reçoit le throw.
//   - Le clip : la voix sèche intacte, la queue du throw dans le silence, Throw only, Delay au tempo, Rise, Duck, mots choisis.
//   - Le plugin : son traversant intact, capture, clip écrit, re-rendu, pré-écoute, clic sur un mot, état du projet.
//   - Captures PNG de l'interface.
//   SwellThrowTest <dossier de sortie> <voix.wav>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <cstdlib>

using namespace juce;

static bool ok = true;
static void check (bool cond, const String& what)
{
    std::printf ("  [%s] %s\n", cond ? "ok" : "FAIL", what.toRawUTF8());
    ok &= cond;
}

static void setParam (ThrowAudioProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static AudioBuffer<float> loadVoice (const File& f, double& srOut)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
    AudioBuffer<float> b;
    if (rd == nullptr) return b;
    srOut = rd->sampleRate;
    AudioBuffer<float> tmp ((int) rd->numChannels, (int) rd->lengthInSamples);
    rd->read (&tmp, 0, (int) rd->lengthInSamples, 0, true, true);
    b.setSize (2, tmp.getNumSamples());
    for (int ch = 0; ch < 2; ++ch)
        b.copyFrom (ch, 0, tmp, jmin (ch, tmp.getNumChannels() - 1), 0, tmp.getNumSamples());
    b.applyGain (0.5f / jmax (0.001f, b.getMagnitude (0, b.getNumSamples()))); // crête à −6 dBFS
    return b;
}

static void writeWav (const File& f, const AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> stream (f.createOutputStream());
    if (auto w = wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static float rmsDb (const AudioBuffer<float>& b, int from, int len)
{
    from = jlimit (0, b.getNumSamples(), from);
    len = jlimit (0, b.getNumSamples() - from, len);
    if (len <= 0) return -200.0f;
    double s = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = from; i < from + len; ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return Decibels::gainToDecibels ((float) std::sqrt (s / (2.0 * len)), -200.0f);
}

// le throw seul : le clip moins la voix sèche (placée après le préroll)
static AudioBuffer<float> wetOf (const ThrowEngine::Result& r, const AudioBuffer<float>& dry)
{
    AudioBuffer<float> w (r.clip);
    for (int ch = 0; ch < 2; ++ch)
        w.addFrom (ch, r.preroll, dry, ch, 0, jmin (dry.getNumSamples(), w.getNumSamples() - r.preroll), -1.0f);
    return w;
}

static void pump (ThrowAudioProcessor& p, int ms = 400)
{
    MessageManager::getInstance()->runDispatchLoopUntil (ms);
    p.waitForRender (8000);
    MessageManager::getInstance()->runDispatchLoopUntil (50);
}

int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();
    ScopedJuceInitialiser_GUI init;
    const File outDir = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "test-out");
    outDir.createDirectory();
    const auto clipsDir = outDir.getChildFile ("clips");
    clipsDir.deleteRecursively();
    setenv ("SWELL_THROW_FOLDER", clipsDir.getFullPathName().toRawUTF8(), 1);

    double sr = 44100.0;
    const auto voice = loadVoice (File::getCurrentWorkingDirectory().getChildFile (argc > 2 ? argv[2] : "Tests/voix.wav"), sr);
    if (voice.getNumSamples() == 0) { std::printf ("voix introuvable\n"); return 1; }
    std::printf ("Swell Throw — banc de test (%.1f s de voix)\n", voice.getNumSamples() / sr);
    auto ms = [&] (int samples) { return roundToInt (samples * 1000.0 / sr); };

    ThrowEngine::Settings base;
    base.mode = ThrowEngine::reverbMode;
    const auto words = ThrowEngine::findWords (voice, sr, base.gapMs);

    std::printf ("[1] phrases et mots\n");
    {
        const int phrases = words.empty() ? 0 : words.back().phrase + 1;
        check (phrases == 3, String (phrases) + " phrases, " + String ((int) words.size()) + " mots");
        const auto last = ThrowEngine::defaultThrows (words);
        check (last.size() == 3, "le dernier mot de chaque phrase est choisi (" + String ((int) last.size()) + ")");
        for (int w : last)
        {
            const auto& wd = words[(size_t) w];
            check (wd.end - wd.start >= (int) (0.15 * sr) && wd.end - wd.start <= (int) (0.9 * sr),
                   "    phrase " + String (wd.phrase + 1) + " : dernier mot " + String (ms (wd.end - wd.start)) + " ms");
        }
    }

    std::printf ("[2] clip voix + throw (Reverb)\n");
    {
        const auto r = ThrowEngine::render (voice, sr, base);
        check (r.ok && r.thrown.size() == 3 && r.preroll == 0, String::fromUTF8 ("3 throws, pas de préroll"));
        const auto wet = wetOf (r, voice);
        const int firstWord = words[(size_t) r.thrown.front()].start;
        float before = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < firstWord; ++i) before = jmax (before, std::abs (wet.getSample (ch, i)));
        check (before < 1.0e-5f, String::fromUTF8 ("voix sèche intacte avant le 1er mot envoyé (écart ") + String (before, 7) + ")");
        for (int w : r.thrown)
        {
            const float db = rmsDb (wet, words[(size_t) w].end + (int) (0.05 * sr), (int) (0.5 * sr));
            check (db > -36.0f, "    throw du mot " + String (w + 1) + " dans le silence : " + String (db, 1) + " dBFS");
        }
        check (r.clip.getNumSamples() > voice.getNumSamples(), String::fromUTF8 ("le clip garde la queue après la voix (+")
               + String ((r.clip.getNumSamples() - voice.getNumSamples()) / sr, 1) + " s)");
        writeWav (outDir.getChildFile ("01_voix.wav"), voice, sr);
        writeWav (outDir.getChildFile ("02_reverb.wav"), r.clip, sr);
    }

    std::printf ("[3] Throw only\n");
    {
        auto s = base; s.throwOnly = true;
        const auto r = ThrowEngine::render (voice, sr, s);
        const int firstWord = words[(size_t) r.thrown.front()].start;
        check (r.clip.getMagnitude (0, firstWord) < 1.0e-6f && rmsDb (r.clip, 0, r.clip.getNumSamples()) > -45.0f,
               "le clip ne contient que le throw");
        writeWav (outDir.getChildFile ("03_throw_only.wav"), r.clip, sr);
    }

    std::printf ("[4] Delay au tempo\n");
    {
        auto s = base; s.mode = ThrowEngine::delayMode; s.time = 3; s.bpm = 120.0; // 1/4 = 500 ms
        const auto r = ThrowEngine::render (voice, sr, s);
        const auto wet = wetOf (r, voice);
        const int w0 = words[(size_t) r.thrown.front()].start;
        int first = -1;
        for (int i = w0; i < wet.getNumSamples() && first < 0; ++i)
            if (std::abs (wet.getSample (0, i)) > 0.01f || std::abs (wet.getSample (1, i)) > 0.01f) first = i;
        check (first > 0 && std::abs (ms (first - w0) - 500) < 40, String::fromUTF8 ("1er écho ") + String (ms (first - w0)) + String::fromUTF8 (" ms après le mot (1/4 à 120 BPM)"));
        writeWav (outDir.getChildFile ("04_delay.wav"), r.clip, sr);
        s.mode = ThrowEngine::bothMode; s.time = 1;
        writeWav (outDir.getChildFile ("05_both.wav"), ThrowEngine::render (voice, sr, s).clip, sr);
    }

    std::printf ("[4b] Both : Delay mix et Reverb mix séparés\n");
    {
        auto s = base; s.mode = ThrowEngine::bothMode; s.time = 3; s.bpm = 120.0; s.decay = 0.5f;
        auto wetFor = [&] (float d, float r) { auto t = s; t.delayMix = d; t.reverbMix = r; return wetOf (ThrowEngine::render (voice, sr, t), voice); };
        const int w0 = words[(size_t) ThrowEngine::defaultThrows (words).front()].start;
        // 1er écho (500 ms après le mot) : il vient du delay ; la nappe entre les échos vient de la reverb
        const int echo = w0 + (int) (0.5 * sr), between = w0 + (int) (0.80 * sr);
        const auto full = wetFor (1.0f, 1.0f), noDelay = wetFor (0.0f, 1.0f), noReverb = wetFor (1.0f, 0.0f), none = wetFor (0.0f, 0.0f);
        const float eFull = rmsDb (full, echo, (int) (0.1 * sr)), eNoDelay = rmsDb (noDelay, echo, (int) (0.1 * sr));
        const float bFull = rmsDb (full, between, (int) (0.15 * sr)), bNoReverb = rmsDb (noReverb, between, (int) (0.15 * sr));
        check (eNoDelay < eFull - 6.0f, String::fromUTF8 ("Delay mix à 0 : l'écho baisse (") + String (eFull, 1) + " -> " + String (eNoDelay, 1) + " dB)");
        check (bNoReverb < bFull - 6.0f, String::fromUTF8 ("Reverb mix à 0 : la nappe entre les échos baisse (") + String (bFull, 1) + " -> " + String (bNoReverb, 1) + " dB)");
        check (none.getMagnitude (0, none.getNumSamples()) < 1.0e-5f, String::fromUTF8 ("les deux à 0 : plus de throw du tout"));
    }

    std::printf ("[5] mots choisis\n");
    {
        auto s = base; s.customWords = true; s.words = { 0 };
        const auto r = ThrowEngine::render (voice, sr, s);
        check (r.thrown.size() == 1 && r.thrown[0] == 0, String::fromUTF8 ("seul le 1er mot est envoyé"));
        const auto wet = wetOf (r, voice);
        check (rmsDb (wet, words[0].end, (int) (0.3 * sr)) > -40.0f, "la queue suit le 1er mot");
    }

    std::printf ("[6] Rise (reverse)\n");
    {
        auto s = base; s.rise = ThrowEngine::riseAndTail; s.bpm = 120.0;
        const auto r = ThrowEngine::render (voice, sr, s);
        const int beat = (int) (0.5 * sr);
        check (r.preroll >= 0 && r.preroll % beat == 0, String::fromUTF8 ("préroll en temps entiers (") + String (r.preroll / beat) + " temps)");
        const auto wet = wetOf (r, voice);
        const int w = r.preroll + words[(size_t) r.thrown.front()].start;
        check (rmsDb (wet, w - (int) (0.3 * sr), (int) (0.3 * sr)) > -40.0f, String::fromUTF8 ("la montée sonne juste avant le mot"));
        writeWav (outDir.getChildFile ("06_rise.wav"), r.clip, sr);
    }

    std::printf ("[7] Duck\n");
    {
        auto s = base; s.decay = 0.9f;
        const auto plain = wetOf (ThrowEngine::render (voice, sr, s), voice);
        s.duck = 1.0f;
        const auto ducked = wetOf (ThrowEngine::render (voice, sr, s), voice);
        int p2 = 0;
        for (auto& w : words) if (w.phrase == 1) { p2 = w.start; break; }
        const float a = rmsDb (plain, p2, (int) (0.6 * sr)), b = rmsDb (ducked, p2, (int) (0.6 * sr));
        check (b < a - 6.0f, "la queue s'efface sous la phrase suivante (" + String (a, 1) + " -> " + String (b, 1) + " dB)");
    }

    std::printf ("[8] presets (44,1 et 96 kHz)\n");
    {
        ThrowAudioProcessor p;
        for (double rate : { 44100.0, 96000.0 })
            for (int i = 0; i < p.getNumPrograms(); ++i)
            {
                p.loadPreset (i);
                const auto r = ThrowEngine::render (voice, rate, p.currentSettings());
                bool finite = true;
                for (int ch = 0; ch < 2; ++ch)
                    for (int k = 0; k < r.clip.getNumSamples(); ++k) finite &= std::isfinite (r.clip.getSample (ch, k));
                const float peak = r.clip.getMagnitude (0, r.clip.getNumSamples());
                check (r.ok && finite && peak <= 0.99f && r.thrown.size() == 3,
                       String (rate / 1000.0, 1) + " kHz  " + p.getProgramName (i).paddedRight (' ', 18) + " crête "
                           + String (Decibels::gainToDecibels (peak), 1) + " dBFS, " + String (r.clip.getNumSamples() / rate, 1) + " s");
            }
    }

    std::printf ("[9] plugin\n");
    ThrowAudioProcessor p;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    {
        AudioBuffer<float> b (2, 512); MidiBuffer m;
        for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, 0, voice, ch, (int) (1.0 * sr), 512);
        AudioBuffer<float> ref (b);
        p.processBlock (b, m);
        float diff = 0; for (int n = 0; n < 512; ++n) diff = jmax (diff, std::abs (b.getSample (0, n) - ref.getSample (0, n)));
        check (diff == 0.0f, "le son traverse sans changement");

        p.toggleCapture();
        for (int pos = 0; pos + 512 <= voice.getNumSamples(); pos += 512)
        {
            AudioBuffer<float> blk (2, 512);
            for (int ch = 0; ch < 2; ++ch) blk.copyFrom (ch, 0, voice, ch, pos, 512);
            p.processBlock (blk, m);
        }
        check (p.getCaptureState() == ThrowAudioProcessor::CaptureState::recording, String::fromUTF8 ("la capture démarre au premier son"));
        p.toggleCapture();
        b.clear(); p.processBlock (b, m);
        pump (p, 300);
        const auto info = p.getRenderInfo();
        check (info.file.existsAsFile(), String::fromUTF8 ("clip écrit : ") + info.file.getFileName());
        check (info.thrown.size() == 3, String::fromUTF8 ("le clip capturé jette 3 mots (") + info.status + ")");
        check (clipsDir.getChildFile ("Sources").getNumberOfChildFiles (File::findFiles, "*.wav") == 1, String::fromUTF8 ("la voix capturée est gardée pour le projet"));

        const auto first = info.file;
        setParam (p, ParamID::decay, 0.9f);
        pump (p);
        const auto second = p.getRenderInfo().file;
        check (second.existsAsFile() && second != first && ! first.existsAsFile(), String::fromUTF8 ("un réglage refait le clip, l'ancien (jamais glissé) est supprimé"));

        p.togglePreview();
        float mx = 0;
        for (int i = 0; i < 100; ++i) { b.clear(); p.processBlock (b, m); mx = jmax (mx, b.getMagnitude (0, 512)); }
        check (mx > 0.05f, String::fromUTF8 ("la pré-écoute joue le clip"));
        p.stopPreview();

        p.toggleWord (0);
        check (p.isWordPlaying(), "cliquer un mot le fait entendre");
        pump (p);
        auto thrown = p.getRenderInfo().thrown;
        check (thrown.size() == 4 && thrown.front() == 0, String::fromUTF8 ("le mot cliqué rejoint le throw (") + String ((int) thrown.size()) + " mots)");
        p.toggleWord (0);
        pump (p);
        check (p.getRenderInfo().thrown.size() == 3, "un 2e clic le retire");
        p.toggleWord (1);
        pump (p);
        MemoryBlock state; p.getStateInformation (state);
        ThrowAudioProcessor q;
        q.setPlayConfigDetails (2, 2, sr, 512);
        q.prepareToPlay (sr, 512);
        q.setStateInformation (state.getData(), (int) state.getSize());
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        pump (q, 600);
        check (q.getRenderInfo().thrown == p.getRenderInfo().thrown && q.getRenderInfo().file.existsAsFile(),
               String::fromUTF8 ("à la réouverture du projet, la voix et les mots choisis reviennent"));
        p.resetWords();
        pump (p);
        check (p.getRenderInfo().thrown.size() == 3, String::fromUTF8 ("« Last word of each phrase » revient au choix automatique"));
    }

    std::printf ("[ui] captures\n");
    {
        setParam (p, ParamID::decay, 0.6f);
        pump (p);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
        auto* main = dynamic_cast<ThrowAudioProcessorEditor*> (ed.get());
        check (main != nullptr, String::fromUTF8 ("fenêtre ") + String (ed->getWidth()) + "x" + String (ed->getHeight()));
        if (main == nullptr) return 1;
        MessageManager::getInstance()->runDispatchLoopUntil (300);
        main->getView().refreshNow();
        auto snap = [&] (Component& c, const char* name)
        {
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
            PNGImageFormat png; auto f = outDir.getChildFile (name); f.deleteFile();
            FileOutputStream os (f); png.writeImageToStream (img, os);
        };
        snap (*ed, "ui.png");
        setParam (p, ParamID::mode, 1.0f);
        pump (p);
        main->getView().refreshNow();
        snap (*ed, "ui_delay.png");
        main->getView().setMoreOpen (true);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        snap (*ed, "ui_more.png");
        main->getView().setMoreOpen (false);
        setParam (p, ParamID::mode, 2.0f);
        pump (p);
        main->getView().refreshNow();
        main->getView().showSettings();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        snap (*ed, "ui_settings.png");
        main->getView().showHelp();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        snap (*ed, "ui_help.png");

        ThrowAudioProcessor pe;
        pe.setPlayConfigDetails (2, 2, sr, 512);
        pe.prepareToPlay (sr, 512);
        std::unique_ptr<AudioProcessorEditor> ee (pe.createEditor());
        ee->setBounds (0, 0, ee->getWidth(), ee->getHeight());
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        snap (*ee, "ui_empty.png");
    }

    std::printf (ok ? "\nTout est bon.\n" : "\nDES CONTRÔLES ONT ÉCHOUÉ.\n");
    return ok ? 0 : 1;
}
