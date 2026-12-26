// =============================================================================
//  EngineTests.cpp
//
//  Headless checks for the audio engine, state and performance controls.
//  Build:  cmake -B build -DLOOPSAB_TESTS=ON && cmake --build build --target LoopSaboteurTests
//  Run:    ctest --test-dir build --output-on-failure
//
//  Compiled with access control off, so the tests can look at private state.
// =============================================================================
#include "PluginProcessor.h"
#include <atomic>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <new>

// Counts heap allocations made on the current thread while armed.
static thread_local bool countAllocs = false;
static thread_local long numAllocs   = 0;
void* operator new (size_t n)
{
    if (countAllocs) ++numAllocs;
    if (void* p = std::malloc (n)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept         { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }

using P = LoopSaboteurProcessor;
static int failures = 0;

static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok) ++failures;
}
static double dB (double ratio) { return 10.0 * std::log10 (ratio + 1.0e-12); }

struct PlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool   playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing);
        return i;
    }
};

struct Rig
{
    std::unique_ptr<P> p { new P };
    PlayHead ph;
    double sr; int bs;
    juce::MidiBuffer midi;

    explicit Rig (double rate = 48000.0, int block = 256) : sr (rate), bs (block)
    {
        p->setPlayHead (&ph);
        p->setRateAndBufferSizeDetails (sr, bs);
        p->prepareToPlay (sr, bs);
        p->rng.setSeed (7);
        set ("globalmix", 1.0f);
        set ("chance", 1.0f);
    }
    void set (const char* id, float v)
    {
        auto* q = p->apvts.getParameter (id);
        q->setValueNotifyingHost (q->convertTo0to1 (v));
    }
    float get (const char* id) { return p->apvts.getRawParameterValue (id)->load(); }

    using In  = std::function<float (long)>;
    using Out = std::function<void (long, float, float)>;
    void run (long n, const In& in, const Out& out = {})
    {
        juce::AudioBuffer<float> b (2, bs);
        for (long t = 0; t < n; t += bs)
        {
            for (int i = 0; i < bs; ++i)
            {
                const float x = in (t + i);
                b.setSample (0, i, x);
                b.setSample (1, i, x);
            }
            p->processBlock (b, midi);
            midi.clear();
            if (out)
                for (int i = 0; i < bs; ++i)
                    out (t + i, b.getSample (0, i), b.getSample (1, i));
            if (ph.playing) ph.ppq += bs * ph.bpm / 60.0 / sr;
        }
    }
};

static float sine (double hz, long t, double sr) { return (float) std::sin (juce::MathConstants<double>::twoPi * std::fmod (hz * t / sr, 1.0)); }
static float kick (long t)
{
    const long q = t % 12000;
    return 0.8f * std::cos (q * 0.01f) * std::exp (-(float) q / 2500.0f);
}

