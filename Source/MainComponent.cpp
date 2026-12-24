#include "MainComponent.h"
#include "UiMetrics.h"

MainComponent::MainComponent()
{
    formatManager.registerBasicFormats();

    addAndMakeVisible(openButton);
    addAndMakeVisible(playPauseButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(seekSlider);
    addAndMakeVisible(infoLabel);
    addAndMakeVisible(currentTimeLabel);
    addAndMakeVisible(totalTimeLabel);
    addAndMakeVisible(reverseButton);
    addAndMakeVisible(saveButton);

    reverseButton.setClickingTogglesState(true);





    saveButton.onClick = [this]()
        {
            const auto& sourceBuffer = isReverseEnabled ? reverseBuffer : forwardBuffer;
            if (sourceBuffer.getNumSamples() <= 0 || sourceBuffer.getNumChannels() <= 0)
                return;

            juce::File saveDir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                .getChildFile("RadioGAGA_Exports");
            saveDir.createDirectory();

            fileChooser = std::make_unique<juce::FileChooser>(
                "Save Audio as WAV",
                saveDir.getChildFile("exported_audio.wav"),
                "*.wav");

            auto chooserFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles;

            fileChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& fc)
                {
                    auto targetFile = fc.getResult();
                    if (targetFile == juce::File{})
                        return;

                    if (!targetFile.hasFileExtension(".wav"))
                        targetFile = targetFile.withFileExtension(".wav");

                    const auto& src = isReverseEnabled ? reverseBuffer : forwardBuffer;
                    const int numChannels = src.getNumChannels();
                    const int numSamples = src.getNumSamples();

                    // 원본 버퍼를 보호하기 위해 내보내기용 버퍼 복사 후 게인 적용
                    juce::AudioBuffer<float> exportBuffer;
                    exportBuffer.makeCopyOf(src);

                    const float gainLinear = juce::Decibels::decibelsToGain(static_cast<float>(gainKnob.getValue()));
                    if (!juce::approximatelyEqual(gainLinear, 1.0f))
                    {
                        exportBuffer.applyGain(0, numSamples, gainLinear);
                    }

                    if (targetFile.existsAsFile())
                        targetFile.deleteFile();

                    auto outStream = targetFile.createOutputStream();
                    if (outStream == nullptr)
                        return;

                    juce::WavAudioFormat wavFormat;
                    const double outSampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
                    const int bitsPerSample = 24;

                    std::unique_ptr<juce::AudioFormatWriter> writer(
                        wavFormat.createWriterFor(outStream.get(), outSampleRate, static_cast<unsigned int>(numChannels), bitsPerSample, {}, 0));

                    if (writer != nullptr)
                    {
                        // writer가 outStream 소유권을 가져가므로 release()로 중복 해제 방지
                        outStream.release();
                        writer->writeFromAudioSampleBuffer(exportBuffer, 0, numSamples);
                    }
                });
        };
    


    playPauseButton.setEnabled(false);
    stopButton.setEnabled(false);
    seekSlider.setEnabled(false);

    seekSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    seekSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    seekSlider.setRange(0.0, 1.0, 0.01);

    // 사용자가 슬라이더를 끌 때는 타이머가 위치 값을 덮어쓰지 않도록 플래그 관리
    seekSlider.onDragStart = [this] { isDraggingSlider = true; };
    seekSlider.onDragEnd = [this] {
        isDraggingSlider = false;
        if (transportSource.getLengthInSeconds() > 0.0)
            transportSource.setPosition(seekSlider.getValue());
        };
    seekSlider.onValueChange = [this] {
        if (isDraggingSlider)
            currentTimeLabel.setText(formatTime(seekSlider.getValue()), juce::dontSendNotification);
        };

    openButton.onClick = [this] { pickAudioFile(); };
    playPauseButton.onClick = [this] { togglePlayPause(); };
    stopButton.onClick = [this] { stopPlayback(); };

    // AudioAppComponent의 AudioDeviceManager 초기화 (입력 0채널, 출력 2채널)
    setAudioChannels(1, 2);
    setSize(640, 640);
    startTimerHz(30);



    // Volume 노브 (0.0 ~ 1.0, 기본값 0.8)
    volumeKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);

	// volumeKnob.setColour(juce::Slider::rotarySliderFillColourId, juce::Colours::lightblue);

    volumeKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    volumeKnob.setRange(0.0, 1.0, 0.01);
    volumeKnob.setValue(0.8, juce::dontSendNotification);
    transportSource.setGain(0.8f);

    volumeTitleLabel.setText("Volume", juce::dontSendNotification);
    volumeValueLabel.setText("80 %", juce::dontSendNotification);

    volumeKnob.onValueChange = [this]()
        {
            const float vol = static_cast<float>(volumeKnob.getValue());
            transportSource.setGain(vol);
            volumeValueLabel.setText(juce::String(juce::roundToInt(vol * 100.0f)) + " %", juce::dontSendNotification);
        };

    addAndMakeVisible(volumeKnob);
    addAndMakeVisible(volumeTitleLabel);
    addAndMakeVisible(volumeValueLabel);

    // Gain 노브 (-24.0 dB ~ +12.0 dB, 기본값 0.0 dB)
    gainKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    gainKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    gainKnob.setRange(-24.0, 12.0, 0.1);
    gainKnob.setValue(0.0, juce::dontSendNotification);

    gainTitleLabel.setText("Gain", juce::dontSendNotification);
    gainValueLabel.setText("0.0 dB", juce::dontSendNotification);





    gainKnob.onValueChange = [this]()
        {
            const double db = gainKnob.getValue();
            const juce::String sign = (db > 0.0) ? "+" : "";
            gainValueLabel.setText(sign + juce::String(db, 1) + " dB", juce::dontSendNotification);
            
			repaint(); // 파형 표시를 위해 repaint() 호출
        };

    addAndMakeVisible(gainKnob);
    addAndMakeVisible(gainTitleLabel);
    addAndMakeVisible(gainValueLabel);

	// 노브 스타일 설정 (회전형, 색상 등)

    auto styleKnob = [](juce::Slider& knob)
        {
            knob.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colours::darkgrey);
            knob.setColour(juce::Slider::rotarySliderFillColourId, juce::Colours::orange);
            knob.setColour(juce::Slider::thumbColourId, juce::Colours::white);
        };
    styleKnob(volumeKnob);
    styleKnob(gainKnob);

    configureEditableValueLabel(volumeValueLabel, volumeKnob, true);
    configureEditableValueLabel(gainValueLabel, gainKnob, false);
    syncValueLabelsFromKnobs();

	// 리버스 버튼 클릭 시 역재생 구문

    reverseButton.setClickingTogglesState(true);
    reverseButton.onClick = [this]()
        {
            if (forwardSource == nullptr || reverseSource == nullptr)
                return;

            const bool wasPlaying = transportSource.isPlaying();
            const double totalLen = transportSource.getLengthInSeconds();
            const double curPos = transportSource.getCurrentPosition();

            isReverseEnabled = reverseButton.getToggleState();
            auto* activeSource = isReverseEnabled ? reverseSource.get() : forwardSource.get();

            const double targetPos = (totalLen > 0.0)
                ? juce::jlimit(0.0, totalLen, totalLen - curPos)
                : 0.0;

            transportSource.stop();
            transportSource.setSource(nullptr);
            transportSource.setSource(activeSource, 0, nullptr, currentSampleRate, forwardBuffer.getNumChannels());
            transportSource.setPosition(targetPos);

            if (wasPlaying)
                transportSource.start();
            
			repaint(); // 파형 표시를 위해 repaint() 호출
        
        };

    
    recordButton.setClickingTogglesState(true);

    recordButton.onClick = [this]()
        {
            if (recordButton.getToggleState())
                startRecording();
            else
                stopRecording();
        };


    readPitchButton.setEnabled(false);
    readPitchButton.onClick = [this]()
        {
            if (isAnalyzingPitch || forwardBuffer.getNumSamples() <= 0)
                return;

            setPitchAnalysisUiLocked(true);
            repaint();

            const int numChannels = forwardBuffer.getNumChannels();
            const int totalSamples = forwardBuffer.getNumSamples();
            const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
            const int winSize = pitchWindowSize;
            const int hopSize = pitchHopSize;
            const int maxPts = maxPitchPoints;

            // 스레드 안전성을 위해 오디오 샘플을 로컬 버퍼로 복사
            std::vector<std::vector<float>> copiedChannels(
                static_cast<size_t>(numChannels),
                std::vector<float>(static_cast<size_t>(totalSamples), 0.0f));

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float* src = forwardBuffer.getReadPointer(ch);
                std::copy(src, src + totalSamples, copiedChannels[static_cast<size_t>(ch)].begin());
            }

            juce::Component::SafePointer<MainComponent> safeThis(this);

            std::thread([safeThis, channels = std::move(copiedChannels),
                numChannels, totalSamples, sr, winSize, hopSize, maxPts]()
                {
                    std::vector<PitchPoint> computedPoints;

                    if (numChannels > 0 && totalSamples >= winSize && sr > 0.0 && hopSize > 0)
                    {
                        const int minLag = juce::jmax(2, static_cast<int>(sr / 1050.0));
                        const int maxLag = juce::jmin(winSize - 2, static_cast<int>(sr / 65.0));

                        if (maxLag > minLag)
                        {
                            const int estimatedMaxPoints = juce::jmax(
                                1024,
                                static_cast<int>((static_cast<double>(totalSamples) / static_cast<double>(hopSize)) + 16));
                            computedPoints.reserve(static_cast<size_t>(juce::jmin(estimatedMaxPoints, maxPts)));

                            std::vector<float> win(static_cast<size_t>(winSize), 0.0f);

                            for (int start = 0; start + winSize <= totalSamples; start += hopSize)
                            {
                                if (static_cast<int>(computedPoints.size()) >= maxPts)
                                    break;

                                double sumSq = 0.0;
                                for (int i = 0; i < winSize; ++i)
                                {
                                    float sampleSum = 0.0f;
                                    for (int ch = 0; ch < numChannels; ++ch)
                                        sampleSum += channels[static_cast<size_t>(ch)][static_cast<size_t>(start + i)];

                                    const float m = sampleSum / static_cast<float>(numChannels);
                                    win[static_cast<size_t>(i)] = m;
                                    sumSq += static_cast<double>(m) * static_cast<double>(m);
                                }

                                const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(winSize)));
                                if (rms < 0.015f)
                                    continue;

                                int bestLag = -1;
                                double bestCorr = 0.0;

                                for (int lag = minLag; lag <= maxLag; ++lag)
                                {
                                    double corr = 0.0;
                                    double energyA = 0.0;
                                    double energyB = 0.0;
                                    const int n = winSize - lag;

                                    for (int i = 0; i < n; ++i)
                                    {
                                        const double a = static_cast<double>(win[static_cast<size_t>(i)]);
                                        const double b = static_cast<double>(win[static_cast<size_t>(i + lag)]);
                                        corr += a * b;
                                        energyA += a * a;
                                        energyB += b * b;
                                    }

                                    const double denom = std::sqrt(energyA * energyB);
                                    if (denom > 1.0e-9)
                                    {
                                        const double normCorr = corr / denom;
                                        if (normCorr > bestCorr)
                                        {
                                            bestCorr = normCorr;
                                            bestLag = lag;
                                        }
                                    }
                                }

                                if (bestLag > 0 && bestCorr > 0.72)
                                {
                                    const float freqHz = static_cast<float>(sr / static_cast<double>(bestLag));
                                    float midiVal = 0.0f;
                                    const juce::String name = MainComponent::freqToNoteName(freqHz, midiVal);

                                    if (name.isNotEmpty())
                                    {
                                        PitchPoint pt;
                                        pt.timeSec = static_cast<double>(start + winSize / 2) / sr;
                                        pt.frequencyHz = freqHz;
                                        pt.midiNote = midiVal;
                                        pt.noteName = name;
                                        computedPoints.push_back(pt);
                                    }
                                }
                            }
                        }
                    }

                    juce::MessageManager::callAsync([safeThis, points = std::move(computedPoints)]() mutable
                        {
                            if (safeThis == nullptr)
                                return;

                            safeThis->pitchPoints = std::move(points);
                            safeThis->hasPitchAnalysis = !safeThis->pitchPoints.empty();
                            safeThis->setPitchAnalysisUiLocked(false);
                            safeThis->repaint();
                        });
                }).detach();
        };
        addAndMakeVisible(readPitchButton);

        addAndMakeVisible(recordButton);
    // 미리보기 버퍼 초기화 + 위 내용은 스피너 추가된거

    readPitchButton.setEnabled(false);
    
    recordPreviewRing.assign(static_cast<size_t>(previewRingSize), 0.0f);
    recordPreviewWritePos.store(0);
}

