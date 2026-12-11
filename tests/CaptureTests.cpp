// DJS Listener and DJS Local Bridge: transparency, real-time safety, sample-exact alignment, every state of a capture.
//   arch_capture_tests [--snapshot <dir>]
#include "PluginEditor.h"
#include "Bridge.h"
#include <iostream>
#include <new>
#include <thread>
#include <unistd.h>

static thread_local bool watching = false;
static thread_local int allocations = 0;
void* operator new (size_t n) { if (watching) ++allocations; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { if (watching) ++allocations; std::free (p); }
void operator delete (void* p, size_t) noexcept { if (watching) ++allocations; std::free (p); }

static int failures = 0, checks = 0;
static void expect (bool ok, const juce::String& what) { ++checks; if (! ok) { ++failures; std::cout << "  FAIL  " << what << "\n"; } }
static void fill (juce::AudioBuffer<float>& b, juce::Random& r) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, r.nextFloat() * 2.0f - 1.0f); }
static bool same (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) { for (int c = 0; c < a.getNumChannels(); ++c) if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0) return false; return true; }

struct FakeHead : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (playing); if (timeline) p.setTimeInSamples (samples); p.setBpm (122.0); return p; }
    juce::int64 samples = 0; bool playing = true, timeline = true;
};

/** What track t sounds like at a place of the timeline: no two places or tracks are alike. */
static float truth (int t, juce::int64 at) { juce::Random r (at * 64 + t); r.nextInt(); return r.nextFloat() * 1.8f - 0.9f; }

/** A DAW in this process: several tracks with the plugin, one transport, blocks at the speed of real time times five. */
struct FakeDaw
{
    struct T { ListenerProcessor p; FakeHead head; };
    std::vector<std::unique_ptr<T>> tracks; juce::int64 place = 0; int block = 512; double fs = 48000; juce::int64 silentUntil = 0;
    explicit FakeDaw (int n, double rate = 48000, int size = 512) : block (size), fs (rate) { for (int i = 0; i < n; ++i) { auto t = std::make_unique<T>(); juce::AudioProcessor::TrackProperties x; x.name = "Track " + juce::String (i); t->p.updateTrackProperties (x); t->p.setPlayHead (&t->head); t->p.setRateAndBufferSizeDetails (fs, block); t->p.prepareToPlay (fs, block); t->p.housekeeping(); tracks.push_back (std::move (t)); } }
    void housekeeping() { for (auto& t : tracks) t->p.housekeeping(); }
    void run (double seconds, bool playing, juce::int64 loopStart = -1, juce::int64 loopEnd = -1, bool timeline = true)
    {
        juce::int64 left = (juce::int64) (seconds * fs); juce::MidiBuffer m; int k = 0;
        while (left > 0)
        {
            int n = (int) juce::jmin<juce::int64> (block, left); if (loopEnd > 0 && place < loopEnd && place + n > loopEnd) n = (int) (loopEnd - place);
            for (size_t i = 0; i < tracks.size(); ++i)
            {
                auto& t = *tracks[i]; t.head.playing = playing; t.head.timeline = timeline; t.head.samples = place;
                juce::AudioBuffer<float> b (2, n); for (int j = 0; j < n; ++j) { const float v = playing && ! (i == 1 && place + j < silentUntil) ? truth ((int) i, place + j) : 0.0f; b.setSample (0, j, v); b.setSample (1, j, -v); }
                t.p.processBlock (b, m);
            }
            if (playing) { place += n; if (loopEnd > 0 && place >= loopEnd) place = loopStart; }
            left -= n; if (++k % 10 == 0) housekeeping();
            juce::Thread::sleep (juce::jmax (1, (int) (n / fs * 1000 / 5)));
        }
    }
};
static bool waitFor (arch::Bridge& b, arch::Bridge::State s, int ms, FakeDaw* d = nullptr) { for (int i = 0; i < ms / 20; ++i) { if (b.status().state == s) return true; if (d != nullptr) d->housekeeping(); juce::Thread::sleep (20); } return false; }
static juce::AudioBuffer<float> read (const juce::File& f) { if (! f.existsAsFile()) return {}; juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatReader> r (w.createReaderFor (f.createInputStream().release(), true)); if (r == nullptr) return {}; juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); return b; }

