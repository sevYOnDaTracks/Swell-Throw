#include "ThrowEngine.h"
#include "SwellLang.h"

namespace ThrowEngine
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

const StringArray& timeNames()
{
    static const StringArray n { "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
    return n;
}
double timeBeats (int i) { static constexpr double b[] { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 }; return b[jlimit (0, 5, i)]; }
float reverbSeconds (float decay) { return 0.8f + 7.2f * decay; }
int repeatsFor (float decay) { return 1 + roundToInt (decay * 7.0f); }
String roomName (float size)
{
    return size < 0.3f  ? swell::tr ("Room", "Pièce", "Sala")
         : size < 0.55f ? swell::tr ("Studio", "Studio", "Estudio")
         : size < 0.8f  ? swell::tr ("Hall", "Salle", "Auditorio")
                        : swell::tr ("Cathedral", "Cathédrale", "Catedral");
}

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
    const float seconds = jmax (0.2f, rt60);
    for (int i = 0; i < lines; ++i)
    {
        auto& l = line[(size_t) i];
        l.target = baseMs[i] * scale * 0.001f * (float) sr;
        l.length = l.target;
        l.gain = std::pow (10.0f, -3.0f * l.target / (seconds * (float) sr));
    }
    preTarget = preDelay = (0.008f + 0.032f * size) * (float) sr;
    // amortissement : de 2,5 kHz (sombre) à 14 kHz (brillant)
    damp = onePole (sr, 2500.0f * std::pow (5.6f, jlimit (0.0f, 1.0f, tone)));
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
    const int psize = (int) pre.size();
    pre[(size_t) preWrite] = 0.5f * (inL + inR);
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

void TempoDelay::prepare (double sampleRate, double maxSeconds)
{
    sr = sampleRate;
    bufL.assign ((size_t) (maxSeconds * sr) + 8, 0.0f);
    bufR.assign (bufL.size(), 0.0f);
    reset();
}

void TempoDelay::reset()
{
    std::fill (bufL.begin(), bufL.end(), 0.0f);
    std::fill (bufR.begin(), bufR.end(), 0.0f);
    write = 0;
    lpL = lpR = hpL = hpR = 0.0f;
}

float TempoDelay::read (const std::vector<float>& b, float delay) const
{
    const int size = (int) b.size();
    float pos = (float) write - delay;
    while (pos < 0.0f) pos += (float) size;
    const int i0 = (int) pos;
    const float f = pos - (float) i0;
    return b[(size_t) (i0 % size)] + f * (b[(size_t) ((i0 + 1) % size)] - b[(size_t) (i0 % size)]);
}

void TempoDelay::process (float inL, float inR, float& outL, float& outR, float delaySamples, float feedback, float lpCoef)
{
    const float d = jlimit (1.0f, (float) bufL.size() - 4.0f, delaySamples);
    const float yl = read (bufL, d), yr = read (bufR, d);
    const float hpc = onePole (sr, 160.0f);
    auto filt = [&] (float x, float& lp, float& hp)
    {
        lp += lpCoef * (x - lp);
        hp += hpc * (lp - hp);
        return lp - hp;
    };
    const float fl = filt (yl, lpL, hpL), fr = filt (yr, lpR, hpR);
    // ping-pong : l'entrée part à gauche, chaque passage change de côté
    bufL[(size_t) write] = 0.5f * (inL + inR) + feedback * fr;
    bufR[(size_t) write] = feedback * fl;
    if (++write >= (int) bufL.size()) write = 0;
    outL = yl;
    outR = yr;
}

// ------------------------------------------------------------------ mots et phrases

std::vector<Word> findWords (const AudioBuffer<float>& src, double sr, float gapMs)
{
    std::vector<Word> words;
    const int n = src.getNumSamples(), chs = src.getNumChannels();
    if (n == 0 || chs == 0) return words;

    const float attack = std::exp (-1.0f / (0.0005f * (float) sr));
    const float release = std::exp (-1.0f / (0.030f * (float) sr));
    const float fastRelease = std::exp (-1.0f / (0.006f * (float) sr));
    const float peakDecay = std::exp (-1.0f / (3.0f * (float) sr));
    const float localDecay = std::exp (-1.0f / (0.15f * (float) sr));
    const int gap = jmax (1, (int) (gapMs * 0.001f * (float) sr));
    const int dipMin = (int) (0.006 * sr);

    float env = 0, fastEnv = 0, localPeak = 0, peakRef = 0;
    bool inVoice = false, inDip = false, phraseOpen = false;
    int dipCount = 0, lastAbove = -1, phrase = -1, voiceOff = -1;

    struct Onset { int at, phrase, endBefore; };
    std::vector<Onset> onsets;
    std::vector<int> phraseEnd;
    auto addOnset = [&] (int at) { onsets.push_back ({ jmax (0, at), phrase, lastAbove }); };

    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;
        for (int c = 0; c < chs; ++c) level = jmax (level, std::abs (src.getSample (c, i)));
        env = level > env ? level + attack * (env - level) : level + release * (env - level);
        fastEnv = level > fastEnv ? level + attack * (fastEnv - level) : level + fastRelease * (fastEnv - level);
        peakRef = jmax (env, peakRef * peakDecay);
        localPeak = jmax (env, localPeak * localDecay);
        // seuils relatifs à la voix (−22 / −27 dB sous ses crêtes récentes), avec un plancher absolu
        const float thrOn = jmax (0.004f, peakRef * 0.08f), thrOff = jmax (0.0025f, peakRef * 0.045f);

        if (env > thrOn && ! inVoice)
        {
            inVoice = true;
            // la phrase se termine si la voix s'est tue assez longtemps (mesuré depuis sa dernière sortie)
            if (! phraseOpen || i - voiceOff >= gap)
            {
                if (phraseOpen) phraseEnd.push_back (voiceOff);
                phraseOpen = true;
                ++phrase;
            }
            addOnset (i - (int) (0.010 * sr));
            inDip = false;
            dipCount = 0;
            localPeak = env;
        }
        if (env > thrOff) lastAbove = i;
        if (inVoice && env < thrOff) { inVoice = false; voiceOff = lastAbove; }

        // dans la voix : un creux net puis une remontée = début d'un nouveau mot
        if (inVoice)
        {
            const float dipLevel = jmax (thrOff, localPeak * 0.3f);
            if (fastEnv < dipLevel)
            {
                if (++dipCount >= dipMin) inDip = true;
            }
            else
            {
                if (inDip && fastEnv > dipLevel * 2.0f)
                {
                    addOnset (i - (int) (0.012 * sr));
                    inDip = false;
                    localPeak = fastEnv;
                }
                if (fastEnv > dipLevel * 2.0f) dipCount = 0;
            }
        }
    }
    if (phraseOpen) phraseEnd.push_back (lastAbove);
    if (onsets.empty()) return words;

    const int tail = (int) (0.03 * sr);
    for (size_t k = 0; k < onsets.size(); ++k)
    {
        Word w;
        w.start = onsets[k].at;
        w.phrase = onsets[k].phrase;
        const bool lastInPhrase = k + 1 == onsets.size() || onsets[k + 1].phrase != w.phrase;
        w.end = lastInPhrase ? jmin (n, phraseEnd[(size_t) w.phrase] + tail)
                             : jmin (onsets[k + 1].at, onsets[k + 1].endBefore + tail);
        w.end = jmax (w.start + 1, w.end);
        words.push_back (w);
    }

    // une syllabe très courte (« je », « re ») rejoint le mot qui suit dans la même phrase
    const int minWord = (int) (0.15 * sr);
    for (size_t k = 0; k + 1 < words.size();)
    {
        if (words[k].end - words[k].start < minWord && words[k + 1].phrase == words[k].phrase)
        {
            words[k + 1].start = words[k].start;
            words.erase (words.begin() + (long) k);
        }
        else ++k;
    }
    // un dernier mot trop court reprend le mot d'avant
    for (size_t k = 1; k < words.size(); ++k)
    {
        const bool last = k + 1 == words.size() || words[k + 1].phrase != words[k].phrase;
        if (last && words[k].end - words[k].start < minWord && words[k - 1].phrase == words[k].phrase)
        {
            words[k - 1].end = words[k].end;
            words.erase (words.begin() + (long) k);
            --k;
        }
    }
    for (size_t k = 0; k < words.size(); ++k)
        words[k].last = k + 1 == words.size() || words[k + 1].phrase != words[k].phrase;
    return words;
}