// ---------------------------------------------------------------------------
static void testState()
{
    std::cout << "Saving and loading\n";
    Rig a;
    for (int i = 0; i < 8; ++i)
    {
        auto& s = a.p->scenes[i];
        s.engineStage = i; s.engineMix = 0.1f * (float) i; s.interpMode = i % 3;
        s.engineIntensity = 0.1f * (float) i; s.gate = -0.5f; s.trimDb = (float) i - 3.0f;
        s.lookbackBehaviour = i % 4;
        a.p->sceneStored[i] = true;
    }
    a.p->setSelectedScene (5); a.p->loadSceneToKnobs (5);
    a.p->setSeqOn (true);
    juce::MemoryBlock mb;
    a.p->getStateInformation (mb);

    Rig b;
    b.p->setStateInformation (mb.getData(), (int) mb.getSize());
    bool engines = true, shape = true, trims = true;
    for (int i = 0; i < 8; ++i)
    {
        auto& x = a.p->scenes[i]; auto& y = b.p->scenes[i];
        engines = engines && x.engineStage == y.engineStage && std::abs (x.engineMix - y.engineMix) < 1e-4f
                  && x.interpMode == y.interpMode && std::abs (x.engineIntensity - y.engineIntensity) < 1e-4f;
        shape = shape && std::abs (y.gate + 0.5f) < 1e-4f;
        trims = trims && std::abs (x.trimDb - y.trimDb) < 1e-4f && x.lookbackBehaviour == y.lookbackBehaviour;
    }
    check (engines, "every Act keeps its own engine");
    check (shape,   "negative Shape survives");
    check (trims,   "Level trim and slice start mode survive");
    check (b.p->getEngineVersion() == P::kEngineNew, "new sessions reload with the new engine");
    check (b.p->getSelectedScene() == 5 && b.get ("act") == 5.0f, "open Act restored, host parameter agrees");
    check (b.p->isSeqOn() && b.get ("seqon") == 1.0f, "sequencer on restored, host parameter agrees");
    check (a.p->validateStateRoundTrip().isEmpty(), "built-in round trip check");

    auto act = a.p->serializeAct (3);
    b.p->loadActFromXml (*act, 0);
    check (std::abs (b.p->scenes[0].gate + 0.5f) < 1e-4f, "negative Shape survives in preset files");

    // A session from before 1.0: no engineVer, no new parameters.
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    xml->removeAttribute ("engineVer");
    if (auto* st = xml->getChildByName (a.p->apvts.state.getType()))
        for (auto* id : { "act", "seqon", "bypass" })
            if (auto* c = st->getChildByAttribute ("id", id))
                st->removeChildElement (c, true);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    Rig c;
    c.p->setStateInformation (old.getData(), (int) old.getSize());
    check (c.p->getEngineVersion() == P::kEngineClassic, "old sessions load with the Classic engine");
    check (c.p->getSelectedScene() == 5 && c.p->isSeqOn(), "old sessions keep open Act and sequencer state");
    check (c.get ("act") == 5.0f && c.get ("seqon") == 1.0f, "old sessions set the new host parameters");
}

static void testSliceEdges()
{
    std::cout << "Slice edges\n";
    for (float mix : { 1.0f, 0.5f })
    {
        Rig r; r.set ("mix", mix);
        float lo = 9.0f, jump = 0.0f, last = 0.0f;
        r.run (96000, [] (long) { return 0.5f; }, [&] (long t, float l, float)
        {
            if (t > 48000) { lo = juce::jmin (lo, l); jump = juce::jmax (jump, std::abs (l - last)); }
            last = l;
        });
        check (lo > 0.49f, "no dip between slices at mix " + juce::String (mix, 1) + " (lowest " + juce::String (lo, 3) + ")");
        check (jump < 0.01f, "no click between slices at mix " + juce::String (mix, 1));
    }

    Rig r; r.set ("mix", 1.0f); r.set ("division", 5); r.set ("lookback", 5);
    double in = 0, out = 0;
    r.run (96000, kick, [&] (long t, float l, float)
    {
        if (t > 48000 && t % 24000 < 240) { out += l * l; in += kick (t) * kick (t); }
    });
    check (std::abs (dB (out / in)) < 1.0, "a kick keeps its attack (" + juce::String (dB (out / in), 1) + " dB in the first 5 ms)");
}

static void testTransparency()
{
    std::cout << "Transparency\n";
    for (float amp : { 0.5f, 0.98f, 1.5f })
    {
        Rig r; r.set ("globalmix", 0.0f);
        float err = 0.0f;
        r.run (48000, [&] (long t) { return amp * sine (220, t, 48000); },
               [&] (long t, float l, float) { err = juce::jmax (err, std::abs (l - amp * sine (220, t, 48000))); });
        check (err < 1.0e-6f, "Global Mix 0 passes audio untouched at peak " + juce::String (amp, 2));
    }
    Rig r; r.set ("mix", 1.0f); r.set ("feedback", 0.95f); r.set ("drive", 1.0f); r.set ("shimmer", 1.0f);
    float peak = 0.0f;
    r.run (48000 * 8, [] (long t) { return 0.8f * sine (110, t, 48000); },
           [&] (long, float l, float) { peak = juce::jmax (peak, std::abs (l)); });
    check (peak <= 1.0f, "runaway settings stay under 0 dBFS (" + juce::String (peak, 3) + ")");
}