MainComponent::~MainComponent()
{
    stopTimer();
    stopRecording();
    shutdownAudio();
    releaseAudioSource();
    backgroundWriterThread.stopThread(4000);

}

void MainComponent::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    currentSampleRate = sampleRate; // 녹음하기 위해서 선언 추가
    transportSource.prepareToPlay(samplesPerBlockExpected, sampleRate);

}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    // 1. 녹음 중이면 입력 채널 샘플 기록 + 실시간 스크롤 파형용 링 버퍼 저장
    {
        const juce::ScopedLock sl(writerLock);
        if (activeWriter != nullptr && bufferToFill.numSamples > 0)
        {
            activeWriter->write(bufferToFill.buffer->getArrayOfReadPointers(), bufferToFill.numSamples);

            const float* inCh0 = bufferToFill.buffer->getReadPointer(0);
            int writeIdx = recordPreviewWritePos.load(std::memory_order_relaxed);

            for (int i = 0; i < bufferToFill.numSamples; ++i)
            {
                recordPreviewRing[static_cast<size_t>(writeIdx)] = inCh0[i];
                writeIdx = (writeIdx + 1) % previewRingSize;
            }

            recordPreviewWritePos.store(writeIdx, std::memory_order_release);
        }
    }

    // 2. 재생할 소스가 없으면 출력 버퍼 비우고 종료
    if (forwardSource == nullptr && reverseSource == nullptr)
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    transportSource.getNextAudioBlock(bufferToFill);

    // 3. Gain 노브 값 적용
    const float gainLinear = juce::Decibels::decibelsToGain(static_cast<float>(gainKnob.getValue()));
    if (!juce::approximatelyEqual(gainLinear, 1.0f))
    {
        bufferToFill.buffer->applyGain(bufferToFill.startSample, bufferToFill.numSamples, gainLinear);
    }
}


void MainComponent::releaseResources()
{
    transportSource.releaseResources();
}

