#include <cstdlib>
#include <thread>
#include "TestHelpers.h"

using namespace testing;

// Counts heap calls on a thread while armed, by standing in front of glibc's allocator. That
// catches operator new, juce::HeapBlock and anything else that ends in malloc or free.
static thread_local bool allocationTrap = false;
static thread_local int allocationsSeen = 0;

#if defined (__GLIBC__) && ! defined (__SANITIZE_ADDRESS__) && ! defined (__SANITIZE_THREAD__)
 #define CORTEXIA_TRAP_ALLOCATIONS 1
extern "C"
{
    void* __libc_malloc (size_t);
    void* __libc_calloc (size_t, size_t);
    void* __libc_realloc (void*, size_t);
    void* __libc_memalign (size_t, size_t);
    void __libc_free (void*);

    static void count() { if (allocationTrap) ++allocationsSeen; }
    void* malloc (size_t n)                  { count(); return __libc_malloc (n); }
    void* calloc (size_t n, size_t size)     { count(); return __libc_calloc (n, size); }
    void* realloc (void* p, size_t n)        { count(); return __libc_realloc (p, n); }
    void* aligned_alloc (size_t a, size_t n) { count(); return __libc_memalign (a, n); }
    void free (void* p)                      { count(); __libc_free (p); }
}
#endif

static void everythingOn (CortexiaAudioProcessor& p)
{
    for (int id : { params::flt2_enable, params::dist_enable, params::ott_enable, params::chorus_enable, params::delay_enable, params::reverb_enable, params::eq_enable })
        setParam (p, id, 1.0f);
    setParam (p, params::polyphony, 16.0f);
    setParam (p, params::engA_partials, 512.0f);
    setParam (p, params::engB_warp_amt, 0.3f);
    setParam (p, params::engA_blur, 0.3f);
    setParam (p, params::engA_prism, 0.2f);
    setParam (p, params::mix_mode, 1.0f);
    for (int i = 0; i < kMaxModSlots; ++i)
        p.state.matrix.setSlot (i, { static_cast<ModSource> (1 + i % 18), i % 2 == 0,
                                     static_cast<std::int16_t> (i % 2 == 0 ? params::flt1_cutoff : params::engB_wt_pos), 0.05f });
}

struct RealtimeTests final : juce::UnitTest
{
    RealtimeTests() : UnitTest ("Real-time safety", "realtime") {}

    void runTest() override
    {
        beginTest ("processBlock never touches the heap");
        {
           #if CORTEXIA_TRAP_ALLOCATIONS
            CortexiaAudioProcessor p;
            everythingOn (p);
            p.setPlayConfigDetails (0, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> buffer (2, 256);

            // The trap itself has to work for the result to mean anything.
            allocationsSeen = 0;
            allocationTrap = true;
            { juce::HeapBlock<char> a (100); std::vector<double> b (100); juce::ignoreUnused (a, b); }
            allocationTrap = false;
            expectGreaterOrEqual (allocationsSeen, 3);

            allocationsSeen = 0;
            for (int b = 0; b < 800; ++b)
            {
                // Everything the message thread might do between blocks
                juce::MidiBuffer midi;
                if (b % 5 == 0)  midi.addEvent (juce::MidiMessage::noteOn (1, 30 + b % 60, 0.8f), b % 256);
                if (b % 5 == 3)  midi.addEvent (juce::MidiMessage::noteOff (1, 30 + (b - 3) % 60), 5);
                if (b % 7 == 0)  midi.addEvent (juce::MidiMessage::pitchWheel (1, b * 20 % 16383), 10);
                if (b == 100)    p.state.loadFactoryWavetable (3);
                if (b == 150)    setParam (p, params::arp_enable, 1.0f);
                if (b == 250)    setParam (p, params::arp_enable, 0.0f);
                if (b == 200)    setParam (p, params::oversampling, 2.0f);
                if (b >= 400 && b % 25 == 0) setParam (p, params::flt1_type, (float) (b / 25 % 9));
                if (b == 300)    setParam (p, params::engA_partials, 16.0f);
                if (b == 400)    setParam (p, params::engA_partials, 300.0f);
                if (b == 500)    p.panic();
                if (b == 600)    p.playFromUi (juce::MidiMessage::noteOn (1, 60, 1.0f));

                allocationTrap = true;
                p.processBlock (buffer, midi);
                allocationTrap = false;
                expect (allFinite (buffer));
            }
            expectEquals (allocationsSeen, 0);
           #else
            logMessage ("  skipped: the allocator is not replaced in this build");
           #endif
        }

        beginTest ("Editing from another thread while audio runs");
        {
            CortexiaAudioProcessor p;
            everythingOn (p);
            std::atomic<bool> stop { false };
            std::thread editor ([&]
            {
                juce::Random r (3);
                int n = 0;
                while (! stop)
                {
                    p.state.loadFactoryWavetable (n++ % 10);
                    p.state.setMseg (r.nextInt (4), MsegShape::pluck());
                    for (int k = 0; k < 512; ++k) p.state.setPartial (k, r.nextFloat());
                    p.state.matrix.setSlot (r.nextInt (32), { ModSource::Lfo1, true, params::flt1_cutoff, r.nextFloat() });
                    p.state.wavetable.collectGarbage();
                }
            });
            const auto out = render (p, 96000, { on (0, 40), on (0, 52), on (10, 59), off (50000, 40) });
            stop = true;
            editor.join();
            expect (allFinite (out));
        }
    }
};

static RealtimeTests realtimeTests;

// Not part of the default run: timings depend on the machine. CortexiaTests bench
struct Benchmark final : juce::UnitTest
{
    Benchmark() : UnitTest ("CPU load", "bench") {}

