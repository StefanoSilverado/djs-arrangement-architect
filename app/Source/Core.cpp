#include "Core.h"

namespace arch::app
{
    static juce::File home()
    {
        if (const auto own = juce::SystemStats::getEnvironmentVariable ("DJS_ARCH_HOME", {}); own.isNotEmpty()) return juce::File (own);
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/DJ Silverado Music/djs-arrangement-architect");
    }
    static juce::File musicFolder()
    {
        if (juce::SystemStats::getEnvironmentVariable ("DJS_ARCH_HOME", {}).isNotEmpty()) return home().getChildFile ("Music");
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("DJ Silverado Music/Arrangement Architect");
    }
    static juce::File recoveryFile() { return home().getChildFile ("recovery.json"); }

    int paintText (juce::Graphics* g, const juce::String& text, juce::Font font, juce::Colour colour, int x, int y, int width)
    {
        juce::AttributedString s; s.append (text, font, colour); s.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout l; l.createLayout (s, (float) width);
        if (g != nullptr) l.draw (*g, juce::Rectangle<float> ((float) x, (float) y, (float) width, l.getHeight() + 2));
        return (int) std::ceil (l.getHeight());
    }
    juce::Colour sourceColour (const Project& p, const juce::String& lane)
    {
        if (lane == "fx1") return DjsAnalysisStyle::series (10);
        if (lane == "fx2") return DjsAnalysisStyle::series (11);
        if (auto* s = p.source (lane)) return DjsAnalysisStyle::series ((int) s->role);
        return DjsAnalysisStyle::series (9);
    }
    juce::Colour sectionColour (SectionType t)
    {
        static const int map[] { 1, 1, 2, 4, 6, 5, 0, 0, 3, 1 };      // what belongs together looks alike: the ends, the drops
        return DjsAnalysisStyle::series (map[(int) t]);
    }

    // ---- the mixer: renders the last thing asked for, on its own thread -----------------------------
    class Workspace::Mixer : private juce::Thread
    {
    public:
        explicit Mixer (Workspace& w) : juce::Thread ("Mixer"), ws (w) { startThread (juce::Thread::Priority::normal); }
        ~Mixer() override { latest = -1; signalThreadShouldExit(); notify(); stopThread (20000); }
        void ask (int number, std::shared_ptr<Project> p, float trim) { { const juce::ScopedLock sl (lock); wanted = p; wantedNumber = number; wantedTrim = trim; latest = number; } notify(); }
    private:
        void run() override
        {
            while (! threadShouldExit())
            {
                std::shared_ptr<Project> p; int n = 0; float trim = 1;
                { const juce::ScopedLock sl (lock); p.swap (wanted); n = wantedNumber; trim = wantedTrim; }
                if (p == nullptr) { wait (-1); continue; }
                const Progress go = [this, n] (float) { return latest == n && ! threadShouldExit(); };
                const auto send = [this, n, token = std::weak_ptr<int> (ws.alive)] (MixPtr m, bool final) { juce::MessageManager::callAsync ([&w = ws, token, n, m, final] { if (! token.expired()) w.mixArrived (n, m, final); }); };
                const auto* a = p->arrangement(); if (a == nullptr) { send (nullptr, true); continue; }
                auto m = buildMix (*p, *a, ws.cache, go, [&] (MixPtr early) { send (early, false); }, trim);
                if (m == nullptr) continue;
                send (m, true);
                if (p->compare >= 0 && p->compare < (int) p->versions.size())
                {
                    auto o = buildMix (*p, p->versions[(size_t) p->compare], ws.otherCache, go);
                    if (o != nullptr) juce::MessageManager::callAsync ([&w = ws, token = std::weak_ptr<int> (ws.alive), n, o] { if (! token.expired()) w.compareArrived (n, o); });
                }
                else ws.otherCache.clear();
            }
        }
        Workspace& ws; juce::CriticalSection lock; std::shared_ptr<Project> wanted; int wantedNumber = 0; float wantedTrim = 1; std::atomic<int> latest { 0 };
    };

    // ---- Workspace ---------------------------------------------------------------------------------
    Workspace::Workspace()
    {
        home().createDirectory();
        settings = std::make_unique<juce::PropertiesFile> (home().getChildFile ("preferences.settings"), juce::PropertiesFile::Options());
        project = std::make_unique<Project>(); grid = settings->getDoubleValue ("grid", 4);
        AudioConfig c; c.output = settings->getValue ("output"); c.outputFirst = settings->getIntValue ("outputFirst"); c.rate = settings->getDoubleValue ("sampleRate"); c.buffer = settings->getIntValue ("buffer"); player.useConfig (c);
        mixer = std::make_unique<Mixer> (*this);
        startTimerHz (40);
    }
    Workspace::~Workspace()
    {
        stopTimer(); cancelled = true; if (job.joinable()) job.join();
        alive = nullptr; player.play (false); mixer = nullptr; settings->saveIfNeeded();
    }
    const Section* Workspace::section() const { if (auto* a = arrangement()) for (auto& s : a->sections) if (s.id == selectedSection) return &s; return nullptr; }

    void Workspace::timerCallback()
    {
        const auto pos = player.position(); const bool on = player.isPlaying();
        if (pos != lastPosition || on != lastPlaying) { lastPosition = pos; lastPlaying = on; listeners.call (&WorkspaceListener::playheadMoved); }
        if (jobRunning) listeners.call (&WorkspaceListener::statusChanged);
        const auto time = juce::Time::getMillisecondCounter();
        if (time - lastSlow < 250) return;
        lastSlow = time; player.tidy();
        if (auditioning.isNotEmpty() && ! on) audition ({});
        if (message.isNotEmpty() && time - messageAt > (messageIsError ? 12000u : 6000u)) tell ({});
        if (! jobRunning && bridge.status().state == Bridge::State::imported) importCapture();
        listeners.call (&WorkspaceListener::captureChanged);
        if (autosaveNeeded && ! isEmpty() && time - lastAutosave > 15000)
        {
            lastAutosave = time; autosaveNeeded = false;
            auto* o = new juce::DynamicObject(); juce::var v (o); o->setProperty ("savedAs", project->file.getFullPathName()); o->setProperty ("project", project->toVar());
            juce::TemporaryFile temp (recoveryFile()); if (temp.getFile().replaceWithText (juce::JSON::toString (v))) temp.overwriteTargetFileWithTemporary();
        }
    }