void MainComponent::startRecording()
{
	// 녹음 미리보기 버퍼 초기화  
    std::fill(recordPreviewRing.begin(), recordPreviewRing.end(), 0.0f);
    recordPreviewWritePos.store(0);
    isRecording = true;
    
    if (currentSampleRate <= 0.0)
        return;

	// 녹음 상태 초기화
    hasPitchAnalysis = false;
    pitchPoints.clear();
    readPitchButton.setEnabled(false);

    // 기존 재생 중이면 멈춤
    transportSource.stop();

    auto folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("RadioGAGA_Recordings");
    folder.createDirectory();

    const auto stamp = juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S");
    lastRecordedFile = folder.getNonexistentChildFile("rec_" + stamp, ".wav");

    auto outStream = lastRecordedFile.createOutputStream();
    if (outStream == nullptr)
        return;

    juce::WavAudioFormat wavFormat;
    // 입력 1채널 기준 (필요 시 2채널로 변경 가능)
    const int numInputChannels = 1;
    auto* writer = wavFormat.createWriterFor(outStream.get(), currentSampleRate,
        static_cast<unsigned int>(numInputChannels), 24, {}, 0);

    if (writer == nullptr)
        return;

    outStream.release(); // writer가 스트림 소유권을 가져감

    if (backgroundWriterThread.getThreadName().isEmpty())
        backgroundWriterThread.startThread();
    else if (!backgroundWriterThread.isThreadRunning())
        backgroundWriterThread.startThread();

    threadedWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(
        writer, backgroundWriterThread, 32768);

    {
        const juce::ScopedLock sl(writerLock);
        activeWriter = threadedWriter.get();
    }

    recordButton.setButtonText("Stop Rec");
}

void MainComponent::stopRecording()
{
    // 화면보여주기 위해..
    isRecording = false;
    repaint();
    
    {
        const juce::ScopedLock sl(writerLock);
        activeWriter = nullptr;
    }

    threadedWriter.reset(); // 파일 헤더 기록 및 파일 닫기 완료

    // recordButton.setToggleState(false, juce::dontSendNotification);
    recordButton.setButtonText("Record");

    // 녹음된 WAV 파일을 UI에 그대로 불러오기
    if (lastRecordedFile.existsAsFile())
    {
        
        loadAudioFile(lastRecordedFile);
    }
}

void MainComponent::loadAudioFile(const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr)
    {
        infoLabel.setText("Unsupported or unreadable file: " + file.getFileName(),
            juce::dontSendNotification);
        return;
    }

    stopPlayback();
    releaseAudioSource();

    const double sourceSampleRate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
    const double lengthSeconds = (sourceSampleRate > 0.0)
        ? static_cast<double>(reader->lengthInSamples) / sourceSampleRate
        : 0.0;

    loadBuffersFromReader(reader.get());
    readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);

    isReverseEnabled = reverseButton.getToggleState();
    auto* initialSource = isReverseEnabled ? reverseSource.get() : forwardSource.get();

    const double deviceSampleRate = (deviceManager.getCurrentAudioDevice() != nullptr)
        ? deviceManager.getCurrentAudioDevice()->getCurrentSampleRate()
        : sourceSampleRate;

    transportSource.stop();
    transportSource.setSource(initialSource, 0, nullptr, sourceSampleRate, forwardBuffer.getNumChannels());
    transportSource.prepareToPlay(512, deviceSampleRate);

    seekSlider.setRange(0.0, juce::jmax(0.1, lengthSeconds), 0.01);
    seekSlider.setValue(0.0, juce::dontSendNotification);
    seekSlider.setEnabled(true);

    hasPitchAnalysis = false;
    pitchPoints.clear();
    readPitchButton.setEnabled(forwardBuffer.getNumSamples() > 0);

    playPauseButton.setButtonText("Play");
    playPauseButton.setEnabled(true);
    stopButton.setEnabled(true);

    infoLabel.setText(
        file.getFileName() + "  |  " +
        juce::String(sourceSampleRate, 0) + " Hz  |  " +
        juce::String(forwardBuffer.getNumChannels()) + " ch",
        juce::dontSendNotification);

    updateTimeLabels();
    repaint();
      

}

juce::File MainComponent::copyUrlToTempCache (const juce::URL& url, const juce::String& fallbackName)
{
    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress));
    // 참고: JUCE 버전에서 createInputStream (false)가 막히면 위 옵션으로 교체
    if (stream == nullptr)
        return {};

    auto safeName = fallbackName.isNotEmpty() ? fallbackName : url.getFileName();
    if (safeName.isEmpty())
        safeName = "radiogaga_import.audio";

    const auto ext = juce::File (safeName).getFileExtension();
    auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory)
            .getChildFile ("RadioGAGA_Cache");
    tempDir.createDirectory();

    const auto targetFile = tempDir.getChildFile (
            "import_" + juce::String (juce::Time::currentTimeMillis()) + (ext.isNotEmpty() ? ext : ".bin"));

    juce::FileOutputStream out (targetFile);
    if (!out.openedOk())
        return {};

    out.writeFromInputStream (*stream, -1);
    out.flush();
    return targetFile.existsAsFile() ? targetFile : juce::File {};
}



namespace
{
    void layoutButtonRow (juce::Rectangle<int> rowBounds,
                          const juce::Array<juce::Component*>& buttons,
                          const radiogaga::ui::Metrics& m)
    {
        if (buttons.isEmpty())
            return;

        const int gap = m.controlGap;
        const int btnH = m.buttonHeight (rowBounds.getHeight());
        const int y = rowBounds.getCentreY() - btnH / 2;

        juce::FlexBox fb;
        fb.flexDirection = juce::FlexBox::Direction::row;
        fb.justifyContent = juce::FlexBox::JustifyContent::spaceBetween;
        fb.alignItems = juce::FlexBox::AlignItems::center;

        for (auto* btn : buttons)
        {
            if (btn == nullptr) continue;
            juce::FlexItem item (*btn);
            item.minHeight = static_cast<float> (btnH);
            item.height = static_cast<float> (btnH);
            item.flexGrow = 1.0f;
            item.margin = juce::FlexItem::Margin (0.0f, static_cast<float> (gap) * 0.5f, 0.0f, static_cast<float> (gap) * 0.5f);
            fb.items.add (item);
        }

        auto inner = rowBounds.withHeight (btnH).withY (y);
        fb.performLayout (inner.toFloat());
    }
} // namespace


