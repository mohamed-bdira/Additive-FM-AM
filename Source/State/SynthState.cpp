#include "SynthState.h"
#include <unordered_map>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DSP/Engines/FactoryWavetables.h"

namespace cortexia
{
    namespace
    {
        // Blobs are little-endian float32 on every platform JUCE targets.
        template <typename Source>
        juce::String encodeFloats (const Source& values)
        {
            juce::MemoryOutputStream raw;
            for (const auto& v : values)
                raw.writeFloat (static_cast<float> (v));
            return juce::Base64::toBase64 (raw.getData(), raw.getDataSize());
        }

        bool decodeFloats (const juce::String& text, std::vector<float>& out)
        {
            juce::MemoryOutputStream raw;
            if (text.isEmpty() || ! juce::Base64::convertFromBase64 (raw, text))
                return false;

            juce::MemoryInputStream in (raw.getData(), raw.getDataSize(), false);
            out.resize (raw.getDataSize() / sizeof (float));
            for (auto& v : out)
                if (v = in.readFloat(); ! math::isFinite (v))
                    v = 0.0f;
            return true;
        }
    }

    SynthState::SynthState() { resetToDefaults(); }

    void SynthState::setPartial (int index, float amp) noexcept
    {
        partialAmps[static_cast<size_t> (index)].store (std::clamp (amp, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    void SynthState::setMorphPartial (int index, float amp) noexcept
    {
        morphAmps[static_cast<size_t> (index)].store (std::clamp (amp, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    void SynthState::setCurvePoint (int index, float gain) noexcept
    {
        spectralCurve[static_cast<size_t> (index)].store (std::clamp (gain, 0.0f, 2.0f), std::memory_order_relaxed);
    }

    void SynthState::setArpLevel (int step, float level) noexcept
    {
        arpLevels[static_cast<size_t> (step)].store (std::clamp (level, 0.0f, 1.0f), std::memory_order_relaxed);
    }

    void SynthState::setArpTranspose (int step, int semitones) noexcept
    {
        arpTransposes[static_cast<size_t> (step)].store (std::clamp (semitones, -12, 12), std::memory_order_relaxed);
    }

    MsegShape SynthState::getMseg (int index) const
    {
        const juce::ScopedLock sl (editLock);
        return msegs[static_cast<size_t> (index)];
    }

    void SynthState::setMseg (int index, MsegShape shape)
    {
        shape.sanitise();
        const juce::ScopedLock sl (editLock);
        msegTables[static_cast<size_t> (index)].render (shape);
        msegs[static_cast<size_t> (index)] = std::move (shape);
    }

    juce::String SynthState::getMacroName (int index) const
    {
        const juce::ScopedLock sl (editLock);
        return macroNames[static_cast<size_t> (index)];
    }

    void SynthState::setMacroName (int index, const juce::String& name)
    {
        const juce::ScopedLock sl (editLock);
        macroNames[static_cast<size_t> (index)] = name.trim().substring (0, 24);
    }

    void SynthState::loadFactoryWavetable (int index)
    {
        const auto names = wavetables::getFactoryNames();
        index = std::clamp (index, 0, names.size() - 1);
        {
            const juce::ScopedLock sl (editLock);
            if (wavetableSource.name == names[index])
                return;
        }
        setUserWavetable (names[index], wavetables::generate (index));
    }

    void SynthState::setUserWavetable (const juce::String& name, const std::vector<float>& samples)
    {
        installWavetable ({ name, wavetables::split (samples) });
    }

    void SynthState::setWavetable (const juce::String& name, wavetables::Frames frames)
    {
        if (frames.empty())
            return;
        auto clean = name.trim().substring (0, 48);
        if (clean.isEmpty())
            clean = "Untitled";
        installWavetable ({ wavetables::indexOf (clean) >= 0 ? clean + " edit" : clean, std::move (frames) });
    }

    void SynthState::installWavetable (WavetableSource next)
    {
        next.frames.resize (std::min (next.frames.size(), static_cast<size_t> (kWavetableFrames)));
        WavetableSource old;
        std::shared_ptr<const MipmapWavetable> ready;
        {
            const juce::ScopedLock sl (editLock);
            old = wavetableSource;
            ready = wavetable.get();
        }
        std::unordered_map<const std::vector<float>*, int> known;
        for (size_t f = 0; f < old.frames.size(); ++f)
            known[old.frames[f].get()] = static_cast<int> (f);
        std::vector<const float*> data;
        std::vector<int> reuse;
        for (const auto& f : next.frames)
        {
            const auto it = known.find (f.get());
            data.push_back (f->data());
            reuse.push_back (it != known.end() ? it->second : -1);
        }
        auto table = std::make_shared<const MipmapWavetable> (data, ready.get(), reuse);
        const juce::ScopedLock sl (editLock);
        wavetableSource = std::move (next);
        wavetable.set (std::move (table));
        ++revision;
    }

    SynthState::WavetableSource SynthState::getWavetable() const
    {
        const juce::ScopedLock sl (editLock);
        return wavetableSource;
    }

    juce::Result SynthState::loadWavetableFile (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
            return juce::Result::fail (file.getFileName() + " is not a readable audio file.");
        if (reader->lengthInSamples < 16)
            return juce::Result::fail (file.getFileName() + " is too short to hold a waveform.");

        const auto maxLength = static_cast<juce::int64> (kWavetableFrames) * kWavetableSize;
        const int length = static_cast<int> (std::min (reader->lengthInSamples, maxLength));
        juce::AudioBuffer<float> buffer (static_cast<int> (std::max (1u, reader->numChannels)), length);
        reader->read (&buffer, 0, length, 0, true, true);
        const float* src = buffer.getReadPointer (0);

        std::vector<float> frames;
        if (length < kWavetableSize)
        {
            // Shorter than one frame: treat the file as a single cycle and stretch it.
            frames.resize (static_cast<size_t> (kWavetableSize));
            for (int i = 0; i < kWavetableSize; ++i)
            {
                const float x = static_cast<float> (i) * static_cast<float> (length) / kWavetableSize;
                const int a = static_cast<int> (x);
                frames[static_cast<size_t> (i)] = math::lerp (src[a], src[(a + 1) % length], x - static_cast<float> (a));
            }
        }
        else
        {
            // Tables are whole numbers of frames. Anything else is most likely a recorded note.
            if (reader->lengthInSamples % kWavetableSize != 0)
                frames = wavetables::framesFromRecording (src, length, reader->sampleRate, 64);
            if (frames.empty())
                frames.assign (src, src + length / kWavetableSize * kWavetableSize);
        }

        float peak = 0.0f;
        for (auto& v : frames)
        {
            v = math::isFinite (v) ? v : 0.0f;
            peak = std::max (peak, std::abs (v));
        }
        if (peak < 1.0e-6f)
            return juce::Result::fail (file.getFileName() + " is silent.");
        for (auto& v : frames)
            v /= peak;

        auto name = file.getFileNameWithoutExtension();
        if (wavetables::indexOf (name) >= 0)
            name << " (file)";     // factory names are reserved: they are saved without their data
        setUserWavetable (name, frames);
        return juce::Result::ok();
    }

    juce::Result SynthState::saveWavetableFile (const juce::File& file) const
    {
        const auto failure = juce::Result::fail ("Could not write " + file.getFullPathName());
        const auto samples = getWavetableFrames();
        const juce::TemporaryFile temporary (file);     // an existing file is only replaced by a complete one
        {
            auto output = std::make_unique<juce::FileOutputStream> (temporary.getFile());
            if (output->failedToOpen())
                return failure;
            std::unique_ptr<juce::OutputStream> stream = std::move (output);
            const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (24));
            if (writer == nullptr)
                return failure;
            const float* channel = samples.data();
            if (! writer->writeFromFloatArrays (&channel, 1, static_cast<int> (samples.size())))
                return failure;
        }
        return temporary.overwriteTargetFileWithTemporary() ? juce::Result::ok() : failure;
    }

    juce::String SynthState::getWavetableName() const
    {
        const juce::ScopedLock sl (editLock);
        return wavetableSource.name;
    }

    std::vector<float> SynthState::getWavetableFrames() const
    {
        const juce::ScopedLock sl (editLock);
        return wavetables::join (wavetableSource.frames);
    }

    void SynthState::resetToDefaults()
    {
        for (int k = 0; k < kMaxPartials; ++k)
        {
            setPartial (k, 1.0f / static_cast<float> (k + 1));                            // sawtooth
            setMorphPartial (k, k % 2 == 0 ? 1.0f / static_cast<float> (k + 1) : 0.0f);   // square
        }
        for (int i = 0; i < kSpectralCurveSize; ++i)
            setCurvePoint (i, 1.0f);
        for (int i = 0; i < kArpSteps; ++i)
        {
            setArpLevel (i, 1.0f);
            setArpTranspose (i, 0);
        }
        fxOrder.store ({});
        matrix.clear();
        for (int m = 0; m < kNumMacros; ++m)
            setMacroName (m, {});
        loadFactoryWavetable (0);
        setMseg (0, MsegShape::sine());
        setMseg (1, MsegShape::triangle());
        setMseg (2, MsegShape::sawDown());
        setMseg (3, MsegShape::square());
        ++revision;
    }

    SynthState::Snapshot SynthState::capture() const
    {
        Snapshot s;
        for (size_t i = 0; i < s.partials.size(); ++i)
        {
            s.partials[i] = partialAmps[i].load (std::memory_order_relaxed);
            s.morph[i] = morphAmps[i].load (std::memory_order_relaxed);
        }
        for (size_t i = 0; i < s.curve.size(); ++i)
            s.curve[i] = spectralCurve[i].load (std::memory_order_relaxed);
        s.fxOrder = fxOrder.load();
        for (size_t i = 0; i < s.arpLevels.size(); ++i)
        {
            s.arpLevels[i] = arpLevels[i].load (std::memory_order_relaxed);
            s.arpTransposes[i] = arpTransposes[i].load (std::memory_order_relaxed);
        }
        for (int i = 0; i < kMaxModSlots; ++i)
            s.mods[static_cast<size_t> (i)] = matrix.getSlot (i);
        const juce::ScopedLock sl (editLock);
        s.msegs = msegs;
        s.macroNames = macroNames;
        s.wavetable = wavetableSource;
        return s;
    }

    void SynthState::apply (const Snapshot& from, const Snapshot& to)
    {
        for (size_t i = 0; i < to.partials.size(); ++i)
            if (! juce::exactlyEqual (from.partials[i], to.partials[i]))
                setPartial (static_cast<int> (i), to.partials[i]);
        for (size_t i = 0; i < to.morph.size(); ++i)
            if (! juce::exactlyEqual (from.morph[i], to.morph[i]))
                setMorphPartial (static_cast<int> (i), to.morph[i]);
        for (size_t i = 0; i < to.curve.size(); ++i)
            if (! juce::exactlyEqual (from.curve[i], to.curve[i]))
                setCurvePoint (static_cast<int> (i), to.curve[i]);
        if (! (from.fxOrder == to.fxOrder))
            fxOrder.store (to.fxOrder);
        for (size_t i = 0; i < to.arpLevels.size(); ++i)
        {
            if (! juce::exactlyEqual (from.arpLevels[i], to.arpLevels[i]))
                setArpLevel (static_cast<int> (i), to.arpLevels[i]);
            if (from.arpTransposes[i] != to.arpTransposes[i])
                setArpTranspose (static_cast<int> (i), to.arpTransposes[i]);
        }
        for (size_t i = 0; i < to.mods.size(); ++i)
            if (! (from.mods[i] == to.mods[i]))
                matrix.setSlot (static_cast<int> (i), to.mods[i]);
        for (size_t i = 0; i < to.msegs.size(); ++i)
            if (! (from.msegs[i].nodes == to.msegs[i].nodes))
                setMseg (static_cast<int> (i), to.msegs[i]);
        for (size_t i = 0; i < to.macroNames.size(); ++i)
            if (from.macroNames[i] != to.macroNames[i])
                setMacroName (static_cast<int> (i), to.macroNames[i]);
        if (! (from.wavetable == to.wavetable))
            installWavetable (to.wavetable);
        ++revision;
    }

    juce::String SynthState::describeChange (const Snapshot& a, const Snapshot& b)
    {
        juce::StringArray parts;
        if (a.partials != b.partials)                 parts.add ("Partials");
        if (a.morph != b.morph)                       parts.add ("Morph target");
        if (a.curve != b.curve)                       parts.add ("Filter curve");
        if (! (a.fxOrder == b.fxOrder))               parts.add ("Effect order");
        if (a.arpLevels != b.arpLevels || a.arpTransposes != b.arpTransposes) parts.add ("Arpeggiator steps");
        if (! (a.mods == b.mods))                     parts.add ("Modulation");
        for (size_t i = 0; i < a.msegs.size(); ++i)
            if (! (a.msegs[i].nodes == b.msegs[i].nodes))
                parts.add ("LFO " + juce::String (i + 1) + " shape");
        if (a.macroNames != b.macroNames)             parts.add ("Macro name");
        if (! (a.wavetable == b.wavetable))                      parts.add ("Wavetable");
        return parts.joinIntoString (", ");
    }

    std::unique_ptr<juce::XmlElement> SynthState::createXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("SpectralData");
        xml->createNewChildElement ("Partials")->addTextElement (encodeFloats (partialAmps));
        xml->createNewChildElement ("MorphPartials")->addTextElement (encodeFloats (morphAmps));
        xml->createNewChildElement ("FilterCurve")->addTextElement (encodeFloats (spectralCurve));

        for (int i = 0; i < kNumMsegs; ++i)
        {
            std::vector<float> flat;
            for (const auto& n : getMseg (i).nodes)
                flat.insert (flat.end(), { n.time, n.value, n.curveTension });
            auto* e = xml->createNewChildElement ("Mseg");
            e->setAttribute ("index", i);
            e->addTextElement (encodeFloats (flat));
        }

        {
            const juce::ScopedLock sl (editLock);
            auto* e = xml->createNewChildElement ("Wavetable");
            e->setAttribute ("name", wavetableSource.name);
            e->setAttribute ("factory", wavetables::indexOf (wavetableSource.name) >= 0 ? 1 : 0);
            if (! e->getBoolAttribute ("factory"))
            {
                // 16-bit and deflated: a full 256-frame table would otherwise add 2.7 MB of text.
                juce::MemoryOutputStream packed;
                {
                    juce::GZIPCompressorOutputStream zip (packed, 6);
                    for (const auto& f : wavetableSource.frames)
                        for (float v : *f)
                            zip.writeShort (static_cast<short> (juce::roundToInt (std::clamp (v, -1.0f, 1.0f) * 32767.0f)));
                }
                e->addTextElement (juce::Base64::toBase64 (packed.getData(), packed.getDataSize()));
            }
        }

        for (int m = 0; m < kNumMacros; ++m)
            if (const auto name = getMacroName (m); name.isNotEmpty())
            {
                auto* e = xml->createNewChildElement ("Macro");
                e->setAttribute ("index", m);
                e->setAttribute ("name", name);
            }

        auto* arp = xml->createNewChildElement ("ArpSteps");
        arp->setAttribute ("transpose", encodeFloats (arpTransposes));
        arp->addTextElement (encodeFloats (arpLevels));

        juce::StringArray effects;
        for (int i = 0; i < kNumFx; ++i)
            effects.add (kFxNames[static_cast<size_t> (fxOrder.load()[i])].data());
        xml->createNewChildElement ("Effects")->setAttribute ("order", effects.joinIntoString (" "));

        auto* mods = xml->createNewChildElement ("ModMatrix");
        for (int i = 0; i < kMaxModSlots; ++i)
        {
            const auto s = matrix.getSlot (i);
            if (s.source == ModSource::None && s.dest < 0)
                continue;
            auto* e = mods->createNewChildElement ("Slot");
            e->setAttribute ("index", i);
            e->setAttribute ("sourceId", kModSourceNames[static_cast<size_t> (s.source)]);
            e->setAttribute ("destId", s.dest >= 0 ? params::def (s.dest).id : "");
            e->setAttribute ("depth", s.depth);
            e->setAttribute ("bipolar", s.bipolar ? 1 : 0);
        }
        return xml;
    }

    void SynthState::restoreFromXml (const juce::XmlElement* xml)
    {
        resetToDefaults();
        if (xml == nullptr)
            return;

        std::vector<float> values;
        if (auto* e = xml->getChildByName ("Partials"); e != nullptr && decodeFloats (e->getAllSubText(), values))
            for (int k = 0; k < kMaxPartials; ++k)
                setPartial (k, k < static_cast<int> (values.size()) ? values[static_cast<size_t> (k)] : 0.0f);

        if (auto* e = xml->getChildByName ("MorphPartials"); e != nullptr && decodeFloats (e->getAllSubText(), values))
            for (int k = 0; k < kMaxPartials; ++k)
                setMorphPartial (k, k < static_cast<int> (values.size()) ? values[static_cast<size_t> (k)] : 0.0f);

        if (auto* e = xml->getChildByName ("FilterCurve"); e != nullptr && decodeFloats (e->getAllSubText(), values))
            for (int i = 0; i < kSpectralCurveSize && i < static_cast<int> (values.size()); ++i)
                setCurvePoint (i, values[static_cast<size_t> (i)]);

        if (auto* e = xml->getChildByName ("Wavetable"))
        {
            const auto name = e->getStringAttribute ("name");
            juce::MemoryOutputStream packed;
            if (e->getBoolAttribute ("factory"))
                loadFactoryWavetable (std::max (0, wavetables::indexOf (name)));
            else if (juce::Base64::convertFromBase64 (packed, e->getAllSubText()))
            {
                juce::MemoryInputStream in (packed.getData(), packed.getDataSize(), false);
                juce::GZIPDecompressorInputStream unzip (in);
                std::vector<float> frames (static_cast<size_t> (kWavetableFrames * kWavetableSize));
                std::vector<juce::uint8> bytes (frames.size() * 2);
                const auto got = static_cast<size_t> (std::max (0, unzip.read (bytes.data(), static_cast<int> (bytes.size())))) / 2;
                for (size_t i = 0; i < got; ++i)
                    frames[i] = static_cast<float> (static_cast<short> (juce::ByteOrder::littleEndianShort (bytes.data() + i * 2))) / 32767.0f;
                frames.resize (got);
                if (got > 0)
                    setUserWavetable (name, frames);
            }
        }

        for (auto* e : xml->getChildWithTagNameIterator ("Mseg"))
        {
            const int index = e->getIntAttribute ("index", -1);
            if (index < 0 || index >= kNumMsegs || ! decodeFloats (e->getAllSubText(), values))
                continue;
            MsegShape shape;
            for (size_t i = 0; i + 2 < values.size(); i += 3)
                shape.nodes.push_back ({ values[i], values[i + 1], values[i + 2] });
            setMseg (index, std::move (shape));
        }

        for (auto* e : xml->getChildWithTagNameIterator ("Macro"))
            if (const int index = e->getIntAttribute ("index", -1); juce::isPositiveAndBelow (index, kNumMacros))
                setMacroName (index, e->getStringAttribute ("name"));

        if (auto* e = xml->getChildByName ("ArpSteps"))
        {
            if (decodeFloats (e->getAllSubText(), values))
                for (int i = 0; i < kArpSteps && i < static_cast<int> (values.size()); ++i)
                    setArpLevel (i, values[static_cast<size_t> (i)]);
            if (decodeFloats (e->getStringAttribute ("transpose"), values))
                for (int i = 0; i < kArpSteps && i < static_cast<int> (values.size()); ++i)
                    setArpTranspose (i, static_cast<int> (std::clamp (values[static_cast<size_t> (i)], -12.0f, 12.0f)));
        }

        if (auto* e = xml->getChildByName ("Effects"))
        {
            std::vector<Fx> list;
            for (const auto& name : juce::StringArray::fromTokens (e->getStringAttribute ("order"), " ", {}))
                for (int i = 0; i < kNumFx; ++i)
                    if (name == kFxNames[static_cast<size_t> (i)].data())
                        list.push_back (static_cast<Fx> (i));
            fxOrder.store (FxOrder::fromList (list));
        }

        if (auto* mods = xml->getChildByName ("ModMatrix"))
            for (auto* e : mods->getChildWithTagNameIterator ("Slot"))
            {
                const int index = e->getIntAttribute ("index", -1);
                if (index < 0 || index >= kMaxModSlots)
                    continue;
                ModSlot s;
                for (int i = 0; i < kNumModSources; ++i)
                    if (e->getStringAttribute ("sourceId") == kModSourceNames[static_cast<size_t> (i)])
                        s.source = static_cast<ModSource> (i);
                s.dest = static_cast<std::int16_t> (params::indexOf (e->getStringAttribute ("destId")));
                s.depth = static_cast<float> (e->getDoubleAttribute ("depth"));
                s.bipolar = e->getBoolAttribute ("bipolar");
                matrix.setSlot (index, s);
            }
        ++revision;
    }
}
