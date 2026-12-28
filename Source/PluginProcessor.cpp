#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

RadioGAGAProcessor::RadioGAGAProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

void RadioGAGAProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int numChannels = juce::jmax(1, getTotalNumOutputChannels());
    const int bufferLength = static_cast<int> (currentSampleRate * kMaxBufferSeconds);

    captureBuffer.setSize(numChannels, bufferLength);
    pitchDelayBuffer.setSize(numChannels, static_cast<int> (currentSampleRate * 0.25));
    clearCaptureBuffer();
}

void RadioGAGAProcessor::releaseResources()
{
    clearCaptureBuffer();
}

void RadioGAGAProcessor::clearCaptureBuffer()
{
    captureBuffer.clear();
    pitchDelayBuffer.clear();
    pitchRing.fill(0.0f);
    writePos = 0;
    readPos = 0;
    windowOffset = 0;
    validSamples = 0;
    pitchWritePos = 0;
    pitchSamplesSinceCheck = 0;
    delayWritePos = 0;
    grainPhaseA = 0.0f;
    grainPhaseB = 0.5f;
    currentPitchRatio = 1.0f;
    smoothedShiftSemis = 0.0f;
    prevReverseMode = false;
    modeMix = 0.0f;
    detectedNote.store(-1);
    targetNote.store(-1);
    detectedHz.store(0.0f);
}

bool RadioGAGAProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

int RadioGAGAProcessor::quantizeNoteLowTieBreak(float midiFloat, const std::array<bool, 12>& mask)
{
    int activeCount = 0;
    for (bool b : mask)
        if (b) ++activeCount;
    if (activeCount == 0)
        return -1;

    const float notePos = std::fmod(midiFloat, 12.0f);
    const float wrapped = notePos < 0.0f ? notePos + 12.0f : notePos;

    int bestNote = -1;
    float bestDist = 999.0f;

    for (int n = 0; n < 12; ++n)
    {
        if (!mask[static_cast<size_t>(n)])
            continue;

        // 원형 12음 거리 (-6 .. +6)
        float diff = static_cast<float>(n) - wrapped;
        while (diff > 6.0f) diff -= 12.0f;
        while (diff < -6.0f) diff += 12.0f;

        const float absDist = std::abs(diff);
        if (absDist < bestDist - 0.001f)
        {
            bestDist = absDist;
            bestNote = n;
        }
        else if (std::abs(absDist - bestDist) <= 0.001f && diff < 0.0f)
        {
            // 동거리(예: 도(0)와 미(4) 사이 레(2))일 때 낮은 쪽 우선
            bestNote = n;
        }
    }
    return bestNote;
}

float RadioGAGAProcessor::estimatePitchHz() const
{
    const int minLag = juce::jmax(2, static_cast<int> (currentSampleRate / 1000.0)); // ~1000Hz
    const int maxLag = juce::jmin(kPitchBufferSize / 2, static_cast<int> (currentSampleRate / 65.0)); // ~65Hz

    float energy = 0.0f;
    for (int i = 0; i < kPitchBufferSize; ++i)
        energy += pitchRing[static_cast<size_t>(i)] * pitchRing[static_cast<size_t>(i)];

    if (energy < 0.05f)
        return 0.0f;

    int bestLag = -1;
    float bestCorr = 0.0f;

    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        float corr = 0.0f;
        for (int i = 0; i < kPitchBufferSize - lag; ++i)
        {
            const int idx1 = (pitchWritePos + i) % kPitchBufferSize;
            const int idx2 = (pitchWritePos + i + lag) % kPitchBufferSize;
            corr += pitchRing[static_cast<size_t>(idx1)] * pitchRing[static_cast<size_t>(idx2)];
        }
        if (corr > bestCorr)
        {
            bestCorr = corr;
            bestLag = lag;
        }
    }

    if (bestLag <= 0 || bestCorr < energy * 0.25f)
        return 0.0f;

    return static_cast<float>(currentSampleRate / static_cast<double>(bestLag));
}

void RadioGAGAProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            isPlaying.store(pos->getIsPlaying(), std::memory_order_relaxed);
            if (auto b = pos->getBpm())
                bpm.store(*b, std::memory_order_relaxed);
        }
    }

    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = numInputChannels; ch < numOutputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    float mag = 0.0f;
    for (int ch = 0; ch < numInputChannels; ++ch)
        mag = juce::jmax(mag, buffer.getMagnitude(ch, 0, numSamples));

    peakLevel.store(mag, std::memory_order_relaxed);
    const bool activeSig = mag > 0.0005f;
    hasSignal.store(activeSig, std::memory_order_relaxed);

    const float gainLinear = juce::Decibels::decibelsToGain(gainDb.load(std::memory_order_relaxed));
    const float reqSec = juce::jlimit(0.0f, static_cast<float> (kMaxBufferSeconds),
        reverseSeconds.load(std::memory_order_relaxed));
    const bool revRequested = reverseMode.load(std::memory_order_relaxed);

    const int capLen = captureBuffer.getNumSamples();
    const int requestedWindow = static_cast<int> (reqSec * currentSampleRate);
    const int activeWindow = (requestedWindow >= static_cast<int> (0.05 * currentSampleRate))
        ? juce::jmin(requestedWindow, capLen)
        : 0;

    const bool canReverse = revRequested && (activeWindow > 0) && (validSamples > 0);
    if (canReverse && !prevReverseMode)
    {
        const int effectiveLen = juce::jmin(activeWindow, validSamples);
        readPos = (writePos - 1 + capLen) % capLen;
        windowOffset = effectiveLen;
    }
    prevReverseMode = canReverse;

    const float mixStep = 1.0f / juce::jmax(1.0f, static_cast<float> (currentSampleRate * 0.015));
    const bool snapOn = snapEnabled.load(std::memory_order_relaxed);
    const float speed = juce::jlimit(0.05f, 1.0f, retuneSpeed.load(std::memory_order_relaxed));

    std::array<bool, 12> localMask{};
    for (int n = 0; n < 12; ++n)
        localMask[static_cast<size_t>(n)] = scaleMask[static_cast<size_t>(n)].load(std::memory_order_relaxed);

    const int delayLen = pitchDelayBuffer.getNumSamples();
    const float grainPeriod = juce::jmax(64.0f, static_cast<float>(currentSampleRate * 0.045));

    for (int i = 0; i < numSamples; ++i)
    {
        const float targetMix = canReverse ? 1.0f : 0.0f;
        if (modeMix < targetMix)
            modeMix = juce::jmin(targetMix, modeMix + mixStep);
        else if (modeMix > targetMix)
            modeMix = juce::jmax(targetMix, modeMix - mixStep);

        const int effectiveLen = juce::jmin(activeWindow, validSamples);
        float monoSample = 0.0f;

        for (int ch = 0; ch < numOutputChannels; ++ch)
        {
            const int srcCh = juce::jmin(ch, juce::jmax(0, numInputChannels - 1));
            const float inSample = numInputChannels > 0 ? buffer.getSample(srcCh, i) : 0.0f;
            monoSample += inSample;

            if (capLen > 0 && !canReverse)
                captureBuffer.setSample(ch, writePos, inSample);

            float revSample = inSample;
            if (capLen > 0 && canReverse && effectiveLen > 0)
                revSample = captureBuffer.getSample(ch, readPos);

            const float mixed = inSample * (1.0f - modeMix) + revSample * modeMix;

            // 듀얼 그레인 피치시프트
            float outSample = mixed;
            if (snapOn && delayLen > 8)
            {
                pitchDelayBuffer.setSample(ch, delayWritePos, mixed);

                const float ratio = currentPitchRatio;
                const float rate = (1.0f - ratio) / grainPeriod;

                grainPhaseA += rate;
                grainPhaseB += rate;
                if (grainPhaseA >= 1.0f) grainPhaseA -= 1.0f;
                if (grainPhaseA < 0.0f) grainPhaseA += 1.0f;
                if (grainPhaseB >= 1.0f) grainPhaseB -= 1.0f;
                if (grainPhaseB < 0.0f) grainPhaseB += 1.0f;

                const float delayA = grainPhaseA * grainPeriod;
                const float delayB = grainPhaseB * grainPeriod;

                auto readDelayed = [&](float d) -> float
                    {
                        float pos = static_cast<float>(delayWritePos) - d;
                        while (pos < 0.0f) pos += static_cast<float>(delayLen);
                        const int i0 = static_cast<int>(pos) % delayLen;
                        const int i1 = (i0 + 1) % delayLen;
                        const float frac = pos - std::floor(pos);
                        return pitchDelayBuffer.getSample(ch, i0) * (1.0f - frac)
                            + pitchDelayBuffer.getSample(ch, i1) * frac;
                    };

                const float winA = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * grainPhaseA);
                const float winB = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * grainPhaseB);
                const float norm = juce::jmax(0.001f, winA + winB);
                outSample = (readDelayed(delayA) * winA + readDelayed(delayB) * winB) / norm;
            }

            buffer.setSample(ch, i, outSample * gainLinear);
        }

        monoSample /= static_cast<float> (juce::jmax(1, numOutputChannels));
        pitchRing[static_cast<size_t> (pitchWritePos)] = monoSample;
        pitchWritePos = (pitchWritePos + 1) % kPitchBufferSize;
        ++pitchSamplesSinceCheck;

        if (capLen > 0)
        {
            if (!canReverse)
            {
                writePos = (writePos + 1) % capLen;
                validSamples = juce::jmin(validSamples + 1, capLen);
            }
            else if (effectiveLen > 0)
            {
                readPos = (readPos - 1 + capLen) % capLen;
                --windowOffset;
                if (windowOffset <= 0)
                {
                    windowOffset = effectiveLen;
                    readPos = (writePos - 1 + capLen) % capLen;
                }
            }
        }

        if (delayLen > 0)
            delayWritePos = (delayWritePos + 1) % delayLen;
    }

    // 약 85ms마다 피치 검출 및 12음 스냅 목표 계산
    if (pitchSamplesSinceCheck >= static_cast<int> (currentSampleRate * 0.085))
    {
        pitchSamplesSinceCheck = 0;
        const float hz = activeSig ? estimatePitchHz() : 0.0f;
        detectedHz.store(hz, std::memory_order_relaxed);

        if (hz > 50.0f)
        {
            const float midiFloat = 69.0f + 12.0f * std::log2(hz / 440.0f);
            const int detNote = (static_cast<int> (std::floor(midiFloat + 0.5f)) % 12 + 12) % 12;
            detectedNote.store(detNote, std::memory_order_relaxed);

            if (snapOn)
            {
                const int tgtNote = quantizeNoteLowTieBreak(midiFloat, localMask);
                targetNote.store(tgtNote, std::memory_order_relaxed);

                if (tgtNote >= 0)
                {
                    float diff = static_cast<float> (tgtNote - detNote);
                    while (diff > 6.0f) diff -= 12.0f;
                    while (diff < -6.0f) diff += 12.0f;

                    smoothedShiftSemis += (diff - smoothedShiftSemis) * speed;
                    currentPitchRatio = std::pow(2.0f, smoothedShiftSemis / 12.0f);
                }
                else
                {
                    currentPitchRatio = 1.0f;
                }
            }
            else
            {
                targetNote.store(detNote, std::memory_order_relaxed);
                currentPitchRatio = 1.0f;
            }
        }
        else
        {
            detectedNote.store(-1, std::memory_order_relaxed);
            targetNote.store(-1, std::memory_order_relaxed);
            smoothedShiftSemis *= 0.8f;
            currentPitchRatio = std::pow(2.0f, smoothedShiftSemis / 12.0f);
        }
    }
}

