#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ParamIDs
{
    static constexpr const char* zap         = "zap";
    static constexpr const char* length      = "length";
    static constexpr const char* sweepDepth  = "sweepDepth";
    static constexpr const char* sweepSpeed  = "sweepSpeed";
    static constexpr const char* endPitch    = "endPitch";
    static constexpr const char* gate        = "gate";
    static constexpr const char* dryWet      = "dryWet";
    static constexpr const char* mode        = "mode";
    static constexpr const char* tempoSync   = "tempoSync";
    static constexpr const char* sensitivity = "sensitivity";
    static constexpr const char* outputDb    = "outputDb";
}

ZapFXAudioProcessor::ZapFXAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ZAPFX_PARAMS", createParameterLayout())
{
    pZap         = apvts.getRawParameterValue (ParamIDs::zap);
    pLength      = apvts.getRawParameterValue (ParamIDs::length);
    pSweepDepth  = apvts.getRawParameterValue (ParamIDs::sweepDepth);
    pSweepSpeed  = apvts.getRawParameterValue (ParamIDs::sweepSpeed);
    pEndPitch    = apvts.getRawParameterValue (ParamIDs::endPitch);
    pGate        = apvts.getRawParameterValue (ParamIDs::gate);
    pDryWet      = apvts.getRawParameterValue (ParamIDs::dryWet);
    pMode        = apvts.getRawParameterValue (ParamIDs::mode);
    pTempoSync   = apvts.getRawParameterValue (ParamIDs::tempoSync);
    pSensitivity = apvts.getRawParameterValue (ParamIDs::sensitivity);
    pOutputDb    = apvts.getRawParameterValue (ParamIDs::outputDb);
}

juce::AudioProcessorValueTreeState::ParameterLayout ZapFXAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto pctFormat = [] (float v, int) { return juce::String (static_cast<int> (std::round (v * 100.0f))) + " %"; };
    auto msFormat  = [] (float v, int) { return juce::String (v, 1) + " ms"; };
    auto stFormat  = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " st"; };
    auto dbFormat  = [] (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::zap, 1 },
        "ZAP",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.75f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::length, 1 },
        "LENGTH",
        juce::NormalisableRange<float> (5.0f, 30.0f, 0.1f, 0.85f),
        18.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (msFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::sweepDepth, 1 },
        "SWEEP DEPTH",
        juce::NormalisableRange<float> (0.0f, 48.0f, 0.1f),
        30.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (stFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::sweepSpeed, 1 },
        "SWEEP SPEED",
        juce::NormalisableRange<float> (1.0f, 30.0f, 0.1f, 0.65f),
        8.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (msFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::endPitch, 1 },
        "END PITCH",
        juce::NormalisableRange<float> (-24.0f, 0.0f, 0.1f),
        -4.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (stFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::gate, 1 },
        "GATE",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.35f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::dryWet, 1 },
        "DRY/WET",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        1.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::mode, 1 },
        "MODE",
        juce::StringArray { "INPUT", "HYBRID", "SYNTH" },
        1));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::tempoSync, 1 },
        "TEMPO SYNC",
        false));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::sensitivity, 1 },
        "TRIG SENS",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.55f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::outputDb, 1 },
        "OUTPUT",
        juce::NormalisableRange<float> (-12.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (dbFormat)));

    return { params.begin(), params.end() };
}

zapfx::ZapParams ZapFXAudioProcessor::readCurrentParams() const noexcept
{
    zapfx::ZapParams p;
    p.zapMacro     = pZap         ? pZap->load()         : 0.75f;
    p.lengthMs     = pLength      ? pLength->load()      : 18.0f;
    p.sweepDepthSt = pSweepDepth  ? pSweepDepth->load()  : 30.0f;
    p.sweepSpeedMs = pSweepSpeed  ? pSweepSpeed->load()  : 8.0f;
    p.endPitchSt   = pEndPitch    ? pEndPitch->load()    : -4.0f;
    p.gate         = pGate        ? pGate->load()        : 0.35f;
    p.dryWet       = pDryWet      ? pDryWet->load()      : 1.0f;
    p.mode         = static_cast<zapfx::ZapMode> (pMode ? static_cast<int> (std::round (pMode->load())) : 1);
    p.tempoSync    = pTempoSync   ? (pTempoSync->load() >= 0.5f) : false;
    p.sensitivity  = pSensitivity ? pSensitivity->load() : 0.55f;
    p.outputDb     = pOutputDb    ? pOutputDb->load()    : 0.0f;
    return p;
}

void ZapFXAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    dsp.prepare (sampleRate);
    dsp.snapParameters (readCurrentParams());
}

void ZapFXAudioProcessor::releaseResources()
{
    dsp.reset();
}

bool ZapFXAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    if (in != juce::AudioChannelSet::disabled() && in != out)
        return false;

    return true;
}

void ZapFXAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto params = readCurrentParams();

    // Extract host tempo/PPQ safely (falls back to 128 BPM in standalone)
    zapfx::HostSyncInfo host;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            host.valid = true;
            host.isPlaying = pos->getIsPlaying();
            if (auto bpm = pos->getBpm())
                host.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition())
                host.ppqPos = *ppq;
        }
    }

    dsp.updateBeatSync (params, host, numSamples);

    // Handle UI "TEST ZAP" audition button trigger
    if (manualTriggerPending.exchange (false, std::memory_order_acq_rel))
        dsp.triggerZap (1.0f, -1.0f);

    // Process sample-accurate MIDI note-on triggers
    auto midiIt = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();

    float* chL = buffer.getWritePointer (0);
    float* chR = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;

    const double bpm = (host.valid && host.bpm >= 40.0) ? host.bpm : 128.0;

    for (int i = 0; i < numSamples; ++i)
    {
        while (midiIt != midiEnd && (*midiIt).samplePosition <= i)
        {
            const auto msg = (*midiIt).getMessage();
            if (msg.isNoteOn())
            {
                const float vel = msg.getFloatVelocity();
                const float freqHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (msg.getNoteNumber()));
                dsp.triggerZap (std::clamp (vel, 0.25f, 1.0f), freqHz);
            }
            ++midiIt;
        }

        const float inL = chL[i];
        const float inR = chR ? chR[i] : inL;

        float outL = 0.0f;
        float outR = 0.0f;
        dsp.processSample (inL, inR, outL, outR, params, bpm);

        chL[i] = outL;
        if (chR)
            chR[i] = outR;
    }

    // Clear any extra channels beyond stereo
    for (int ch = 2; ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);
}

juce::AudioProcessorEditor* ZapFXAudioProcessor::createEditor()
{
    return new ZapFXAudioProcessorEditor (*this);
}

void ZapFXAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ZapFXAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ZapFXAudioProcessor();
}
