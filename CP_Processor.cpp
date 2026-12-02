#include "CP_Processor.h"
#include "CP_Editor.h"
#include <cmath>

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout CPProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    using Ch = juce::AudioParameterChoice;
    using B = juce::AudioParameterBool;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back (std::make_unique<F> ("inGain",  "Input",  R (-12.f, 12.f, 0.1f), 0.f));
    p.push_back (std::make_unique<F> ("outGain", "Output", R (-12.f, 12.f, 0.1f), 0.f));

    // pitch
    p.push_back (std::make_unique<B>  ("pcOn", "Pitch On", false));
    p.push_back (std::make_unique<Ch> ("pcKey", "Key",
        juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    p.push_back (std::make_unique<Ch> ("pcScale", "Scale", juce::StringArray { "Chromatic", "Major", "Minor" }, 1));
    p.push_back (std::make_unique<F>  ("pcSpeed", "Retune Speed", R (0.f, 100.f, 0.1f), 20.f));
    p.push_back (std::make_unique<Ch> ("pcRange", "Voice Range",
        juce::StringArray { "Bass / Tenor", "Alto / Soprano" }, 0));

    // EQ
    const float defF[cp::kBands] = { 60.f, 150.f, 400.f, 1000.f, 2500.f, 5000.f, 9000.f, 14000.f };
    for (int b = 0; b < cp::kBands; ++b)
    {
        const juce::String s (b + 1);
        p.push_back (std::make_unique<B>  ("eq" + s + "On", "Band " + s + " On", false));
        p.push_back (std::make_unique<Ch> ("eq" + s + "Type", "Band " + s + " Type",
            juce::StringArray { "Bell", "Low Shelf", "High Shelf", "High Pass", "Low Pass" },
            b == 0 ? 3 : (b == cp::kBands - 1 ? 2 : 0)));
        p.push_back (std::make_unique<F>  ("eq" + s + "Freq", "Band " + s + " Freq", R (20.f, 20000.f, 1.f, 0.3f), defF[b]));
        p.push_back (std::make_unique<F>  ("eq" + s + "Gain", "Band " + s + " Gain", R (-18.f, 18.f, 0.1f), 0.f));
        p.push_back (std::make_unique<F>  ("eq" + s + "Q", "Band " + s + " Q", R (0.1f, 18.f, 0.01f, 0.5f), 0.8f));
    }

    // reverb
    p.push_back (std::make_unique<F> ("rvMix",  "Reverb Mix",  R (0.f, 100.f, 0.1f), 0.f));
    p.push_back (std::make_unique<F> ("rvSize", "Reverb Size", R (0.f, 100.f, 0.1f), 50.f));
    p.push_back (std::make_unique<F> ("rvDamp", "Reverb Damp", R (0.f, 100.f, 0.1f), 50.f));
    p.push_back (std::make_unique<F> ("rvPre",  "Reverb Pre-Delay", R (0.f, 100.f, 0.1f), 20.f));

    // delay
    p.push_back (std::make_unique<F>  ("dlMix", "Delay Mix", R (0.f, 100.f, 0.1f), 0.f));
    p.push_back (std::make_unique<Ch> ("dlDiv", "Delay Time",
        juce::StringArray { "1/16", "1/8", "1/8 dotted", "1/4", "1/2" }, 1));
    p.push_back (std::make_unique<F>  ("dlFb", "Delay Feedback", R (0.f, 100.f, 0.1f), 35.f));
    p.push_back (std::make_unique<F>  ("dlTone", "Delay Tone", R (1000.f, 12000.f, 1.f, 0.5f), 5000.f));
    p.push_back (std::make_unique<B>  ("dlPing", "Ping-Pong", true));

    // timing
    p.push_back (std::make_unique<B>  ("tsOn", "Timing On", false));
    p.push_back (std::make_unique<Ch> ("tsGrid", "Timing Grid", juce::StringArray { "1/4", "1/8", "1/16" }, 1));
    p.push_back (std::make_unique<F>  ("tsStrength", "Timing Strength", R (0.f, 100.f, 1.f), 100.f));

    return { p.begin(), p.end() };
}

CPProcessor::CPProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool CPProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    const auto out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void CPProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;

    pitch.prepare (sr);
    snap.prepare (sr);
    setLatencySamples (snap.getLatency() + cp::PitchCorrector::dryDelay);

    for (auto& row : eqF) for (auto& f : row) f.reset();
    for (auto& c : eqCache) c = EqCache();

    dlSize = (int) (5.0 * sr);
    for (auto& b : dlBuf) b.assign ((size_t) dlSize, 0.0f);
    dlWp = 0; dlTime = 0.0f; dlLp = { 0.0f, 0.0f };

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) samplesPerBlock, 2 };
    reverb.prepare (spec);
    reverb.reset();
    wetBuf.setSize (2, juce::jmax (samplesPerBlock, 1));
    for (auto& b : preBuf) b.assign ((size_t) (0.2 * sr) + 8, 0.0f);
    prePos = 0;
    auto hp = juce::dsp::IIR::Coefficients<float>::makeHighPass (sr, 250.0);
    for (auto& f : wetHp) { f.reset(); f.coefficients = hp; }

    lastIn = juce::Decibels::decibelsToGain (param ("inGain"));
    lastOut = juce::Decibels::decibelsToGain (param ("outGain"));
}