void MainComponent::resized()
{
    const float displayScale = 2.5f; // 임시 테스트 상수
    const auto m = radiogaga::ui::computeMetrics (getLocalBounds(), displayScale);
    const bool isPortraitMobile = (m.isMobileTouch && m.isPortrait);

    auto area = getLocalBounds();
#if JUCE_ANDROID
    const int statusBarGuard = isPortraitMobile
                               ? juce::jmax (m.outerPadding, juce::roundToInt (28.0f * displayScale))
                               : juce::jmax (m.outerPadding, juce::roundToInt (18.0f * displayScale));
    const int navBarGuard = isPortraitMobile
                            ? juce::jmax (m.outerPadding, juce::roundToInt (48.0f * displayScale))
                            : juce::jmax (m.outerPadding, juce::roundToInt (24.0f * displayScale));
    area.removeFromTop (statusBarGuard);
    area.removeFromBottom (navBarGuard);
#endif
    area = area.reduced (m.outerPadding);

    // 0. 행 높이 계산 (Landscape에서는 파형+노브 세로 확보를 위해 상한 적용)
    const int availH   = area.getHeight();
    const int headerH  = isPortraitMobile
                         ? juce::jmax (m.headerHeight, m.scaled (72))
                         : juce::jlimit (m.minTouchSize, juce::roundToInt (availH * 0.20f), m.headerHeight);
    const int seekH    = isPortraitMobile
                         ? juce::jmax (30, m.minTouchSize)
                         : juce::jlimit (32, 44, juce::roundToInt (availH * 0.12f));
    const int controlH = isPortraitMobile
                         ? m.buttonHeight (40, m.minTouchSize)
                         : juce::jlimit (42, 56, juce::roundToInt (availH * 0.16f));

    // 1. 상단 헤더 (Portrait: 버튼 1줄 + infoLabel 1줄 / Landscape: 1줄)
    auto headerArea = area.removeFromTop (headerH);
    area.removeFromTop (isPortraitMobile ? m.sectionGap : juce::jmax (2, m.controlGap / 2));

    const int topGap = m.controlGap;
    if (isPortraitMobile)
    {
        const int labelH = juce::jlimit (18, 26, m.scaled (20));
        auto infoArea = headerArea.removeFromBottom (labelH);
        headerArea.removeFromBottom (juce::jmax (4, topGap / 2));

        layoutButtonRow (headerArea, { &openButton, &reverseButton, &saveButton }, m);

        infoLabel.setVisible (true);
        infoLabel.setJustificationType (juce::Justification::centredLeft);
        infoLabel.setMinimumHorizontalScale (0.75f);
        infoLabel.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 14.0f, static_cast<float> (labelH) * 0.65f))));
        infoLabel.setBounds (infoArea.reduced (4, 0));
    }
    else
    {
        const int rightW = juce::jmax (m.minTouchSize * 3, headerArea.getWidth() / 5);
        const int openW  = juce::jmax (m.minTouchSize * 2, headerArea.getWidth() / 8);

        auto rightButtons = headerArea.removeFromRight (rightW);
        auto openArea     = headerArea.removeFromLeft (openW);

        headerArea.removeFromLeft (topGap);
        headerArea.removeFromRight (topGap);

        layoutButtonRow (openArea, { &openButton }, m);
        layoutButtonRow (rightButtons, { &reverseButton, &saveButton }, m);

        infoLabel.setVisible (true);
        infoLabel.setJustificationType (juce::Justification::centredLeft);
        infoLabel.setMinimumHorizontalScale (0.8f);
        infoLabel.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 15.0f, static_cast<float> (m.scaled (13))))));
        infoLabel.setBounds (headerArea);
    }

    // 2. 시크 바 행
    auto seekRow = area.removeFromTop (seekH);
    currentTimeLabel.setBounds (seekRow.removeFromLeft (m.scaled (56)));
    totalTimeLabel.setBounds (seekRow.removeFromRight (m.scaled (56)));
    seekSlider.setBounds (seekRow.reduced (m.controlGap, 0));

    area.removeFromTop (isPortraitMobile ? m.sectionGap : juce::jmax (2, m.controlGap / 2));

    // 3. 컨트롤 버튼 행 (Play / Stop / Record / Read Pitch 복구)
    auto controlRow = area.removeFromTop (controlH);
    layoutButtonRow (controlRow, { &playPauseButton, &stopButton, &recordButton, &readPitchButton }, m);

    area.removeFromTop (isPortraitMobile ? m.sectionGap : juce::jmax (2, m.controlGap / 2));

    // 4. 노브 + 라벨 헬퍼
    auto updateKnobAndLabels = [](juce::Rectangle<int> slot,
                                  juce::Slider& knob,
                                  juce::Label& titleLabel,
                                  juce::Label& valueLabel)
    {
        const int labelH = juce::jlimit (12, 20, slot.getHeight() / 6);
        const float fontH = juce::jlimit (9.5f, 14.0f, static_cast<float> (labelH) * 0.78f);

        titleLabel.setFont (juce::Font (juce::FontOptions (fontH)));
        valueLabel.setFont (juce::Font (juce::FontOptions (fontH)));

        titleLabel.setBounds (slot.removeFromBottom (labelH));
        valueLabel.setBounds (slot.removeFromBottom (labelH));

        const int knobSide = juce::jmin (slot.getWidth() - 4, slot.getHeight() - 4);
        if (knobSide >= 20)
        {
            auto centred = juce::Rectangle<int> (knobSide, knobSide).withCentre (slot.getCentre());
            knob.setBounds (centred);
        }
    };

    // 5. 노브 & 파형 영역 분기
    if (isPortraitMobile)
    {
        const int knobRowH = juce::jlimit (140, 220, area.getHeight() / 4);
        auto knobArea = area.removeFromBottom (knobRowH);
        area.removeFromBottom (m.sectionGap);

        auto leftKnob  = knobArea.removeFromLeft (knobArea.getWidth() / 2);
        auto rightKnob = knobArea;

        updateKnobAndLabels (leftKnob, volumeKnob, volumeTitleLabel, volumeValueLabel);
        updateKnobAndLabels (rightKnob, gainKnob, gainTitleLabel, gainValueLabel);

        waveformBounds = area.reduced (0, m.controlGap);
    }
    else
    {
        const int knobPanelW = juce::jlimit (150, 220, area.getWidth() * 24 / 100);
        auto knobArea = area.removeFromRight (knobPanelW);
        area.removeFromRight (m.controlGap);

        auto leftKnob  = knobArea.removeFromLeft (knobArea.getWidth() / 2);
        auto rightKnob = knobArea;

        updateKnobAndLabels (leftKnob, volumeKnob, volumeTitleLabel, volumeValueLabel);
        updateKnobAndLabels (rightKnob, gainKnob, gainTitleLabel, gainValueLabel);

        waveformBounds = area.reduced (0, juce::jmax (2, m.controlGap / 2));
    }
}



void MainComponent::timerCallback()
{
    static bool wasPlaying = false;
    const bool nowPlaying = transportSource.isPlaying(); // 파형 표시 위한 변수 두개 추가
 
    // MainComponent::timerCallback() 안쪽
    if (isAnalyzingPitch)
    {
        repaint();
    }


    if (nowPlaying || wasPlaying || isRecording)
    {
        repaint();
    }

    wasPlaying = nowPlaying;

    // 슬라이더 사용이랑 파형 표시 싱크...

    if (!isDraggingSlider && transportSource.getLengthInSeconds() > 0.0)
    {
        const double pos = transportSource.getCurrentPosition();
        seekSlider.setValue(pos, juce::dontSendNotification);
        updateTimeLabels();

		repaint(); // 파형 표시를 위해 repaint() 호출

    }

    // 곡 끝에 도달해 재생이 멈췄을 때 버튼 상태 동기화
    if (!transportSource.isPlaying() && playPauseButton.getButtonText() == "Pause")
        playPauseButton.setButtonText("Play");
}

void MainComponent::pickAudioFile()
{
       
    fileChooser = std::make_unique<juce::FileChooser>(
        "Select an audio file to play...",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.wav;*.mp3");

    fileChooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                const auto urlResults = fc.getURLResults();
                const auto fileResult = fc.getResult();

                if (urlResults.isEmpty() && !fileResult.existsAsFile())
                    return;

                std::unique_ptr<juce::AudioFormatReader> reader;
                juce::String displayName;

                if (!urlResults.isEmpty())
                {
                    const auto url = urlResults.getReference(0);
                    displayName = url.getFileName();
                    if (displayName.isEmpty())
                        displayName = fileResult.getFileName();

                    if (auto stream = url.createInputStream(false))
                        reader.reset(formatManager.createReaderFor(std::move(stream)));
                }
                else
                {
                    displayName = fileResult.getFileName();
                    reader.reset(formatManager.createReaderFor(fileResult));
                }

                if (reader == nullptr)
                {
                    infoLabel.setText("Unsupported or unreadable file: " + displayName,
                                      juce::dontSendNotification);
                    return;
                }

                stopPlayback();
                releaseAudioSource();

                const double sourceSampleRate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;
                const int numChannels = static_cast<int>(reader->numChannels);
                const double lengthSeconds = (sourceSampleRate > 0.0)
                                             ? static_cast<double>(reader->lengthInSamples) / sourceSampleRate
                                             : 0.0;

                loadBuffersFromReader(reader.get());
                readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);

                isReverseEnabled = reverseButton.getToggleState();
                auto* initialSource = isReverseEnabled ? reverseSource.get() : forwardSource.get();

                const double deviceSampleRate = (deviceManager.getCurrentAudioDevice() != nullptr)
                                                ? deviceManager.getCurrentAudioDevice()->getCurrentSampleRate()
                                                : sourceSampleRate;

                transportSource.stop();
                transportSource.setSource(initialSource, 0, nullptr, sourceSampleRate, forwardBuffer.getNumChannels());
                transportSource.prepareToPlay(512, deviceSampleRate);

                hasPitchAnalysis = false;
                pitchPoints.clear();
                readPitchButton.setEnabled(forwardBuffer.getNumSamples() > 0);

                seekSlider.setRange(0.0, juce::jmax(0.1, lengthSeconds), 0.01);
                seekSlider.setValue(0.0, juce::dontSendNotification);
                seekSlider.setEnabled(true);

                playPauseButton.setButtonText("Play");
                playPauseButton.setEnabled(true);
                stopButton.setEnabled(true);

                infoLabel.setText(
                        displayName + "  |  " +
                        juce::String(sourceSampleRate, 0) + " Hz  |  " +
                        juce::String(numChannels) + " ch",
                        juce::dontSendNotification);

                updateTimeLabels();
            });

}