std::vector<int> defaultThrows (const std::vector<Word>& words)
{
    std::vector<int> t;
    for (int i = 0; i < (int) words.size(); ++i)
        if (words[(size_t) i].last) t.push_back (i);
    return t;
}

// ------------------------------------------------------------------ rendu

namespace
{
struct Chain
{
    Reverb reverb;
    TempoDelay delay;
    int mode = bothMode;
    float delaySamples = 0, feedback = 0, lpCoef = 0, dGain = 0.75f, rGain = 1.0f;

    void prepare (double sr, const Settings& s)
    {
        mode = s.mode;
        // en Both, le delay et la reverb ont chacun leur niveau ; sinon, Mix règle le tout plus loin
        dGain = mode == bothMode ? s.delayMix : 1.0f;
        rGain = mode == bothMode ? s.reverbMix : 1.0f;
        reverb.prepare (sr);
        reverb.setParams (s.size, reverbSeconds (s.decay), s.tone);
        delaySamples = (float) (timeBeats (s.time) * 60.0 / jlimit (40.0, 300.0, s.bpm) * sr);
        delay.prepare (sr, delaySamples / sr + 0.1);
        feedback = std::pow (0.03f, 1.0f / (float) repeatsFor (s.decay));
        lpCoef = onePole (sr, 2000.0f * std::pow (6.0f, s.tone));
    }
    void process (float inL, float inR, float& outL, float& outR)
    {
        float dL = 0, dR = 0, rL = 0, rR = 0;
        if (mode != reverbMode) delay.process (inL, inR, dL, dR, delaySamples, feedback, lpCoef);
        if (mode == reverbMode) reverb.process (inL, inR, rL, rR);
        else if (mode == bothMode) reverb.process (0.3f * inL + 0.8f * dL, 0.3f * inR + 0.8f * dR, rL, rR);
        if (mode == reverbMode) { outL = rL; outR = rR; }
        else if (mode == delayMode) { outL = dL; outR = dR; }
        else { outL = dGain * dL + rGain * rL; outR = dGain * dR + rGain * rR; }
    }
};

float tailSeconds (const Settings& s)
{
    const double beat = 60.0 / jlimit (40.0, 300.0, s.bpm);
    const float delayTail = (float) (timeBeats (s.time) * beat * (repeatsFor (s.decay) + 1)) + 0.3f;
    const float revTail = reverbSeconds (s.decay) * 1.1f + 0.1f;
    const float t = s.mode == reverbMode ? revTail : s.mode == delayMode ? delayTail : delayTail + revTail;
    return jmin (12.0f, t);
}
} // namespace

