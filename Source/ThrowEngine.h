#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <vector>

namespace swellthrow
{
// Réglages lus à chaque bloc (valeurs normalisées).
struct Settings
{
    int mode = 2;          // 0 = Reverb, 1 = Delay, 2 = Les deux (le delay part dans la reverb)
    float sens = 0.45f;    // 0..1 : silence attendu avant le throw, 120..520 ms
    float tone = 0.1f;     // -1..1 : sombre ↔ brillant
    float size = 0.62f;    // 0..1 : taille de la salle, ou division du tempo en delay
    float decay = 0.58f;   // 0..1 : durée de la queue, ou nombre de répétitions
    float mix = 0.7f;      // 0..1 : niveau du throw (la voix sèche reste à 100 %)
    int trigger = 0;       // 0 = chaque phrase, 1 = une phrase sur deux, 2 = phrases longues
    bool reverse = false;  // le mot part à l'envers dans la reverb
    bool pingPong = true;  // delay : échos gauche / droite
    float outputDb = 0.0f;
    double bpm = 120.0;
};

inline float silenceMs (float sens) { return 120.0f + 400.0f * sens; }
inline float reverbSeconds (float decay) { return 0.8f + 7.2f * decay; }
inline int repeatsFor (float decay) { return 1 + juce::roundToInt (decay * 7.0f); }
inline int divisionIndex (float size) { return juce::jlimit (0, 5, (int) (size * 6.0f)); }
inline float divisionBeats (int i) { static constexpr float b[] { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f }; return b[juce::jlimit (0, 5, i)]; }
inline const char* divisionName (int i)
{
    static constexpr const char* n[] { "1/16", "1/8", "1/8 point\xc3\xa9" "e", "1/4", "1/4 point\xc3\xa9" "e", "1/2" };
    return n[juce::jlimit (0, 5, i)];
}
inline const char* roomName (float size) { return size < 0.3f ? "Pi\xc3\xa8" "ce" : size < 0.55f ? "Studio" : size < 0.8f ? "Salle" : "Cath\xc3\xa9" "drale"; }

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
    float seconds = 3.0f, damp = 0.3f;
    double lfo = 0.0;
};

// Delay synchronisé au tempo, ping-pong ou centré, filtré à chaque passage.
class TempoDelay
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (float inL, float inR, float& outL, float& outR, float seconds, float feedback, bool pingPong, float lpCoef);
private:
    float read (const std::vector<float>&, int write, float delay) const;
    double sr = 44100.0;
    std::vector<float> bufL, bufR;
    int write = 0;
    float time = 0.0f, lpL = 0, lpR = 0, hpL = 0, hpR = 0;
};

class ThrowEngine
{
public:
    void prepare (double sampleRate, int maxBlock, int channels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    // ---- pour l'interface (écrit par le thread audio, lu par l'éditeur)
    static constexpr int displayColumns = 300;
    static constexpr double columnSeconds = 0.018;
    enum class State { idle = 0, voice, waiting, throwing };
    std::array<std::atomic<float>, displayColumns> dispDry {}, dispWet {};
    std::array<std::atomic<int>, displayColumns> dispFlag {}; // 1 = mot envoyé dans le throw
    std::atomic<juce::int64> columnsWritten { 0 };
    std::atomic<int> state { 0 }, throwCount { 0 };

    // ---- pour les tests
    juce::int64 lastThrowStart() const noexcept { return lastFireAt; }
    juce::int64 lastWordStart() const noexcept { return lastWordFrom; }
    juce::int64 lastWordEnd() const noexcept { return lastWordTo; }

private:
    void detect (float level, const Settings&);
    void fire (const Settings&);
    void markColumns (juce::int64 from, juce::int64 to);

    double sr = 44100.0;
    int numChannels = 2;

    // historique de la voix (pour récupérer le dernier mot après coup)
    juce::AudioBuffer<float> history;
    int histSize = 0;
    juce::int64 now = 0; // échantillons écoulés

    // détection
    float env = 0, fastEnv = 0, peakRef = 0, localPeak = 0;
    float attackCoef = 0, releaseCoef = 0, fastRelease = 0, peakDecay = 0, localDecay = 0;
    bool inVoice = false, inDip = false, phraseActive = false;
    int dipCount = 0;
    juce::int64 lastAbove = 0, phraseStart = 0;
    std::array<juce::int64, 16> onsets {};
    int onsetCount = 0, phraseIndex = 0;

    // mot capturé, rejoué dans les effets
    juce::AudioBuffer<float> capture;
    int captureLength = 0, playPos = -1;
    bool playReversed = false;
    juce::int64 lastFireAt = -1, lastWordFrom = -1, lastWordTo = -1;

    Reverb reverb;
    TempoDelay delay;
    float tiltLpL = 0, tiltLpR = 0, wetLevel = 0;
    juce::SmoothedValue<float> wetGain, outGain;

    // affichage
    int columnLength = 1, columnPos = 0;
    float colDry = 0, colWet = 0;
};
} // namespace swellthrow