void MainComponent::togglePlayPause()
{
    if (transportSource.isPlaying())
    {
        transportSource.stop();
        playPauseButton.setButtonText("Play");
    }
    else
    {
        // 끝 위치에 멈춰 있었다면 처음부터 다시 재생
        if (transportSource.getCurrentPosition() >= transportSource.getLengthInSeconds() - 0.05)
            transportSource.setPosition(0.0);

        transportSource.start();
        playPauseButton.setButtonText("Pause");
    }
}

void MainComponent::stopPlayback()
{
    transportSource.stop();
    transportSource.setPosition(0.0);
    playPauseButton.setButtonText("Play");
    seekSlider.setValue(0.0, juce::dontSendNotification);
    updateTimeLabels();
}

void MainComponent::releaseAudioSource()
{
    transportSource.setSource(nullptr);
    readerSource.reset();
}

void MainComponent::updateTimeLabels()
{
    const double current = isDraggingSlider ? seekSlider.getValue() : transportSource.getCurrentPosition();
    const double total = transportSource.getLengthInSeconds();

    currentTimeLabel.setText(formatTime(current), juce::dontSendNotification);
    totalTimeLabel.setText(formatTime(total), juce::dontSendNotification);
}

juce::String MainComponent::formatTime(double seconds)
{
    const int totalSec = juce::jmax(0, static_cast<int>(seconds));
    const int mins = totalSec / 60;
    const int secs = totalSec % 60;
    return juce::String::formatted("%02d:%02d", mins, secs);
}


void MainComponent::syncValueLabelsFromKnobs()
{
    if (!volumeValueLabel.isBeingEdited())
    {
        const float vol = static_cast<float>(volumeKnob.getValue());
        volumeValueLabel.setText(
            juce::String(juce::roundToInt(vol * 100.0f)) + "%",
            juce::dontSendNotification);
    }

    if (!gainValueLabel.isBeingEdited())
    {
        const double db = gainKnob.getValue();
        const juce::String sign = (db > 0.0) ? "+" : "";
        gainValueLabel.setText(
            sign + juce::String(db, 1) + " dB",
            juce::dontSendNotification);
    }
}

void MainComponent::configureEditableValueLabel(juce::Label& label,
    juce::Slider& targetKnob,
    bool isPercentage)
{
    label.setEditable(false, true, false);
    label.setJustificationType(juce::Justification::centred);

    label.onEditorShow = [this, &label, &targetKnob, isPercentage]()
        {
            if (auto* editor = label.getCurrentTextEditor())
            {
                editor->setJustification(juce::Justification::centred);
                editor->selectAll();

                editor->onReturnKey = [this, &label, editor, &targetKnob, isPercentage]()
                    {
                        const juce::String submittedText = editor->getText();
                        editor->setVisible(false);
                        giveAwayKeyboardFocus();

                        juce::String raw = submittedText.trim();
                        if (isPercentage)
                            raw = raw.replaceCharacters("%", "").trim();
                        else
                            raw = raw.replace("dB", "", true).trim();

                        if (!raw.isEmpty() &&
                            (juce::CharacterFunctions::isDigit(raw[0]) || raw[0] == '-' || raw[0] == '+' || raw[0] == '.'))
                        {
                            const double parsed = raw.getDoubleValue();
                            if (std::isfinite(parsed))
                            {
                                const double targetValue = isPercentage
                                    ? juce::jlimit(targetKnob.getMinimum(), targetKnob.getMaximum(), parsed / 100.0)
                                    : juce::jlimit(targetKnob.getMinimum(), targetKnob.getMaximum(), parsed);

                                targetKnob.setValue(targetValue, juce::sendNotificationSync);
                            }
                        }

                        syncValueLabelsFromKnobs();
                    };
            }
        };

    label.onEditorHide = [this, &label, &targetKnob, isPercentage]()
        {
            juce::String raw = label.getText().trim();
            if (isPercentage)
                raw = raw.replaceCharacters("%", "").trim();
            else
                raw = raw.replace("dB", "", true).trim();

            if (raw.isEmpty() || (!juce::CharacterFunctions::isDigit(raw[0]) && raw[0] != '-' && raw[0] != '+' && raw[0] != '.'))
            {
                syncValueLabelsFromKnobs();
                return;
            }

            const double parsed = raw.getDoubleValue();
            if (!std::isfinite(parsed))
            {
                syncValueLabelsFromKnobs();
                return;
            }

            const double targetValue = isPercentage
                ? juce::jlimit(targetKnob.getMinimum(), targetKnob.getMaximum(), parsed / 100.0)
                : juce::jlimit(targetKnob.getMinimum(), targetKnob.getMaximum(), parsed);

            targetKnob.setValue(targetValue, juce::sendNotificationSync);
            syncValueLabelsFromKnobs();
        };
}


// 이하 주파수 노트 변환
juce::String MainComponent::freqToNoteName(float freqHz, float& outMidiFloat)
{
    if (freqHz <= 0.0f)
    {
        outMidiFloat = -1.0f;
        return {};
    }

    outMidiFloat = 69.0f + 12.0f * std::log2(freqHz / 440.0f);
    const int midiInt = juce::roundToInt(outMidiFloat);
    const int semitone = ((midiInt % 12) + 12) % 12;
    const int octave = (midiInt / 12) - 1;

    static const char* noteNames[12] = {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };

    return juce::String(noteNames[semitone]) + juce::String(octave);
}




