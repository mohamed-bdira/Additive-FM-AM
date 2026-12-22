#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include "DSP/Core/DspConstants.h"

namespace cortexia
{
    // Turns held keys into a pattern. Steps sit on the host's beat grid while it plays, and on a grid
    // that starts with the first key otherwise. Sits between the incoming MIDI and the voices, and
    // reports notes through a callback: send (channel, note, velocity), velocity 0 = note off.
    class Arpeggiator
    {
    public:
        enum Mode { Up, Down, UpDown, AsPlayed, Random, Chord };

        struct Settings
        {
            bool on = false, hold = false;
            int mode = Up, octaves = 1, steps = kArpSteps;
            double beatsPerStep = 0.25;
            float gate = 0.5f;      // of a step; 1 = tied to the next note
            float swing = 0.0f;     // 1 pushes every second step back by half its length
            std::array<float, kArpSteps> level {};        // 0 = rest
            std::array<int, kArpSteps> transpose {};      // semitones
        };

        void reset() noexcept
        {
            numKeys = numPlaying = 0;
            pedal = false;
            lastStep = kNoStep;
            beat = 0.0;
        }

        bool isOn() const noexcept { return s.on; }
        bool isPedalDown() const noexcept { return pedal; }
        int getCurrentStep() const noexcept { return numKeys > 0 && s.on ? shownStep : -1; }

        // Once per block. ppq is the host's position in quarter notes, empty while it is stopped.
        void beginBlock (const Settings& next, double samplesPerBeatNow, std::optional<double> ppq) noexcept
        {
            const bool starting = next.on && ! s.on;
            s = next;
            samplesPerBeat = samplesPerBeatNow;
            if (! holding())
                dropReleasedKeys();
            if (ppq)
                beat = *ppq;
            else if (starting)
                beat = 0.0;
            if (starting)
            {
                lastStep = kNoStep;
                noteIndex = 0;
            }
            locked = ppq.has_value();
        }

        // Keys are followed even while off, so switching on works with a chord already held.
        void keyDown (int channel, int note, int velocity) noexcept
        {
            if (holding() && std::none_of (keys.begin(), keys.begin() + numKeys, [] (const Key& k) { return k.down; }))
            {
                // A new chord replaces the held one without disturbing the rhythm.
                if (numKeys > 0)
                    noteIndex = 0;
                const bool running = numKeys > 0;
                numKeys = 0;
                addKey ({ channel, note, velocity, true }, ! running);
                return;
            }
            removeKey (channel, note);
            addKey ({ channel, note, velocity, true }, numKeys == 0);
        }

        void keyUp (int channel, int note) noexcept
        {
            if (! holding())
                removeKey (channel, note);
            else
                for (int i = 0; i < numKeys; ++i)
                    if (key (i).channel == channel && key (i).note == note)
                        key (i).down = false;
        }

        void setPedal (bool down) noexcept
        {
            pedal = down;
            if (! holding())
                dropReleasedKeys();
        }

        void clearKeys() noexcept { numKeys = 0; }

        template <typename Send>
        void releaseAll (Send&& send) noexcept
        {
            for (int i = 0; i < numPlaying; ++i)
                send (playing[static_cast<size_t> (i)].channel, playing[static_cast<size_t> (i)].note, 0);
            numPlaying = 0;
        }

        // Sends whatever is due at the current sample.
        template <typename Send>
        void tick (Send&& send) noexcept
        {
            if (numPlaying > 0 && (gateLeft <= 0 || (numKeys == 0 && gateLeft == kTied)))
                releaseAll (send);
            if (! s.on || numKeys == 0)
                return;

            const auto now = locate();
            // The host's own rounding can put a block a hair before a step that has already played.
            if (now.step == lastStep || (now.step == lastStep - 1 && now.end - beat < 0.02 * s.beatsPerStep))
                return;
            lastStep = now.step;
            // Catch up with a key that came slightly late. Any later, wait for the next step.
            if (beat - now.start > 0.25 * (now.end - now.start))
                return;

            const auto index = static_cast<size_t> (((now.step % s.steps) + s.steps) % s.steps);
            shownStep = static_cast<int> (index);
            const float level = s.level[index];
            if (level <= 0.0f)
            {
                releaseAll (send);
                return;
            }

            const auto old = playing;
            const int numOld = numPlaying;
            choose (s.transpose[index], level);
            const auto isIn = [] (const auto& list, int count, const Key& k)
            {
                return std::any_of (list.begin(), list.begin() + count, [&k] (const Key& o) { return o.note == k.note && o.channel == k.channel; });
            };
            // Tied notes overlap, so that a mono patch slides. A repeated note has to let go first.
            const bool tied = s.gate > 0.995f;
            for (int i = 0; i < numOld; ++i)
                if (const auto& k = old[static_cast<size_t> (i)]; ! tied || isIn (playing, numPlaying, k))
                    send (k.channel, k.note, 0);
            for (int i = 0; i < numPlaying; ++i)
                send (playing[static_cast<size_t> (i)].channel, playing[static_cast<size_t> (i)].note, playing[static_cast<size_t> (i)].velocity);
            if (tied)
                for (int i = 0; i < numOld; ++i)
                    if (const auto& k = old[static_cast<size_t> (i)]; ! isIn (playing, numPlaying, k))
                        send (k.channel, k.note, 0);
            gateLeft = tied ? kTied : std::max (32, static_cast<int> (static_cast<double> (s.gate) * (now.end - now.start) * samplesPerBeat));
        }

