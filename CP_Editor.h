#pragma once
#include "CP_Processor.h"

class CPLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CPLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

class PitchPanel;
class EqPanel;
class FxPanel;
class TimingPanel;

class CPEditor : public juce::AudioProcessorEditor
{
public:
    explicit CPEditor (CPProcessor&);
    ~CPEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showTab (int index);

    CPProcessor& proc;
    CPLookAndFeel laf;

    std::unique_ptr<PitchPanel> pitchPanel;
    std::unique_ptr<EqPanel> eqPanel;
    std::unique_ptr<FxPanel> fxPanel;
    std::unique_ptr<TimingPanel> timingPanel;

    juce::TextButton tabs[4];
    juce::Slider inSlider, outSlider;
    juce::Label inLabel, outLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CPEditor)
};