static double gainAt (double sr, int mode, float tone, double hz)
{
    Rig r (sr); r.set ("mix", 1.0f); r.set ("tone", tone);
    r.p->scenes[0].filterMode = mode;
    double e = 0; long n = 0;
    r.run ((long) sr, [&] (long t) { return 0.25f * sine (hz, t, sr); },
           [&] (long t, float l, float) { if (t > sr / 2) { e += l * l; ++n; } });
    return dB (e / n / 0.03125);
}

static void testFilterAndShapers()
{
    std::cout << "Filter, Drive and Fold\n";
    check (gainAt (44100, loopsab::kFilterLP, 1.0f, 10000) > -1.0, "low-pass fully open passes 10 kHz at 44.1k");
    check (gainAt (44100, loopsab::kFilterTilt, 0.5f, 10000) > -0.1, "Tone at centre is flat at 10 kHz");
    check (gainAt (44100, loopsab::kFilterTilt, 0.49f, 10000) > -1.5, "Tone just below centre has no jump");
    const double a = gainAt (44100, loopsab::kFilterLP, 0.8f, 8000), b = gainAt (96000, loopsab::kFilterLP, 0.8f, 8000);
    check (std::abs (a - b) < 1.0, "same cutoff at 44.1k and 96k");

    // Aliasing: 9 kHz into Drive. Harmonics above Nyquist must not fold to 9.9 kHz etc.
    for (int which : { 0, 1 })
    {
        loopsab::Oversampler4x os; loopsab::DriveShape d; loopsab::FoldShape f;
        d.set (1.0f, loopsab::kDriveDiode); f.set (0.6f, loopsab::kFoldSine);
        double s1 = 0, c1 = 0, total = 0; const long n = 44100;
        const double hz = 9001.0;
        double sAl = 0, cAl = 0; const double alias = 44100.0 - 3 * hz;   // where the 3rd harmonic lands
        for (long t = 0; t < n + 2000; ++t)
        {
            const float x = 0.5f * sine (hz, t, 44100);
            const float y = which == 0 ? os.process (x, d) : os.process (x, f);
            if (t < 2000) continue;
            const double w = juce::MathConstants<double>::twoPi / 44100.0 * (double) t;
            s1 += y * std::sin (w * hz);  c1 += y * std::cos (w * hz);
            sAl += y * std::sin (w * alias); cAl += y * std::cos (w * alias);
            total += y * y;
        }
        const double rel = dB ((sAl * sAl + cAl * cAl) / (s1 * s1 + c1 * c1));
        check (rel < -70.0, juce::String (which == 0 ? "Drive" : "Fold") + " aliasing is inaudible (" + juce::String (rel, 0) + " dB)");
    }
    loopsab::FoldShape tri; tri.set (1.0f, loopsab::kFoldTriangle);
    check (std::abs (tri (0.0f)) < 1e-6f, "Triangle fold keeps silence silent");
}

static void testBufferSafety()
{
    std::cout << "Capture buffer\n";
    Rig r; r.set ("mix", 1.0f); r.set ("lookback", 1); r.set ("rate", 5);
    float peak = 0.0f;
    r.run (48000 * 36, [] (long t) { return t < 48000 * 10 ? 0.5f : 0.0f; },
           [&] (long t, float l, float) { if (t > 48000 * 12) peak = juce::jmax (peak, std::abs (l)); });
    check (peak < 1.0e-4f, "fast slices never reach audio from 32 seconds ago");
}

