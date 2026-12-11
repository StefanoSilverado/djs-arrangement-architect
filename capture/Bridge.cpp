#include "Bridge.h"

namespace arch
{
    using S = Bridge::State;
    const char* Bridge::stateName (State s) { static const char* n[] { "Idle", "Armed", "Recording", "Paused", "Finalizing", "Imported", "Failed" }; return n[(int) s]; }

    Bridge::Bridge() : juce::Thread ("DJS Local Bridge") { startThread (juce::Thread::Priority::high); }
    Bridge::~Bridge() { signalThreadShouldExit(); notify(); stopThread (8000); }

    Bridge::Status Bridge::status() const { const juce::ScopedLock sl (lock); return now; }
    void Bridge::set (State s, const juce::String& message) { { const juce::ScopedLock sl (lock); now.state = s; now.message = message; } if (onChange) onChange(); }
    juce::String Bridge::arm (const juce::File& f)
    {
        const auto s = status();
        if (s.state == S::armed || s.state == S::recording || s.state == S::paused || s.state == S::finalizing) return "A capture is already going on";
        if (s.tracks.empty()) return "No DJS Listener was found. Put it on the tracks you want, in your DAW";
        if (f.getFullPathName().isEmpty() || (! f.isDirectory() && f.createDirectory().failed())) return "The folder for the recordings cannot be made";
        if (f.getBytesFreeOnVolume() < 500 * 1024 * 1024) return "Less than 500 MB are free on the disk";
        folder = f; wantStop = wantCancel = wantReset = false; wantArm = true; notify(); return {};
    }
    void Bridge::stop() { wantStop = true; notify(); }
    void Bridge::cancel() { wantCancel = true; notify(); }
    void Bridge::reset() { wantReset = true; notify(); }

    void Bridge::poll()
    {
        const auto s = status().state;
        const auto app = s == S::armed ? archlink::AppState::armed : s == S::recording || s == S::paused ? archlink::AppState::recording : archlink::AppState::idle;
        const auto list = registrar.poll (app);
        const juce::ScopedLock sl (lock);
        if (s == S::idle || s == S::imported || s == S::failed)
        {
            if (s != S::idle) return;      // the result stays on screen
            now.tracks.clear();
            for (auto& x : list) { Track t; t.name = juce::String::fromUTF8 (x.name.c_str()); t.identity = juce::String (x.identity); t.slot = x.slot; t.colour = x.colour; now.tracks.push_back (t); }
        }
    }

    void Bridge::run()
    {
        juce::uint32 lastPoll = 0;
        while (! threadShouldExit())
        {
            const auto time = juce::Time::getMillisecondCounter();
            if (lastPoll == 0 || time - lastPoll > 250) { poll(); lastPoll = time; }
            const auto state = status().state;
            if (wantReset.exchange (false) && (state == S::imported || state == S::failed)) { { const juce::ScopedLock sl (lock); now = {}; } poll(); if (onChange) onChange(); }
            if (wantArm.exchange (false))
            {
                lanes.clear(); origin = -1; firstSeen = stoppedAt = 0; startBeat = 0; rate = tempo = 0; session_ = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S");
                for (auto& x : registrar.poll (archlink::AppState::armed))
                {
                    auto l = std::make_unique<Lane>();
                    if (! l->reader.open (registrar.registry(), x)) continue;
                    l->track.name = juce::String::fromUTF8 (x.name.c_str()); l->track.identity = juce::String (x.identity); l->track.slot = x.slot; l->track.colour = x.colour;
                    lanes.push_back (std::move (l));
                }
                if (lanes.empty()) set (S::failed, "The plugins went away before the capture could start");
                else { { const juce::ScopedLock sl (lock); now.tracks.clear(); for (auto& l : lanes) now.tracks.push_back (l->track); now.seconds = 0; } set (S::armed, "Armed - waiting for audio. Press Play in your DAW"); poll(); }
            }
            const auto s = status().state;
            if (s == S::armed || s == S::recording || s == S::paused) { session(); wait (10); } else wait (60);
        }
        if (! lanes.empty()) { const auto s = status().state; if (s == S::recording || s == S::paused) finish(); }
    }

