#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <memory>
#include <vector>
#include "CP_DSP.h"

class CPProcessor : public juce::AudioProcessor
{
public:
    CPProcessor();
    ~CPProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "CristianVocalSuite"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // values shown by the editor
    std::atomic<float> detectedMidi { -1.0f }, correctedMidi { -1.0f }, lastSnapMs { 0.0f };
    static constexpr int scopeSize = 2048;
    std::array<float, scopeSize> scope {};
    std::atomic<int> scopePos { 0 };

private:
    float param (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void updateEq();
    void processDelay (float** ch, int nCh, int n, double bpm);
    void processReverb (juce::AudioBuffer<float>& buffer, int nCh, int n);

    using Filter = juce::dsp::IIR::Filter<float>;
    struct EqCache { bool on = false; int type = -1; float f = -1.0f, g = 1.0e9f, q = -1.0f; };
    std::array<EqCache, cp::kBands> eqCache;
    std::array<std::array<Filter, 2>, cp::kBands> eqF;

    cp::PitchCorrector pitch;
    cp::TimeSnap snap;

    // delay
    std::array<std::vector<float>, 2> dlBuf;
    int dlSize = 0, dlWp = 0;
    float dlTime = 0.0f;
    std::array<float, 2> dlLp { 0.0f, 0.0f };

    // reverb
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> wetBuf;
    std::array<std::vector<float>, 2> preBuf;
    int prePos = 0;
    std::array<Filter, 2> wetHp;

    float lastIn = 1.0f, lastOut = 1.0f;
    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CPProcessor)
};