void CPProcessor::updateEq()
{
    for (int b = 0; b < cp::kBands; ++b)
    {
        const juce::String s (b + 1);
        EqCache n;
        n.on   = param ("eq" + s + "On") > 0.5f;
        n.type = (int) param ("eq" + s + "Type");
        n.f    = param ("eq" + s + "Freq");
        n.g    = param ("eq" + s + "Gain");
        n.q    = param ("eq" + s + "Q");
        auto& c = eqCache[(size_t) b];
        if (n.on && (! c.on || n.type != c.type || n.f != c.f || n.g != c.g || n.q != c.q))
        {
            auto coeffs = cp::makeBand (n.type, sr, n.f, n.g, n.q);
            for (auto& f : eqF[(size_t) b]) f.coefficients = coeffs;
        }
        c = n;
    }
}

void CPProcessor::processDelay (float** ch, int nCh, int n, double bpm)
{
    const float mix = param ("dlMix") * 0.01f;
    static const float divBeats[5] = { 0.25f, 0.5f, 0.75f, 1.0f, 2.0f };
    const float beats = divBeats[juce::jlimit (0, 4, (int) param ("dlDiv"))];
    const float targetSamples = juce::jlimit (32.0f, (float) (dlSize - 4), (float) (beats * 60.0 / bpm * sr));
    const float fb = param ("dlFb") * 0.01f * 0.92f;
    const bool ping = param ("dlPing") > 0.5f;
    const float lpCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * param ("dlTone") / (float) sr);
    if (dlTime < 1.0f) dlTime = targetSamples;

    auto readTap = [this] (int c, float delay)
    {
        float rp = (float) dlWp - delay;
        while (rp < 0.0f) rp += (float) dlSize;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const int i1 = i0 + 1 >= dlSize ? 0 : i0 + 1;
        return dlBuf[(size_t) c][(size_t) i0] * (1.0f - fr) + dlBuf[(size_t) c][(size_t) i1] * fr;
    };

    for (int i = 0; i < n; ++i)
    {
        dlTime += (targetSamples - dlTime) * 0.0005f;
        const float inL = ch[0][i];
        const float inR = nCh > 1 ? ch[1][i] : inL;
        const float dL = readTap (0, dlTime), dR = readTap (1, dlTime);
        dlLp[0] += (dL - dlLp[0]) * lpCoef;
        dlLp[1] += (dR - dlLp[1]) * lpCoef;

        const float fbL = ping ? dlLp[1] : dlLp[0];
        const float fbR = ping ? dlLp[0] : dlLp[1];
        const float wL = ping ? 0.5f * (inL + inR) : inL;
        const float wR = ping ? 0.0f : inR;
        dlBuf[0][(size_t) dlWp] = wL + fbL * fb;
        dlBuf[1][(size_t) dlWp] = wR + fbR * fb;
        dlWp = dlWp + 1 >= dlSize ? 0 : dlWp + 1;

        if (nCh > 1) { ch[0][i] = inL + dL * mix; ch[1][i] = inR + dR * mix; }
        else         { ch[0][i] = inL + 0.5f * (dL + dR) * mix; }
    }
}

