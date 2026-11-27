#include "ThrowEngine.h"

namespace swellthrow
{
using namespace juce;

namespace
{
constexpr float baseMs[8] { 37.1f, 41.3f, 47.9f, 53.3f, 61.7f, 67.1f, 73.9f, 83.3f };
constexpr float diffMs[4] { 4.77f, 3.59f, 12.73f, 9.31f };
constexpr float maxScale = 1.7f;

void hadamard8 (float* v)
{
    for (int h = 1; h < 8; h <<= 1)
        for (int i = 0; i < 8; i += h * 2)
            for (int j = i; j < i + h; ++j)
            {
                const float a = v[j], b = v[j + h];
                v[j] = a + b;
                v[j + h] = a - b;
            }
    for (int i = 0; i < 8; ++i) v[i] *= 0.35355339f; // 1/√8 : matrice unitaire
}
float onePole (double sr, float hz) { return 1.0f - std::exp (-MathConstants<float>::twoPi * hz / (float) sr); }
} // namespace

// ------------------------------------------------------------------ reverb

void Reverb::prepare (double sampleRate)
{
    sr = sampleRate;
    for (int i = 0; i < lines; ++i)
        line[(size_t) i].buf.assign ((size_t) (baseMs[i] * maxScale * 0.001 * sr + 0.002 * sr) + 8, 0.0f);
    for (int i = 0; i < 4; ++i)
        diffuser[(size_t) i].buf.assign ((size_t) (diffMs[i] * 0.001 * sr) + 1, 0.0f);
    pre.assign ((size_t) (0.06 * sr) + 4, 0.0f);
    reset();
}

void Reverb::reset()
{
    for (auto& l : line) { std::fill (l.buf.begin(), l.buf.end(), 0.0f); l.write = 0; l.lp = 0; l.length = l.target; }
    for (auto& d : diffuser) { std::fill (d.buf.begin(), d.buf.end(), 0.0f); d.pos = 0; }
    std::fill (pre.begin(), pre.end(), 0.0f);
    preWrite = 0;
    preDelay = preTarget;
    lfo = 0.0;
}

void Reverb::setParams (float size, float rt60, float tone)
{
    const float scale = 0.45f + 1.2f * jlimit (0.0f, 1.0f, size);
    seconds = jmax (0.2f, rt60);
    for (int i = 0; i < lines; ++i)
    {
        auto& l = line[(size_t) i];
        l.target = baseMs[i] * scale * 0.001f * (float) sr;
        if (l.length <= 0.0f) l.length = l.target;
        l.gain = std::pow (10.0f, -3.0f * l.target / (seconds * (float) sr));
    }
    preTarget = (0.008f + 0.032f * size) * (float) sr;
    // amortissement : de 2,5 kHz (sombre) à 14 kHz (brillant)
    damp = onePole (sr, 2500.0f * std::pow (5.6f, (tone + 1.0f) * 0.5f));
}

float Reverb::read (const Line& l, float delay) const
{
    const int size = (int) l.buf.size();
    float pos = (float) l.write - delay;
    while (pos < 0.0f) pos += (float) size;
    const int i0 = (int) pos;
    const float f = pos - (float) i0;
    const float a = l.buf[(size_t) (i0 % size)], b = l.buf[(size_t) ((i0 + 1) % size)];
    return a + f * (b - a);
}

float Reverb::allpass (Allpass& a, float x, float g)
{
    const float d = a.buf[(size_t) a.pos];
    const float y = d - g * x;
    a.buf[(size_t) a.pos] = x + g * y;
    if (++a.pos >= (int) a.buf.size()) a.pos = 0;
    return y;
}

void Reverb::process (float inL, float inR, float& outL, float& outR)
{
    // pré-délai
    const int psize = (int) pre.size();
    pre[(size_t) preWrite] = 0.5f * (inL + inR);
    preDelay += (preTarget - preDelay) * 0.0005f;
    int rp = preWrite - (int) preDelay;
    if (rp < 0) rp += psize;
    float x = pre[(size_t) rp];
    if (++preWrite >= psize) preWrite = 0;

    for (auto& d : diffuser) x = allpass (d, x, 0.62f);

    lfo += 0.5 / sr;
    if (lfo > 1.0) lfo -= 1.0;
    const float depth = 0.00035f * (float) sr;

    float v[lines], o[lines];
    for (int i = 0; i < lines; ++i)
    {
        auto& l = line[(size_t) i];
        l.length += (l.target - l.length) * 0.0004f; // changement de taille sans clic
        float delay = l.length;
        if (i < 4) delay += depth * (float) std::sin (MathConstants<double>::twoPi * lfo + i * MathConstants<double>::halfPi);
        o[i] = read (l, delay);
        l.lp += damp * (o[i] - l.lp);
        v[i] = l.lp * l.gain;
    }
    hadamard8 (v);
    static constexpr float sign[lines] { 1, -1, 1, 1, -1, 1, -1, -1 };
    for (int i = 0; i < lines; ++i)
    {
        auto& l = line[(size_t) i];
        l.buf[(size_t) l.write] = v[i] + x * sign[i] * 0.45f;
        if (++l.write >= (int) l.buf.size()) l.write = 0;
    }
    outL = 0.42f * (o[0] - o[2] + o[4] - o[6] + 0.5f * (o[1] + o[7]));
    outR = 0.42f * (o[1] - o[3] + o[5] - o[7] + 0.5f * (o[2] - o[4]));
}

// ------------------------------------------------------------------ delay

void TempoDelay::prepare (double sampleRate)
{
    sr = sampleRate;
    bufL.assign ((size_t) (2.6 * sr) + 4, 0.0f);
    bufR.assign (bufL.size(), 0.0f);
    reset();
}

void TempoDelay::reset()
{
    std::fill (bufL.begin(), bufL.end(), 0.0f);
    std::fill (bufR.begin(), bufR.end(), 0.0f);
    write = 0;
    time = 0.0f;
    lpL = lpR = hpL = hpR = 0.0f;
}

float TempoDelay::read (const std::vector<float>& b, int w, float delay) const
{
    const int size = (int) b.size();
    float pos = (float) w - delay;
    while (pos < 0.0f) pos += (float) size;
    const int i0 = (int) pos;
    const float f = pos - (float) i0;
    return b[(size_t) (i0 % size)] + f * (b[(size_t) ((i0 + 1) % size)] - b[(size_t) (i0 % size)]);
}

void TempoDelay::process (float inL, float inR, float& outL, float& outR, float seconds, float feedback, bool pingPong, float lpCoef)
{
    const float target = jlimit (1.0f, (float) bufL.size() - 4.0f, seconds * (float) sr);
    if (time <= 0.0f) time = target;
    time += (target - time) * 0.0008f; // glissement doux si le tempo change
    const float yl = read (bufL, write, time), yr = read (bufR, write, time);

    // chaque passage est filtré : grave coupé à 160 Hz, aigus selon le ton
    const float hpc = onePole (sr, 160.0f);
    auto filt = [&] (float x, float& lp, float& hp)
    {
        lp += lpCoef * (x - lp);
        hp += hpc * (lp - hp);
        return lp - hp;
    };
    const float fl = filt (yl, lpL, hpL), fr = filt (yr, lpR, hpR);
    if (pingPong)
    {
        bufL[(size_t) write] = 0.5f * (inL + inR) + feedback * fr;
        bufR[(size_t) write] = feedback * fl;
    }
    else
    {
        bufL[(size_t) write] = inL + feedback * fl;
        bufR[(size_t) write] = inR + feedback * fr;
    }
    if (++write >= (int) bufL.size()) write = 0;
    outL = yl;
    outR = yr;
}

// ------------------------------------------------------------------ moteur

void ThrowEngine::prepare (double sampleRate, int, int channels)
{
    sr = sampleRate;
    numChannels = jmax (1, channels);
    histSize = (int) (4.0 * sr);
    history.setSize (2, histSize);
    capture.setSize (2, (int) (1.2 * sr) + 8);
    attackCoef = std::exp (-1.0f / (0.0005f * (float) sr));
    releaseCoef = std::exp (-1.0f / (0.030f * (float) sr));
    fastRelease = std::exp (-1.0f / (0.006f * (float) sr)); // suit les petits creux entre les mots
    peakDecay = std::exp (-1.0f / (3.0f * (float) sr));
    localDecay = std::exp (-1.0f / (0.15f * (float) sr));
    columnLength = jmax (1, (int) (columnSeconds * sr));
    reverb.prepare (sr);
    delay.prepare (sr);
    wetGain.reset (sr, 0.05);
    outGain.reset (sr, 0.05);
    outGain.setCurrentAndTargetValue (1.0f); // sinon la sortie démarrerait à 0 puis remonterait
    reset();
}

void ThrowEngine::reset()
{
    history.clear();
    capture.clear();
    now = 0;
    env = fastEnv = peakRef = localPeak = 0.0f;
    inVoice = inDip = phraseActive = false;
    dipCount = 0;
    lastAbove = phraseStart = 0;
    onsetCount = phraseIndex = 0;
    captureLength = 0;
    playPos = -1;
    lastFireAt = lastWordFrom = lastWordTo = -1;
    reverb.reset();
    delay.reset();
    tiltLpL = tiltLpR = wetLevel = 0.0f;
    columnPos = 0;
    colDry = colWet = 0.0f;
    for (int i = 0; i < displayColumns; ++i) { dispDry[(size_t) i] = 0.0f; dispWet[(size_t) i] = 0.0f; dispFlag[(size_t) i] = 0; }
    columnsWritten = 0;
    state = 0;
}

void ThrowEngine::detect (float level, const Settings& s)
{
    env = level > env ? level + attackCoef * (env - level) : level + releaseCoef * (env - level);
    fastEnv = level > fastEnv ? level + attackCoef * (fastEnv - level) : level + fastRelease * (fastEnv - level);
    peakRef = jmax (env, peakRef * peakDecay);
    localPeak = jmax (env, localPeak * localDecay);

    // seuils relatifs à la voix (−22 dB / −27 dB sous ses crêtes récentes), avec un plancher absolu
    const float thrOn = jmax (0.004f, peakRef * 0.08f);
    const float thrOff = jmax (0.0025f, peakRef * 0.045f);
    auto addOnset = [this] (int64 at) { onsets[(size_t) (onsetCount++ % (int) onsets.size())] = at; };

    if (env > thrOn && ! inVoice)
    {
        inVoice = true;
        if (! phraseActive) { phraseActive = true; phraseStart = now; ++phraseIndex; }
        addOnset (now - (int64) (0.010 * sr)); // garde l'attaque de la consonne
        inDip = false;
        dipCount = 0;
        localPeak = env;
    }
    if (env > thrOff) lastAbove = now;
    if (inVoice && env < thrOff) inVoice = false;

    // dans la phrase : un creux net puis une remontée = début d'un nouveau mot
    if (inVoice)
    {
        const float dipLevel = jmax (thrOff, localPeak * 0.3f);
        if (fastEnv < dipLevel)
        {
            if (++dipCount >= (int) (0.006 * sr)) inDip = true;
        }
        else
        {
            if (inDip && fastEnv > dipLevel * 2.0f)
            {
                addOnset (now - (int64) (0.012 * sr));
                inDip = false;
                localPeak = fastEnv;
            }
            if (fastEnv > dipLevel * 2.0f) dipCount = 0;
        }
    }

    const auto wait = (int64) (silenceMs (s.sens) * 0.001f * (float) sr);
    if (phraseActive && ! inVoice && now - lastAbove >= wait)
        fire (s);
}

void ThrowEngine::fire (const Settings& s)
{
    phraseActive = false;
    const int64 end = jmin (now, lastAbove + (int64) (0.03 * sr)); // garde la chute naturelle du mot
    const int64 minLen = (int64) (0.25 * sr), maxLen = (int64) capture.getNumSamples() - 8;

    // le dernier départ de mot qui laisse au moins 250 ms de son
    int64 start = -1;
    const int stored = jmin (onsetCount, (int) onsets.size());
    for (int k = 0; k < stored; ++k)
    {
        const int64 o = onsets[(size_t) ((onsetCount - 1 - k) % (int) onsets.size())];
        if (o < phraseStart - (int64) (0.02 * sr)) break;
        if (end - o >= minLen) { start = o; break; }
    }
    if (start < 0) start = phraseStart - (int64) (0.01 * sr);
    start = jmax (start, end - maxLen, now - (int64) histSize + 1, (int64) 0);
    if (end - start < (int64) (0.03 * sr)) return;

    bool go = true;
    if (s.trigger == 1) go = (phraseIndex % 2) == 1;                         // une phrase sur deux (la 1re, la 3e…)
    if (s.trigger == 2) go = (lastAbove - phraseStart) >= (int64) (1.5 * sr); // phrases d'au moins 1,5 s
    if (! go) return;

    captureLength = (int) (end - start);
    const int fade = jmin (captureLength / 2, (int) (0.004 * sr));
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* dst = capture.getWritePointer (ch);
        const auto* src = history.getReadPointer (ch);
        for (int i = 0; i < captureLength; ++i)
        {
            float g = 1.0f;
            if (i < fade) g = (float) i / (float) fade;
            else if (i >= captureLength - fade) g = (float) (captureLength - 1 - i) / (float) fade;
            dst[i] = src[(size_t) ((start + i) % histSize)] * g;
        }
    }
    playPos = 0;
    playReversed = s.reverse && s.mode != 1;
    lastFireAt = now;
    lastWordFrom = start;
    lastWordTo = end;
    ++throwCount;
    markColumns (start, end);
}