    bool Bridge::openFiles()
    {
        for (auto& l : lanes)
        {
            auto name = juce::File::createLegalFileName (l->track.name).trim().substring (0, 60); if (name.isEmpty()) name = "Track";
            l->file = folder.getChildFile (session_).getNonexistentChildFile (name, ".wav", false); l->file.getParentDirectory().createDirectory();
            std::unique_ptr<juce::OutputStream> stream (l->file.createOutputStream()); if (stream == nullptr) return false;
            juce::WavAudioFormat wav; l->writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            if (l->writer == nullptr) return false;
            l->track.file = l->file;
        }
        return true;
    }

    /** Audio goes where the DAW's timeline says: what arrives twice (a loop in the DAW) is kept once, what is missing is silence. */
    void Bridge::put (Lane& l, juce::int64 place, const std::vector<float>& left, const std::vector<float>& right)
    {
        int skip = 0; const int n = (int) left.size();
        if (place < l.written) skip = (int) juce::jmin<juce::int64> (n, l.written - place);
        if (skip >= n) return;
        place += skip;
        if (place > l.written)
        {
            if (place - l.written > (juce::int64) (rate * 1800)) return;      // a jump of half an hour is not a pause in the music
            std::vector<float> none (4096, 0.0f); const float* z[] { none.data(), none.data() };
            while (l.written < place) { const int k = (int) juce::jmin<juce::int64> (4096, place - l.written); if (! l.writer->writeFromFloatArrays (z, 2, k)) { set (S::failed, "The disk is full or cannot be written"); return; } l.written += k; }
        }
        const float* d[] { left.data() + skip, right.data() + skip };
        if (! l.writer->writeFromFloatArrays (d, 2, n - skip)) { set (S::failed, "The disk is full or cannot be written"); return; }
        l.written += n - skip;
    }

    void Bridge::session()
    {
        if (wantCancel.exchange (false))
        {
            for (auto& l : lanes) { l->reader.close(); l->writer = nullptr; if (l->file != juce::File()) l->file.deleteFile(); }
            if (folder.getChildFile (session_).isDirectory() && folder.getChildFile (session_).getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0) folder.getChildFile (session_).deleteFile();
            lanes.clear(); { const juce::ScopedLock sl (lock); now = {}; } poll(); set (S::idle); return;
        }
        const auto time = juce::Time::getMillisecondCounter();
        bool playing = false; int alive = 0;
        archlink::BlockInfo info; std::vector<float> left, right;
        for (auto& l : lanes)
        {
            if (l->reader.alive()) ++alive; else l->track.alive = false;
            for (int guard = 0; guard < 4000 && l->reader.next (info, left, right); ++guard)
            {
                if ((info.flags & archlink::playing) == 0) { l->freeRun = -1; continue; }
                playing = true;
                if (rate <= 0) { rate = l->reader.sampleRate(); tempo = l->reader.tempo(); bpb = l->reader.beatsPerBar(); }
                juce::int64 at = info.timeline;
                if ((info.flags & archlink::hasTimeline) == 0)      // a host without a timeline: the blocks in their order, from the same moment
                {
                    l->track.timeline = false;
                    if (l->freeRun < 0) l->freeRun = l->written + juce::jmax<juce::int64> (0, origin);
                    at = l->freeRun; l->freeRun += info.frames;
                }
                float top = 0; for (auto v : left) top = juce::jmax (top, std::abs (v)); for (auto v : right) top = juce::jmax (top, std::abs (v)); l->track.level = juce::jmax (top, l->track.level * 0.9f);
                if (status().state == S::armed)
                {
                    // the first moment any plugin saw is the start for all: a track that begins with silence stays in its place
                    if (firstSeen == 0) firstSeen = time;
                    if (origin < 0 || at < origin) { if (origin < 0 || origin - at < (juce::int64) (rate * 4)) { origin = at; startBeat = info.beat; } }
                    l->waiting.push_back ({ at, left, right });
                }
                else put (*l, at - origin, left, right);
            }
            l->track.lost = l->reader.lost(); l->track.frames = l->written; l->track.level *= 0.97f;
        }
        {
            const juce::ScopedLock sl (lock); now.tracks.clear(); juce::int64 longest = 0; for (auto& l : lanes) { now.tracks.push_back (l->track); longest = juce::jmax (longest, l->written); }
            now.rate = rate; now.tempo = tempo; now.startBeat = startBeat; now.beatsPerBar = bpb; now.seconds = rate > 0 ? longest / rate : 0;
        }
        const auto state = status().state;
        if (state == S::failed) { for (auto& l : lanes) { l->reader.close(); l->writer = nullptr; } lanes.clear(); return; }
        if (state == S::armed)
        {
            if (wantStop.exchange (false)) { wantCancel = true; return; }
            if (firstSeen != 0 && time - firstSeen > startWindow * 1000)
            {
                if (rate <= 0 || ! openFiles()) { set (S::failed, rate <= 0 ? "The DAW gives no sample rate" : "The recordings cannot be written in " + folder.getFullPathName()); for (auto& l : lanes) l->reader.close(); lanes.clear(); return; }
                for (auto& l : lanes) { for (auto& p : l->waiting) if (p.at >= origin) put (*l, p.at - origin, p.left, p.right); l->waiting.clear(); }
                set (S::recording, "Recording. Press Stop in your DAW when you have enough");
            }
            else if (alive == 0) { set (S::failed, "The DAW was closed, or the plugins were removed, before anything played"); lanes.clear(); }
            return;
        }
        if (playing)
        {
            stoppedAt = 0;
            if (state == S::paused) set (S::recording, "Recording. Press Stop in your DAW when you have enough");
            if (onChange && time % 100 < 12) onChange();
        }
        else if (stoppedAt == 0) stoppedAt = time;
        else if (state == S::recording && time - stoppedAt > 250) set (S::paused, "The DAW stopped");
        if (wantStop.exchange (false) || (stoppedAt != 0 && time - stoppedAt > resumeWindow * 1000) || alive == 0) finish();
    }