juce::AudioProcessorEditor* RadioGAGAProcessor::createEditor()
{
    return new RadioGAGAEditor(*this);
}

void RadioGAGAProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream stream(destData, true);
    stream.writeFloat(gainDb.load());
    stream.writeBool(reverseMode.load());
    stream.writeFloat(reverseSeconds.load());
    stream.writeBool(snapEnabled.load());
    stream.writeFloat(retuneSpeed.load());

    uint16_t maskBits = 0;
    for (int n = 0; n < 12; ++n)
        if (scaleMask[static_cast<size_t>(n)].load())
            maskBits |= static_cast<uint16_t>(1u << n);
    stream.writeShort(static_cast<short>(maskBits));
}

void RadioGAGAProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    juce::MemoryInputStream stream(data, static_cast<size_t>(sizeInBytes), false);
    if (stream.getNumBytesRemaining() >= 4)  gainDb.store(stream.readFloat());
    if (stream.getNumBytesRemaining() >= 1)  reverseMode.store(stream.readBool());
    if (stream.getNumBytesRemaining() >= 4)  reverseSeconds.store(juce::jlimit(0.0f, 4.0f, stream.readFloat()));
    if (stream.getNumBytesRemaining() >= 1)  snapEnabled.store(stream.readBool());
    if (stream.getNumBytesRemaining() >= 4)  retuneSpeed.store(juce::jlimit(0.05f, 1.0f, stream.readFloat()));
    if (stream.getNumBytesRemaining() >= 2)
    {
        const uint16_t maskBits = static_cast<uint16_t> (stream.readShort());
        for (int n = 0; n < 12; ++n)
            scaleMask[static_cast<size_t>(n)].store((maskBits & (1u << n)) != 0);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RadioGAGAProcessor();
}