void ThrowEngine::markColumns (int64 from, int64 to)
{
    const int64 written = columnsWritten.load();
    for (int64 c = from / columnLength; c <= to / columnLength; ++c)
        if (c >= written - displayColumns + 1 && c <= written)
            dispFlag[(size_t) (c % displayColumns)] = 1;
}

void ThrowEngine::process (AudioBuffer<float>& buffer, const Settings& s)
{
    const int n = buffer.getNumSamples();
    const int chans = jmin (buffer.getNumChannels(), numChannels);
    if (chans <= 0 || n <= 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;

    reverb.setParams (s.size, reverbSeconds (s.decay), s.tone);
    const float delaySeconds = jmin (2.5f, divisionBeats (divisionIndex (s.size)) * 60.0f / (float) jlimit (40.0, 300.0, s.bpm));
    const int reps = repeatsFor (s.decay);
    const float feedback = std::pow (0.03f, 1.0f / (float) reps);
    const float lpCoef = onePole (sr, 2000.0f * std::pow (6.0f, (s.tone + 1.0f) * 0.5f));
    const float tiltCoef = onePole (sr, 900.0f);
    const float gHigh = Decibels::decibelsToGain (s.tone * 6.0f), gLow = Decibels::decibelsToGain (-s.tone * 2.5f);
    const float wetDecay = std::exp (-1.0f / (0.05f * (float) sr));
    wetGain.setTargetValue (s.mix * (s.mode == 1 ? 0.85f : 1.0f));
    outGain.setTargetValue (Decibels::decibelsToGain (s.outputDb));

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;
        const int hp = (int) (now % histSize);
        history.setSample (0, hp, inL);
        history.setSample (1, hp, inR);
        detect (jmax (std::abs (inL), std::abs (inR)), s);

        // le mot capturé est rejoué une fois dans les effets
        float cL = 0.0f, cR = 0.0f;
        if (playPos >= 0)
        {
            const int idx = playReversed ? captureLength - 1 - playPos : playPos;
            cL = capture.getSample (0, idx);
            cR = capture.getSample (1, idx);
            if (++playPos >= captureLength) playPos = -1;
        }

        float dL, dR, rL, rR;
        const bool toDelay = s.mode != 0;
        delay.process (toDelay ? cL : 0.0f, toDelay ? cR : 0.0f, dL, dR, delaySeconds, feedback, s.pingPong, lpCoef);
        const float revInL = s.mode == 0 ? cL : s.mode == 2 ? 0.3f * cL + 0.8f * dL : 0.0f;
        const float revInR = s.mode == 0 ? cR : s.mode == 2 ? 0.3f * cR + 0.8f * dR : 0.0f;
        reverb.process (revInL, revInR, rL, rR);

        float wL, wR;
        if (s.mode == 0) { wL = rL; wR = rR; }
        else if (s.mode == 1) { wL = dL; wR = dR; }
        else { wL = 0.75f * dL + rL; wR = 0.75f * dR + rR; }

        // ton : inclinaison du throw autour de 900 Hz
        tiltLpL += tiltCoef * (wL - tiltLpL);
        tiltLpR += tiltCoef * (wR - tiltLpR);
        wL = tiltLpL * gLow + (wL - tiltLpL) * gHigh;
        wR = tiltLpR * gLow + (wR - tiltLpR) * gHigh;

        const float wg = wetGain.getNextValue(), og = outGain.getNextValue();
        wL *= wg;
        wR *= wg;
        L[i] = (inL + wL) * og;
        if (R != nullptr) R[i] = (inR + wR) * og;

        const float wetAbs = jmax (std::abs (wL), std::abs (wR));
        wetLevel = jmax (wetAbs, wetLevel * wetDecay);
        colDry = jmax (colDry, std::abs (inL), std::abs (inR));
        colWet = jmax (colWet, wetAbs);
        if (++columnPos >= columnLength)
        {
            const int64 c = columnsWritten.load();
            const auto slot = (size_t) (c % displayColumns);
            dispDry[slot] = colDry;
            dispWet[slot] = colWet;
            dispFlag[(size_t) ((c + 1) % displayColumns)] = 0; // la colonne suivante repart sans marque
            columnsWritten = c + 1;
            columnPos = 0;
            colDry = colWet = 0.0f;
        }
        ++now;
    }

    State st = State::idle;
    if (inVoice || now - lastAbove < (int64) (0.03 * sr)) st = State::voice;
    else if (phraseActive) st = State::waiting;
    else if (wetLevel > 0.002f) st = State::throwing;
    state = (int) st;
}
} // namespace swellthrow
