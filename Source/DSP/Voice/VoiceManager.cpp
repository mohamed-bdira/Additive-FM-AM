#include "VoiceManager.h"

namespace cortexia
{
    void VoiceManager::prepare (double sampleRate)
    {
        for (size_t i = 0; i < voices.size(); ++i)
            voices[i].prepare (sampleRate, static_cast<int> (i));
        reset();
    }

    void VoiceManager::reset() noexcept
    {
        for (auto& v : voices)
            v.reset();
        numHeld = 0;
        lastPitch = -1.0f;
        lead = nullptr;
    }

    int VoiceManager::getNumActiveVoices() const noexcept
    {
        int n = 0;
        for (const auto& v : voices)
            n += v.isActive() && ! v.isStealing() ? 1 : 0;
        return n;
    }

    void VoiceManager::handleMidi (const std::uint8_t* d, int size, RenderContext& ctx) noexcept
    {
        if (size < 2 || d[0] < 0x80 || d[0] >= 0xf0)
            return;
        const int channel = (d[0] & 0x0f) + 1;
        const int d1 = d[1] & 0x7f;
        const int d2 = size > 2 ? d[2] & 0x7f : 0;
        auto& ch = ctx.channels[static_cast<size_t> (channel)];

        switch (d[0] & 0xf0)
        {
            case 0x80: noteOff (channel, d1, ctx); break;
            case 0x90:
                if (d2 > 0)
                    noteOn (channel, d1, static_cast<float> (d2) / 127.0f, ctx);
                else
                    noteOff (channel, d1, ctx);
                break;
            case 0xa0:
                for (auto& v : voices)
                    if (v.isActive() && v.getNote() == d1 && v.getChannel() == channel)
                        v.setPolyPressure (static_cast<float> (d2) / 127.0f);
                break;
            case 0xb0:
                if (d1 == 1 || (d1 == 74 && ctx.mpe))  ch.modWheel = static_cast<float> (d2) / 127.0f;
                else if (d1 == 64)                     setSustain (channel, d2 >= 64, ctx);
                else if (d1 == 120)                    allNotesOff (true);
                else if (d1 == 121)                    { setSustain (channel, false, ctx); ch = {}; }
                else if (d1 == 123)                    allNotesOff (false);
                break;
            case 0xd0: ch.pressure = static_cast<float> (d1) / 127.0f; break;
            case 0xe0:
            {
                const int v = (d1 | (d2 << 7)) - 8192;
                ch.bend = static_cast<float> (v) / (v < 0 ? 8192.0f : 8191.0f);
                break;
            }
            default: break;
        }
    }

    void VoiceManager::allNotesOff (bool immediately) noexcept
    {
        numHeld = 0;
        for (auto& v : voices)
            if (v.isActive())
            {
                v.keyDown = v.heldBySustain = false;
                if (immediately)
                    v.fadeOutFast();
                else if (! v.isReleasing())
                    v.release();
            }
    }

    CortexiaVoice& VoiceManager::allocate (int maxVoices) noexcept
    {
        // Over the polyphony limit: retire voices to a short fade. Released voices go first
        // (quietest), then the oldest held note.
        while (getNumActiveVoices() >= maxVoices)
        {
            CortexiaVoice* victim = nullptr;
            for (auto& v : voices)
            {
                if (! v.isActive() || v.isStealing())
                    continue;
                const bool better = victim == nullptr
                    || (v.isReleasing() && ! victim->isReleasing())
                    || (v.isReleasing() == victim->isReleasing()
                        && (v.isReleasing() ? v.getLevel() < victim->getLevel() : v.age < victim->age));
                if (better)
                    victim = &v;
            }
            if (victim == nullptr)
                break;
            victim->fadeOutFast();
        }

        CortexiaVoice* quietest = &voices.front();
        for (auto& v : voices)
        {
            if (! v.isActive())
                return v;
            if (v.isStealing() && (! quietest->isStealing() || v.getLevel() < quietest->getLevel()))
                quietest = &v;
        }
        return *quietest;   // more simultaneous steals than spares: cut the quietest tail
    }