void MainComponent::analyzePitchFromBuffer()
{
    pitchPoints.clear();
    hasPitchAnalysis = false;

        const int numChannels = forwardBuffer.getNumChannels();
    const int totalSamples = forwardBuffer.getNumSamples();
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;

    if (numChannels <= 0 || totalSamples < pitchWindowSize || sr <= 0.0)
        return;

    const double bufferDurationSec = static_cast<double>(totalSamples) / sr;
    const int maxSampleByTime = totalSamples;

    const int estimatedMaxPoints = juce::jmax(
        1024,
        static_cast<int>((static_cast<double>(maxSampleByTime) / juce::jmax(1, pitchHopSize)) + 16));

    pitchPoints.clear();
    pitchPoints.reserve(static_cast<size_t>(estimatedMaxPoints));


    const int minLag = juce::jmax(2, static_cast<int>(sr / 1050.0)); // ~1050 Hz 상한
    const int maxLag = juce::jmin(pitchWindowSize - 2, static_cast<int>(sr / 65.0)); // ~65 Hz 하한

    if (maxLag <= minLag)
        return;

    
    for (int start = 0; start + pitchWindowSize <= maxSampleByTime; start += pitchHopSize)
    {
        
        if (static_cast<int>(pitchPoints.size()) >= maxPitchPoints)
            break;

        // 멀티채널이면 평균 모노 윈도우 생성
        double sumSq = 0.0;
        std::vector<float> win(static_cast<size_t>(pitchWindowSize), 0.0f);

        for (int i = 0; i < pitchWindowSize; ++i)
        {
            float sampleSum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sampleSum += forwardBuffer.getSample(ch, start + i);

            const float m = sampleSum / static_cast<float>(numChannels);
            win[static_cast<size_t>(i)] = m;
            sumSq += static_cast<double>(m) * static_cast<double>(m);
        }

        const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(pitchWindowSize)));
        if (rms < 0.015f) // 묵음/배경노이즈 컷오프
            continue;

        int bestLag = -1;
        double bestCorr = 0.0;

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double corr = 0.0;
            double energyA = 0.0;
            double energyB = 0.0;
            const int n = pitchWindowSize - lag;

            for (int i = 0; i < n; ++i)
            {
                const double a = static_cast<double>(win[static_cast<size_t>(i)]);
                const double b = static_cast<double>(win[static_cast<size_t>(i + lag)]);
                corr += a * b;
                energyA += a * a;
                energyB += b * b;
            }

            const double denom = std::sqrt(energyA * energyB);
            if (denom > 1.0e-9)
            {
                const double normCorr = corr / denom;
                if (normCorr > bestCorr)
                {
                    bestCorr = normCorr;
                    bestLag = lag;
                }
            }
        }

        if (bestLag > 0 && bestCorr > 0.72) // 주기성(유성음/음정 명료도) 임계값
        {
            const float freqHz = static_cast<float>(sr / static_cast<double>(bestLag));
            float midiVal = 0.0f;
            const juce::String name = freqToNoteName(freqHz, midiVal);

            if (name.isNotEmpty())
            {
                PitchPoint pt;
                pt.timeSec = static_cast<double>(start + pitchWindowSize / 2) / sr;
                pt.frequencyHz = freqHz;
                pt.midiNote = midiVal;
                pt.noteName = name;
                pitchPoints.push_back(pt);
            }
        }
    }

    hasPitchAnalysis = !pitchPoints.empty();
}

void MainComponent::setPitchAnalysisUiLocked(bool locked)
{
    isAnalyzingPitch = locked;
    const bool hasAudio = forwardBuffer.getNumSamples() > 0;

    readPitchButton.setEnabled(!locked && hasAudio);
    openButton.setEnabled(!locked);
    recordButton.setEnabled(!locked);
    reverseButton.setEnabled(!locked && (forwardSource != nullptr && reverseSource != nullptr));
    saveButton.setEnabled(!locked && hasAudio);
    stopButton.setEnabled(!locked && hasAudio);
    playPauseButton.setEnabled(!locked && hasAudio);
    seekSlider.setEnabled(!locked && hasAudio);
}

// 이하 리버스 기능
void MainComponent::loadBuffersFromReader(juce::AudioFormatReader* reader)
{
	repaint(); // 파형 표시를 위해 repaint() 호출

    if (reader == nullptr || reader->lengthInSamples <= 0)
        return;

    const int numChannels = static_cast<int>(reader->numChannels);
    const int numSamples = static_cast<int>(reader->lengthInSamples);
    currentSampleRate = reader->sampleRate > 0.0 ? reader->sampleRate : 44100.0;

    forwardBuffer.setSize(numChannels, numSamples);
    reverseBuffer.setSize(numChannels, numSamples);

    reader->read(&forwardBuffer, 0, numSamples, 0, true, true);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* src = forwardBuffer.getReadPointer(ch);
        float* dst = reverseBuffer.getWritePointer(ch);

        for (int i = 0; i < numSamples; ++i)
        {
            dst[i] = src[numSamples - 1 - i];
        }
    }

    forwardSource = std::make_unique<juce::MemoryAudioSource>(forwardBuffer, false);
    reverseSource = std::make_unique<juce::MemoryAudioSource>(reverseBuffer, false);
}

double MainComponent::getTotalAudioDurationSec() const
{
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    if (forwardBuffer.getNumSamples() <= 0 || sr <= 0.0)
        return 0.0;

    return static_cast<double>(forwardBuffer.getNumSamples()) / sr;
}

void MainComponent::clampViewRange()
{
    pitchZoomFactor = juce::jlimit(1.0, 16.0, pitchZoomFactor);
    const double visibleRatio = 1.0 / pitchZoomFactor;
    const double maxStartRatio = juce::jmax(0.0, 1.0 - visibleRatio);
    pitchViewStartRatio = juce::jlimit(0.0, maxStartRatio, pitchViewStartRatio);
}

void MainComponent::getVisibleTimeRange(double& outStartSec, double& outEndSec) const
{
    const double totalSec = getTotalAudioDurationSec();
    if (totalSec <= 0.0)
    {
        outStartSec = 0.0;
        outEndSec = 1.0;
        return;
    }

    const double visibleRatio = 1.0 / pitchZoomFactor;
    const double maxStartRatio = juce::jmax(0.0, 1.0 - visibleRatio);
    const double startRatio = juce::jlimit(0.0, maxStartRatio, pitchViewStartRatio);

    outStartSec = startRatio * totalSec;
    outEndSec = juce::jmin(totalSec, (startRatio + visibleRatio) * totalSec);
    if (outEndSec <= outStartSec)
        outEndSec = totalSec;
}

void MainComponent::drawTimelineAndZoomBar(juce::Graphics& g, juce::Rectangle<int> barArea)
{
    timelineBarBounds = barArea.toFloat();

    // 우측 줌 컨트롤 버튼 영역 (- / 1x / +)
    const int btnW = 30;
    auto ctrlArea = barArea.removeFromRight(btnW * 3 + 8);
    zoomOutButtonBounds = ctrlArea.removeFromLeft(btnW).toFloat().reduced(1.0f);
    ctrlArea.removeFromLeft(2);
    zoomResetButtonBounds = ctrlArea.removeFromLeft(btnW).toFloat().reduced(1.0f);
    ctrlArea.removeFromLeft(2);
    zoomInButtonBounds = ctrlArea.removeFromLeft(btnW).toFloat().reduced(1.0f);

    auto drawZoomBtn = [&g](juce::Rectangle<float> r, const juce::String& text)
        {
            g.setColour(juce::Colour(0xff2a2f3a));
            g.fillRoundedRectangle(r, 4.0f);
            g.setColour(juce::Colour(0xff4a5262));
            g.drawRoundedRectangle(r, 4.0f, 1.0f);
            g.setColour(juce::Colours::white);
            g.setFont(12.0f);
            g.drawText(text, r, juce::Justification::centred, false);
        };

    drawZoomBtn(zoomOutButtonBounds, "-");
    drawZoomBtn(zoomResetButtonBounds, juce::String(juce::roundToInt(pitchZoomFactor)) + "x");
    drawZoomBtn(zoomInButtonBounds, "+");

    // 좌측 타임라인 미니맵 트랙
    auto mapRect = barArea.reduced(2, 3).toFloat();
    g.setColour(juce::Colour(0xff181b22));
    g.fillRoundedRectangle(mapRect, 4.0f);
    g.setColour(juce::Colour(0xff343a46));
    g.drawRoundedRectangle(mapRect, 4.0f, 1.0f);

    const double visibleRatio = 1.0 / pitchZoomFactor;
    const double startRatio = juce::jlimit(0.0, juce::jmax(0.0, 1.0 - visibleRatio), pitchViewStartRatio);

    const float vpX = mapRect.getX() + static_cast<float>(startRatio) * mapRect.getWidth();
    const float vpW = juce::jmax(14.0f, static_cast<float>(visibleRatio) * mapRect.getWidth());
    timelineViewportBounds = juce::Rectangle<float>(vpX, mapRect.getY() + 1.0f,
        juce::jmin(vpW, mapRect.getRight() - vpX),
        mapRect.getHeight() - 2.0f);

    // 현재 보고 있는 구간 하이라이트 박스
    g.setColour(juce::Colour(0x44ffa000));
    g.fillRoundedRectangle(timelineViewportBounds, 3.0f);
    g.setColour(juce::Colour(0xffffa000));
    g.drawRoundedRectangle(timelineViewportBounds, 3.0f, 1.5f);
}