    void Workspace::startJob (const juce::String& title, std::function<bool (const Progress&, juce::String&)> work, std::function<void()> after)
    {
        if (jobRunning) return;
        if (job.joinable()) job.join();
        jobRunning = true; cancelled = false; value = 0; text = title;
        if (auditioning.isNotEmpty()) audition ({});
        job = std::thread ([this, work, after, token = std::weak_ptr<int> (alive)]
        {
            juce::String error; bool ok = false;
            try { ok = work ([this] (float v) { value = v; return ! cancelled; }, error); }
            catch (const std::bad_alloc&) { error = "There is not enough memory for this"; }
            catch (...) { error = "Something went wrong. Nothing was changed"; }
            juce::MessageManager::callAsync ([this, ok, error, after, token]
            {
                if (token.expired()) return;
                if (job.joinable()) job.join();
                jobRunning = false;
                if (ok) { if (after) after(); } else tell (error.isNotEmpty() ? error : "Cancelled", error.isNotEmpty());
                listeners.call (&WorkspaceListener::statusChanged);
            });
        });
        listeners.call (&WorkspaceListener::statusChanged);
    }

    // ---- hearing -----------------------------------------------------------------------------------
    void Workspace::rebuild() { ++mixWanted; mixer->ask (mixWanted, std::make_shared<Project> (*project), mix() != nullptr ? mix()->trim : 1.0f); }
    void Workspace::mixArrived (int number, MixPtr m, bool final)
    {
        if (number != mixWanted) return;
        if (final) mixDone = number;
        else if (m != nullptr && mix() != nullptr && mix()->frames == m->frames) { auto c = std::make_shared<Mix> (*m); c->energy = mix()->energy; c->loudness = mix()->loudness; m = c; }
        sounds.clear(); if (m != nullptr) for (auto& l : m->lanes) for (auto& c : l.clips) sounds[c.clip] = c.sound;
        player.setMix (0, m, project->rate); updateLoop();
        listeners.call (&WorkspaceListener::mixChanged);
    }
    void Workspace::compareArrived (int number, MixPtr m) { if (number == mixWanted) { player.setMix (1, m, project->rate); listeners.call (&WorkspaceListener::mixChanged); } }
    void Workspace::arrangementEdited()
    {
        std::erase_if (selection, [this] (auto& id) { return arrangement() == nullptr || arrangement()->clip (id) == nullptr; }); if (section() == nullptr) selectedSection = {};
        rebuild(); listeners.call (&WorkspaceListener::arrangementChanged); listeners.call (&WorkspaceListener::selectionChanged);
    }

    void Workspace::togglePlay()
    {
        if (player.isPlaying()) { player.play (false); return; }
        if (auditioning.isEmpty() && mix() == nullptr) return;
        if (const auto e = player.play (true); e.isNotEmpty()) tell (e, true);
    }
    void Workspace::stop() { if (auditioning.isNotEmpty()) return audition ({}); player.play (false); player.seek (loop && loopRange.getLength() > 0 ? (juce::int64) (loopRange.getStart() * project->framesPerBeat()) : 0); listeners.call (&WorkspaceListener::playheadMoved); }
    void Workspace::seekBeat (double b) { if (auditioning.isNotEmpty()) audition ({}); player.seek ((juce::int64) (juce::jmax (0.0, b) * project->framesPerBeat())); listeners.call (&WorkspaceListener::playheadMoved); }
    void Workspace::updateLoop() { const auto r = loopRange.isEmpty() ? juce::Range<double> (0, totalBeats()) : loopRange; const double f = project->framesPerBeat(); player.setLoop (loop && auditioning.isEmpty(), (juce::int64) (r.getStart() * f), (juce::int64) (r.getEnd() * f)); }
    void Workspace::setLoop (bool on) { loop = on; updateLoop(); listeners.call (&WorkspaceListener::selectionChanged); }
    void Workspace::setLoopRange (juce::Range<double> r) { loopRange = r; updateLoop(); listeners.call (&WorkspaceListener::selectionChanged); }
    void Workspace::hear (int s) { if (s == 1 && player.mix (1) == nullptr) return; player.select (s); listeners.call (&WorkspaceListener::selectionChanged); }
    void Workspace::saveAudio() { const auto& c = player.audio(); settings->setValue ("output", c.output); settings->setValue ("outputFirst", c.outputFirst); settings->setValue ("sampleRate", c.rate); settings->setValue ("buffer", c.buffer); settings->saveIfNeeded(); }

    void Workspace::audition (const juce::String& id)
    {
        const bool was = auditioning.isNotEmpty(); player.play (false);
        const auto* s = project->source (id);
        if (s == nullptr || s->audio == nullptr) { auditioning = {}; if (was) { player.select (0); player.setMix (2, nullptr, project->rate); player.seek (0); updateLoop(); } listeners.call (&WorkspaceListener::selectionChanged); return; }
        auto r = std::make_shared<Rendered>(); r->audio.makeCopyOf (s->audio->audio); r->frames = r->audio.getNumSamples(); r->low = r->high = { 0.0f };
        auto m = std::make_shared<Mix>(); m->frames = r->frames; LaneMix l; l.lane = id; l.gain = juce::Decibels::decibelsToGain (s->gainDb); PlayClip c; c.sound = r; l.clips.push_back (c); m->lanes.push_back (l);
        auditioning = id; updateLoop(); player.setMix (2, m, project->rate); player.select (2); player.seek (0);
        if (const auto e = player.play (true); e.isNotEmpty()) { tell (e, true); if (! player.isPlaying()) return audition ({}); }
        listeners.call (&WorkspaceListener::selectionChanged);
    }

