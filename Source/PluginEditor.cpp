#include "PluginEditor.h"

namespace
{
    const char* kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const juce::Colour kYellowActive{ 0xffffd500 };
    const juce::Colour kTargetHighlight{ 0xffff9100 };
    const juce::Colour kOffButtonBg{ 0xff2b2d30 };
    const juce::Colour kDarkText{ 0xff141517 };
}

juce::String RadioGAGAEditor::noteName(int noteIndex)
{
    if (noteIndex < 0 || noteIndex >= 12)
        return "--";
    return kNoteNames[noteIndex];
}

RadioGAGAEditor::RadioGAGAEditor(RadioGAGAProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    titleLabel.setText("RadioGAGA VST3", juce::dontSendNotification);
    titleLabel.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel);

    signalBadge.setText("NO SIGNAL", juce::dontSendNotification);
    signalBadge.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(signalBadge);

    transportBadge.setText("DAW: STOPPED | 120.0 BPM", juce::dontSendNotification);
    transportBadge.setJustificationType(juce::Justification::centred);
    transportBadge.setColour(juce::Label::backgroundColourId, juce::Colour(0xff2b2d30));
    addAndMakeVisible(transportBadge);

    pitchBadge.setText("Pitch: -- -> -- (Floor)", juce::dontSendNotification);
    pitchBadge.setJustificationType(juce::Justification::centred);
    pitchBadge.setColour(juce::Label::backgroundColourId, juce::Colour(0xff252a34));
    addAndMakeVisible(pitchBadge);

    dawRecButton.setEnabled(false);
    dawPlayButton.setEnabled(false);
    addAndMakeVisible(dawRecButton);
    addAndMakeVisible(dawPlayButton);

    reverseButton.setToggleState(audioProcessor.reverseMode.load(), juce::dontSendNotification);
    reverseButton.onClick = [this]
        {
            audioProcessor.reverseMode.store(reverseButton.getToggleState(), std::memory_order_relaxed);
        };
    addAndMakeVisible(reverseButton);

    reverseLengthLabel.setText("Buffer Length (0.0 - 4.0s)", juce::dontSendNotification);
    addAndMakeVisible(reverseLengthLabel);

    reverseLengthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    reverseLengthSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 22);
    reverseLengthSlider.setTextValueSuffix(" s");
    reverseLengthSlider.setRange(0.0, 4.0, 0.05);
    reverseLengthSlider.setValue(audioProcessor.reverseSeconds.load(), juce::dontSendNotification);
    reverseLengthSlider.onValueChange = [this]
        {
            audioProcessor.reverseSeconds.store(static_cast<float> (reverseLengthSlider.getValue()), std::memory_order_relaxed);
        };
    addAndMakeVisible(reverseLengthSlider);

    snapButton.setToggleState(audioProcessor.snapEnabled.load(), juce::dontSendNotification);
    snapButton.onClick = [this]
        {
            audioProcessor.snapEnabled.store(snapButton.getToggleState(), std::memory_order_relaxed);
        };
    addAndMakeVisible(snapButton);

    clearButton.onClick = [this] { setAllNotes(false); };
    allButton.onClick = [this] { setAllNotes(true); };
    clearButton.setColour(juce::TextButton::buttonColourId, kOffButtonBg);
    allButton.setColour(juce::TextButton::buttonColourId, kYellowActive);
    allButton.setColour(juce::TextButton::textColourOffId, kDarkText);
    addAndMakeVisible(clearButton);
    addAndMakeVisible(allButton);

    for (int n = 0; n < 12; ++n)
    {
        auto& btn = noteButtons[static_cast<size_t>(n)];
        btn.setButtonText(kNoteNames[n]);
        btn.setClickingTogglesState(true);
        btn.setConnectedEdges(juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);

        const bool on = audioProcessor.scaleMask[static_cast<size_t>(n)].load();
        btn.setToggleState(on, juce::dontSendNotification);
        btn.onClick = [this, n]
            {
                const bool state = noteButtons[static_cast<size_t> (n)].getToggleState();
                audioProcessor.scaleMask[static_cast<size_t> (n)].store(state, std::memory_order_relaxed);
            };
        addAndMakeVisible(btn);
    }

    gainLabel.setText("Output Gain (dB)", juce::dontSendNotification);
    addAndMakeVisible(gainLabel);

    gainSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    gainSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 64, 22);
    gainSlider.setRange(-24.0, 12.0, 0.1);
    gainSlider.setValue(audioProcessor.gainDb.load(), juce::dontSendNotification);
    gainSlider.onValueChange = [this]
        {
            audioProcessor.gainDb.store(static_cast<float> (gainSlider.getValue()), std::memory_order_relaxed);
        };
    addAndMakeVisible(gainSlider);

    setSize(540, 430);
    startTimerHz(15);
}

RadioGAGAEditor::~RadioGAGAEditor()
{
    stopTimer();
}

void RadioGAGAEditor::setAllNotes(bool enabled)
{
    for (int n = 0; n < 12; ++n)
    {
        audioProcessor.scaleMask[static_cast<size_t>(n)].store(enabled, std::memory_order_relaxed);
        noteButtons[static_cast<size_t>(n)].setToggleState(enabled, juce::dontSendNotification);
    }
}