static int hostProcess (int seconds)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::VST3PluginFormat format; juce::OwnedArray<juce::PluginDescription> found; format.findAllTypesForFile (found, juce::File (LISTENER_VST3).getFullPathName());
    if (found.isEmpty()) { std::cerr << "not found\n"; return 4; }
    juce::AudioPluginFormatManager manager; juce::addDefaultFormatsToManager (manager); juce::String error; auto plugin = manager.createPluginInstance (*found[0], 48000, 512, error); if (plugin == nullptr) { std::cerr << error << "\n"; return 5; }
    juce::AudioProcessor::TrackProperties track; track.name = juce::String ("From the host"); plugin->updateTrackProperties (track); FakeHead head; plugin->setPlayHead (&head);
    plugin->prepareToPlay (48000, 512); juce::Random random (1); bool identical = plugin->getLatencySamples() == 0; const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) seconds * 1000;
    while (juce::Time::getMillisecondCounter() < end) { juce::AudioBuffer<float> b (2, 512); fill (b, random); const juce::AudioBuffer<float> copy (b); juce::MidiBuffer m; plugin->processBlock (b, m); head.samples += 512; identical = identical && same (b, copy); juce::MessageManager::getInstance()->runDispatchLoopUntil (8); }
    plugin->releaseResources(); return identical ? 0 : 6;
}

static void plugin()
{
    juce::Random random (3); archlink::Registrar reg; reg.poll (archlink::AppState::armed);
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int block : { 1, 32, 441, 512, 4096, 16384 }) for (int channels : { 1, 2 })
    {
        ListenerProcessor p; juce::AudioProcessor::BusesLayout l; const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); l.inputBuses.add (set); l.outputBuses.add (set); bool ok = p.setBusesLayout (l);
        p.setRateAndBufferSizeDetails (fs, block); p.prepareToPlay (fs, block); p.housekeeping(); archlink::Reader r; ok = ok && r.open (reg.registry(), reg.poll (archlink::AppState::armed).at (0)); p.housekeeping(); ok = ok && p.isSending();
        for (int k = 0; k < 4; ++k) { juce::AudioBuffer<float> b (channels, block); fill (b, random); const juce::AudioBuffer<float> copy (b); juce::MidiBuffer m; p.processBlock (b, m); ok = ok && same (b, copy); }
        expect (ok && p.getLatencySamples() == 0, "bit-transparent while sending: " + juce::String (fs) + " Hz, " + juce::String (block) + ", " + juce::String (channels));
    }
    {
        ListenerProcessor p; FakeHead head; p.setPlayHead (&head); p.prepareToPlay (48000, 512); p.housekeeping(); archlink::Reader r; r.open (reg.registry(), reg.poll (archlink::AppState::armed).at (0)); p.housekeeping();
        juce::AudioBuffer<float> b (2, 512); fill (b, random); juce::MidiBuffer m;
        allocations = 0; watching = true; for (int k = 0; k < 3000; ++k) { head.samples += 512; p.processBlock (b, m); } watching = false;
        expect (allocations == 0, "no memory on the audio thread, also when nobody reads");
        archlink::BlockInfo i; std::vector<float> x, y; while (r.next (i, x, y)) {} expect (r.lost() > 0, "what was overwritten is counted");
        head.samples = 12345; p.processBlock (b, m); expect (r.next (i, x, y) && i.timeline == 12345 && i.frames == 512 && std::memcmp (x.data(), b.getReadPointer (0), 2048) == 0 && std::memcmp (y.data(), b.getReadPointer (1), 2048) == 0 && r.tempo() == 122.0, "audio and place arrive exactly");
        p.setNonRealtime (true); p.processBlock (b, m); expect (! r.next (i, x, y), "an offline render is not sent");
        juce::MemoryBlock state; p.setTypedName ("Bass"); p.getStateInformation (state); ListenerProcessor q; q.setStateInformation (state.getData(), (int) state.getSize()); expect (q.typedName() == "Bass" && q.identity() == p.identity(), "the name is saved");
        q.prepareToPlay (48000, 512); q.housekeeping(); expect (q.identity() != p.identity(), "a copied track is a track of its own"); ListenerProcessor z; z.setStateInformation ("junk", 4); expect (z.typedName().isEmpty(), "a broken state is ignored");
    }
}