static void testActs()
{
    std::cout << "Acts, MIDI and automation\n";
    // The open tab must not change what a pattern sounds like.
    for (int fx = 0; fx < 3; ++fx)
    {
        std::vector<float> out[2];
        for (int tab = 0; tab < 2; ++tab)
        {
            juce::Random noise (5);
            Rig r;
            auto& s = r.p->scenes[0];
            s.mix = 1.0f; s.drive = 0.8f; s.fxOnDryDrive = (fx == 1); s.smear = fx == 2 ? 0.8f : 0.0f;
            s.engineStage = 3; s.engineMix = 1.0f;
            r.p->setSeqOn (true);
            for (int i = 0; i < 16; ++i) r.p->setStepScene (i, i % 3 == 2 ? -1 : 0);
            r.p->setSelectedScene (tab); r.p->loadSceneToKnobs (tab);
            r.p->rng.setSeed (9);
            r.run (96000, [&] (long) { return 0.3f * (noise.nextFloat() * 2.0f - 1.0f); },
                   [&] (long, float l, float) { out[tab].push_back (l); });
        }
        // The output stage has its own noise, so compare loudness in short windows.
        double worst = 0.0;
        for (size_t w = 4800; w + 1200 < out[0].size(); w += 1200)
        {
            double e0 = 1e-9, e1 = 1e-9;
            for (size_t i = w; i < w + 1200; ++i) { e0 += out[0][i] * out[0][i]; e1 += out[1][i] * out[1][i]; }
            worst = juce::jmax (worst, std::abs (dB (e0 / e1)));
        }
        const char* names[] = { "plain", "DRIVE on whole stream", "SMEAR" };
        check (worst < 0.5, juce::String ("open tab does not affect the sound: ") + names[fx] + " (" + juce::String (worst, 2) + " dB)");
    }

    Rig r;
    r.p->scenes[2].mix = 0.9f; r.p->scenes[2].drive = 0.77f; r.p->scenes[2].divisionIdx = 4;
    r.midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 100);
    r.run (256, [] (long) { return 0.1f; });
    check (r.p->getSelectedScene() == 2, "note D1 selects Act C");
    check (std::abs (r.p->paramsForSelected().drive - 0.77f) < 1e-5f, "its settings apply at once, before the knobs move");
    r.p->timerCallback();
    check (std::abs (r.get ("drive") - 0.77f) < 1e-3f && r.get ("act") == 2.0f, "the knobs and the host follow");
    r.midi.addEvent (juce::MidiMessage::noteOff (1, 38), 0);
    r.midi.addEvent (juce::MidiMessage::programChange (1, 6), 10);
    r.run (256, [] (long) { return 0.1f; });
    check (r.p->getSelectedScene() == 6, "program change 7 selects Act G");
    r.p->timerCallback();
    r.set ("act", 1);
    check (r.p->getSelectedScene() == 1, "automating Act switches it");
    r.p->timerCallback();
    check (std::abs (r.p->scenes[2].drive - 0.77f) < 1e-5f, "switching never overwrites another Act");
    r.set ("seqon", 1); check (r.p->isSeqOn(), "Sequencer On can be automated");
    r.set ("bypass", 1); check (r.p->isMasterBypassed(), "Bypass can be automated");
    check (r.p->getBypassParameter() != nullptr, "the host sees the bypass parameter");

    // Holding a key over an empty pattern plays that Act; letting go stops it.
    Rig h; h.p->setSeqOn (true); h.p->clearAllSteps();
    h.p->scenes[3].mix = 1.0f; h.p->scenes[3].chance = 1.0f;
    h.run (24000, [] (long) { return 0.1f; });
    const auto before = h.p->fireCounter;
    h.midi.addEvent (juce::MidiMessage::noteOn (1, 39, (juce::uint8) 90), 0);
    h.run (24000, [] (long) { return 0.1f; });
    const auto during = h.p->fireCounter;
    h.midi.addEvent (juce::MidiMessage::noteOff (1, 39), 0);
    h.run (24000, [] (long) { return 0.1f; });
    check (before == 0 && during >= 4 && h.p->fireCounter - during <= 1, "a held key plays its Act over the pattern");
}