void RadioGAGAEditor::timerCallback()
{
    const bool sig = audioProcessor.hasSignal.load(std::memory_order_relaxed);
    const bool playing = audioProcessor.isPlaying.load(std::memory_order_relaxed);
    const double currentBpm = audioProcessor.bpm.load(std::memory_order_relaxed);

    signalBadge.setText(sig ? "SIGNAL ACTIVE" : "NO SIGNAL", juce::dontSendNotification);
    signalBadge.setColour(juce::Label::backgroundColourId, sig ? juce::Colour(0xff2e7d32) : juce::Colours::darkgrey);

    transportBadge.setText(juce::String(playing ? "DAW: PLAYING | " : "DAW: STOPPED | ")
        + juce::String(currentBpm, 1) + " BPM",
        juce::dontSendNotification);

    const int det = audioProcessor.detectedNote.load(std::memory_order_relaxed);
    const int tgt = audioProcessor.targetNote.load(std::memory_order_relaxed);
    const float hz = audioProcessor.detectedHz.load(std::memory_order_relaxed);

    juce::String pText = "Pitch: " + noteName(det) + " -> " + noteName(tgt);
    if (hz > 50.0f)
        pText += " (" + juce::String(hz, 0) + " Hz)";
    pitchBadge.setText(pText, juce::dontSendNotification);

    int activeCount = 0;
    for (int n = 0; n < 12; ++n)
    {
        const bool active = audioProcessor.scaleMask[static_cast<size_t>(n)].load(std::memory_order_relaxed);
        if (active) ++activeCount;

        auto& btn = noteButtons[static_cast<size_t>(n)];
        btn.setToggleState(active, juce::dontSendNotification);

        if (n == tgt && sig && active)
        {
            btn.setColour(juce::TextButton::buttonColourId, kTargetHighlight);
            btn.setColour(juce::TextButton::buttonOnColourId, kTargetHighlight);
            btn.setColour(juce::TextButton::textColourOffId, kDarkText);
            btn.setColour(juce::TextButton::textColourOnId, kDarkText);
        }
        else if (active)
        {
            btn.setColour(juce::TextButton::buttonColourId, kYellowActive);
            btn.setColour(juce::TextButton::buttonOnColourId, kYellowActive);
            btn.setColour(juce::TextButton::textColourOffId, kDarkText);
            btn.setColour(juce::TextButton::textColourOnId, kDarkText);
        }
        else
        {
            btn.setColour(juce::TextButton::buttonColourId, kOffButtonBg);
            btn.setColour(juce::TextButton::buttonOnColourId, kOffButtonBg);
            btn.setColour(juce::TextButton::textColourOffId, juce::Colours::lightgrey);
            btn.setColour(juce::TextButton::textColourOnId, juce::Colours::lightgrey);
        }
    }

    // Clear / All 버튼 상태도 노랑 계열로 대비
    clearButton.setColour(juce::TextButton::buttonColourId,
        activeCount == 0 ? kYellowActive : kOffButtonBg);
    clearButton.setColour(juce::TextButton::textColourOffId,
        activeCount == 0 ? kDarkText : juce::Colours::whitesmoke);

    allButton.setColour(juce::TextButton::buttonColourId,
        activeCount == 12 ? kYellowActive : juce::Colour(0xff5c5318));
    allButton.setColour(juce::TextButton::textColourOffId,
        activeCount == 12 ? kDarkText : kYellowActive);

    repaint();
}

void RadioGAGAEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1e1f22));

    const float peak = juce::jlimit(0.0f, 1.0f, audioProcessor.peakLevel.load(std::memory_order_relaxed));
    auto meterArea = juce::Rectangle<int>(20, getHeight() - 34, getWidth() - 40, 14);
    g.setColour(juce::Colour(0xff2b2d30));
    g.fillRoundedRectangle(meterArea.toFloat(), 4.0f);

    if (peak > 0.0005f)
    {
        auto fill = meterArea.withWidth(static_cast<int> (meterArea.getWidth() * peak));
        g.setColour(peak > 0.9f ? juce::Colours::red : juce::Colour(0xff4caf50));
        g.fillRoundedRectangle(fill.toFloat(), 4.0f);
    }
}

void RadioGAGAEditor::resized()
{
    auto area = getLocalBounds().reduced(20);

    auto topRow = area.removeFromTop(32);
    titleLabel.setBounds(topRow.removeFromLeft(260));
    signalBadge.setBounds(topRow.removeFromRight(140));

    area.removeFromTop(10);
    auto statusRow = area.removeFromTop(28);
    transportBadge.setBounds(statusRow.removeFromLeft(230));
    statusRow.removeFromLeft(10);
    pitchBadge.setBounds(statusRow);

    area.removeFromTop(12);
    auto dawRow = area.removeFromTop(30);
    dawRecButton.setBounds(dawRow.removeFromLeft(120));
    dawRow.removeFromLeft(10);
    dawPlayButton.setBounds(dawRow.removeFromLeft(120));

    area.removeFromTop(12);
    reverseButton.setBounds(area.removeFromTop(26));

    area.removeFromTop(6);
    reverseLengthLabel.setBounds(area.removeFromTop(18));
    reverseLengthSlider.setBounds(area.removeFromTop(26));

    area.removeFromTop(12);
    auto snapRow = area.removeFromTop(28);
    snapButton.setBounds(snapRow.removeFromLeft(240));
    allButton.setBounds(snapRow.removeFromRight(64));
    snapRow.removeFromRight(6);
    clearButton.setBounds(snapRow.removeFromRight(68));

    area.removeFromTop(8);
    auto noteRow = area.removeFromTop(36);
    const int gap = 3;
    const int btnW = (noteRow.getWidth() - gap * 11) / 12;
    for (int n = 0; n < 12; ++n)
    {
        noteButtons[static_cast<size_t>(n)].setBounds(noteRow.removeFromLeft(btnW));
        if (n < 11) noteRow.removeFromLeft(gap);
    }

    area.removeFromTop(12);
    gainLabel.setBounds(area.removeFromTop(18));
    gainSlider.setBounds(area.removeFromTop(26));
}