    void VoiceManager::noteOn (int channel, int note, float velocity, const RenderContext& ctx) noexcept
    {
        const int maxVoices = std::clamp (static_cast<int> (ctx.param (params::polyphony) + 0.5f), 1, kMaxVoices);
        removeHeld (channel, note);
        if (numHeld == static_cast<int> (held.size()))
            removeHeld (held[0].channel, held[0].note);
        held[static_cast<size_t> (numHeld++)] = { note, channel, velocity };

        // Mono: overlapping notes slide the sounding voice instead of retriggering it.
        if (maxVoices == 1 && lead != nullptr && lead->isActive() && lead->keyDown && ! lead->isReleasing())
        {
            lead->changeNote (note, velocity, channel);
            lastPitch = static_cast<float> (note);
            return;
        }

        // Repeating a key that is still sounding (e.g. under the sustain pedal) replaces it.
        for (auto& v : voices)
            if (v.isActive() && ! v.isReleasing() && v.getNote() == note && v.getChannel() == channel)
            {
                v.keyDown = v.heldBySustain = false;
                v.release();
            }

        auto& voice = allocate (maxVoices);
        const bool glide = lastPitch >= 0.0f && ctx.param (params::glide_time) > 0.0f;
        voice.start (note, velocity, channel, glide ? lastPitch : static_cast<float> (note), ctx);
        voice.age = ++noteCounter;
        voice.keyDown = true;
        lead = &voice;
        lastPitch = static_cast<float> (note);
    }

    void VoiceManager::removeHeld (int channel, int note) noexcept
    {
        int out = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[static_cast<size_t> (i)].note != note || held[static_cast<size_t> (i)].channel != channel)
                held[static_cast<size_t> (out++)] = held[static_cast<size_t> (i)];
        numHeld = out;
    }

    void VoiceManager::noteOff (int channel, int note, const RenderContext& ctx) noexcept
    {
        removeHeld (channel, note);
        for (auto& v : voices)
        {
            if (! v.isActive() || ! v.keyDown || v.getNote() != note || v.getChannel() != channel)
                continue;

            if (ctx.param (params::polyphony) < 1.5f && numHeld > 0 && &v == lead)
            {
                const auto& back = held[static_cast<size_t> (numHeld - 1)];
                v.changeNote (back.note, back.velocity, back.channel);
                lastPitch = static_cast<float> (back.note);
                return;
            }

            v.keyDown = false;
            if (ctx.channels[static_cast<size_t> (channel)].sustain || (ctx.mpe && ctx.channels[1].sustain))
                v.heldBySustain = true;
            else
                v.release();
        }
    }

    void VoiceManager::setSustain (int channel, bool down, RenderContext& ctx) noexcept
    {
        ctx.channels[static_cast<size_t> (channel)].sustain = down;
        if (! down)
            for (auto& v : voices)
                if (v.isActive() && v.heldBySustain && (v.getChannel() == channel || (ctx.mpe && channel == 1)))
                {
                    v.heldBySustain = false;
                    v.release();
                }
    }

    void VoiceManager::updateResonatorTuning (RenderContext& ctx) const noexcept
    {
        std::array<bool, 128> notes {};
        for (const auto& v : voices)
            if (v.isActive() && (v.keyDown || v.heldBySustain))
                notes[static_cast<size_t> (v.getNote())] = true;
        ctx.resonatorTuning.update (notes, static_cast<int> (ctx.param (params::flt2_scale) + 0.5f));
    }

    void VoiceManager::render (float* left, float* right, int numSamples, const RenderContext& ctx) noexcept
    {
        for (auto& v : voices)
            if (v.isActive())
                v.render (left, right, numSamples, ctx);
    }
}
