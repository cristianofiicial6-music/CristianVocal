#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

namespace cp
{
constexpr int kBands = 8;
enum BandType { Bell = 0, LowShelf, HighShelf, HighPass, LowPass };

inline juce::dsp::IIR::Coefficients<float>::Ptr makeBand (int type, double sr, float f, float gainDb, float q)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    f = juce::jlimit (20.0f, (float) (sr * 0.45), f);
    q = juce::jmax (0.1f, q);
    const float g = juce::Decibels::decibelsToGain (gainDb);
    switch (type)
    {
        case LowShelf:  return C::makeLowShelf (sr, f, q, g);
        case HighShelf: return C::makeHighShelf (sr, f, q, g);
        case HighPass:  return C::makeHighPass (sr, f, q);
        case LowPass:   return C::makeLowPass (sr, f, q);
        default:        return C::makePeakFilter (sr, f, q, g);
    }
}

// ---------------------------------------------------------------- scales
inline bool noteAllowed (int pitchClass, int key, int scale)
{
    static const bool major[12] = { true, false, true, false, true, true, false, true, false, true, false, true };
    static const bool minor[12] = { true, false, true, true, false, true, false, true, true, false, true, false };
    const int rel = ((pitchClass - key) % 12 + 12) % 12;
    if (scale == 1) return major[rel];
    if (scale == 2) return minor[rel];
    return true;
}

inline float snapToScale (float midi, int key, int scale)
{
    float best = std::round (midi), bestD = 1.0e9f;
    const int base = (int) std::floor (midi);
    for (int n = base - 2; n <= base + 3; ++n)
    {
        if (! noteAllowed (((n % 12) + 12) % 12, key, scale)) continue;
        const float d = std::abs ((float) n - midi);
        if (d < bestD) { bestD = d; best = (float) n; }
    }
    return best;
}

// ---------------------------------------------------------------- YIN pitch detector
class PitchDetector
{
public:
    void prepare (int maxTau) { cm.assign ((size_t) maxTau + 4, 1.0f); }

    // x holds W + tauMax samples (oldest first). Returns f0 in Hz or 0 when unvoiced.
    float detect (const float* x, int W, int tauMin, int tauMax, double sr, float& confidence)
    {
        confidence = 0.0f;
        double running = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0.0f;
            for (int j = 0; j < W; j += 2)
            {
                const float d = x[j] - x[j + tau];
                s += d * d;
            }
            running += s;
            cm[(size_t) tau] = running > 1.0e-12 ? (float) ((double) s * tau / running) : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (cm[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            float mn = 1.0e9f;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (cm[(size_t) tau] < mn) { mn = cm[(size_t) tau]; best = tau; }
            if (best < 0 || mn > 0.35f) return 0.0f;
        }

        float t = (float) best;
        if (best > 1 && best + 1 <= tauMax)
        {
            const float a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const float den = a - 2.0f * b + c;
            if (std::abs (den) > 1.0e-9f) t += 0.5f * (a - c) / den;
        }
        confidence = 1.0f - cm[(size_t) best];
        return t > 1.0f ? (float) (sr / t) : 0.0f;
    }

private:
    std::vector<float> cm;
};

// ---------------------------------------------------------------- pitch-synchronous two-tap shifter
struct Shifter
{
    static constexpr int N = 16384, M = N - 1;
    std::vector<float> buf = std::vector<float> ((size_t) N, 0.0f);
    int wp = 0;
    float phase = 0.25f;

    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); wp = 0; phase = 0.25f; }

    float tap (float delay) const
    {
        float rp = (float) wp - delay;
        while (rp < 0.0f) rp += (float) N;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        return buf[(size_t) (i0 & M)] * (1.0f - fr) + buf[(size_t) ((i0 + 1) & M)] * fr;
    }
    static float win (float p)
    {
        const float s = std::sin (juce::MathConstants<float>::pi * p);
        return s * s;
    }

    float process (float x, float ratio, float G)
    {
        buf[(size_t) wp] = x;
        phase += (1.0f - ratio) / G;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f;
        p2 -= std::floor (p2);
        const float o = tap (phase * G + 2.0f) * win (phase) + tap (p2 * G + 2.0f) * win (p2);
        wp = (wp + 1) & M;
        return o;
    }
};