void MainComponent::mouseDown(const juce::MouseEvent& e)
{
    const auto pos = e.position;

    if (zoomInButtonBounds.contains(pos))
    {
        pitchZoomFactor *= 1.5;
        clampViewRange();
        repaint();
        return;
    }
    if (zoomOutButtonBounds.contains(pos))
    {
        pitchZoomFactor /= 1.5;
        clampViewRange();
        repaint();
        return;
    }
    if (zoomResetButtonBounds.contains(pos))
    {
        pitchZoomFactor = 1.0;
        pitchViewStartRatio = 0.0;
        repaint();
        return;
    }
    if (timelineBarBounds.contains(pos))
    {
        const double visibleRatio = 1.0 / pitchZoomFactor;
        const double maxStartRatio = juce::jmax(0.0, 1.0 - visibleRatio);
        const double barStartX = timelineBarBounds.getX() + 2.0;
        const double barW = juce::jmax(1.0, static_cast<double>(timelineBarBounds.getWidth() - 104.0f));
        const double clickRatio = juce::jlimit(0.0, 1.0, (pos.x - barStartX) / barW);

        if (timelineViewportBounds.contains(pos))
        {
            isDraggingTimelineWindow = true;
            timelineDragStartRatioOffset = clickRatio - pitchViewStartRatio;
        }
        else
        {
            // 클릭한 지점이 뷰포트 중앙이 되도록 이동
            pitchViewStartRatio = juce::jlimit(0.0, maxStartRatio, clickRatio - visibleRatio * 0.5);
            isDraggingTimelineWindow = true;
            timelineDragStartRatioOffset = clickRatio - pitchViewStartRatio;
            repaint();
        }
        return;
    }
}

void MainComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!isDraggingTimelineWindow)
        return;

    const double visibleRatio = 1.0 / pitchZoomFactor;
    const double maxStartRatio = juce::jmax(0.0, 1.0 - visibleRatio);
    const double barStartX = timelineBarBounds.getX() + 2.0;
    const double barW = juce::jmax(1.0, static_cast<double>(timelineBarBounds.getWidth() - 104.0f));
    const double dragRatio = juce::jlimit(0.0, 1.0, (e.position.x - barStartX) / barW);

    pitchViewStartRatio = juce::jlimit(0.0, maxStartRatio, dragRatio - timelineDragStartRatioOffset);
    repaint();
}

void MainComponent::mouseUp(const juce::MouseEvent&)
{
    isDraggingTimelineWindow = false;
}

void MainComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const double visibleRatio = 1.0 / pitchZoomFactor;
    const double maxStartRatio = juce::jmax(0.0, 1.0 - visibleRatio);

    if (e.mods.isCtrlDown() || e.mods.isCommandDown() || timelineBarBounds.contains(e.position))
    {
        // Ctrl + 휠 또는 타임라인 바 위 휠: 확대/축소
        if (wheel.deltaY > 0.0f)
            pitchZoomFactor *= 1.25;
        else if (wheel.deltaY < 0.0f)
            pitchZoomFactor /= 1.25;

        clampViewRange();
        repaint();
        return;
    }

    // 일반 휠(가로 deltaX 또는 세로 deltaY): 현재 줌 상태에서 좌우 이동
    const double moveDelta = (std::abs(wheel.deltaX) > std::abs(wheel.deltaY) ? -wheel.deltaX : -wheel.deltaY) * 0.15 * visibleRatio;
    pitchViewStartRatio = juce::jlimit(0.0, maxStartRatio, pitchViewStartRatio + moveDelta);
    repaint();
}

