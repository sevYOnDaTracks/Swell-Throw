#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

// Moteur hors ligne de Swell Throw : trouve les phrases et leurs mots dans une voix,
// puis rend un clip « voix + throw » : le dernier mot de chaque phrase (ou les mots choisis)
// part dans une reverb, un delay calé sur le tempo, ou les deux. Le reste de la voix reste sec.
namespace ThrowEngine
{
    enum Mode { reverbMode = 0, delayMode = 1, bothMode = 2 };
    enum Rise { riseOff = 0, riseOnly = 1, riseAndTail = 2 };

    struct Settings
    {
        double bpm    = 120.0;
        int    mode   = bothMode;
        float  size   = 0.6f;    // 0..1 : taille de la salle (reverb)
        int    time   = 1;       // division du delay : index dans timeNames()
        float  decay  = 0.55f;   // 0..1 : durée de la queue (reverb) / répétitions (delay)
        float  tone   = 0.55f;   // 0..1 : sombre ↔ brillant
        float  duck   = 0.0f;    // 0..1 : le throw s'efface quand la voix reprend
        float  mix    = 0.7f;    // 0..1 : niveau du throw (la voix sèche reste à 100 %)
        float  delayMix  = 0.55f;// 0..1 : en Both, niveau du delay
        float  reverbMix = 0.7f; // 0..1 : en Both, niveau de la reverb (Mix ne sert pas en Both)
        float  gapMs  = 300.0f;  // silence qui sépare deux phrases
        float  width  = 0.8f;    // 0..1 : mono ↔ large (ping-pong en delay)
        int    rise   = riseOff; // reverse : le throw monte avant le mot
        bool   throwOnly = false;// le clip ne contient que le throw
        float  gainDb = 0.0f;
        std::vector<int> words;  // mots qui reçoivent le throw ; vide = le dernier de chaque phrase
        bool   customWords = false;
    };

    struct Word { int start = 0, end = 0, phrase = 0; bool last = false; };

    struct Result
    {
        juce::AudioBuffer<float> clip;
        std::vector<int> thrown;                       // index des mots envoyés
        std::vector<std::pair<int, int>> regions;      // dans le clip : du début du mot (ou de la montée) à la fin de sa queue
        int preroll = 0;                               // échantillons ajoutés en tête (montée avant le 1er mot)
        int phrases = 0, wordsFound = 0;
        bool ok = false;
    };

    const juce::StringArray& timeNames();
    double timeBeats (int index);
    float reverbSeconds (float decay);
    int repeatsFor (float decay);
    juce::String roomName (float size);

    std::vector<Word> findWords (const juce::AudioBuffer<float>& source, double sr, float gapMs);
    std::vector<int> defaultThrows (const std::vector<Word>&);
    Result render (const juce::AudioBuffer<float>& source, double sr, const Settings&);
    std::vector<float> peaks (const juce::AudioBuffer<float>& b, int columns);

    // Reverb à réseau de retards (8 lignes, matrice de Hadamard), modulée, amortie.
    class Reverb
    {
    public:
        void prepare (double sampleRate);
        void reset();
        void setParams (float size, float seconds, float tone);
        void process (float inL, float inR, float& outL, float& outR);
    private:
        static constexpr int lines = 8;
        struct Line { std::vector<float> buf; int write = 0; float length = 0, target = 0, gain = 0, lp = 0; };
        struct Allpass { std::vector<float> buf; int pos = 0; };
        float read (const Line&, float delay) const;
        float allpass (Allpass&, float x, float g);
        double sr = 44100.0;
        std::array<Line, lines> line;
        std::array<Allpass, 4> diffuser;
        std::vector<float> pre; int preWrite = 0; float preDelay = 0, preTarget = 0;
        float damp = 0.3f;
        double lfo = 0.0;
    };

    // Delay ping-pong calé sur le tempo, filtré à chaque passage.
    class TempoDelay
    {
    public:
        void prepare (double sampleRate, double maxSeconds);
        void reset();
        void process (float inL, float inR, float& outL, float& outR, float delaySamples, float feedback, float lpCoef);
    private:
        float read (const std::vector<float>&, float delay) const;
        double sr = 44100.0;
        std::vector<float> bufL, bufR;
        int write = 0;
        float lpL = 0, lpR = 0, hpL = 0, hpR = 0;
    };
}