static void testOnsets()
{
    std::cout << "Slicing on hits\n";
    juce::Random noise (2);
    Rig r; r.set ("mix", 1.0f); r.set ("division", 4); r.set ("lookback", 5);
    r.p->scenes[0].lookbackBehaviour = loopsab::kLookbackTransient;
    // Hits played 25 ms late against the grid, over a soft bass.
    const long late = 1200;
    auto in = [&] (long t)
    {
        const long q = (t + 12000 - late) % 12000;
        return 0.15f * sine (55, t, 48000) + 0.6f * std::exp (-(float) q / 700.0f) * (noise.nextFloat() * 2.0f - 1.0f);
    };
    int hits = 0, good = 0; long long fires = 0;
    juce::AudioBuffer<float> b (2, 1);
    r.bs = 1;
    r.run (48000 * 4, in, [&] (long t, float, float)
    {
        if (r.p->fireCounter == fires) return;
        fires = r.p->fireCounter;
        if (t < 60000) return;
        const double age = std::fmod ((double) r.p->writePos - r.p->voice.sliceBasePos + r.p->circularBufferSize, (double) r.p->circularBufferSize);
        const long start = t - (long) age;                       // time of the first sample of the slice
        const long offset = ((start - late) % 12000 + 12000) % 12000;
        ++hits;
        if (offset > 12000 - 240 || offset < 24) ++good;          // at most 5 ms before the hit
    });
    check (hits > 10 && good == hits, "slices start just before each hit (" + juce::String (good) + " of " + juce::String (hits) + ")");
    check (r.p->onsets.getCount() < 20 && r.p->onsets.getCount() > 12, "one detection per hit (" + juce::String (r.p->onsets.getCount()) + " for 16)");
}

static void testRobustness()
{
    std::cout << "Robustness\n";
    for (int fx = 0; fx < 3; ++fx)
    {
        Rig r; auto& s = r.p->scenes[0];
        s.fxOnDryTone = (fx == 1); r.set ("tone", 0.3f); r.set ("mix", 1.0f); r.set ("smear", fx == 2 ? 0.9f : 0.0f);
        double e = 0;
        r.run (96000, [] (long t) { return t == 30000 ? std::nanf ("") : t == 31000 ? INFINITY : 0.3f * sine (200, t, 48000); },
               [&] (long t, float l, float) { if (! std::isfinite (l)) ++failures; if (t > 60000) e += l * l; });
        check (e > 1.0, juce::String ("recovers from NaN and infinity, variant ") + juce::String (fx));
    }

    // Every division, lookback, rate, mode at random, with odd block sizes.
    juce::Random rnd (12);
    bool finite = true; float peak = 0.0f;
    for (int k = 0; k < 24; ++k)
    {
        Rig r (k % 3 == 0 ? 44100.0 : k % 3 == 1 ? 48000.0 : 96000.0, 17 + rnd.nextInt (500));
        r.p->setEngineVersion (1 + k % 2);
        r.p->randomizeEverything();
        for (auto& s : r.p->scenes)
        {
            s.stretch = rnd.nextFloat(); s.stretchMode = rnd.nextInt (4); s.shimmer = rnd.nextFloat(); s.shimmerOctave = rnd.nextInt (6);
            s.filterMode = rnd.nextInt (4); s.res = 0.98f; s.fxOnDryTone = rnd.nextBool(); s.fxOnDryFold = rnd.nextBool();
            s.lookbackBehaviour = rnd.nextInt (4); s.feedback = 0.9f; s.smearCharacter = rnd.nextInt (3); s.engineStage = rnd.nextInt (11); s.engineMix = 1.0f;
        }
        r.p->setSeqOn (k % 4 != 0);
        if (k % 5 == 0) r.set ("freeze", 1);
        r.ph.bpm = 60 + rnd.nextInt (160);
        r.run (60000, kick, [&] (long, float l, float rr) { finite = finite && std::isfinite (l) && std::isfinite (rr); peak = juce::jmax (peak, std::abs (l)); });
        finite = finite && r.p->nonFiniteResets.load() == 0;
    }
    check (finite, "random settings never produce NaN");
    check (peak < 4.0f, "random settings stay bounded (peak " + juce::String (peak, 2) + ")");
}