    void measure (const juce::String& title, int voices, const std::function<void (CortexiaAudioProcessor&)>& setup)
    {
        CortexiaAudioProcessor p;
        makeNeutral (p);
        setParam (p, params::polyphony, 16.0f);
        setup (p);
        p.setPlayConfigDetails (0, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buffer (2, 256);
        juce::MidiBuffer midi, none;
        for (int v = 0; v < voices; ++v)
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + v * 3, 0.8f), 0);
        p.processBlock (buffer, midi);

        std::vector<double> times;
        for (int b = 0; b < 1500; ++b)
        {
            const auto t0 = juce::Time::getHighResolutionTicks();
            p.processBlock (buffer, none);
            times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0));
        }
        std::sort (times.begin(), times.end());
        const double block = 256.0 / 48000.0;
        logMessage ("  " + title.paddedRight (' ', 46) + "median " + juce::String (100.0 * times[times.size() / 2] / block, 2).paddedLeft (' ', 6)
                    + "%   99th percentile " + juce::String (100.0 * times[times.size() * 99 / 100] / block, 2).paddedLeft (' ', 6) + "%");
        expect (times[times.size() / 2] < block);
    }

    // The heaviest single block, which is what causes dropouts at small buffer sizes. The same
    // performance runs several times and each block keeps its fastest time, so that interruptions by
    // other programs do not count.
    void measurePeaks (const juce::String& title, int voices, const std::function<void (CortexiaAudioProcessor&)>& setup)
    {
        constexpr int size = 64, onset = 16, total = 400, runs = 16;
        std::vector<double> best (total, 1.0);
        CortexiaAudioProcessor p;
        makeNeutral (p);
        setParam (p, params::polyphony, 16.0f);
        setup (p);
        p.setPlayConfigDetails (0, 2, 48000.0, size);
        juce::AudioBuffer<float> buffer (2, size);
        juce::MidiBuffer chord, none;
        for (int v = 0; v < voices; ++v)
            chord.addEvent (juce::MidiMessage::noteOn (1, 36 + v * 3, 0.8f), 0);
        for (int r = 0; r < runs; ++r)
        {
            p.prepareToPlay (48000.0, size);
            for (size_t b = 0; b < total; ++b)
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                p.processBlock (buffer, b == 0 ? chord : none);
                best[b] = std::min (best[b], juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0));
            }
        }
        const auto percent = [] (double seconds) { return juce::String (100.0 * seconds * 48000.0 / size, 1).paddedLeft (' ', 6) + "%"; };
        const double first = *std::max_element (best.begin(), best.begin() + onset), later = *std::max_element (best.begin() + onset, best.end());
        double mean = 0.0;
        for (size_t b = onset; b < total; ++b)
            mean += best[b] / (total - onset);
        logMessage ("  " + title.paddedRight (' ', 46) + "average " + percent (mean) + "   worst block " + percent (later) + "   worst at the start of a chord " + percent (first));
        expect (later > 0.0);
    }

    void runTest() override
    {
        CortexiaAudioProcessor names;
        auto& p1 = names.apvts;
        beginTest ("Share of one core at 48 kHz, 256-sample blocks");
        const auto off = [] (CortexiaAudioProcessor& p) { setParam (p, params::engA_enable, 0.0f); };
        const auto wavetable = [off] (CortexiaAudioProcessor& p)
        {
            setParam (p, params::engB_enable, 1.0f);
            setParam (p, params::engB_warp_amt, 0.3f);
            setParam (p, params::engB_wt_pos, 0.4f);
        };
        measure ("Overhead, no engines, 8 voices", 8, off);
        measure ("Additive low, 16 partials, 8 voices", 8, [] (auto& p) { setParam (p, params::engA_partials, 16.0f); });
        measure ("Additive, 512 partials, 8 voices", 8, [] (auto& p) { setParam (p, params::engA_partials, 512.0f); });
        measure ("Wavetable + 2x PM (with modulator), 8 voices", 8, [wavetable] (auto& p) { wavetable (p); setParam (p, params::engA_partials, 16.0f); });
        measure ("Both filters, no engines, 8 voices", 8, [off] (auto& p) { off (p); setParam (p, params::flt1_enable, 1.0f); setParam (p, params::flt2_enable, 1.0f); });
        for (int type : { 1, 5, 6, 8 })
            measure ("Filter only: " + p1.getParameter (params::def (params::flt1_type).id)->getText ((float) type / 8.0f, 20) + ", 8 voices", 8,
                     [off, type] (auto& p) { off (p); setParam (p, params::flt1_enable, 1.0f); setParam (p, params::flt1_type, (float) type); });
        measure ("Master FX rack, 1 voice", 1, [off] (auto& p)
        {
            off (p);
            for (int id : { params::dist_enable, params::ott_enable, params::chorus_enable, params::delay_enable, params::reverb_enable, params::eq_enable, params::limiter_enable })
                setParam (p, id, 1.0f);
        });
        const auto full = [] (CortexiaAudioProcessor& p) { everythingOn (p); setParam (p, params::engB_enable, 1.0f); setParam (p, params::flt1_enable, 1.0f); };
        measure ("Everything, 8 voices", 8, full);
        measure ("Everything, 16 voices", 16, full);
        measure ("Everything, 16 voices, 8+16 unison, 4x", 16, [full] (auto& p)
        {
            full (p);
            setParam (p, params::engA_unison_v, 8.0f);
            setParam (p, params::engB_unison_v, 16.0f);
            setParam (p, params::oversampling, 2.0f);
        });

        beginTest ("Peaks at 48 kHz, 64-sample blocks");
        const auto additive = [] (CortexiaAudioProcessor& p) { setParam (p, params::engA_partials, 512.0f); };
        measurePeaks ("Overhead, no engines, 8 voices", 8, off);
        measurePeaks ("Additive, 512 partials, 4 voices", 4, additive);
        measurePeaks ("Additive, 512 partials, 8 voices", 8, additive);
        measurePeaks ("Additive, 512 partials, 16 voices", 16, additive);
        measurePeaks ("Additive, 512 partials, 8 unison, 16 voices", 16, [additive] (auto& p) { additive (p); setParam (p, params::engA_unison_v, 8.0f); });
        measurePeaks ("Master FX rack, 1 voice", 1, [off] (auto& p)
        {
            off (p);
            for (int id : { params::dist_enable, params::ott_enable, params::chorus_enable, params::delay_enable, params::reverb_enable, params::eq_enable, params::limiter_enable })
                setParam (p, id, 1.0f);
        });
        measurePeaks ("Everything, 16 voices", 16, full);
    }
};

static Benchmark benchmark;