// MainComponent::paint()에서 파형을 그리는 부분

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff14161a));

     if (waveformBounds.isEmpty())
        return;

    // 파형 영역 배경 및 테두리
    g.setColour(juce::Colour(0xff1e2229));
    g.fillRoundedRectangle(waveformBounds.toFloat(), 6.0f);

    g.setColour(juce::Colour(0xff343a46));
    g.drawRoundedRectangle(waveformBounds.toFloat(), 6.0f, 1.0f);

    const auto& activeBuffer = isReverseEnabled ? reverseBuffer : forwardBuffer;
    const int numSamples = activeBuffer.getNumSamples();
    const int numChannels = activeBuffer.getNumChannels();

    auto workBounds = waveformBounds;
    auto timelineArea = workBounds.removeFromBottom(24).reduced(10, 2);
    drawTimelineAndZoomBar(g, timelineArea);

    auto plotArea = workBounds.reduced(10, 6).toFloat();
    // auto plotArea = waveformBounds.reduced(10, 12).toFloat();

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    const double totalDurationSec = juce::jmax(0.001, static_cast<double>(numSamples) / sr);

    double viewStartSec = 0.0;
    double viewEndSec = totalDurationSec;
    getVisibleTimeRange(viewStartSec, viewEndSec);
    const double viewSpanSec = juce::jmax(0.001, viewEndSec - viewStartSec);
    
    const double curPosSec = transportSource.getCurrentPosition();
    if (curPosSec >= viewStartSec && curPosSec <= viewEndSec)
    {
        const double relPos = (curPosSec - viewStartSec) / viewSpanSec;
        const float playheadX = plotArea.getX() + static_cast<float>(relPos * plotArea.getWidth());

        g.setColour(juce::Colours::white);
        g.drawLine(playheadX, plotArea.getY(), playheadX, plotArea.getBottom(), 1.5f);
    }
       
    //위 내용들도 추가.. 확대 축소 위함

    const float midY = plotArea.getCentreY();
    const float halfH = plotArea.getHeight() * 0.48f;
    const float gainLinear = juce::Decibels::decibelsToGain(static_cast<float>(gainKnob.getValue()));

    // 가운데 0dB 기준선
    g.setColour(juce::Colour(0xff2d333f));
    g.drawHorizontalLine(static_cast<int>(midY), plotArea.getX(), plotArea.getRight());

    // 픽셀 단위로 min / max 피크를 뽑아 수직선으로 그리기
    const int pixelWidth = juce::jmax(1, static_cast<int>(plotArea.getWidth()));
    const double samplesPerPixel = static_cast<double>(numSamples) / static_cast<double>(pixelWidth);

    g.setColour(isReverseEnabled ? juce::Colour(0xffff7b54) : juce::Colour(0xffffa000));

    for (int x = 0; x < pixelWidth; ++x)
    {
        const double t0 = viewStartSec + (static_cast<double>(x) / pixelWidth) * viewSpanSec;
        const double t1 = viewStartSec + (static_cast<double>(x + 1) / pixelWidth) * viewSpanSec;

        const int maxSampleIndex = juce::jmax(0, numSamples - 1);
        const int startSample = juce::jlimit(0, maxSampleIndex, static_cast<int>(t0 * sr));
        const int safeEndMax = juce::jmax(startSample + 1, numSamples);
        const int endSample = juce::jlimit(startSample + 1, safeEndMax, static_cast<int>(t1 * sr));
       
        float minVal = 0.0f;
        float maxVal = 0.0f;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* data = activeBuffer.getReadPointer(ch);
            for (int i = startSample; i < endSample; ++i)
            {
                const float s = data[i] * gainLinear;
                if (s < minVal) minVal = s;
                if (s > maxVal) maxVal = s;
            }
        }

        const float yTop = juce::jlimit(plotArea.getY(), plotArea.getBottom(), midY - maxVal * halfH);
        const float yBot = juce::jlimit(plotArea.getY(), plotArea.getBottom(), midY - minVal * halfH);
        const float px = plotArea.getX() + static_cast<float>(x);

        g.drawVerticalLine(static_cast<int>(px), yTop, juce::jmax(yTop + 1.0f, yBot));
    }

    // 현재 재생 위치(플레이헤드) 세로선
    const double totalLen = transportSource.getLengthInSeconds();
    if (totalLen > 0.0)
    {
        const double progress = juce::jlimit(0.0, 1.0, transportSource.getCurrentPosition() / totalLen);
        const float playheadX = plotArea.getX() + static_cast<float>(progress * plotArea.getWidth());

        g.setColour(juce::Colours::white);
        g.drawLine(playheadX, plotArea.getY(), playheadX, plotArea.getBottom(), 1.5f);
    }

    // 1. 녹음 중일 때는 파일 로드 여부와 무관하게 실시간 스크롤 파형을 먼저 그리기
    if (isRecording)
    {
        const int visibleSamples = juce::jmin(previewRingSize, static_cast<int>(currentSampleRate > 0.0 ? currentSampleRate * 4.0 : 44100.0 * 4.0));
        const int latestPos = recordPreviewWritePos.load(std::memory_order_acquire);
        const int startRingPos = (latestPos - visibleSamples + previewRingSize) % previewRingSize;

        const double samplesPerPixel = static_cast<double>(visibleSamples) / static_cast<double>(pixelWidth);
        g.setColour(juce::Colour(0xffff4d4d));

        for (int x = 0; x < pixelWidth; ++x)
        {
            const int maxRelIndex = juce::jmax(0, visibleSamples - 1);
            const int relStart = juce::jlimit(0, maxRelIndex, static_cast<int>(x * samplesPerPixel));
            const int relEnd = juce::jlimit(relStart + 1, juce::jmax(1, visibleSamples), static_cast<int>((x + 1) * samplesPerPixel));
            
            // const int relStart = juce::jlimit(0, visibleSamples - 1, static_cast<int>(x * samplesPerPixel));
            // const int relEnd = juce::jlimit(relStart + 1, visibleSamples, static_cast<int>((x + 1) * samplesPerPixel));

            float minVal = 0.0f;
            float maxVal = 0.0f;

            for (int i = relStart; i < relEnd; ++i)
            {
                const int ringIdx = (startRingPos + i) % previewRingSize;
                const float s = recordPreviewRing[static_cast<size_t>(ringIdx)] * gainLinear;
                if (s < minVal) minVal = s;
                if (s > maxVal) maxVal = s;
            }

            const float yTop = juce::jlimit(plotArea.getY(), plotArea.getBottom(), midY - maxVal * halfH);
            const float yBot = juce::jlimit(plotArea.getY(), plotArea.getBottom(), midY - minVal * halfH);
            const float px = plotArea.getX() + static_cast<float>(x);

            g.drawVerticalLine(static_cast<int>(px), yTop, juce::jmax(yTop + 1.0f, yBot));
        }

        return;
    }

    // 2. 녹음 중이 아닐 때만 기존 버퍼 기준 안내/파형 그리기
    
    if (numSamples <= 0 || numChannels <= 0)
    {
        g.setColour(juce::Colours::grey);
        g.setFont(juce::Font(juce::FontOptions(14.0f)));
        g.drawText("Load an audio file to view waveform.", waveformBounds, juce::Justification::centred);
        return;
    }

    // 피치 분석이 완료된 경우: 영역을 웨이브폼(상단) + 피치 레인(하단)으로 분리 표시
    const bool showPitchLane = hasPitchAnalysis && !pitchPoints.empty();
    juce::Rectangle<float> waveArea = plotArea;
    juce::Rectangle<float> pitchArea;

    if (showPitchLane)
    {
        const float gap = 8.0f;
        const float pitchHeight = juce::jmax(54.0f, plotArea.getHeight() * 0.38f);
        pitchArea = plotArea.removeFromBottom(pitchHeight);
        plotArea.removeFromBottom(gap);
        waveArea = plotArea;
    }

    if (showPitchLane)
    {
        const double sr = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        const double totalDurationSec = juce::jmax(0.001, static_cast<double>(numSamples) / sr);

        // 피치 레인 배경 및 구분선
        g.setColour(juce::Colour(0xff141920));
        g.fillRoundedRectangle(pitchArea, 6.0f);

        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.drawRoundedRectangle(pitchArea, 6.0f, 1.0f);

        // 기준 보조선(중간 음역 가이드)
        const float guideY = pitchArea.getCentreY();
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawHorizontalLine(static_cast<int>(guideY), pitchArea.getX() + 6.0f, pitchArea.getRight() - 6.0f);

        // MIDI 범위(C2=36 ~ C6=84) 기준 세로 매핑
        const float minMidi = 36.0f;
        const float maxMidi = 84.0f;
        const float laneTop = pitchArea.getY() + 12.0f;
        const float laneBottom = pitchArea.getBottom() - 12.0f;
        const float laneH = juce::jmax(10.0f, laneBottom - laneTop);

        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        float lastLabelX = -1000.0f;

        for (const auto& pt : pitchPoints)
        {
            if (pt.timeSec < viewStartSec || pt.timeSec > viewEndSec)
                continue;

            const double normX = (pt.timeSec - viewStartSec) / viewSpanSec;
            const float px = pitchArea.getX() + static_cast<float>(normX * pitchArea.getWidth());
            
            // const double normX = juce::jlimit(0.0, 1.0, pt.timeSec / totalDurationSec);
            // const float px = pitchArea.getX() + static_cast<float>(normX * pitchArea.getWidth());

            const float normMidi = juce::jlimit(0.0f, 1.0f, (pt.midiNote - minMidi) / (maxMidi - minMidi));
            const float py = laneBottom - normMidi * laneH;

            // 피치 포인트 마커
            g.setColour(juce::Colour(0xffff9f1c));
            g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);

            // 라벨 겹침 방지(가로 간격 28px 이상일 때만 음계 텍스트 표시)
            if (px - lastLabelX >= 28.0f && pt.noteName.isNotEmpty())
            {
                const float labelW = 36.0f;
                const float labelH = 15.0f;
                const float lx = juce::jlimit(pitchArea.getX() + 2.0f, pitchArea.getRight() - labelW - 2.0f, px + 4.0f);
                const float ly = juce::jlimit(pitchArea.getY() + 2.0f, pitchArea.getBottom() - labelH - 2.0f, py - labelH * 0.5f);

                g.setColour(juce::Colour(0xff232b36).withAlpha(0.92f));
                g.fillRoundedRectangle(lx, ly, labelW, labelH, 3.0f);

                g.setColour(juce::Colours::white);
                g.drawText(pt.noteName, juce::Rectangle<float>(lx, ly, labelW, labelH), juce::Justification::centred, false);

                lastLabelX = lx + labelW * 0.6f;
            }
        }
    }

    if (isAnalyzingPitch)
    {
        const bool blinkOn = ((juce::Time::getMillisecondCounter() / 350) % 2) == 0;
        if (blinkOn)
        {
            const auto banner = waveformBounds.toFloat().withSizeKeepingCentre(220.0f, 42.0f);

            g.setColour(juce::Colour(0xf0161a22));
            g.fillRoundedRectangle(banner, 8.0f);

            g.setColour(juce::Colour(0xffffa000));
            g.drawRoundedRectangle(banner, 8.0f, 1.5f);

            g.setColour(juce::Colours::white);
            g.setFont(juce::Font(juce::FontOptions(14.0f)));
            g.drawText("Progressing...", banner, juce::Justification::centred, false);
        }
    }


}