static void testUndo()
{
    std::cout << "Undo\n";
    Rig r;
    auto tick = [&] (bool user) { r.p->updateUndo (user, true); };
    tick (false);
    check (! r.p->canUndo(), "nothing to undo at first");

    r.set ("drive", 0.5f); tick (true);
    r.set ("drive", 0.8f); tick (true);
    r.p->setSelectedScene (2); r.p->loadSceneToKnobs (2); tick (true);
    r.p->setStepScene (3, 2); r.p->setStepLock (3, 0, 5.0f); tick (true);
    check (r.p->undoSteps.size() == 3, "three edits make three steps, opening an Act makes none");

    r.p->undo();
    check (r.p->getStepScene (3) == -1 && std::isnan (r.p->getStepLock (3, 0)), "step and p-lock undone");
    r.p->undo();
    check (std::abs (r.get ("drive") - 0.5f) < 1e-3f && r.p->getSelectedScene() == 0, "knob undone, in the Act it belongs to");
    r.p->undo();
    check (r.get ("drive") < 1e-3f && ! r.p->canUndo(), "back to the start");
    r.p->redo(); r.p->redo(); r.p->redo();
    check (r.p->getStepScene (3) == 2 && std::abs (r.p->scenes[0].drive - 0.8f) < 1e-3f && ! r.p->canRedo(), "redo goes all the way forward");

    r.set ("tone", 0.2f); tick (false);
    check (r.p->undoSteps.size() == 3, "host automation makes no steps");
    r.p->undoCheckpoint(); r.p->randomizeEverything(); r.p->undo();
    check (std::abs (r.p->scenes[2].tone - 0.2f) < 1e-3f && r.p->getStepScene (3) == 2, "Randomise EVERYTHING can be undone");
    r.set ("fold", 0.3f); tick (true);
    check (! r.p->canRedo(), "a new edit drops the redo steps");

    juce::MemoryBlock mb;
    r.p->getStateInformation (mb);
    r.p->setStateInformation (mb.getData(), (int) mb.getSize());
    tick (false);
    check (! r.p->canUndo(), "loading a session clears the history");
}

// Two bars of drums and bass, about as loud as a loop off a sample pack.
static std::vector<float> makeLoop()
{
    std::vector<float> v (96000);
    juce::Random r (3);
    auto hit = [&] (double beat, double gain, double decaySec, auto tone)
    {
        const long at = (long) (beat * 12000);              // 16ths at 120 bpm are 6000 samples
        for (long i = 0; i < (long) (decaySec * 48000 * 5) && at + i < 96000; ++i)
            v[(size_t) (at + i)] += (float) (gain * std::exp (-i / (decaySec * 48000)) * tone (i / 48000.0));
    };
    auto kickTone  = [] (double s) { return std::sin (2 * 3.14159 * (50 * s + 4.0 * (1 - std::exp (-s * 30)))); };
    auto snareTone = [&] (double s) { return 0.6 * (r.nextFloat() * 2 - 1) + 0.5 * std::sin (2 * 3.14159 * 190 * s); };
    auto hatTone   = [&, z = 0.0f] (double) mutable { const float x = r.nextFloat() * 2 - 1, y = x - z; z = x; return (double) y; };
    for (int bar = 0; bar < 2; ++bar)
    {
        const double o = bar * 4.0;
        for (double b : { 0.0, 1.25, 2.5 })                        hit (o + b, 0.75, 0.09, kickTone);
        for (double b : { 1.0, 3.0, 3.75 })                        hit (o + b, b > 3.5 ? 0.3 : 0.6, 0.06, snareTone);
        for (int k = 0; k < 8; ++k)                                hit (o + k * 0.5, k % 2 ? 0.16 : 0.1, 0.02, hatTone);
        const double notes[] = { 55.0, 55.0, 65.4, 49.0 };
        for (int k = 0; k < 4; ++k)
            hit (o + k + 0.5, 0.22, 0.12, [f = notes[k]] (double s) { return std::sin (2 * 3.14159 * f * s) + 0.4 * std::sin (4 * 3.14159 * f * s); });
    }
    for (auto& x : v) x = juce::jlimit (-0.98f, 0.98f, x);
    return v;
}