// ---------------------------------------------------------------- pitch corrector
class PitchCorrector
{
public:
    struct Params { bool on = false; int key = 0, scale = 0; float speed = 20.0f; int range = 0; };
    float detectedMidi = -1.0f, correctedMidi = -1.0f;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        hop = sr > 60000.0 ? 512 : 256;
        W = sr > 60000.0 ? 2048 : 1024;
        maxTau = (int) (sr / 70.0) + 2;
        detector.prepare (maxTau);
        scratch.assign ((size_t) (W + maxTau + 8), 0.0f);
        ana.assign ((size_t) anaSize, 0.0f);
        for (auto& s : shifter) s.reset();
        for (auto& d : dry) d.assign ((size_t) dryLen, 0.0f);
        anaPos = 0; hopCount = 0; dryPos = 0;
        ratioS = ratioT = 1.0f; blendOn = 0.0f; voicedS = 0.0f; voiced = false;
        shiftSmooth = 0.0f; lastTarget = -1.0f; Gt = Gs = 1000.0f;
        detectedMidi = correctedMidi = -1.0f;
    }

    static constexpr int dryDelay = 600;

    void process (float** ch, int nCh, int n, const Params& p)
    {
        for (int i = 0; i < n; ++i)
        {
            const float mono = nCh > 1 ? 0.5f * (ch[0][i] + ch[1][i]) : ch[0][i];
            ana[(size_t) anaPos] = mono;
            anaPos = (anaPos + 1) & anaMask;
            if (++hopCount >= hop) { hopCount = 0; analyse (p); }

            ratioS += (ratioT - ratioS) * 0.01f;
            Gs += (Gt - Gs) * 0.0005f;
            blendOn += ((p.on ? 1.0f : 0.0f) - blendOn) * 0.004f;
            voicedS += ((voiced ? 1.0f : 0.0f) - voicedS) * 0.01f;
            const float w = blendOn * voicedS;

            for (int c = 0; c < nCh; ++c)
            {
                const float x = ch[c][i];
                dry[(size_t) c][(size_t) dryPos] = x;
                const float d = dry[(size_t) c][(size_t) ((dryPos - dryDelay + dryLen) & (dryLen - 1))];
                const float s = shifter[(size_t) c].process (x, ratioS, Gs);
                ch[c][i] = d + (s - d) * w;
            }
            dryPos = (dryPos + 1) & (dryLen - 1);
        }
    }

private:
    void analyse (const Params& p)
    {
        if (! p.on) { voiced = false; ratioT = 1.0f; detectedMidi = correctedMidi = -1.0f; return; }

        const int need = W + maxTau;
        for (int k = 0; k < need; ++k)
            scratch[(size_t) k] = ana[(size_t) (((anaPos - need + k) + anaSize) & anaMask)];

        float en = 0.0f; int cnt = 0;
        for (int k = maxTau; k < need; k += 4) { en += scratch[(size_t) k] * scratch[(size_t) k]; ++cnt; }
        if (std::sqrt (en / (float) juce::jmax (1, cnt)) < 0.003f)
        {
            voiced = false; ratioT = 1.0f; detectedMidi = correctedMidi = -1.0f; return;
        }

        const float minF = p.range == 0 ? 70.0f : 140.0f;
        const float maxF = p.range == 0 ? 500.0f : 1100.0f;
        const int tauMin = juce::jmax (2, (int) (sr / maxF));
        const int tauMax = juce::jmin (maxTau - 1, (int) (sr / minF));

        float conf = 0.0f;
        const float f0 = detector.detect (scratch.data(), W, tauMin, tauMax, sr, conf);
        if (f0 <= 0.0f || conf < 0.7f)
        {
            voiced = false; ratioT = 1.0f; detectedMidi = correctedMidi = -1.0f; return;
        }

        const float midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);
        float target = snapToScale (midi, p.key, p.scale);
        if (lastTarget > 0.0f
            && noteAllowed ((((int) lastTarget % 12) + 12) % 12, p.key, p.scale)
            && std::abs (midi - lastTarget) < 0.65f)
            target = lastTarget;
        lastTarget = target;

        const float desired = juce::jlimit (-12.0f, 12.0f, target - midi);
        const float tau = p.speed * 0.004f;
        const float coef = tau <= 0.0005f ? 1.0f : 1.0f - std::exp (-(float) hop / ((float) sr * tau));
        shiftSmooth += (desired - shiftSmooth) * coef;
        ratioT = std::pow (2.0f, shiftSmooth / 12.0f);
        voiced = true;

        const float period = (float) sr / f0;
        const int k = juce::jmax (2, 2 * (int) std::lround (0.0125f * f0));
        Gt = juce::jlimit (200.0f, 6000.0f, (float) k * period);

        detectedMidi = midi;
        correctedMidi = midi + shiftSmooth;
    }

    static constexpr int anaSize = 8192, anaMask = anaSize - 1, dryLen = 2048;
    double sr = 44100.0;
    int hop = 256, W = 1024, maxTau = 700, anaPos = 0, hopCount = 0, dryPos = 0;
    std::vector<float> ana, scratch;
    PitchDetector detector;
    std::array<Shifter, 2> shifter;
    std::array<std::vector<float>, 2> dry;
    float ratioS = 1.0f, ratioT = 1.0f, blendOn = 0.0f, voicedS = 0.0f, shiftSmooth = 0.0f,
          lastTarget = -1.0f, Gt = 1000.0f, Gs = 1000.0f;
    bool voiced = false;
};