    // ---- undo --------------------------------------------------------------------------------------
    void Workspace::remember (const juce::String& what, const juce::String& key)
    {
        const auto time = juce::Time::getMillisecondCounter(); touched();
        if (key.isNotEmpty() && key == lastKey && time - lastEdit < 900 && ! past.empty()) { lastEdit = time; return; }
        lastKey = key; lastEdit = time; future.clear();
        past.push_back ({ what, std::make_unique<Project> (*project) }); if (past.size() > 80) past.erase (past.begin());
    }
    void Workspace::restore (std::vector<Step>& from, std::vector<Step>& to)
    {
        if (from.empty() || jobRunning) return;
        auto s = std::move (from.back()); from.pop_back(); to.push_back ({ s.what, std::make_unique<Project> (*project) });
        s.state->file = project->file; *project = *s.state; lastKey = {}; touched();
        player.select (0); player.setMix (1, nullptr, project->rate);
        arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::undo() { restore (past, future); }
    void Workspace::redo() { restore (future, past); }
    void Workspace::edit (const juce::String& what, std::function<void (Project&)> fn, const juce::String& key)
    {
        if (jobRunning) return;
        remember (what, key); fn (*project);
        if (auto* a = arrangement()) a->quality = judge (*project, *a);
        arrangementEdited();
    }

    // ---- material ----------------------------------------------------------------------------------
    juce::File Workspace::captureFolder() const { return musicFolder().getChildFile ("Recordings"); }
    juce::File Workspace::assets()
    {
        if (project->assets == juce::File() || ! project->assets.isDirectory()) { project->assets = musicFolder().getChildFile ("Audio").getChildFile (juce::File::createLegalFileName (project->name).substring (0, 40) + " " + newId().substring (0, 6)); project->assets.createDirectory(); }
        return project->assets;
    }
    /** The loop in three layers, as sources of their own in place of the original. */
    static bool splitInto (Project& p, const juce::String& id, const juce::File& folder, const Progress& progress, juce::String& error)
    {
        auto* s = p.source (id); if (s == nullptr || s->audio == nullptr) { error = "The audio is missing"; return false; }
        const auto whole = *s; const double bar = p.rate * 60 / (whole.bpm > 0 ? whole.bpm : p.sourceBpm) * p.beatsPerBar; const int total = whole.audio->frames();
        // of a long piece, the part the engine works on; of a loop, its musical length
        const double first = whole.firstBeat * p.rate, bars = whole.analysis != nullptr ? whole.analysis->bars : 1; int from = (int) std::lround (first), to = juce::jmin (total, (int) std::lround (first + bars * bar));
        if (bars > p.loopBars) { from = (int) std::lround (first + p.loopStart * bar); to = juce::jmin (total, (int) std::lround (from + p.loopBars * bar)); }
        if (to - from < 4096) { from = 0; to = total; }
        juce::AudioBuffer<float> part (2, to - from); for (int c = 0; c < 2; ++c) part.copyFrom (c, 0, whole.audio->audio, c, from, to - from);
        const auto parts = splitLoop (part, p.rate, progress); if (parts == nullptr) return false;
        const char* names[] { "Low end", "Hits", "Music" }; const Role roles[] { Role::bass, Role::percussion, Role::chords }; int k = 0;
        std::erase_if (p.sources, [&] (auto& x) { return x.parent == id; });
        for (auto* b : { &parts->low, &parts->hits, &parts->music })
        {
            Source n; n.id = newId(); n.name = names[k]; n.parent = id; n.origin = "split of " + whole.name; n.role = roles[k]; n.roleByHand = true; n.roleConfidence = 0.7f; n.bpm = whole.bpm; n.firstBeat = 0;
            n.file = folder.getNonexistentChildFile (juce::File::createLegalFileName (whole.name) + " - " + names[k], ".wav", false);
            if (! saveWav (n.file, *b, p.rate, 32, error)) return false;
            auto a = std::make_shared<AudioData>(); a->rate = p.rate; a->audio = std::move (*b); n.audio = a; p.sources.push_back (n); ++k;
        }
        p.source (id)->hidden = true; analyseProject (p, true, {}); return true;
    }

    void Workspace::importFiles (const juce::Array<juce::File>& given)
    {
        juce::Array<juce::File> files; for (auto f : given) { if (f.isDirectory()) { for (auto& x : f.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg")) files.add (x); } else files.add (f); }
        std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        files.removeIf ([this] (auto& f) { for (auto& s : project->sources) if (s.file == f) return true; return false; });
        if (files.isEmpty()) return tell ("This audio is already in the project");
        if (project->sources.size() + (size_t) files.size() > 64) return tell ("A project holds up to 64 tracks", true);
        auto work = std::make_shared<Project> (*project); auto bad = std::make_shared<juce::StringArray>();
        startJob (files.size() == 1 ? "Listening to " + files[0].getFileNameWithoutExtension() : "Listening to " + juce::String (files.size()) + " tracks", [work, files, bad] (const Progress& progress, juce::String& error)
        {
            const bool fresh = work->sources.empty(); int i = 0; juce::String e;
            for (auto& f : files)
            {
                Source s; s.id = newId(); s.name = f.getFileNameWithoutExtension(); s.file = f; s.origin = "file"; s.audio = loadAudio (f, work->sources.empty() ? 0 : work->rate, e);
                if (s.audio == nullptr) { bad->add (e); continue; }
                if (work->sources.empty()) { if (s.audio->rate < 32000 || s.audio->rate > 96000) { s.audio = loadAudio (f, s.audio->rate < 32000 ? 44100 : 96000, e); } work->rate = s.audio->rate; }
                if (! fresh) s.bpm = work->sourceBpm;
                work->sources.push_back (s); if (! progress (0.4f * (float) ++i / (float) files.size())) return false;
            }
            if (work->sources.empty() || bad->size() == files.size()) { error = bad->isEmpty() ? juce::String ("Nothing could be read") : (*bad)[0]; return false; }
            if (fresh)
            {
                // the part of the names they share says nothing: "KIT_01_122BPM_Kick" is Kick
                if (files.size() > 2) { juce::String common = work->sources[0].name; for (auto& s : work->sources) { int k = 0; while (k < common.length() && k < s.name.length() && common[k] == s.name[k]) ++k; common = common.substring (0, k); } const int cut = juce::jmax (common.lastIndexOfChar ('_'), common.lastIndexOfChar (' '), common.lastIndexOfChar ('-')) + 1; if (cut > 3) for (auto& s : work->sources) if (s.name.length() > cut + 1) s.name = s.name.substring (cut); }
                work->name = files.size() == 1 ? files[0].getFileNameWithoutExtension() : files[0].getParentDirectory().getFileName();
            }
            analyseProject (*work, ! fresh, [&] (float v) { return progress (0.4f + 0.6f * v); });
            return progress (1);
        }, [this, work, bad] { remember ("Import", {}); work->file = project->file; *project = *work; arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); if (! bad->isEmpty()) tell (bad->joinIntoString (". "), true); });
    }

    void Workspace::importCapture()
    {
        const auto status = bridge.status(); bridge.reset();
        if (status.tracks.empty()) return;
        auto work = std::make_shared<Project> (*project); auto note = std::make_shared<juce::String>();
        startJob ("Bringing in what the DAW played", [work, status, note] (const Progress& progress, juce::String& error)
        {
            const bool fresh = work->sources.empty(); if (fresh) work->rate = juce::jlimit (32000.0, 96000.0, status.rate); int i = 0, silent = 0;
            const bool knows = status.tempo > 30;
            if (fresh) { work->name = "From the DAW"; if (knows) { work->bpm = work->sourceBpm = status.tempo; work->bpmConfidence = 1; } work->beatsPerBar = status.beatsPerBar; }
            const double tempo = knows ? status.tempo : work->sourceBpm; double into = std::fmod (status.startBeat, (double) work->beatsPerBar); if (into < 0) into += work->beatsPerBar; if (into < 0.02 || into > work->beatsPerBar - 0.02) into = 0;
            for (auto& t : status.tracks)
            {
                Source s; s.id = newId(); s.name = t.name; s.file = t.file; s.origin = "capture"; s.audio = loadAudio (t.file, work->rate, error); if (s.audio == nullptr) return false;
                s.bpm = tempo; s.firstBeat = into > 0 ? (work->beatsPerBar - into) * 60 / tempo : 0;
                if (s.audio->audio.getMagnitude (0, s.audio->frames()) < 1e-4f) ++silent; else work->sources.push_back (s);
                if (! progress (0.4f * (float) ++i / (float) status.tracks.size())) return false;
            }
            if (silent == (int) status.tracks.size()) { error = "All the tracks were silent"; return false; }
            if (silent > 0) *note = juce::String (silent) + (silent == 1 ? " silent track was left out" : " silent tracks were left out");
            analyseProject (*work, knows || ! fresh, [&] (float v) { return progress (0.4f + 0.6f * v); });
            return progress (1);
        }, [this, work, note] { remember ("Import from the DAW", {}); work->file = project->file; *project = *work; arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); if (note->isNotEmpty()) tell (*note); });
    }

    void Workspace::split (const juce::String& id)
    {
        const auto folder = assets(); auto work = std::make_shared<Project> (*project);
        startJob ("Splitting in three layers: low end, hits, music", [work, id, folder] (const Progress& pr, juce::String& e) { return splitInto (*work, id, folder, pr, e); },
            [this, work] { remember ("Split", {}); *project = *work; arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); tell ("Three layers that add up to the original. Your own stems, when you have them, always sound better"); });
    }
    void Workspace::unsplit (const juce::String& id)
    {
        edit ("Join the split", [&] (Project& p) { if (auto* s = p.source (id)) s->hidden = false; std::set<juce::String> gone; for (auto& s : p.sources) if (s.parent == id) gone.insert (s.id); for (auto& a : p.versions) std::erase_if (a.clips, [&] (auto& c) { return gone.contains (c.source); }); std::erase_if (p.sources, [&] (auto& s) { return s.parent == id; }); });
        listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::removeSource (const juce::String& id)
    {
        if (auditioning == id) audition ({});
        edit ("Remove a track", [&] (Project& p) { for (auto& a : p.versions) std::erase_if (a.clips, [&] (auto& c) { return c.source == id; }); std::erase_if (p.sources, [&] (auto& s) { return s.id == id || s.parent == id; }); });
        listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::relink (const juce::String& id, const juce::File& f)
    {
        auto work = std::make_shared<Project> (*project);
        startJob ("Listening to " + f.getFileNameWithoutExtension(), [work, id, f] (const Progress&, juce::String& error) { auto* s = work->source (id); if (s == nullptr) return false; s->audio = loadAudio (f, work->rate, error); if (s->audio == nullptr) return false; s->file = f; s->missing = false; s->analysis = analyseSource (*s, *work); return true; },
            [this, work] { remember ("Find a file", {}); *project = *work; arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); });
    }
    void Workspace::editSource (const juce::String& id, const juce::String& what, std::function<void (Source&)> fn) { edit (what, [&] (Project& p) { if (auto* s = p.source (id)) fn (*s); }); listeners.call (&WorkspaceListener::projectChanged); }
    void Workspace::setTempo (double bpm)
    {
        bpm = juce::jlimit (40.0, 240.0, bpm); if (std::abs (bpm - project->sourceBpm) < 0.005) return;
        auto work = std::make_shared<Project> (*project); work->sourceBpm = work->bpm = bpm; work->bpmConfidence = 1; for (auto& s : work->sources) { s.bpm = bpm; }
        startJob ("Listening again at " + number (bpm, 2) + " BPM", [work] (const Progress& progress, juce::String&) { analyseProject (*work, true, progress); return progress (1); }, [this, work] { remember ("Tempo", {}); *project = *work; arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); });
    }
    void Workspace::setArrangementTempo (double bpm) { bpm = juce::jlimit (40.0, 240.0, bpm); if (std::abs (bpm - project->bpm) < 0.005) return; const double at = beat(); edit ("Tempo", [&] (Project& p) { p.bpm = bpm; }); seekBeat (at); listeners.call (&WorkspaceListener::projectChanged); }

    // ---- arranging ---------------------------------------------------------------------------------
    void Workspace::setSettings (const Settings& s) { if (s == project->settings) return; project->settings = s; touched(); listeners.call (&WorkspaceListener::statusChanged); }
    void Workspace::generateVersion()
    {
        if (isEmpty()) return;
        auto work = std::make_shared<Project> (*project); int visible = 0; juce::String only; bool stereo = false;
        for (auto& s : work->sources) if (! s.hidden && ! s.excluded && s.audio != nullptr) { ++visible; only = s.id; stereo = ! isDrum (s.role) || s.role == Role::percussion; }
        const bool splits = visible == 1 && stereo; const auto folder = splits ? assets() : juce::File(); work->assets = project->assets;
        work->settings.seed = (juce::uint32) juce::Random::getSystemRandom().nextInt (0x7ffffff) + 1;
        startJob ("Writing an arrangement", [this, work, splits, only, folder] (const Progress& progress, juce::String& error)
        {
            if (splits && ! splitInto (*work, only, folder, [&] (float v) { return progress (v * 0.4f); }, error)) return false;
            const float base = splits ? 0.4f : 0.0f, rest = 1 - base;
            auto a = generate (*work, work->settings, [&] (float v) { return progress (base + rest * 0.2f * v); });
            if (a == nullptr) { if (! cancelled) error = "There is nothing to arrange: every track is silent or left out"; return false; }
            int n = 1; const auto taken = [&] (const juce::String& s) { for (auto& v : work->versions) if (v.name == s) return true; return false; }; while (taken ("Version " + juce::String (n))) ++n;
            a->name = "Version " + juce::String (n); work->versions.push_back (*a); work->active = (int) work->versions.size() - 1;
            return buildMix (*work, *a, cache, [&] (float v) { return progress (base + rest * (0.2f + 0.8f * v)); }) != nullptr;
        }, [this, work]
        {
            remember ("New arrangement", {}); const auto own = project->settings; *project = *work; project->settings = own; selection.clear(); selectedSection = {}; loopRange = {}; player.select (0); player.seek (0);
            arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged); if (onGenerated) onGenerated();
        });
    }
    void Workspace::regenerate (Scope scope)
    {
        int fresh = 0;
        edit (scope.section.isNotEmpty() ? "New section" : scope.lane.isNotEmpty() ? "New track" : "New clips", [&] (Project& p)
        {
            auto* a = p.arrangement(); if (a == nullptr) return; const auto old = a->settings; a->settings = p.settings; a->settings.minutes = old.minutes; a->settings.shape = old.shape;
            fresh = arch::regenerate (p, *a, scope, (juce::uint32) juce::Random::getSystemRandom().nextInt (0x7ffffff));
        });
        tell (fresh > 0 ? juce::String (fresh) + (fresh == 1 ? " new clip" : " new clips") : "Nothing changed: it is locked, or every clip was made by hand");
    }