        // How far to render before tick() has something to do again
        int samplesToNext (int limit) const noexcept
        {
            int n = limit;
            if (numPlaying > 0 && gateLeft != kTied)
                n = std::min (n, gateLeft);
            if (s.on && numKeys > 0)
                n = static_cast<int> (std::min (static_cast<double> (n), std::ceil ((locate().end - beat) * samplesPerBeat - 1.0e-6)));
            return std::max (1, n);
        }

        void advance (int numSamples) noexcept
        {
            if (gateLeft != kTied)
                gateLeft -= numSamples;
            beat += numSamples / samplesPerBeat;
        }

        // For chord-following effects: the keys, not the one note sounding now
        template <typename Fn>
        void forEachKey (Fn&& fn) const noexcept
        {
            for (int i = 0; i < numKeys; ++i)
                fn (keys[static_cast<size_t> (i)].note);
        }

    private:
        struct Key { int channel = 1, note = 0, velocity = 0; bool down = false; };
        struct Position { long long step; double start, end; };
        static constexpr int kMaxKeys = 16, kTied = std::numeric_limits<int>::max();
        static constexpr long long kNoStep = std::numeric_limits<long long>::min() / 2;

        Key& key (int i) noexcept { return keys[static_cast<size_t> (i)]; }
        bool holding() const noexcept { return s.on && (s.hold || pedal); }

        Position locate() const noexcept
        {
            const double length = s.beatsPerStep, at = beat + 1.0e-9;
            const auto pair = std::floor (at / (2.0 * length));
            const double start = pair * 2.0 * length, middle = start + length * (1.0 + 0.5 * static_cast<double> (s.swing));
            const auto step = static_cast<long long> (pair) * 2;
            return at < middle ? Position { step, start, middle } : Position { step + 1, middle, start + 2.0 * length };
        }

        void addKey (const Key& k, bool first) noexcept
        {
            if (numKeys == kMaxKeys)
                removeKey (keys[0].channel, keys[0].note);
            key (numKeys++) = k;
            if (first)
            {
                noteIndex = 0;
                lastStep = kNoStep;
                if (! locked)
                    beat = 0.0;
            }
        }

        void removeKey (int channel, int note) noexcept
        {
            numKeys = static_cast<int> (std::remove_if (keys.begin(), keys.begin() + numKeys, [=] (const Key& k) { return k.channel == channel && k.note == note; }) - keys.begin());
        }

        void dropReleasedKeys() noexcept
        {
            numKeys = static_cast<int> (std::remove_if (keys.begin(), keys.begin() + numKeys, [] (const Key& k) { return ! k.down; }) - keys.begin());
        }

        // Fills `playing` with the notes of the next step.
        void choose (int transpose, float level) noexcept
        {
            auto order = keys;
            if (s.mode != AsPlayed)
                std::sort (order.begin(), order.begin() + numKeys, [] (const Key& a, const Key& b) { return a.note < b.note; });

            numPlaying = 0;
            const auto add = [&] (const Key& k, int octave)
            {
                int note = k.note + 12 * octave + transpose;
                while (note > 127) note -= 12;
                while (note < 0)   note += 12;
                const int velocity = std::clamp (static_cast<int> (static_cast<float> (k.velocity) * level + 0.5f), 1, 127);
                for (int i = 0; i < numPlaying; ++i)
                    if (playing[static_cast<size_t> (i)].note == note && playing[static_cast<size_t> (i)].channel == k.channel)
                        return;
                playing[static_cast<size_t> (numPlaying++)] = { k.channel, note, velocity, true };
            };

            const int count = numKeys * s.octaves;
            const int n = noteIndex++;
            if (s.mode == Chord)
            {
                for (int i = 0; i < numKeys; ++i)
                    add (order[static_cast<size_t> (i)], n % s.octaves);
                return;
            }
            int i = n % count;
            if (s.mode == Down)
                i = count - 1 - i;
            else if (s.mode == UpDown && count > 1)
            {
                i = n % (2 * count - 2);
                i = i < count ? i : 2 * count - 2 - i;
            }
            else if (s.mode == Random)
            {
                seed = seed * 1664525u + 1013904223u;
                i = static_cast<int> ((seed >> 16) % static_cast<std::uint32_t> (count));
                if (i == lastRandom && count > 1)
                    i = (i + 1) % count;
                lastRandom = i;
            }
            add (order[static_cast<size_t> (i % numKeys)], i / numKeys);
        }

        Settings s;
        std::array<Key, kMaxKeys> keys, playing;
        int numKeys = 0, numPlaying = 0, noteIndex = 0, gateLeft = 0, shownStep = 0, lastRandom = -1;
        bool pedal = false, locked = false;
        double beat = 0.0, samplesPerBeat = 24000.0;
        long long lastStep = kNoStep;
        std::uint32_t seed = 0x5eed;
    };
}