// ---------------------------------------------------------------- phrase timing snap
// Delays the signal by a fixed latency L (reported to the host). At the start of each
// phrase (onset after a silence) the delay is changed so the phrase lands on the nearest
// grid line of the project tempo. Changes happen only in silence, so there are no clicks.
class TimeSnap
{
public:
    float lastShiftMs = 0.0f;
    int getLatency() const { return L; }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        L = (int) (0.12 * sr);
        size = 1;
        while (size < 4 * L + 8192) size <<= 1;
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        wp = 0; curDelay = L; env = 0.0f; silent = 0; wasAbove = false;
        gap = 2 * L + (int) (0.1 * sr);
        lastShiftMs = 0.0f;
    }

    void process (float** ch, int nCh, int n, bool on, double gridBeats, float strength,
                  double bpm, double ppq, bool playing)
    {
        const double beatsPerSample = bpm / (60.0 * sr);
        for (int i = 0; i < n; ++i)
        {
            float mono = 0.0f;
            for (int c = 0; c < nCh; ++c) { buf[(size_t) c][(size_t) wp] = ch[c][i]; mono += ch[c][i]; }
            mono /= (float) nCh;

            const float a = std::abs (mono);
            env += (a - env) * (a > env ? 0.05f : 0.0008f);
            const bool above = env > 0.02f, below = env < 0.006f;

            if (below)
            {
                if (silent < (1 << 30)) ++silent;
                wasAbove = false;
                if (silent > 64 && (! on || ! playing)) curDelay = L;
            }
            else if (above)
            {
                if (! wasAbove)
                {
                    if (on && playing && silent > gap)
                        onset (ppq + (double) i * beatsPerSample, gridBeats, strength, bpm);
                    wasAbove = true;
                }
                silent = 0;
            }

            for (int c = 0; c < nCh; ++c)
                ch[c][i] = buf[(size_t) c][(size_t) ((wp - curDelay) & mask)];
            wp = (wp + 1) & mask;
        }
    }

private:
    void onset (double beatNow, double gridBeats, float strength, double bpm)
    {
        if (bpm < 20.0 || gridBeats <= 0.0) return;
        const double beatOnset = beatNow - 0.004 * bpm / 60.0;
        const double nearest = std::round (beatOnset / gridBeats) * gridBeats;
        double shiftSamp = (nearest - beatOnset) * 60.0 / bpm * sr * (double) strength;
        shiftSamp = juce::jlimit (-(double) (L - 600), (double) L, shiftSamp);
        curDelay = L + (int) std::lround (shiftSamp);
        lastShiftMs = (float) (shiftSamp / sr * 1000.0);
    }

    double sr = 44100.0;
    int L = 5000, size = 32768, mask = 32767, wp = 0, curDelay = 5000, silent = 0, gap = 12000;
    float env = 0.0f;
    bool wasAbove = false;
    std::array<std::vector<float>, 2> buf;
};

} // namespace cp