// Loudness of a preset against the loop it plays on, in dB.
static double presetLevel (int preset, float trimDb, float* peak = nullptr)
{
    static const auto loop = makeLoop();
    Rig r;
    r.p->applyActPreset (0, preset);
    r.p->scenes[0].trimDb = trimDb;
    r.p->loadSceneToKnobs (0);
    double in = 0, out = 0;
    r.run (48000 * 10, [&] (long t) { return loop[(size_t) (t % 96000)]; }, [&] (long t, float l, float rr)
    {
        if (t < 96000) return;
        const double d = loop[(size_t) (t % 96000)];
        in += 2 * d * d; out += l * l + rr * rr;
        if (peak != nullptr) *peak = juce::jmax (*peak, std::abs (l), std::abs (rr));
    });
    return dB (out / in);
}

static bool isSilentPreset (int i) { return juce::String (P::getActPreset (i).name).startsWith ("Cage"); }

// Prints a fresh kPresetTrimDb table. Not a check. Takes a couple of minutes;
// "levels 0 24" does only presets 0 to 23, to run parts side by side.
static void printLevels (int from, int to)
{
    for (int i = from; i < juce::jmin (to, P::getNumActPresets()); ++i)
    {
        const auto& p = P::getActPreset (i);
        float trim = 0.0f;
        const double before = presetLevel (i, 0.0f);
        if (! isSilentPreset (i))
            for (int pass = 0; pass < 5; ++pass)
                trim = (float) juce::jlimit (-12.0, 6.0, trim - presetLevel (i, trim));
        std::cout << "        " << juce::String (std::round (trim * 2.0f) / 2.0f, 1).paddedLeft (' ', 5) << "f,   // "
                  << p.category << " / " << p.name << " (" << juce::String (before, 1) << " dB before)" << std::endl;
    }
}

static void testPresets()
{
    std::cout << "Presets\n";
    check (std::size_t (P::getNumActPresets()) == P::kNumPresetTrims, "every preset has a level match");
    juce::StringArray names, off, loud;
    for (int i = 0; i < P::getNumActPresets(); ++i)
    {
        names.addIfNotAlreadyThere (P::getActPreset (i).name);
        if (isSilentPreset (i)) continue;
        float peak = 0.0f;
        const double level = presetLevel (i, P::getActPreset (i).trimDb, &peak);
        if (level > 2.0 || level < -4.0) off.add (juce::String (P::getActPreset (i).name) + " " + juce::String (level, 1));
        if (peak > 1.0f)            loud.add (juce::String (P::getActPreset (i).name) + " " + juce::String (peak, 2));
    }
    check (names.size() == P::getNumActPresets(), juce::String (names.size()) + " presets, no two with the same name");
    check (off.isEmpty(), "none jumps out: all between -4 and +2 dB of the loop they play on. " + off.joinIntoString (", "));
    check (loud.isEmpty(), "none goes over 0 dBFS. " + loud.joinIntoString (", "));

    for (int i = 0; i < P::getNumSetups(); ++i)
    {
        Rig r;
        r.p->applySetup (i);
        int stamped = 0; juce::String silent;
        for (int s = 0; s < r.p->getSeqLength(); ++s)
        {
            const int act = r.p->getStepScene (s);
            if (act < 0) continue;
            ++stamped;
            Rig one; one.p->applySetup (i); one.p->clearAllSteps(); one.p->setSeqLength (r.p->getSeqLength());
            one.p->setStepScene (s, act); one.p->scenes[act].chance = 1.0f;
            one.run (6000L * r.p->getSeqLength() - 512, [] (long) { return 0.1f; });
            if (one.p->fireCounter == 0) silent << " " << (s + 1);
        }
        check (stamped > 3 && silent.isEmpty() && r.p->getSeqLength() % 16 == 0,
               P::getSetupName (i) + ": " + juce::String (stamped) + " steps, all play." + silent);
    }
}

