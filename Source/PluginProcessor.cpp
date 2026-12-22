#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "State/HarmonicAnalysis.h"

CortexiaAudioProcessor::CortexiaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", cortexia::params::createLayout()),
      presets (apvts, state),
      history (apvts, state, presets)
{
    rawParams.attach (apvts);
    startTimerHz (10);
}

CortexiaAudioProcessor::~CortexiaAudioProcessor() { stopTimer(); }

// Host notification and freeing memory are both off limits in processBlock.
void CortexiaAudioProcessor::timerCallback()
{
    if (getLatencySamples() != engine.getLatencySamples())
        setLatencySamples (engine.getLatencySamples());
    state.wavetable.collectGarbage();
    history.update();
}

bool CortexiaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void CortexiaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    loadMeasurer.reset (sampleRate, samplesPerBlock);
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatencySamples());
}

void CortexiaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());

    double bpm = 120.0;
    std::optional<double> ppq;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            bpm = pos->getBpm().orFallback (120.0);
            if (const auto beats = pos->getPpqPosition(); pos->getIsPlaying() && beats.hasValue())
                ppq = *beats;
        }

    uiMidiFifo.read (uiMidiFifo.getNumReady()).forEach ([this] (int i)
    {
        engine.handleMidiNow (uiMidi[static_cast<size_t> (i)].data(), 3);
    });
    engine.setCpuLoad (static_cast<float> (loadMeasurer.getLoadAsPercentage()));
    engine.process (buffer, midi, juce::jlimit (20.0, 999.0, bpm), ppq);
}

void CortexiaAudioProcessor::playFromUi (const juce::MidiMessage& m) noexcept
{
    const auto scope = uiMidiFifo.write (1);
    if (scope.blockSize1 > 0)
        for (int i = 0; i < 3; ++i)
            uiMidi[static_cast<size_t> (scope.startIndex1)][static_cast<size_t> (i)] = i < m.getRawDataSize() ? m.getRawData()[i] : std::uint8_t {};
}

void CortexiaAudioProcessor::captureEngineB()
{
    using namespace cortexia;
    const auto table = state.wavetable.get();
    if (table == nullptr)
        return;

    // Render one fundamental cycle of the A+B patch. The pitch ratio is rounded to a whole
    // number, because only harmonics can be stored as partials.
    const auto pitch = [this] (int octave, int semi) { return rawParams[octave] * 12.0f + rawParams[semi]; };
    const float interval = pitch (params::engB_octave, params::engB_semi) - pitch (params::engA_octave, params::engA_semi);
    const int ratio = std::max (1, juce::roundToInt (std::pow (2.0f, interval / 12.0f)));

    const int mode = juce::roundToInt (rawParams[params::engB_warp_mode]);
    const float amount = rawParams[params::engB_warp_amt], crossPm = rawParams[params::xmod_a_to_b_pm], crossAm = rawParams[params::xmod_a_to_b_am];
    const bool hasModulator = rawParams[params::engA_enable] >= 0.5f;

    constexpr int size = kWavetableSize;
    const float framePos = rawParams[params::engB_wt_pos] * static_cast<float> (table->getNumFrames() - 1);
    const int frame = std::min (static_cast<int> (framePos), std::max (0, table->getNumFrames() - 2));
    const float* low = table->getMip (0) + frame * MipmapWavetable::kStride;
    const float* high = table->getNumFrames() > 1 ? low + MipmapWavetable::kStride : low;

    const float morph = rawParams[params::engA_morph];
    std::vector<float> cycle (static_cast<size_t> (size) * 2, 0.0f);
    float phase = 0.0f, previous = 0.0f;
    for (int i = 0; i < size; ++i)
    {
        const float t = static_cast<float> (i) / size;
        float m = 0.0f;
        if (hasModulator)
            for (int k = 0; k < kSimdPartials; ++k)
                m += math::lerp (state.partialAmps[static_cast<size_t> (k)].load(), state.morphAmps[static_cast<size_t> (k)].load(), morph) * math::sinCycles (t * static_cast<float> (k + 1));

        float scale = 1.0f, offset = m * 2.0f * crossPm, gain = 1.0f - crossAm + crossAm * (0.5f + 0.5f * m);
        if (mode == WavetableFmEngine::PM) offset += m * 2.0f * amount;
        if (mode == WavetableFmEngine::FM) scale = 1.0f + m * amount * 4.0f;
        if (mode == WavetableFmEngine::AM) gain *= 1.0f - amount + amount * (0.5f + 0.5f * m);
        if (mode == WavetableFmEngine::RM) gain *= 1.0f - amount + amount * m;
        if (mode == WavetableFmEngine::Sync)
        {
            scale = 1.0f + 3.0f * amount;
            if (previous <= 0.0f && m > 0.0f)
                phase = 0.0f;
        }
        previous = m;

        float p = phase + offset;
        p -= std::floor (p);
        p = p < 1.0f ? p : 0.0f;
        cycle[static_cast<size_t> (i)] = gain * math::lerp (MipmapWavetable::read (low, p), MipmapWavetable::read (high, p),
                                                            framePos - static_cast<float> (frame));
        phase += static_cast<float> (ratio) * scale / size;
        phase -= std::floor (phase);
    }

    juce::dsp::FFT fft (kWavetableOrder);
    fft.performFrequencyOnlyForwardTransform (cycle.data(), true);
    const float peak = *std::max_element (cycle.begin() + 1, cycle.begin() + kMaxPartials + 1);
    if (peak < 1.0e-6f)
        return;
    for (int k = 0; k < kMaxPartials; ++k)
        state.setPartial (k, cycle[static_cast<size_t> (k + 1)] / peak);
    // Show what was captured rather than a blend of it with the morph target.
    auto* morphParam = apvts.getParameter (params::def (params::engA_morph).id);
    morphParam->setValueNotifyingHost (0.0f);
    ++state.revision;
}

