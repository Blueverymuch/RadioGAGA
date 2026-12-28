#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

class RadioGAGAProcessor final : public juce::AudioProcessor
{
public:
    RadioGAGAProcessor();
    ~RadioGAGAProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // UI에서 읽을 실시간 상태값
    std::atomic<bool>   hasSignal{ false };
    std::atomic<bool>   isPlaying{ false };
    std::atomic<double> bpm{ 120.0 };
    std::atomic<float>  peakLevel{ 0.0f };
    std::atomic<int>    detectedNote{ -1 };    // 0..11, -1 = 없음
    std::atomic<int>    targetNote{ -1 };    // 0..11, -1 = 없음
    std::atomic<float>  detectedHz{ 0.0f };

    // UI에서 제어할 파라미터
    std::atomic<float>  gainDb{ 0.0f };
    std::atomic<bool>   reverseMode{ false };
    std::atomic<float>  reverseSeconds{ 4.0f };  // 0.0 ~ 4.0초 (0.0 = Bypass)
    std::atomic<bool>   snapEnabled{ true };
    std::atomic<float>  retuneSpeed{ 0.75f }; // 0.05 ~ 1.0
    std::array<std::atomic<bool>, 12> scaleMask{
        true, false, false, false, true, false, false, true, false, false, false, false // 기본 C, E, G
    };

    void clearCaptureBuffer();
    static int quantizeNoteLowTieBreak(float midiFloat, const std::array<bool, 12>& mask);

private:
    static constexpr double kMaxBufferSeconds = 4.0;
    juce::AudioBuffer<float> captureBuffer;

    int writePos = 0;
    int readPos = 0;
    int windowOffset = 0;
    int validSamples = 0;
    bool prevReverseMode = false;
    float modeMix = 0.0f;
    double currentSampleRate = 48000.0;

    // 피치 검출용 링버퍼 (autocorrelation)
    static constexpr int kPitchBufferSize = 2048;
    std::array<float, kPitchBufferSize> pitchRing{};
    int pitchWritePos = 0;
    int pitchSamplesSinceCheck = 0;
    float currentPitchRatio = 1.0f;
    float smoothedShiftSemis = 0.0f;

    // 피치시프트용 듀얼 딜레이 라인 (스테레오 최대 2채널)
    juce::AudioBuffer<float> pitchDelayBuffer;
    int delayWritePos = 0;
    float grainPhaseA = 0.0f;
    float grainPhaseB = 0.5f;

    float estimatePitchHz() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RadioGAGAProcessor)
};
