#include "SynthState.h"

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
                raw.writeFloat (v);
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

    void SynthState::setCurvePoint (int index, float gain) noexcept
    {
        spectralCurve[static_cast<size_t> (index)].store (std::clamp (gain, 0.0f, 2.0f), std::memory_order_relaxed);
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

    void SynthState::resetToDefaults()
    {
        for (int k = 0; k < kMaxPartials; ++k)
            setPartial (k, 1.0f / static_cast<float> (k + 1));   // sawtooth
        for (int i = 0; i < kSpectralCurveSize; ++i)
            setCurvePoint (i, 1.0f);
        matrix.clear();
        setMseg (0, MsegShape::sine());
        setMseg (1, MsegShape::triangle());
        setMseg (2, MsegShape::sawDown());
        setMseg (3, MsegShape::square());
        ++revision;
    }

    std::unique_ptr<juce::XmlElement> SynthState::createXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("SpectralData");
        xml->createNewChildElement ("Partials")->addTextElement (encodeFloats (partialAmps));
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

        if (auto* e = xml->getChildByName ("FilterCurve"); e != nullptr && decodeFloats (e->getAllSubText(), values))
            for (int i = 0; i < kSpectralCurveSize && i < static_cast<int> (values.size()); ++i)
                setCurvePoint (i, values[static_cast<size_t> (i)]);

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