Result render (const AudioBuffer<float>& source, double sr, const Settings& s)
{
    Result r;
    const int n = source.getNumSamples();
    if (n == 0) return r;
    const auto words = findWords (source, sr, s.gapMs);
    r.wordsFound = (int) words.size();
    r.phrases = words.empty() ? 0 : words.back().phrase + 1;
    if (words.empty()) return r;

    for (int w : s.customWords ? s.words : defaultThrows (words))
        if (isPositiveAndBelow (w, (int) words.size()) && std::find (r.thrown.begin(), r.thrown.end(), w) == r.thrown.end())
            r.thrown.push_back (w);
    std::sort (r.thrown.begin(), r.thrown.end());

    const int tail = (int) (tailSeconds (s) * sr);
    const int riseLen = s.rise != riseOff ? (int) (jlimit (0.4f, 3.0f, tailSeconds (s) * 0.6f) * sr) : 0;
    if (riseLen > 0 && ! r.thrown.empty())
    {
        // montée avant le 1er mot : on avance le clip d'un nombre entier de temps, simple à recaler
        const int need = riseLen - words[(size_t) r.thrown.front()].start;
        const int beat = (int) (60.0 / jlimit (40.0, 300.0, s.bpm) * sr);
        if (need > 0) r.preroll = ((need + beat - 1) / beat) * beat;
    }
    const int len = r.preroll + n + tail;

    // source en stéréo
    AudioBuffer<float> dry (2, n);
    for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, source, jmin (c, source.getNumChannels() - 1), 0, n);

    // les mots envoyés, isolés (fondus de 5 ms), à leur place
    AudioBuffer<float> send (2, n);
    send.clear();
    const int fade = (int) (0.005 * sr);
    for (int w : r.thrown)
    {
        const auto& wd = words[(size_t) w];
        const int a = jlimit (0, n, wd.start), b = jlimit (0, n, wd.end), l = b - a;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < l; ++i)
            {
                float g = 1.0f;
                if (i < fade) g = (float) i / (float) fade;
                else if (i >= l - fade) g = (float) (l - 1 - i) / (float) fade;
                send.setSample (c, a + i, dry.getSample (c, a + i) * jmax (0.0f, g));
            }
    }

    AudioBuffer<float> wet (2, len);
    wet.clear();

    // throw : la voix des mots choisis passe dans les effets, la queue sonne dans le silence qui suit
    if (s.rise != riseOnly)
    {
        Chain chain;
        chain.prepare (sr, s);
        for (int i = 0; i < n + tail; ++i)
        {
            const float inL = i < n ? send.getSample (0, i) : 0.0f, inR = i < n ? send.getSample (1, i) : 0.0f;
            float oL, oR;
            chain.process (inL, inR, oL, oR);
            wet.setSample (0, r.preroll + i, oL);
            wet.setSample (1, r.preroll + i, oR);
        }
    }

    // montée inversée : la queue de chaque mot, retournée, finit pile au début du mot
    if (riseLen > 0)
        for (int w : r.thrown)
        {
            const auto& wd = words[(size_t) w];
            const int l = wd.end - wd.start;
            Chain chain;
            chain.prepare (sr, s);
            AudioBuffer<float> resp (2, riseLen);
            for (int i = 0; i < riseLen; ++i)
            {
                const bool in = i < l && wd.start + i < n;
                float oL, oR;
                chain.process (in ? send.getSample (0, wd.start + i) : 0.0f, in ? send.getSample (1, wd.start + i) : 0.0f, oL, oR);
                resp.setSample (0, i, oL);
                resp.setSample (1, i, oR);
            }
            const int endAt = r.preroll + wd.start;
            for (int i = 0; i < riseLen; ++i)
            {
                const int at = endAt - riseLen + i;
                if (at < 0 || at >= len) continue;
                const float u = (float) i / (float) riseLen;
                const float g = 1.4f * u * u;                       // monte doucement puis aspire
                const float cut = i >= riseLen - fade ? (float) (riseLen - 1 - i) / (float) fade : 1.0f;
                for (int c = 0; c < 2; ++c)
                    wet.addSample (c, at, resp.getSample (c, riseLen - 1 - i) * g * jmax (0.0f, cut));
            }
        }

    // ton : inclinaison autour de 900 Hz ; largeur en mid/side ; duck sous le reste de la voix
    {
        const float tiltCoef = onePole (sr, 900.0f);
        const float t = s.tone * 2.0f - 1.0f;
        const float gHigh = Decibels::decibelsToGain (t * 6.0f), gLow = Decibels::decibelsToGain (-t * 2.5f);
        const float att = std::exp (-1.0f / (0.010f * (float) sr)), rel = std::exp (-1.0f / (0.25f * (float) sr));
        float lpL = 0, lpR = 0, duckEnv = 0;
        for (int i = 0; i < len; ++i)
        {
            float L = wet.getSample (0, i), R = wet.getSample (1, i);
            lpL += tiltCoef * (L - lpL);
            lpR += tiltCoef * (R - lpR);
            L = lpL * gLow + (L - lpL) * gHigh;
            R = lpR * gLow + (R - lpR) * gHigh;
            const float mid = 0.5f * (L + R), side = 0.5f * (L - R) * (0.15f + 1.1f * s.width);
            L = mid + side;
            R = mid - side;
            float g = s.mode == bothMode ? 1.0f : s.mix;
            if (s.duck > 0.0f)
            {
                const int si = i - r.preroll;
                float v = 0.0f;
                if (si >= 0 && si < n)
                    v = jmax (std::abs (dry.getSample (0, si) - send.getSample (0, si)), std::abs (dry.getSample (1, si) - send.getSample (1, si)));
                duckEnv = v > duckEnv ? v + att * (duckEnv - v) : v + rel * (duckEnv - v);
                g *= 1.0f - s.duck * 0.88f * jlimit (0.0f, 1.0f, duckEnv * 12.0f);
            }
            wet.setSample (0, i, L * g);
            wet.setSample (1, i, R * g);
        }
    }

    r.clip.makeCopyOf (wet);
    if (! s.throwOnly)
        for (int c = 0; c < 2; ++c) r.clip.addFrom (c, r.preroll, dry, c, 0, n);
    r.clip.applyGain (Decibels::decibelsToGain (s.gainDb));

    // jamais de saturation numérique dans le fichier
    const float peak = r.clip.getMagnitude (0, len);
    if (peak > 0.98f) r.clip.applyGain (0.98f / peak);

    // on coupe le silence de fin
    int last = len - 1;
    while (last > r.preroll + n && r.clip.getMagnitude (last, 1) < 1.0e-4f) --last;
    const int finalLen = jmin (len, last + (int) (0.05 * sr));
    if (finalLen < len)
    {
        AudioBuffer<float> cut (2, finalLen);
        for (int c = 0; c < 2; ++c) cut.copyFrom (c, 0, r.clip, c, 0, finalLen);
        r.clip = std::move (cut);
    }

    for (int w : r.thrown)
    {
        const auto& wd = words[(size_t) w];
        const int a = r.preroll + wd.start - riseLen;
        int b = s.rise == riseOnly ? r.preroll + wd.end : r.preroll + wd.end + tail;
        // à l'écran, la couleur s'arrête là où la phrase suivante reprend (sauf en Throw only)
        if (! s.throwOnly)
            for (auto& next : words)
                if (next.phrase > wd.phrase) { b = jmin (b, r.preroll + next.start); break; }
        r.regions.push_back ({ jmax (0, a), jmin (r.clip.getNumSamples(), b) });
    }
    r.ok = true;
    return r;
}

std::vector<float> peaks (const AudioBuffer<float>& b, int columns)
{
    std::vector<float> p ((size_t) columns * 2, 0.0f);
    const int n = b.getNumSamples();
    if (n == 0 || columns <= 0) return p;
    for (int c = 0; c < columns; ++c)
    {
        const int a = (int) ((int64) c * n / columns), e = jmax (a + 1, (int) ((int64) (c + 1) * n / columns));
        float mn = 0.0f, mx = 0.0f;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = a; i < e && i < n; ++i)
            {
                const float v = b.getSample (ch, i);
                mn = jmin (mn, v);
                mx = jmax (mx, v);
            }
        p[(size_t) c * 2] = mn;
        p[(size_t) c * 2 + 1] = mx;
    }
    return p;
}
}
