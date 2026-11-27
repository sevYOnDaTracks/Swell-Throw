// Banc de test hors-ligne de Swell Throw : le chemin complet du plugin (processBlock), avec des mesures chiffrées.
//   - Sur une vraie voix (3 phrases) : un throw par phrase, déclenché après le silence réglé, sur le dernier mot.
//   - La voix sèche ressort intacte tant qu'aucun throw ne sonne.
//   - Déclenche : une phrase sur deux, phrases longues.
//   - Delay : le premier écho arrive au temps du tempo (1/4 à 120 BPM = 0,5 s).
//   - Un son continu ne déclenche rien tant qu'il ne s'arrête pas ; le silence ne déclenche rien.
//   - Tous les presets, 44,1 et 96 kHz : pas de NaN, niveau raisonnable.
// Écrit des WAV à écouter et des captures PNG de l'interface.
//   SwellThrowTest <dossier de sortie> [voix.wav]
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

using namespace juce;
using swellthrow::Processor;

static bool ok = true;
static String u (const char* s) { return String::fromUTF8 (s); }
static void check (bool cond, const String& what)
{
    std::printf ("  [%s] %s\n", cond ? "ok" : "FAIL", what.toRawUTF8());
    ok &= cond;
}

static void setParam (Processor& p, const char* id, float v)
{
    auto* prm = p.params.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

struct Run
{
    AudioBuffer<float> out;
    std::vector<int64> fires, wordFrom, wordTo;
};

static Run render (Processor& p, const AudioBuffer<float>& in, double sr, int block = 512)
{
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);
    Run r { AudioBuffer<float> (in), {}, {}, {} };
    MidiBuffer midi;
    int64 lastFire = -1;
    for (int s = 0; s < r.out.getNumSamples(); s += block)
    {
        const int n = jmin (block, r.out.getNumSamples() - s);
        AudioBuffer<float> view (r.out.getArrayOfWritePointers(), 2, s, n);
        p.processBlock (view, midi);
        auto& e = p.getEngine();
        if (e.lastThrowStart() != lastFire)
        {
            lastFire = e.lastThrowStart();
            r.fires.push_back (lastFire);
            r.wordFrom.push_back (e.lastWordStart());
            r.wordTo.push_back (e.lastWordEnd());
        }
    }
    return r;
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

// Fins de phrase : dernier échantillon au-dessus de −40 dBFS avant un silence d'au moins 0,6 s.
static std::vector<int> phraseEnds (const AudioBuffer<float>& b, double sr)
{
    std::vector<int> ends;
    const float thr = 0.01f;
    int last = -1, quiet = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        if (std::abs (b.getSample (0, i)) > thr) { last = i; quiet = 0; }
        else if (last >= 0 && ++quiet == (int) (0.6 * sr)) ends.push_back (last);
    }
    return ends;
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

static AudioBuffer<float> difference (const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    AudioBuffer<float> d (a);
    for (int ch = 0; ch < 2; ++ch) d.addFrom (ch, 0, b, ch, 0, b.getNumSamples(), -1.0f);
    return d;
}

static void writeWav (const File& f, const AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> stream (f.createOutputStream());
    if (auto w = wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void setMode (Processor& p, int mode, float sens = 45.0f)
{
    p.setCurrentProgram (0);
    setParam (p, "mode", (float) mode);
    setParam (p, "sens", sens);
    setParam (p, "trigger", 0.0f);
    setParam (p, "reverse", 0.0f);
}

int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();
    ScopedJuceInitialiser_GUI init;
    const File outDir = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "test-out");
    outDir.createDirectory();
    const File voiceFile = argc > 2 ? File::getCurrentWorkingDirectory().getChildFile (argv[2])
                                    : File (__FILE__).getSiblingFile ("voix.wav");
    double sr = 44100.0;
    const auto voice = loadVoice (voiceFile, sr);
    std::printf ("Swell Throw — banc de test (%s, %.1f s)\n", voiceFile.getFileName().toRawUTF8(), voice.getNumSamples() / sr);
    if (voice.getNumSamples() == 0) { std::printf ("voix introuvable\n"); return 1; }

    const auto ends = phraseEnds (voice, sr);
    check (ends.size() == 3, u ("la voix de test a 3 phrases (") + String ((int) ends.size()) + ")");

    {
        std::printf ("Détection sur la voix (mode Reverb, sensibilité 45 %% = 300 ms)\n");
        Processor p;
        setMode (p, 0, 45.0f);
        const auto r = render (p, voice, sr);
        check (r.fires.size() == ends.size(), u ("un throw par phrase (") + String ((int) r.fires.size()) + ")");
        const float wait = swellthrow::silenceMs (0.45f);
        for (size_t k = 0; k < jmin (r.fires.size(), ends.size()); ++k)
        {
            const float afterMs = (float) (r.fires[k] - ends[k]) * 1000.0f / (float) sr;
            const float wordMs = (float) (r.wordTo[k] - r.wordFrom[k]) * 1000.0f / (float) sr;
            const float endGapMs = (float) (r.wordTo[k] - ends[k]) * 1000.0f / (float) sr; // > 0 : le mot garde sa chute
            check (afterMs > wait - 60.0f && afterMs < wait + 60.0f,
                   u ("phrase ") + String ((int) k + 1) + u (" : throw ") + String (roundToInt (afterMs)) + u (" ms après la fin (attendu ≈ ") + String (roundToInt (wait)) + " ms)");
            check (wordMs >= 180.0f && wordMs <= 1000.0f, u ("        dernier mot capté : ") + String (roundToInt (wordMs)) + " ms");
            check (endGapMs > -20.0f && endGapMs < 150.0f, u ("        il va jusqu'au bout de la phrase (") + (endGapMs >= 0 ? "+" : "") + String (roundToInt (endGapMs)) + " ms)");
        }
        const auto wet = difference (r.out, voice);
        if (! r.fires.empty())
        {
            float maxBefore = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < (int) r.fires[0]; ++i) maxBefore = jmax (maxBefore, std::abs (wet.getSample (ch, i)));
            int firstDiff = -1;
            for (int i = 0; i < (int) r.fires[0] && firstDiff < 0; ++i)
                if (std::abs (wet.getSample (0, i)) > 1.0e-6f) firstDiff = i;
            check (maxBefore < 1.0e-6f, u ("voix sèche intacte avant le 1er throw (écart max ") + String (maxBefore, 8)
                                            + u (", 1er écart à ") + String (firstDiff / sr, 3) + " s, throw à " + String (r.fires[0] / sr, 3) + " s)");
            for (size_t k = 0; k < r.fires.size(); ++k)
            {
                const float db = rmsDb (wet, (int) r.fires[k] + (int) (0.05 * sr), (int) (0.5 * sr));
                check (db > -36.0f, u ("throw ") + String ((int) k + 1) + u (" audible dans le silence : ") + String (db, 1) + " dBFS");
            }
        }
        writeWav (outDir.getChildFile ("voix-seche.wav"), voice, sr);
        writeWav (outDir.getChildFile ("throw-reverb.wav"), r.out, sr);
    }

    {
        std::printf ("Sensibilité\n");
        for (float sens : { 0.0f, 100.0f })
        {
            Processor p;
            setMode (p, 0, sens);
            const auto r = render (p, voice, sr);
            const float wait = swellthrow::silenceMs (sens * 0.01f);
            bool good = r.fires.size() == ends.size();
            for (size_t k = 0; good && k < r.fires.size(); ++k)
                good = std::abs ((float) (r.fires[k] - ends[k]) * 1000.0f / (float) sr - wait) < 60.0f;
            check (good, u ("sensibilité ") + String ((int) sens) + u (" % : throws ") + String (roundToInt (wait)) + u (" ms après chaque phrase"));
        }
    }

    {
        std::printf ("Déclenche\n");
        Processor p;
        setMode (p, 0);
        setParam (p, "trigger", 1.0f);
        auto r = render (p, voice, sr);
        check (r.fires.size() == 2, u ("1 phrase sur 2 : ") + String ((int) r.fires.size()) + u (" throws sur 3 phrases"));
        setParam (p, "trigger", 2.0f);
        r = render (p, voice, sr);
        check (r.fires.size() >= 1 && r.fires.size() < 3, u ("phrases longues : ") + String ((int) r.fires.size()) + u (" throws (la phrase courte est sautée)"));
    }

    {
        std::printf ("Delay synchronisé\n");
        Processor p;
        setMode (p, 1);
        setParam (p, "size", 55.0f); // 1/4
        setParam (p, "decay", 50.0f);
        const auto r = render (p, voice, sr); // pas d'hôte : 120 BPM
        const auto wet = difference (r.out, voice);
        if (! r.fires.empty())
        {
            int first = -1;
            for (int i = (int) r.fires[0]; i < wet.getNumSamples() && first < 0; ++i)
                if (std::abs (wet.getSample (0, i)) > 0.01f || std::abs (wet.getSample (1, i)) > 0.01f) first = i;
            const float ms = (float) (first - r.fires[0]) * 1000.0f / (float) sr;
            check (first > 0 && std::abs (ms - 500.0f) < 40.0f, u ("1er écho ") + String (roundToInt (ms)) + u (" ms après le throw (1/4 à 120 BPM = 500 ms)"));
        }
        writeWav (outDir.getChildFile ("throw-delay.wav"), r.out, sr);
        setParam (p, "mode", 2.0f);
        writeWav (outDir.getChildFile ("throw-les-deux.wav"), render (p, voice, sr).out, sr);
        setParam (p, "mode", 0.0f);
        setParam (p, "reverse", 1.0f);
        writeWav (outDir.getChildFile ("throw-reverse.wav"), render (p, voice, sr).out, sr);
    }

    {
        std::printf ("Sons qui ne sont pas des phrases\n");
        Processor p;
        setMode (p, 2);
        AudioBuffer<float> held (2, (int) (5.0 * sr));
        held.clear();
        Random rnd (3);
        for (int i = 0; i < (int) (3.0 * sr); ++i)
        {
            const float v = 0.2f * (rnd.nextFloat() * 2.0f - 1.0f);
            held.setSample (0, i, v); held.setSample (1, i, v);
        }
        const auto r = render (p, held, sr);
        check (r.fires.size() == 1 && r.fires[0] > (int64) (3.0 * sr), u ("son continu de 3 s : un seul throw, après son arrêt"));
        AudioBuffer<float> silence (2, (int) (3.0 * sr));
        silence.clear();
        const auto s = render (p, silence, sr);
        check (s.fires.empty() && s.out.getMagnitude (0, s.out.getNumSamples()) == 0.0f, u ("silence : aucun throw, sortie nulle"));
    }

    {
        std::printf ("Presets\n");
        for (double rate : { 44100.0, 96000.0 })
            for (int i = 0; i < (int) Processor::presets().size(); ++i)
            {
                Processor p;
                p.setCurrentProgram (i);
                const auto r = render (p, voice, rate);
                bool finite = true;
                for (int ch = 0; ch < 2; ++ch)
                    for (int k = 0; k < r.out.getNumSamples(); ++k) finite &= std::isfinite (r.out.getSample (ch, k));
                const float peak = r.out.getMagnitude (0, r.out.getNumSamples());
                const auto wet = difference (r.out, voice);
                const float wetDb = rmsDb (wet, 0, wet.getNumSamples());
                check (finite && peak < 1.6f && r.fires.size() >= 2 && wetDb > -45.0f,
                       String (rate / 1000.0, 1) + " kHz  " + p.getProgramName (i).paddedRight (' ', 20) + " throws " + String ((int) r.fires.size())
                           + u ("  crête ") + String (Decibels::gainToDecibels (peak), 1) + u (" dBFS  throw ") + String (wetDb, 1) + " dB");
                if (rate == 44100.0)
                    writeWav (outDir.getChildFile ("preset-" + String (i + 1) + ".wav"), r.out, rate);
            }
    }

    {
        std::printf ("Taille d'ouverture\n");
        {
            Processor p;
            std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
            check (ed->getWidth() == 960 && ed->getHeight() == 660, u ("nouvelle instance ouverte à 100 % (") + String (ed->getWidth()) + "x" + String (ed->getHeight()) + ")");
        }
        {
            Processor a;
            { std::unique_ptr<AudioProcessorEditor> ed (a.createEditor()); ed->setSize (1200, 825); }
            MemoryBlock state; a.getStateInformation (state);
            Processor b; b.setStateInformation (state.getData(), (int) state.getSize());
            std::unique_ptr<AudioProcessorEditor> ed (b.createEditor());
            check (ed->getWidth() == 1200, u ("taille sauvegardée conservée (") + String (ed->getWidth()) + "x" + String (ed->getHeight()) + ")");
        }
    }

    {
        std::printf ("Captures\n");
        // on joue la voix jusqu'à un moment choisi (en secondes) pour que le hero montre la phrase et son throw
        struct Shot { int preset; int mode; bool more; double until; const char* name; int width = 960; };
        const double t3 = ends.size() == 3 ? ends[2] / sr : 8.0;
        for (auto s : { Shot { 0, 2, false, t3 + 1.3, "ui-les-deux.png" }, Shot { 0, 1, false, t3 + 1.3, "ui-delay.png" },
                        Shot { 2, 0, true, t3 + 1.3, "ui-reverb-plus.png" }, Shot { 0, 2, false, 0.0, "ui-vide.png" },
                        Shot { 3, 1, true, t3 + 1.0, "ui-grand.png", 1440 }, Shot { 6, 0, false, t3 + 1.0, "ui-petit.png", 600 } })
        {
            Processor p;
            p.setCurrentProgram (s.preset);
            setParam (p, "mode", (float) s.mode);
            if (s.until > 0.0)
            {
                AudioBuffer<float> part (2, jmin (voice.getNumSamples(), (int) (s.until * sr)));
                for (int ch = 0; ch < 2; ++ch) part.copyFrom (ch, 0, voice, ch, 0, part.getNumSamples());
                if ((int) (s.until * sr) > voice.getNumSamples())
                {
                    AudioBuffer<float> longer (2, (int) (s.until * sr));
                    longer.clear();
                    for (int ch = 0; ch < 2; ++ch) longer.copyFrom (ch, 0, part, ch, 0, part.getNumSamples());
                    part = longer;
                }
                render (p, part, sr);
            }
            std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
            if (auto* e = dynamic_cast<swellthrow::Editor*> (ed.get())) e->setMoreOpen (s.more);
            ed->setSize (s.width, s.width * 660 / 960);
            check (ed->getWidth() == s.width, u ("taille de fenêtre ") + String (ed->getWidth()) + "x" + String (ed->getHeight()));
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, s.width > 1000 ? 1.0f : 2.0f);
            auto f = outDir.getChildFile (s.name);
            f.deleteFile();
            PNGImageFormat png;
            if (auto os = std::unique_ptr<FileOutputStream> (f.createOutputStream())) png.writeImageToStream (img, *os);
            check (f.existsAsFile(), String ("capture ") + s.name);
        }
    }

    std::printf (ok ? "\nTout est bon.\n" : "\nDES CONTRÔLES ONT ÉCHOUÉ.\n");
    return ok ? 0 : 1;
}