    // ---- clips -------------------------------------------------------------------------------------
    /** Part of a clip, as it sounds there: where it reads from and how far its sweeps have got. */
    static Clip slice (const Project& p, const Clip& c, double from, double to)
    {
        auto o = c; const double cut = from - c.start; o.start = from; o.length = to - from;
        const auto* s = p.source (c.source); const double whole = s != nullptr && s->analysis != nullptr ? s->analysis->bars * p.beatsPerBar : c.sourceLength;
        if (std::abs (cut) > 1e-6)
        {
            double at = std::fmod (cut, juce::jmax (0.0625, c.sourceLength)); if (at < 0) at += c.sourceLength;
            if (c.sourceLength >= whole - 0.01) { o.sourceStart = std::fmod (c.sourceStart + at, juce::jmax (0.0625, whole)); if (o.sourceStart < 0) o.sourceStart += whole; }
            else if (at > 1e-6) { o.sourceStart = c.sourceStart + at; o.sourceLength = juce::jmax (0.0625, c.sourceLength - at); }
            o.fadeIn = 0;
        }
        const double x0 = juce::jlimit (0.0, 1.0, cut / c.length), x1 = juce::jlimit (0.0, 1.0, (to - c.start) / c.length);
        if (to < c.end() - 1e-6) { o.fadeOut = 0; o.tail = 0; }
        if (x0 > 1e-6 || x1 < 1 - 1e-6) for (auto& t : o.chain)
        {
            const bool hz = t.op == Op::lowpass || t.op == Op::highpass; const char* a = t.op == Op::reverb ? "mixFrom" : "from"; const char* b = t.op == Op::reverb ? "mix" : "to";
            if (! hz && t.op != Op::level && t.op != Op::reverb) continue;
            const double f = t.get (a), e = t.get (b); const auto value = [&] (double x) { return (float) (hz ? f * std::pow (e / juce::jmax (1.0, f), x) : f + (e - f) * x); };
            t.values[a] = value (x0); t.values[b] = value (x1);
        }
        o.fadeIn = juce::jmin (o.fadeIn, o.length); o.fadeOut = juce::jmin (o.fadeOut, o.length);
        return o;
    }
    /** Nothing else of its lane stays under a clip that has been put somewhere. */
    void Workspace::clearRoom (Arrangement& a, const Clip& placed)
    {
        std::vector<Clip> out;
        for (auto& c : a.clips)
        {
            if (c.id == placed.id || c.lane != placed.lane || c.end() <= placed.start + 1e-6 || c.start >= placed.end() - 1e-6) { out.push_back (c); continue; }
            if (placed.start - c.start >= 0.0625) out.push_back (slice (*project, c, c.start, placed.start));
            if (c.end() - placed.end() >= 0.0625) { auto r = slice (*project, c, placed.end(), c.end()); if (placed.start - c.start >= 0.0625) r.id = newId(); out.push_back (r); }
        }
        a.clips = std::move (out);
    }
    void Workspace::select (std::set<juce::String> clips, const juce::String& sec) { if (clips == selection && sec == selectedSection) return; selection = std::move (clips); selectedSection = sec; listeners.call (&WorkspaceListener::selectionChanged); }
    void Workspace::editClip (const juce::String& id, const juce::String& what, std::function<void (Clip&)> fn, const juce::String& key) { edit (what, [&] (Project& p) { if (auto* a = p.arrangement()) if (auto* c = a->clip (id)) { fn (*c); c->manual = true; } }, key); }
    void Workspace::moveClips (const std::set<juce::String>& ids, double by, bool copy)
    {
        std::set<juce::String> result;
        edit (copy ? "Copy" : "Move", [&] (Project& p)
        {
            auto* a = p.arrangement(); if (a == nullptr) return; std::vector<Clip> moved;
            for (auto& id : ids) if (auto* c = a->clip (id)) { auto m = *c; m.start = juce::jmax (0.0, m.start + by); m.manual = true; if (copy) m.id = newId(); moved.push_back (m); }
            if (! copy) std::erase_if (a->clips, [&] (auto& c) { return ids.contains (c.id); });
            for (auto& m : moved) { clearRoom (*a, m); a->clips.push_back (m); result.insert (m.id); }
        });
        select (result);
    }
    void Workspace::resizeClip (const juce::String& id, double start, double end)
    {
        edit ("Length", [&] (Project& p) { auto* a = p.arrangement(); auto* c = a != nullptr ? a->clip (id) : nullptr; if (c == nullptr) return; end = juce::jmax (end, start + 0.25); const auto old = *c; auto n = old;
            if (start > old.start + 1e-6) n = slice (p, old, start, old.end()); else if (start < old.start - 1e-6) { n = slice (p, old, start, old.end()); n.fadeIn = old.fadeIn; n.chain = old.chain; }
            n.length = end - n.start; n.fadeIn = juce::jmin (n.fadeIn, n.length); n.fadeOut = juce::jmin (n.fadeOut, n.length); n.manual = true; *c = n; const auto placed = n; clearRoom (*a, placed); }, "length" + id);
    }
    void Workspace::splitClip (const juce::String& id, double at)
    {
        juce::String second; if (const double near = std::round (at * 4) / 4; std::abs (near - at) < 0.001) at = near;      // the playhead stands on a frame, not exactly on the beat
        edit ("Split", [&] (Project& p) { auto* a = p.arrangement(); auto* c = a != nullptr ? a->clip (id) : nullptr; if (c == nullptr || at < c->start + 0.24 || at > c->end() - 0.24) return; const auto old = *c; auto l = slice (p, old, old.start, at), r = slice (p, old, at, old.end()); l.manual = r.manual = true; r.id = second = newId(); r.name = old.name; *c = l; a->clips.push_back (r); });
        if (second.isNotEmpty()) select ({ second });
    }
    void Workspace::deleteClips (const std::set<juce::String>& ids) { if (ids.empty()) return; edit (ids.size() == 1 ? "Delete a clip" : "Delete clips", [&] (Project& p) { if (auto* a = p.arrangement()) std::erase_if (a->clips, [&] (auto& c) { return ids.contains (c.id); }); }); }
    void Workspace::duplicateClips (const std::set<juce::String>& ids) { double from = 1e9, to = 0; if (auto* a = arrangement()) for (auto& id : ids) if (auto* c = a->clip (id)) { from = juce::jmin (from, c->start); to = juce::jmax (to, c->end()); } if (to > from) moveClips (ids, to - from, true); }
    void Workspace::replaceWithVariant (const juce::String& id) { edit ("Variant", [&] (Project& p) { auto* a = p.arrangement(); auto* c = a != nullptr ? a->clip (id) : nullptr; if (c == nullptr) return; const auto key = c->soundKey(); for (int i = 0; i < 8; ++i) { auto v = variant (p, *a, *c, (juce::uint32) juce::Random::getSystemRandom().nextInt()); v.id = c->id; if (v.soundKey() != key) { *c = v; break; } } }); }
    void Workspace::addClip (const juce::String& source, double at)
    {
        const auto id = newId();
        edit ("New clip", [&] (Project& p) { auto* a = p.arrangement(); const auto* s = p.source (source); if (a == nullptr || s == nullptr) return; const double bar = p.beatsPerBar; Clip c; c.id = id; c.source = c.lane = source; c.start = std::floor (at / bar) * bar; c.name = s->name; const auto m = material (p, *s); c.sourceStart = m.getStart(); c.sourceLength = m.getLength(); c.length = 8 * bar; if (auto* sec = a->sectionAt (at / bar)) { c.start = juce::jmax (c.start, sec->startBar * bar); c.length = juce::jmin (c.length, sec->endBar() * bar - c.start); } c.chain = { Transform::make (Op::repeat) }; c.manual = true; c.purpose = "Added by hand"; clearRoom (*a, c); a->clips.push_back (c); });
        select ({ id });
    }
    void Workspace::removeLane (const juce::String& lane) { edit ("Remove a track from the arrangement", [&] (Project& p) { if (auto* a = p.arrangement()) std::erase_if (a->clips, [&] (auto& c) { return c.lane == lane; }); }); }
    void Workspace::editLane (const juce::String& id, const juce::String& what, std::function<void (Lane&)> fn, const juce::String& key) { edit (what, [&] (Project& p) { auto& l = p.lanes[id]; l.id = id; fn (l); }, key); }
    void Workspace::editSection (const juce::String& id, const juce::String& what, std::function<void (Section&)> fn) { edit (what, [&] (Project& p) { if (auto* a = p.arrangement()) for (auto& s : a->sections) if (s.id == id) fn (s); }); }
    void Workspace::duplicateSection (const juce::String& id)
    {
        edit ("Duplicate a section", [&] (Project& p)
        {
            auto* a = p.arrangement(); if (a == nullptr) return; size_t k = 0; while (k < a->sections.size() && a->sections[k].id != id) ++k; if (k == a->sections.size()) return;
            auto s = a->sections[k]; const double bar = p.beatsPerBar, from = s.startBar * bar, to = s.endBar() * bar, len = to - from; std::vector<Clip> out;
            for (auto& c : a->clips)
            {
                // everything after moves along; what reaches across the edge stays in one piece before it
                if (c.start >= to - 1e-6) { auto m = c; m.start += len; out.push_back (m); continue; }
                auto here = c; if (c.end() > to + 1e-6) here = slice (p, c, c.start, to); out.push_back (here); if (c.end() > to + 1e-6) { auto r = slice (p, c, to, c.end()); r.id = newId(); r.start += len; out.push_back (r); }
                if (c.start >= from - 1e-6) { auto d = here; d.id = newId(); d.start += len; out.push_back (d); } else if (here.end() > from + 1e-6) { auto d = slice (p, here, from, here.end()); d.id = newId(); d.start += len; out.push_back (d); }
            }
            a->clips = std::move (out); s.id = "s" + newId(); for (size_t i = k + 1; i < a->sections.size(); ++i) a->sections[i].startBar += s.bars; s.startBar += s.bars; s.locked = false; a->sections.insert (a->sections.begin() + (long) k + 1, s);
        });
    }
    void Workspace::removeSection (const juce::String& id)
    {
        edit ("Remove a section", [&] (Project& p)
        {
            auto* a = p.arrangement(); if (a == nullptr || a->sections.size() < 2) return; size_t k = 0; while (k < a->sections.size() && a->sections[k].id != id) ++k; if (k == a->sections.size()) return;
            const auto s = a->sections[k]; const double bar = p.beatsPerBar, from = s.startBar * bar, to = s.endBar() * bar, len = to - from; std::vector<Clip> out;
            for (auto& c : a->clips)
            {
                if (c.end() <= from + 1e-6) { out.push_back (c); continue; }
                if (c.start < from - 1e-6) out.push_back (slice (p, c, c.start, from));
                if (c.end() > to + 1e-6) { auto r = slice (p, c, juce::jmax (c.start, to), c.end()); r.start -= len; if (c.start < from - 1e-6) r.id = newId(); out.push_back (r); }
            }
            a->clips = std::move (out); a->sections.erase (a->sections.begin() + (long) k); for (size_t i = k; i < a->sections.size(); ++i) a->sections[i].startBar -= s.bars;
        });
    }