static void capture()
{
    using S = arch::Bridge::State; const auto dir = juce::File::createTempFile ("capture"); dir.createDirectory();
    for (auto [fs, block] : { std::pair { 48000.0, 512 }, { 44100.0, 137 }, { 96000.0, 1024 } })
    {
        const auto what = " (" + juce::String (fs) + ", " + juce::String (block) + ")"; arch::Bridge b;
        { juce::String none = b.arm (dir); expect (none.isNotEmpty() && b.status().state == S::idle, "without plugins nothing is armed"); }
        FakeDaw d (3, fs, block); d.place = 777; d.silentUntil = 777 + (juce::int64) fs;
        for (int i = 0; i < 50 && b.status().tracks.size() < 3; ++i) { d.housekeeping(); juce::Thread::sleep (20); }
        expect (b.status().tracks.size() == 3, "three tracks are seen" + what); expect (b.arm (dir).isEmpty() && waitFor (b, S::armed, 1500, &d), "armed" + what);
        d.run (2, false); expect (b.status().state == S::armed, "a DAW that does not play is not recorded" + what);
        d.run (5, true); expect (b.status().state == S::recording, "playing starts the recording" + what);
        d.run (1.5, false); expect (b.status().state == S::paused || b.status().state == S::recording, "a short stop is a pause" + what + arch::Bridge::stateName (b.status().state));
        d.run (2, true); expect (b.status().state == S::recording, "and goes on" + what); d.run (1, false);
        expect (waitFor (b, S::imported, 4000, &d), "a stop ends it" + what); const auto s = b.status();
        expect (s.tracks.size() == 3 && s.rate == fs && s.tempo == 122.0, "three files" + what);
        for (int t = 0; t < (int) s.tracks.size(); ++t)
        {
            const auto a = read (s.tracks[(size_t) t].file); const int n = a.getNumSamples(); expect (std::abs (n - 7 * fs) < fs * 0.05, "the whole performance: " + juce::String (n / fs, 2) + " s" + what);
            int wrong = 0; for (int i = 0; i < n; ++i) { const float v = t == 1 && 777 + i < d.silentUntil ? 0.0f : truth (t, 777 + i); if (a.getSample (0, i) != v || a.getSample (1, i) != -v) ++wrong; } expect (wrong == 0, "track " + juce::String (t) + " is in place to the sample, " + juce::String (wrong) + " wrong" + what);
        }
        b.reset(); expect (waitFor (b, S::idle, 1000, &d) && b.status().tracks.size() == 3, "ready again, with its tracks" + what);
        // a loop in the DAW is recorded once
        expect (b.arm (dir).isEmpty() && waitFor (b, S::armed, 1500, &d), "armed again" + what); d.run (0.5, false); d.place = 0; d.silentUntil = 0; const auto len = (juce::int64) (fs * 2); d.run (5, true, 0, len); d.run (1, false); expect (waitFor (b, S::imported, 4000, &d), "a loop ends too" + what);
        for (int t = 0; t < (int) b.status().tracks.size(); ++t) { const auto a = read (b.status().tracks[(size_t) t].file); int wrong = 0; for (int i = 0; i < a.getNumSamples(); ++i) wrong += a.getSample (0, i) != truth (t, i); expect (a.getNumSamples() == (int) len && wrong == 0, "one pass of the loop, exactly: " + juce::String (a.getNumSamples()) + ", " + juce::String (wrong) + " wrong" + what); }
        b.reset(); waitFor (b, S::idle, 1000, &d);
        if (fs != 48000.0) continue;
        // cancelled, stopped by hand, the DAW closes
        b.arm (dir); waitFor (b, S::armed, 1500, &d); d.run (0.5, false); d.run (2, true); const int before = dir.getNumberOfChildFiles (juce::File::findFiles, "*.wav"); juce::ignoreUnused (before); b.cancel(); expect (waitFor (b, S::idle, 1500, &d), "a cancelled capture leaves nothing");
        b.arm (dir); waitFor (b, S::armed, 1500, &d); b.stop(); expect (waitFor (b, S::idle, 1500, &d), "stopping before anything played goes back");
        b.arm (dir); waitFor (b, S::armed, 1500, &d); d.run (0.5, false); d.run (3, true); b.stop(); expect (waitFor (b, S::imported, 2000, &d) && b.status().seconds > 2, "stopped from the app"); b.reset(); waitFor (b, S::idle, 1000, &d); d.run (0.3, false);
        b.arm (dir); waitFor (b, S::armed, 1500, &d); d.run (0.5, false); d.run (3, true, -1, -1, false); d.run (1, false); expect (waitFor (b, S::imported, 4000, &d), "a host without a timeline"); { int n = 0; for (auto& t : b.status().tracks) { const auto a = read (t.file); n = juce::jmax (n, a.getNumSamples()); } expect (std::abs (n - fs * 3) < fs * 0.2, "is recorded as it comes: " + juce::String (n / fs)); } b.reset(); waitFor (b, S::idle, 1000, &d);
        b.arm (dir); waitFor (b, S::armed, 1500, &d); d.run (0.5, false); d.run (3, true); d.tracks.clear(); expect (waitFor (b, S::imported, 4000), "a DAW that is closed while recording: what arrived is kept"); expect (b.status().message.contains ("closed") && b.status().seconds > 2, b.status().message);
    }
    {   // many tracks at once
        arch::Bridge b; FakeDaw d (24); for (int i = 0; i < 60 && b.status().tracks.size() < 24; ++i) { d.housekeeping(); juce::Thread::sleep (20); } expect (b.status().tracks.size() == 24, "24 tracks"); b.arm (dir); waitFor (b, S::armed, 2000, &d); d.run (0.5, false); d.run (2, true); d.run (1, false); expect (waitFor (b, S::imported, 6000, &d), "are recorded");
        int wrong = 0, t = 0; for (auto& x : b.status().tracks) { const auto a = read (x.file); for (int i = 0; i < a.getNumSamples(); ++i) wrong += a.getSample (0, i) != truth (t, i); ++t; } expect (wrong == 0, "all in place: " + juce::String (wrong) + " wrong");
    }
    dir.deleteRecursively();
    // the built plugin, in a host of its own
    {
        arch::Bridge b; juce::ChildProcess host; host.start (juce::StringArray { juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName(), "--host", "7" });
        for (int i = 0; i < 200 && b.status().tracks.empty(); ++i) juce::Thread::sleep (20); juce::Thread::sleep (500);
        expect (b.status().tracks.size() == 1 && b.status().tracks[0].name == "From the host", "the built VST3 in another process appears, with its track's name"); const auto d2 = juce::File::createTempFile ("capture"); d2.createDirectory();
        expect (b.arm (d2).isEmpty() && waitFor (b, S::recording, 4000), "and is recorded"); host.waitForProcessToFinish (15000); expect (host.getExitCode() == 0, "output identical to input: " + juce::String (host.getExitCode()) + host.readAllProcessOutput()); expect (waitFor (b, S::imported, 4000) && b.status().seconds > 1, "and kept when the host quits: " + b.status().message); d2.deleteRecursively();
    }
}

