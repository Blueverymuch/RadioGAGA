#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

class MainComponent : public juce::AudioAppComponent,
    private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void pickAudioFile();
    void togglePlayPause();
    void stopPlayback();
    void releaseAudioSource();
    void updateTimeLabels();
    void loadBuffersFromReader(juce::AudioFormatReader* reader);
    void startRecording();
    void stopRecording();
    void loadAudioFile(const juce::File& file);

    void configureEditableValueLabel(juce::Label& label,
        juce::Slider& targetKnob,
        bool isPercentage);
    void syncValueLabelsFromKnobs();

    void setPitchAnalysisUiLocked(bool locked);

    static juce::String formatTime(double seconds);

    juce::AudioFormatManager formatManager;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioTransportSource transportSource;

    juce::TextButton openButton{ "Open Audio" };
    juce::TextButton playPauseButton{ "Play" };
    juce::TextButton stopButton{ "Stop" };

	// New buttons for reverse and save functionality
    juce::TextButton reverseButton{ "Reverse" };
    juce::TextButton saveButton{ "Save" };

    juce::Slider seekSlider;
    juce::Label infoLabel{ {}, "No audio file loaded." };
    juce::Label currentTimeLabel{ {}, "00:00" };
    juce::Label totalTimeLabel{ {}, "00:00" };

	// Volume and Gain controls
    juce::Slider volumeKnob;
    juce::Label  volumeTitleLabel;
    juce::Label  volumeValueLabel;

    juce::Slider gainKnob;
    juce::Label  gainTitleLabel;
    juce::Label  gainValueLabel;

    juce::TextEditor volumeValueEditor;
    juce::TextEditor gainValueEditor;

    void setupValueEditor(juce::TextEditor& editor, juce::Slider& targetKnob, bool isPercentage);
    void commitValueEditor(juce::TextEditor& editor, juce::Slider& targetKnob, bool isPercentage);
    void syncValueEditorsFromKnobs();


	// Buffers for forward and reverse playback
    juce::AudioBuffer<float> forwardBuffer;
    juce::AudioBuffer<float> reverseBuffer;

	// waveform display bounds
    juce::Rectangle<int> waveformBounds;

    std::unique_ptr<juce::MemoryAudioSource> forwardSource;
    std::unique_ptr<juce::MemoryAudioSource> reverseSource;

    double currentSampleRate = 44100.0;
    bool isReverseEnabled = false;
    bool isDraggingSlider = false;

	// Recording functionality
    juce::TextButton recordButton{ "Record" };

    juce::TimeSliceThread backgroundWriterThread{ "Audio Recorder Thread" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::CriticalSection writerLock;
    juce::AudioFormatWriter::ThreadedWriter* volatile activeWriter = nullptr;

    juce::File lastRecordedFile;

    juce::File copyUrlToTempCache (const juce::URL& url, const juce::String& fallbackName);

	// Recording state
    bool isRecording = false;

    static constexpr int previewRingSize = 44100 * 8; // 약 8초치(44.1kHz 기준) 스크롤 버퍼
    std::vector<float> recordPreviewRing;
    std::atomic<int> recordPreviewWritePos{ 0 };
    juce::CriticalSection recordPreviewLock;

	// Pitch analysis functionality
    struct PitchPoint
    {
        double timeSec = 0.0;
        float frequencyHz = 0.0f;
        float midiNote = 0.0f;
        juce::String noteName; // 예: C4, C#4, Bb3
    };

    juce::TextButton readPitchButton{ "Read Pitch" };
    bool hasPitchAnalysis = false;
    std::vector<PitchPoint> pitchPoints;

    static constexpr double maxPitchAnalysisSeconds = 60.0;
    static constexpr int pitchWindowSize = 2048;
    static constexpr int pitchHopSize = 1024;
    static constexpr int maxPitchPoints = 1024;

    void analyzePitchFromBuffer();
    static juce::String freqToNoteName(float freqHz, float& outMidiFloat);

    // 가로 줌 & 타임라인 네비게이션 상태
    double pitchZoomFactor = 1.0;        // 1.0x ~ 16.0x
    double pitchViewStartRatio = 0.0;    // 0.0 ~ (1.0 - visibleRatio)
    bool isDraggingTimelineWindow = false;
    double timelineDragStartRatioOffset = 0.0;
    juce::Rectangle<float> timelineBarBounds;
    juce::Rectangle<float> timelineViewportBounds;
    juce::Rectangle<float> zoomOutButtonBounds;
    juce::Rectangle<float> zoomInButtonBounds;
    juce::Rectangle<float> zoomResetButtonBounds;

    // 가로 줌 & 타임라인 네비게이션 헬퍼
    double getTotalAudioDurationSec() const;
    void clampViewRange();
    void getVisibleTimeRange(double& outStartSec, double& outEndSec) const;
    void drawTimelineAndZoomBar(juce::Graphics& g, juce::Rectangle<int> barArea);

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isAnalyzingPitch = false; //분석중 깜빡이게 만들기
    
    void drawPitchSpinner(juce::Graphics& g, juce::Rectangle<float> area);
       

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};