void CPProcessor::processReverb (juce::AudioBuffer<float>& buffer, int nCh, int n)
{
    const float mix = param ("rvMix") * 0.01f;
    if (mix < 0.001f) return;

    if (wetBuf.getNumSamples() < n) wetBuf.setSize (2, n, false, false, true);
    const int preLen = (int) preBuf[0].size();
    const int preSamples = juce::jlimit (0, preLen - 2, (int) (param ("rvPre") * 0.01f * 0.1f * (float) sr));

    for (int c = 0; c < nCh; ++c)
    {
        const float* src = buffer.getReadPointer (c);
        float* w = wetBuf.getWritePointer (c);
        int pos = prePos;
        for (int i = 0; i < n; ++i)
        {
            preBuf[(size_t) c][(size_t) pos] = src[i];
            w[i] = preBuf[(size_t) c][(size_t) ((pos - preSamples + preLen) % preLen)];
            pos = pos + 1 >= preLen ? 0 : pos + 1;
        }
        if (c == nCh - 1) prePos = pos;
    }

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = 0.3f + param ("rvSize") * 0.01f * 0.69f;
    rp.damping = param ("rvDamp") * 0.01f;
    rp.wetLevel = 0.33f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    rp.freezeMode = 0.0f;
    reverb.setParameters (rp);

    juce::dsp::AudioBlock<float> block (wetBuf);
    auto sub = block.getSubsetChannelBlock (0, (size_t) nCh).getSubBlock (0, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx (sub);
    reverb.process (ctx);

    for (int c = 0; c < nCh; ++c)
    {
        float* w = wetBuf.getWritePointer (c);
        float* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
            d[i] += wetHp[(size_t) c].processSample (w[i]) * mix * 1.5f;
    }
}

void CPProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nCh = juce::jmin (buffer.getNumChannels(), 2);
    if (nCh == 0 || n == 0) return;
    for (int c = nCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    // transport info
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
    {
        auto pos = ph->getPosition();
        if (pos.hasValue())
        {
            auto bp = pos->getBpm();   if (bp.hasValue() && *bp > 20.0) bpm = *bp;
            auto pp = pos->getPpqPosition(); if (pp.hasValue()) ppq = *pp;
            playing = pos->getIsPlaying();
        }
    }

    float* ch[2] = { buffer.getWritePointer (0), nCh > 1 ? buffer.getWritePointer (1) : nullptr };

    // input gain
    const float inG = juce::Decibels::decibelsToGain (param ("inGain"));
    buffer.applyGainRamp (0, n, lastIn, inG);
    lastIn = inG;

    // 1) timing snap
    {
        static const double grids[3] = { 1.0, 0.5, 0.25 };
        snap.process (ch, nCh, n, param ("tsOn") > 0.5f,
                      grids[juce::jlimit (0, 2, (int) param ("tsGrid"))],
                      param ("tsStrength") * 0.01f, bpm, ppq, playing);
        lastSnapMs.store (snap.lastShiftMs);
    }

    // 2) pitch correction
    {
        cp::PitchCorrector::Params pp;
        pp.on = param ("pcOn") > 0.5f;
        pp.key = (int) param ("pcKey");
        pp.scale = (int) param ("pcScale");
        pp.speed = param ("pcSpeed");
        pp.range = (int) param ("pcRange");
        pitch.process (ch, nCh, n, pp);
        detectedMidi.store (pitch.detectedMidi);
        correctedMidi.store (pitch.correctedMidi);
    }

    // 3) EQ
    updateEq();
    for (int b = 0; b < cp::kBands; ++b)
    {
        if (! eqCache[(size_t) b].on) continue;
        for (int c = 0; c < nCh; ++c)
        {
            float* d = ch[c];
            for (int i = 0; i < n; ++i) d[i] = eqF[(size_t) b][(size_t) c].processSample (d[i]);
        }
    }

    // 4) delay, 5) reverb
    processDelay (ch, nCh, n, bpm);
    processReverb (buffer, nCh, n);

    // output gain
    const float outG = juce::Decibels::decibelsToGain (param ("outGain"));
    buffer.applyGainRamp (0, n, lastOut, outG);
    lastOut = outG;

    // analyser feed
    int sp = scopePos.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        float m = ch[0][i];
        if (nCh > 1) m = 0.5f * (m + ch[1][i]);
        scope[(size_t) (sp & (scopeSize - 1))] = m;
        ++sp;
    }
    scopePos.store (sp & (scopeSize - 1), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* CPProcessor::createEditor() { return new CPEditor (*this); }

void CPProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CPProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CPProcessor(); }
