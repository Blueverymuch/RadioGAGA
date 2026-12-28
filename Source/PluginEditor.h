#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

class RadioGAGAEditor final : public juce::AudioProcessorEditor,
    private juce::Timer
{
public:
    explicit RadioGAGAEditor(RadioGAGAProcessor&);
    ~RadioGAGAEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setAllNotes(bool enabled);
    static juce::String noteName(int noteIndex);

    RadioGAGAProcessor& audioProcessor;

    juce::Label titleLabel;
    juce::Label signalBadge;
    juce::Label transportBadge;
    juce::Label pitchBadge;

    juce::TextButton dawRecButton{ "REC (DAW)" };
    juce::TextButton dawPlayButton{ "PLAY (DAW)" };

    juce::ToggleButton reverseButton{ "Reverse Buffer" };
    juce::Label reverseLengthLabel;
    juce::Slider reverseLengthSlider;

    juce::ToggleButton snapButton{ "12-Note Snap (Floor Tie)" };
    juce::TextButton clearButton{ "Clear" };
    juce::TextButton allButton{ "All" };
    std::array<juce::TextButton, 12> noteButtons;

    juce::Slider gainSlider;
    juce::Label gainLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RadioGAGAEditor)
};