    // ---- reference ---------------------------------------------------------------------------------
    void Workspace::importReferences (const juce::Array<juce::File>& files)
    {
        if (files.isEmpty()) return; auto found = std::make_shared<std::vector<std::shared_ptr<ReferenceModel>>>(); auto failed = std::make_shared<juce::StringArray>();
        startJob (files.size() == 1 ? "Reading the structure of " + files[0].getFileNameWithoutExtension() : "Reading the structure of " + juce::String (files.size()) + " songs", [files, found, failed] (const Progress& progress, juce::String& error)
        {
            for (int i = 0; i < files.size(); ++i)
            {
                const auto& f = files.getReference (i); const auto part = [&, i] (float v) { return progress (((float) i + v) / (float) files.size()); }; juce::String e; auto a = loadAudio (f, 0, e); if (! part (0.2f)) return false;
                auto m = a != nullptr ? analyseReference (a->audio, a->rate, f.getFileNameWithoutExtension(), [&] (float v) { return part (0.2f + 0.8f * v); }, e) : nullptr; if (! part (1)) return false;
                if (m != nullptr) { m->file = f; found->push_back (m); } else failed->add (files.size() == 1 ? e : f.getFileName() + ": " + e);
            }
            if (found->empty()) error = failed->joinIntoString (". "); return ! found->empty();
        }, [this, found, failed]
        {
            remember ("Reference", {}); for (auto& m : *found) project->addReference (m); fitReference(); if (! failed->isEmpty()) tell (failed->joinIntoString (". "), true); listeners.call (&WorkspaceListener::projectChanged);
        });
    }
    void Workspace::fitReference() { if (project->settings.shape == 3 && project->reference != nullptr) project->settings.minutes = juce::jlimit (0.5, 10.0, std::round (project->reference->bars * 4 / project->bpm * 4) / 4); }
    void Workspace::chooseReference (int i, bool follow)
    {
        if (! juce::isPositiveAndBelow (i, (int) project->references.size())) return; remember ("Choose a reference", {}); project->reference = project->references[(size_t) i]; if (follow) project->settings.shape = 3; fitReference(); listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::removeReference()
    {
        const int i = project->referenceIndex(); if (i < 0) return; remember ("Remove the reference", {}); auto& all = project->references; all.erase (all.begin() + i); project->reference = all.empty() ? nullptr : all[(size_t) juce::jmin (i, (int) all.size() - 1)]; if (all.empty() && project->settings.shape == 3) project->settings.shape = 0; fitReference(); listeners.call (&WorkspaceListener::projectChanged);
    }

    // ---- versions ----------------------------------------------------------------------------------
    void Workspace::showVersion (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) project->versions.size()) || i == project->active) return;
        if (project->compare == i) project->compare = project->active;      // the two change places
        project->active = i; touched(); selection.clear(); selectedSection = {}; player.select (0); arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::duplicateVersion (int i) { if (! juce::isPositiveAndBelow (i, (int) project->versions.size())) return; edit ("Duplicate a version", [&] (Project& p) { auto a = p.versions[(size_t) i]; a.id = newId(); a.name = a.name.upToLastOccurrenceOf (" copy", false, false) + " copy"; a.made = juce::Time::getCurrentTime(); p.versions.push_back (a); p.active = (int) p.versions.size() - 1; }); listeners.call (&WorkspaceListener::projectChanged); }
    void Workspace::renameVersion (int i, const juce::String& n) { if (! juce::isPositiveAndBelow (i, (int) project->versions.size())) return; edit ("Rename", [&] (Project& p) { p.versions[(size_t) i].name = n.substring (0, 60); }); listeners.call (&WorkspaceListener::projectChanged); }
    void Workspace::deleteVersion (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) project->versions.size())) return; player.select (0); player.setMix (1, nullptr, project->rate);
        edit ("Delete a version", [&] (Project& p) { p.versions.erase (p.versions.begin() + i); if (p.active >= i) p.active = juce::jmax (p.active - 1, p.versions.empty() ? -1 : 0); p.compare = -1; }); listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::compareWith (int i) { if (i == project->active) i = -1; player.select (0); player.setMix (1, nullptr, project->rate); project->compare = i; touched(); rebuild(); listeners.call (&WorkspaceListener::projectChanged); }

    // ---- files -------------------------------------------------------------------------------------
    void Workspace::replaceProject (std::unique_ptr<Project> p, const juce::String& path)
    {
        audition ({}); player.play (false); player.select (0); for (int i = 0; i < 3; ++i) player.setMix (i, nullptr, p->rate); player.seek (0);
        project = std::move (p); if (path.isNotEmpty()) project->file = juce::File (path); past.clear(); future.clear(); lastKey = {}; selection.clear(); selectedSection = {}; loop = false; loopRange = {}; sounds.clear(); cache.clear(); otherCache.clear(); changed = autosaveNeeded = false;
        arrangementEdited(); listeners.call (&WorkspaceListener::projectChanged);
    }
    void Workspace::newProject() { replaceProject (std::make_unique<Project>(), {}); discardRecovery(); }
    static bool loadAll (Project& p, const Progress& progress)
    {
        int i = 0; juce::String e;
        for (auto& s : p.sources) { s.audio = loadAudio (s.file, p.rate, e); s.missing = s.audio == nullptr; if (s.audio != nullptr) { const auto role = s.role; const auto sure = s.roleConfidence; const bool hand = s.roleByHand; s.roleByHand = true; s.analysis = analyseSource (s, p); s.role = role; s.roleConfidence = sure; s.roleByHand = hand; } if (! progress ((float) ++i / (float) p.sources.size())) return false; }
        return true;
    }
    void Workspace::openProject (const juce::File& f)
    {
        auto result = std::make_shared<std::unique_ptr<Project>>();
        startJob ("Opening " + f.getFileNameWithoutExtension(), [f, result] (const Progress& progress, juce::String& error) { auto p = Project::load (f, error); if (p == nullptr || ! loadAll (*p, progress)) return false; *result = std::move (p); return true; },
            [this, result, f] { replaceProject (std::move (*result), {}); addRecent (f); if (const auto r = verify(); ! r.isEmpty()) tell (r.joinIntoString (". "), true); });
    }
    juce::StringArray Workspace::verify() { const auto r = project->repair(); if (! r.isEmpty()) listeners.call (&WorkspaceListener::projectChanged); return r; }
    void Workspace::addRecent (const juce::File& f) { auto recent = recentProjects(); recent.removeString (f.getFullPathName()); recent.insert (0, f.getFullPathName()); while (recent.size() > 10) recent.remove (10); settings->setValue ("recent", recent.joinIntoString ("\n")); settings->saveIfNeeded(); }
    juce::StringArray Workspace::recentProjects() const { juce::StringArray out; for (auto& f : juce::StringArray::fromLines (settings->getValue ("recent"))) if (f.isNotEmpty() && juce::File (f).existsAsFile()) out.add (f); return out; }
    bool Workspace::saveProject (const juce::File& f)
    {
        juce::String error; const bool first = project->file != f; if (first) project->name = f.getFileNameWithoutExtension();
        if (! project->save (f, error)) { tell (error, true); return false; }
        changed = false; discardRecovery(); addRecent (f); tell ("Saved " + f.getFileName()); listeners.call (&WorkspaceListener::projectChanged); return true;
    }
    void Workspace::collect()
    {
        if (project->file == juce::File()) return;
        const auto folder = project->file.getSiblingFile (project->file.getFileNameWithoutExtension() + " Audio"); std::vector<std::pair<juce::String, juce::File>> list; for (auto& s : project->sources) if (! s.missing && s.file.getParentDirectory() != folder) list.push_back ({ s.id, s.file });
        auto made = std::make_shared<std::map<juce::String, juce::File>>();
        startJob ("Copying the audio beside the project", [list, folder, made] (const Progress& progress, juce::String& error) { folder.createDirectory(); int i = 0; for (auto& [id, f] : list) { const auto to = folder.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension(), false); if (! f.copyFileTo (to)) { error = "Could not copy " + f.getFileName(); return false; } (*made)[id] = to; if (! progress ((float) ++i / (float) list.size())) return false; } return true; },
            [this, made] { for (auto& s : project->sources) if (const auto i = made->find (s.id); i != made->end()) s.file = i->second; saveProject (project->file); });
    }
    juce::File Workspace::recovery() const { return recoveryFile().existsAsFile() && ! changed && isEmpty() ? recoveryFile() : juce::File(); }
    void Workspace::discardRecovery() { recoveryFile().deleteFile(); autosaveNeeded = false; }
    void Workspace::restoreRecovery()
    {
        juce::var v; juce::String error;
        if (juce::JSON::parse (recoveryFile().loadFileAsString(), v).failed()) { discardRecovery(); return tell ("The unsaved work cannot be read", true); }
        const auto path = v["savedAs"].toString(); std::shared_ptr<std::unique_ptr<Project>> p = std::make_shared<std::unique_ptr<Project>> (Project::fromVar (v["project"], path.isNotEmpty() ? juce::File (path) : juce::File(), error));
        if (*p == nullptr) { discardRecovery(); return tell (error, true); }
        startJob ("Bringing back your work", [p] (const Progress& progress, juce::String&) { return loadAll (**p, progress); }, [this, p] { replaceProject (std::move (*p), {}); changed = autosaveNeeded = true; if (const auto r = verify(); ! r.isEmpty()) tell (r.joinIntoString (". "), true); listeners.call (&WorkspaceListener::projectChanged); });
    }

    void Workspace::exportTo (const juce::File& where, const ExportOptions& o)
    {
        if (arrangement() == nullptr) return;
        const auto folder = where.getChildFile (juce::File::createLegalFileName (project->name + " - " + arrangement()->name)); auto p = std::make_shared<Project> (*project); auto files = std::make_shared<juce::Array<juce::File>>();
        startJob ("Exporting " + arrangement()->name, [this, p, o, folder, files] (const Progress& progress, juce::String& error)
        {
            const auto& a = *p->arrangement(); auto m = buildMix (*p, a, cache, [&] (float v) { return progress (v * 0.4f); }); if (m == nullptr) return false;
            int used = 0; for (auto& l : m->lanes) used += ! l.clips.empty();
            const auto need = (juce::int64) m->frames * 2 * (o.bits / 8) * ((o.master ? 1 : 0) + (o.stems ? used : 0)); if (folder.getParentDirectory().getBytesFreeOnVolume() < need + 50000000) { error = "There is not enough room there: " + juce::File::descriptionOfSizeInBytes (need) + " are needed"; return false; }
            if (! folder.isDirectory() && folder.createDirectory().failed()) { error = "The folder cannot be made there"; return false; }
            const int total = juce::jmax (1, (o.master ? 1 : 0) + (o.stems ? used : 0)); int done = 0;
            const auto write = [&] (const juce::AudioBuffer<float>& b, const juce::File& f) { if (! saveWav (f, b, p->rate, o.bits, error)) return false; juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatReader> r (w.createReaderFor (f.createInputStream().release(), true)); if (r == nullptr || r->lengthInSamples != b.getNumSamples()) { error = f.getFileName() + " did not come out right"; return false; } files->add (f); ++done; return progress (0.4f + 0.55f * (float) done / (float) total); };
            if (o.master && ! write (bounce (*m, -1), folder.getChildFile (juce::File::createLegalFileName (p->name + " - " + a.name) + ".wav"))) return false;
            if (o.stems) { int n = 0; for (int i = 0; i < (int) m->lanes.size(); ++i) if (! m->lanes[(size_t) i].clips.empty()) if (! write (bounce (*m, i), folder.getChildFile ("Stems").getChildFile (juce::String (++n).paddedLeft ('0', 2) + " " + juce::File::createLegalFileName (p->laneName (m->lanes[(size_t) i].lane)) + ".wav"))) return false; }
            if (o.guide || o.report)
            {
                const auto g = makeGuide (*p, a);
                if (o.guide) { const auto pdf = folder.getChildFile ("How to rebuild it.pdf"), txt = folder.getChildFile ("How to rebuild it.txt"); if (! writeGuidePdf (pdf, *p, a, g, error)) return false; if (! txt.replaceWithText (guideText (*p, a, g))) { error = "The guide could not be written"; return false; } files->add (pdf); files->add (txt); }
                if (o.report) { const auto f = folder.getChildFile ("Operations.json"); if (! f.replaceWithText (juce::JSON::toString (operationsReport (*p, a)))) { error = "The report could not be written"; return false; } files->add (f); }
            }
            return progress (1);
        }, [this, files, folder] { exported = *files; tell (juce::String (files->size()) + " files in " + folder.getFileName()); listeners.call (&WorkspaceListener::projectChanged); });
    }
}