juce::Result CortexiaAudioProcessor::importSpectrum (const juce::File& file, bool asMorphTarget, juce::String& message)
{
    using namespace cortexia;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return juce::Result::fail (file.getFileName() + " is not a readable audio file.");

    // Twenty seconds hold the loudest moment of any single note.
    const int length = static_cast<int> (std::min (reader->lengthInSamples, static_cast<juce::int64> (reader->sampleRate * 20.0)));
    const int channels = static_cast<int> (std::min (2u, reader->numChannels));
    if (length <= 0 || channels <= 0)
        return juce::Result::fail (file.getFileName() + " is empty.");
    juce::AudioBuffer<float> audio (channels, length);
    if (! reader->read (&audio, 0, length, 0, true, channels > 1))
        return juce::Result::fail (file.getFileName() + " could not be read.");
    if (channels > 1)
        audio.addFrom (0, 0, audio, 1, 0, length);
    for (int i = 0; i < length; ++i)
        if (! math::isFinite (audio.getSample (0, i)))
            audio.setSample (0, i, 0.0f);

    const auto spectrum = analyseHarmonics (audio.getReadPointer (0), length, reader->sampleRate);
    if (spectrum.count == 0)
        return juce::Result::fail (file.getFileName() + " is silent or too short. Use a note of at least 50 ms.");

    history.perform ("Spectrum from " + file.getFileName(), [&]
    {
        const auto set = [this] (int index, float value)
        {
            auto* p = apvts.getParameter (params::def (index).id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        };
        for (int k = 0; k < kMaxPartials; ++k)
            asMorphTarget ? state.setMorphPartial (k, spectrum.amps[static_cast<size_t> (k)]) : state.setPartial (k, spectrum.amps[static_cast<size_t> (k)]);
        const float needed = static_cast<float> (std::max (16, spectrum.count));
        if (asMorphTarget)
        {
            set (params::engA_partials, std::max (needed, rawParams[params::engA_partials]));
            ++state.revision;
            return;
        }
        for (int i = 0; i < kSpectralCurveSize; ++i)
            state.setCurvePoint (i, 1.0f);
        // Anything that bends the partials would hide what was just read.
        set (params::engA_enable, 1.0f);
        set (params::engA_partials, needed);
        set (params::engA_morph, 0.0f);
        set (params::engA_odd_even, 0.0f);
        set (params::engA_prism, 0.0f);
        set (params::engA_blur, 0.0f);
        ++state.revision;
    });

    if (spectrum.pitched)
    {
        const int note = juce::jlimit (0, 127, juce::roundToInt (69.0f + 12.0f * std::log2 (spectrum.fundamental / 440.0f)));
        message = "Read as " + juce::MidiMessage::getMidiNoteName (note, true, true, 4) + ", " + juce::String (spectrum.fundamental, 1) + " Hz, " + juce::String (spectrum.count) + " partials";
    }
    else
        message = "No clear pitch, so read as a tone of " + juce::String (juce::roundToInt (spectrum.fundamental)) + " Hz";
    return juce::Result::ok();
}

double CortexiaAudioProcessor::getTailLengthSeconds() const
{
    using namespace cortexia::params;
    double tail = rawParams[env1_r] * 0.001;
    if (rawParams[delay_enable] >= 0.5f)
        tail += rawParams[delay_time] * 0.001 * std::log (0.001) / std::log (std::max (0.01, (double) rawParams[delay_feedback]));
    if (rawParams[reverb_enable] >= 0.5f)
        tail += rawParams[reverb_decay];
    return tail;
}

juce::AudioProcessorEditor* CortexiaAudioProcessor::createEditor() { return new CortexiaAudioProcessorEditor (*this); }

void CortexiaAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    copyXmlToBinary (*presets.createStateXml(), dest);
}

void CortexiaAudioProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
    {
        history.requestReset();     // before as well: an update may run while the state is half loaded
        presets.restoreStateXml (*xml);
        history.requestReset();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CortexiaAudioProcessor(); }