int main (int argc, char** argv)
{
    if (argc >= 3 && juce::String (argv[1]) == "--host") return hostProcess (juce::String (argv[2]).getIntValue());
    juce::ScopedJuceInitialiser_GUI gui; if (std::getenv ("DJS_ARCH_LINK_TEST") == nullptr) setenv ("DJS_ARCH_LINK_TEST", ("p" + std::to_string (getpid() % 10000)).c_str(), 1);
    plugin(); capture();
    if (const juce::StringArray args (argv + 1, argc - 1); args.contains ("--snapshot"))
    {
        const juce::File dir (args[args.indexOf ("--snapshot") + 1]); arch::Bridge b; FakeDaw d (4); auto& p = d.tracks[0]->p; p.setTypedName ("Bass");
        const auto shot = [&] (const char* file) { d.housekeeping(); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); for (int i = 0; i < 3; ++i) { d.run (0.1, b.status().state != arch::Bridge::State::armed); dynamic_cast<ListenerEditor&> (*e).tick(); } juce::FileOutputStream out (dir.getChildFile (file)); out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f), out); };
        juce::Thread::sleep (600); shot ("listener-ready.png"); b.arm (juce::File::createTempFile ("x")); waitFor (b, arch::Bridge::State::armed, 1500, &d); shot ("listener-armed.png"); d.run (3, true); juce::Thread::sleep (400); d.housekeeping(); shot ("listener-recording.png"); b.cancel(); juce::Thread::sleep (300);
    }
    archlink::Segment::remove (archlink::registryName());
    std::cout << checks - failures << " / " << checks << (failures == 0 ? " capture checks passed\n" : " capture checks, FAILED\n");
    return failures == 0 ? 0 : 1;
}