    void Bridge::finish()
    {
        const bool gone = std::none_of (lanes.begin(), lanes.end(), [] (auto& l) { return l->reader.alive(); });
        set (S::finalizing, "Finishing the files");
        juce::int64 longest = 0; juce::uint64 lost = 0; for (auto& l : lanes) { longest = juce::jmax (longest, l->written); lost += l->reader.lost(); l->reader.close(); }
        juce::StringArray bad; std::vector<Track> tracks;
        for (auto& l : lanes)
        {
            if (l->writer == nullptr) continue;
            std::vector<float> none (4096, 0.0f); const float* z[] { none.data(), none.data() };
            while (l->written < longest) { const int k = (int) juce::jmin<juce::int64> (4096, longest - l->written); if (! l->writer->writeFromFloatArrays (z, 2, k)) break; l->written += k; }      // all the same length
            l->writer = nullptr;
            juce::WavAudioFormat wav; std::unique_ptr<juce::AudioFormatReader> check (wav.createReaderFor (l->file.createInputStream().release(), true));
            if (check == nullptr || check->lengthInSamples != longest) bad.add (l->track.name);
            auto t = l->track; t.frames = longest; t.file = l->file; tracks.push_back (t);
        }
        lanes.clear();
        { const juce::ScopedLock sl (lock); now.tracks = tracks; now.seconds = rate > 0 ? longest / rate : 0; }
        if (longest < (juce::int64) (rate * 0.5)) { set (S::failed, "Less than half a second was recorded"); return; }
        juce::String m = juce::String ((int) tracks.size()) + (tracks.size() == 1 ? " track, " : " tracks, ") + juce::String (longest / rate, 1) + " seconds";
        if (gone) m << ". The DAW was closed while recording: what had arrived is kept"; if (lost > 0) m << ". Some audio was lost because the Mac was too busy: listen before using it"; if (! bad.isEmpty()) m << ". Incomplete: " << bad.joinIntoString (", ");
        set (S::imported, m);
    }
}