static void testBypassAndLookahead()
{
    std::cout << "Bypass and lookahead\n";
    Rig r; r.set ("mix", 1.0f); r.set ("division", 5);
    float jump = 0.0f, last = 0.0f, err = 0.0f;
    auto in = [] (long t) { return 0.5f * sine (100, t, 48000); };
    auto out = [&] (long t, float l, float) { if (t > 0) jump = juce::jmax (jump, std::abs (l - last)); last = l; };
    r.run (48128, in, out);
    r.p->setMasterBypass (true);
    long off = 48128;
    r.run (24064, [&] (long t) { return in (t + off); }, [&] (long t, float l, float x) { out (1, l, x); if (t > 1000) err = juce::jmax (err, std::abs (l - in (t + off))); });
    off += 24064;
    r.p->setMasterBypass (false);
    r.run (24064, [&] (long t) { return in (t + off); }, [&] (long, float l, float x) { out (1, l, x); });
    check (err == 0.0f, "bypass passes audio untouched");
    check (jump < 0.03f, "bypass switches without a click (" + juce::String (jump, 3) + ")");

    // Change lookahead from another thread while audio runs.
    Rig q; std::atomic<bool> stop { false };
    std::thread ui ([&] { int k = 0; while (! stop) { q.p->lookaheadSamples.store ((k++ % 50) * 900); juce::Thread::sleep (1); } });
    bool ok = true;
    q.run (48000 * 5, in, [&] (long, float l, float) { ok = ok && std::isfinite (l) && std::abs (l) < 1.5f; });
    stop = true; ui.join();
    check (ok, "lookahead can change while playing");
}

static void testCost()
{
    std::cout << "Cost\n";
    for (int cfg = 0; cfg < 3; ++cfg)
    {
        Rig r (48000, 128);
        if (cfg == 1)
        {
            r.p->setSeqOn (true);
            for (int i = 0; i < 16; ++i) r.p->setStepScene (i, i % 8);
            for (auto& s : r.p->scenes) { s.drive = s.fold = s.ringMod = s.tape = s.stretch = s.shimmer = s.smear = 0.5f; s.tone = 0.7f; s.filterMode = 1; s.engineStage = 3; s.engineMix = 1.0f; }
        }
        if (cfg == 2) r.p->setMasterBypass (true);
        r.run (12800, kick);
        numAllocs = 0; countAllocs = true;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        r.run (48000 * 4, kick);
        const double load = (juce::Time::getMillisecondCounterHiRes() - t0) / 40.0;
        countAllocs = false;
        const long allocs = numAllocs;
        const char* names[] = { "default", "sequenced, everything on", "bypassed" };
        check (allocs <= 4, juce::String (names[cfg]) + ": no allocation while playing (" + juce::String (allocs) + "), " + juce::String (load, 2) + "% of one core");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 1 && juce::String (argv[1]) == "levels") 
    {
        printLevels (argc > 2 ? std::atoi (argv[2]) : 0, argc > 3 ? std::atoi (argv[3]) : 1000);
        return 0;
    }
    struct { const char* name; void (*fn)(); } tests[] = {
        { "state", testState }, { "edges", testSliceEdges }, { "transparency", testTransparency },
        { "filter", testFilterAndShapers }, { "buffer", testBufferSafety }, { "acts", testActs },
        { "onsets", testOnsets }, { "robustness", testRobustness }, { "bypass", testBypassAndLookahead }, { "undo", testUndo }, { "presets", testPresets },
        { "cost", testCost } };
    for (auto& t : tests)
        if (argc < 2 || juce::String (argv[1]) == t.name)
            t.fn();
    std::cout << (failures == 0 ? "All passed\n" : juce::String (failures) + " failed\n");
    return failures == 0 ? 0 : 1;
}
