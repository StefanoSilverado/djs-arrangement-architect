#include "Model.h"

namespace arch
{
    static const char* roleNames[] { "Kick", "Snare / Clap", "Hi-hats", "Percussion", "Bass", "Chords", "Pads", "Synth lead", "Arpeggio", "Vocal", "FX", "Unclassified" };
    static const char* opNames[] { "Time-stretch", "Pitch-shift", "Reverse", "Rearrange", "Stutter", "Repeat", "Resample", "Low-pass", "High-pass", "Gate", "Delay", "Reverb", "Transient", "Level", "Beat mute", "White noise" };
    static const char* sectionNames[] { "Intro", "Main Intro", "Groove", "Main Theme", "Breakdown", "Build-up", "Drop", "Main Drop", "Variation", "Outro" };
    template <size_t n> static int find (const char* (&list)[n], const juce::String& s, int other) { for (size_t i = 0; i < n; ++i) if (s == list[i]) return (int) i; return other; }

    const char* roleName (Role r) { return roleNames[(int) r]; }
    Role roleFrom (const juce::String& s) { return (Role) find (roleNames, s, (int) Role::unclassified); }
    const char* opName (Op o) { return opNames[(int) o]; }
    const char* sectionName (SectionType t) { return sectionNames[(int) t]; }
    SectionType sectionFrom (const juce::String& s) { return (SectionType) find (sectionNames, s, 0); }
    juce::String newId() { return juce::Uuid().toDashedString().substring (0, 13).removeCharacters ("-"); }
    juce::String barText (double beat, int bpb) { const int b = (int) std::floor (beat + 1e-6); return juce::String (b / bpb + 1) + "." + juce::String (b % bpb + 1); }

    const std::vector<OpParameter>& opParameters (Op op)
    {
        static const std::vector<std::vector<OpParameter>> all {
            { { "ratio", "Length", "%", 25, 400, 100 } },
            { { "semitones", "Pitch", "st", -24, 24, 0 } },
            {},
            { { "division", "Slice", "beats", 0.25f, 4, 1 }, { "seed", "Pattern", "", 0, 99, 1 } },
            { { "from", "First slice", "beats", 0.125f, 2, 1 }, { "to", "Last slice", "beats", 0.0625f, 2, 0.25f } },
            {},
            { { "rate", "Speed", "%", 25, 200, 100 } },
            { { "from", "Start", "Hz", 60, 20000, 400 }, { "to", "End", "Hz", 60, 20000, 18000 }, { "resonance", "Resonance", "Q", 0.5f, 6, 0.9f } },
            { { "from", "Start", "Hz", 20, 8000, 20 }, { "to", "End", "Hz", 20, 8000, 600 }, { "resonance", "Resonance", "Q", 0.5f, 6, 0.8f } },
            { { "division", "Step", "beats", 0.125f, 2, 0.5f }, { "depth", "Depth", "%", 0, 100, 80 }, { "duty", "Open", "%", 10, 90, 50 } },
            { { "time", "Time", "beats", 0.125f, 2, 0.75f }, { "feedback", "Feedback", "%", 0, 90, 45 }, { "mix", "Mix", "%", 0, 100, 30 }, { "onlyEnd", "Only the last beats", "beats", 0, 8, 0 } },
            { { "size", "Size", "%", 0, 100, 70 }, { "mixFrom", "Mix start", "%", 0, 100, 25 }, { "mix", "Mix end", "%", 0, 100, 25 } },
            { { "attack", "Attack", "dB", -12, 12, 3 }, { "sustain", "Sustain", "dB", -24, 12, 0 } },
            { { "from", "Start", "dB", -48, 6, -18 }, { "to", "End", "dB", -48, 6, 0 } },
            { { "mask", "Beats left out", "", 0, 65535, 8 } },
            { { "seed", "Pattern", "", 1, 999, 1 }, { "decay", "Decay", "beats", 0, 16, 0 } } };
        return all[(size_t) op];
    }

    float Transform::get (const char* id) const
    {
        if (const auto it = values.find (id); it != values.end()) return it->second;
        for (auto& p : opParameters (op)) if (juce::String (p.id) == id) return p.standard;
        return 0;
    }
    Transform Transform::make (Op o, std::initializer_list<std::pair<const char*, float>> v)
    {
        Transform t; t.op = o;
        for (auto& p : opParameters (o)) t.values[p.id] = p.standard;
        for (auto& x : v) t.values[x.first] = x.second;
        return t;
    }
    static juce::String hz (float f) { return f >= 1000 ? juce::String (f / 1000, 1) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
    static juce::String beatsText (float b)
    {
        for (int d : { 1, 2, 4, 8, 16, 32, 64 }) if (std::abs (b - 4.0f / (float) d) < 1e-3f) return "1/" + juce::String (d);
        if (std::abs (b - 0.75f) < 1e-3f) return "1/8 dotted";
        return juce::String (b, 2) + " beats";
    }
    static juce::String whole (float v) { return juce::String (juce::roundToInt (v)); }
    static juce::String db (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String Transform::text() const
    {
        switch (op)
        {
            case Op::stretch:   return "Time-stretch to " + whole (get ("ratio")) + " % of its length";
            case Op::pitch:     return juce::String ("Pitch ") + (get ("semitones") > 0 ? "+" : "") + juce::String (get ("semitones"), std::abs (get ("semitones") - std::round (get ("semitones"))) > 0.01f ? 1 : 0).upToFirstOccurrenceOf (".0", false, false) + " semitones";
            case Op::reverse:   return "Reverse";
            case Op::rearrange: return "Cut into " + beatsText (get ("division")) + " slices and reorder (pattern " + whole (get ("seed")) + ")";
            case Op::stutter:   return std::abs (get ("from") - get ("to")) < 0.01f ? "Stutter at " + beatsText (get ("from")) : "Stutter from " + beatsText (get ("from")) + " to " + beatsText (get ("to"));
            case Op::repeat:    return "Repeat to fill the clip";
            case Op::resample:  return "Play at " + whole (get ("rate")) + " % speed (pitch follows)";
            case Op::lowpass:   return std::abs (get ("from") - get ("to")) < 1 ? "Low-pass at " + hz (get ("from")) : "Low-pass from " + hz (get ("from")) + " to " + hz (get ("to"));
            case Op::highpass:  return std::abs (get ("from") - get ("to")) < 1 ? "High-pass at " + hz (get ("from")) : "High-pass from " + hz (get ("from")) + " to " + hz (get ("to"));
            case Op::gate:      return "Gate every " + beatsText (get ("division")) + ", depth " + whole (get ("depth")) + " %";
            case Op::delay:     return "Delay " + beatsText (get ("time")) + ", feedback " + whole (get ("feedback")) + " %, mix " + whole (get ("mix")) + " %" + (get ("onlyEnd") > 0 ? " on the last " + whole (get ("onlyEnd")) + " beats" : juce::String());
            case Op::reverb:    return "Reverb size " + whole (get ("size")) + " %, mix " + (std::abs (get ("mixFrom") - get ("mix")) < 0.5f ? juce::String() : whole (get ("mixFrom")) + " to ") + whole (get ("mix")) + " %";
            case Op::transient: return "Transients: attack " + db (get ("attack")) + ", sustain " + db (get ("sustain"));
            case Op::level:     return "Level from " + db (get ("from")) + " to " + db (get ("to"));
            case Op::noise:     return get ("decay") > 0 ? "White noise, fading out over " + beatsText (get ("decay")) : juce::String ("White noise");
            case Op::beatMute:
            {
                juce::StringArray b; const int m = (int) get ("mask"); for (int i = 0; i < 16; ++i) if (m & (1 << i)) b.add (juce::String (i + 1));
                return "Silence beat " + b.joinIntoString (", ") + " of the clip's last bars";
            }
        }
        return {};
    }

    juce::String Clip::soundKey() const
    {
        juce::String s; s << source << "|" << juce::String (sourceStart, 4) << "|" << juce::String (sourceLength, 4) << "|" << juce::String (length, 4) << "|" << juce::String (tail, 3) << "|" << engine;
        for (auto& t : chain) if (t.enabled) { s << "|" << (int) t.op; for (auto& v : t.values) s << "," << v.first << "=" << juce::String (v.second, 4); }
        return s;
    }

    float Quality::total() const { return (energyFit * 1.5f + development * 1.2f + variety * 1.2f + identity + harmony + transitions + rhythm) / 7.9f; }

    double Arrangement::beats (int bpb) const { double b = bars() * bpb; for (auto& c : clips) b = juce::jmax (b, c.end()); return b; }
    const Section* Arrangement::sectionAt (double bar) const { for (auto& s : sections) if (bar >= s.startBar && bar < s.endBar()) return &s; return nullptr; }
    Clip* Arrangement::clip (const juce::String& i) { for (auto& c : clips) if (c.id == i) return &c; return nullptr; }
    const Clip* Arrangement::clip (const juce::String& i) const { for (auto& c : clips) if (c.id == i) return &c; return nullptr; }

    Source* Project::source (const juce::String& i) { for (auto& s : sources) if (s.id == i) return &s; return nullptr; }
    const Source* Project::source (const juce::String& i) const { for (auto& s : sources) if (s.id == i) return &s; return nullptr; }
    juce::String Project::laneName (const juce::String& lane) const
    {
        if (lane == "fx1") return "Transitions";
        if (lane == "fx2") return "Impacts";
        if (auto* s = source (lane)) return s->name;
        return lane;
    }
    std::vector<juce::String> Project::laneOrder (const Arrangement& a) const
    {
        std::vector<juce::String> out;
        std::vector<const Source*> list; for (auto& s : sources) if (! s.hidden) list.push_back (&s);
        std::stable_sort (list.begin(), list.end(), [] (auto* x, auto* y) { return (int) x->role < (int) y->role; });
        for (auto* s : list) out.push_back (s->id);
        for (auto& c : a.clips) if (std::find (out.begin(), out.end(), c.lane) == out.end() && c.lane != "fx1" && c.lane != "fx2") out.push_back (c.lane);
        for (auto* fx : { "fx1", "fx2" }) for (auto& c : a.clips) if (c.lane == fx) { out.push_back (fx); break; }
        return out;
    }

    // ---- files -------------------------------------------------------------------------------------
    AudioPtr loadAudio (const juce::File& f, double wanted, juce::String& error)
    {
        juce::AudioFormatManager formats; formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr) { error = f.existsAsFile() ? f.getFileName() + " is not an audio file this app can read" : f.getFileName() + " is missing"; return nullptr; }
        if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0) { error = f.getFileName() + " is empty"; return nullptr; }
        if (reader->lengthInSamples / reader->sampleRate > 1800) { error = f.getFileName() + " is longer than 30 minutes"; return nullptr; }
        auto out = std::make_shared<AudioData>();
        const int n = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> b (2, n);
        if (! reader->read (&b, 0, n, 0, true, true)) { error = f.getFileName() + " could not be read to the end"; return nullptr; }
        for (int c = 0; c < 2; ++c) { auto* d = b.getWritePointer (c); for (int i = 0; i < n; ++i) if (! std::isfinite (d[i])) d[i] = 0; }
        if (wanted > 0 && std::abs (wanted - reader->sampleRate) > 0.5)
        {
            const double ratio = reader->sampleRate / wanted; const int m = (int) std::floor (n / ratio);
            // a low-pass first when going down, so nothing folds back
            if (ratio > 1) for (int k = 0; k < 2; ++k) for (int c = 0; c < 2; ++c) { juce::IIRFilter x; x.setCoefficients (juce::IIRCoefficients::makeLowPass (reader->sampleRate, wanted * 0.45)); x.processSamples (b.getWritePointer (c), n); }
            juce::AudioBuffer<float> r (2, m);
            juce::AudioBuffer<float> padded (2, n + 400); padded.clear(); for (int c = 0; c < 2; ++c) padded.copyFrom (c, 0, b, c, 0, n);
            for (int c = 0; c < 2; ++c)
            {
                juce::WindowedSincInterpolator s; const int late = (int) std::round (s.getBaseLatency());
                std::vector<float> t ((size_t) (m + (int) (late / ratio) + 8), 0.0f);
                s.process (ratio, padded.getReadPointer (c), t.data(), (int) t.size());
                const int skip = (int) std::round (late / ratio);
                r.copyFrom (c, 0, t.data() + juce::jmin (skip, (int) t.size() - m), m);
            }
            b = std::move (r);
        }
        out->rate = wanted > 0 ? wanted : reader->sampleRate;
        out->audio = std::move (b);
        return out;
    }

    bool saveWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate, int bits, juce::String& error)
    {
        f.getParentDirectory().createDirectory();
        const auto temp = f.getSiblingFile (f.getFileNameWithoutExtension() + "." + newId() + ".part");
        {
            std::unique_ptr<juce::OutputStream> stream (temp.createOutputStream());
            if (stream == nullptr) { error = "Cannot write in " + f.getParentDirectory().getFullPathName(); return false; }
            juce::WavAudioFormat wav;
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (bits).withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint : juce::AudioFormatWriterOptions::SampleFormat::integral));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples())) { writer = nullptr; temp.deleteFile(); error = "Cannot write " + f.getFileName(); return false; }
        }
        if (! temp.moveFileTo (f)) { temp.deleteFile(); error = "Cannot replace " + f.getFileName(); return false; }
        return true;
    }

    // ---- saving ------------------------------------------------------------------------------------
    using Obj = juce::DynamicObject;
    static juce::var object (std::initializer_list<std::pair<const char*, juce::var>> list) { auto* o = new Obj(); for (auto& x : list) o->setProperty (x.first, x.second); return o; }
    template <typename T> static juce::var numbers (const std::vector<T>& v) { juce::Array<juce::var> a; for (auto x : v) a.add (x); return a; }
    template <typename T> static std::vector<T> numbersFrom (const juce::var& v) { std::vector<T> out; if (auto* a = v.getArray()) for (auto& x : *a) out.push_back ((T) (double) x); return out; }

    static juce::var settingsVar (const Settings& s)
    {
        return object ({ { "minutes", s.minutes }, { "profile", s.profile }, { "shape", s.shape }, { "density", s.density }, { "variation", s.variation }, { "fidelity", s.fidelity }, { "complexity", s.complexity }, { "transforms", s.transforms },
                         { "drums", s.drums }, { "bass", s.bass }, { "music", s.music }, { "vocals", s.vocals }, { "breaks", s.breaks }, { "buildUps", s.buildUps }, { "seed", (juce::int64) s.seed } });
    }
    static Settings settingsFrom (const juce::var& v)
    {
        Settings s; if (! v.isObject()) return s;
        const auto f = [&] (const char* id, float d) { return juce::jlimit (0.0f, 1.0f, (float) v.getProperty (id, d)); };
        s.minutes = juce::jlimit (0.5, 12.0, (double) v.getProperty ("minutes", 5.0)); s.profile = juce::jlimit (0, 2, (int) v.getProperty ("profile", 1)); s.shape = juce::jlimit (0, 3, (int) v.getProperty ("shape", 0));
        s.density = f ("density", 0.6f); s.variation = f ("variation", 0.5f); s.fidelity = f ("fidelity", 0.6f); s.complexity = f ("complexity", 0.5f); s.transforms = f ("transforms", 0.5f);
        s.drums = f ("drums", 0.5f); s.bass = f ("bass", 0.5f); s.music = f ("music", 0.5f); s.vocals = f ("vocals", 0.5f);
        s.breaks = juce::jlimit (0, 2, (int) v.getProperty ("breaks", 1)); s.buildUps = v.getProperty ("buildUps", true); s.seed = (juce::uint32) (juce::int64) v.getProperty ("seed", 1);
        return s;
    }

    static juce::var arrangementVar (const Arrangement& a)
    {
        juce::Array<juce::var> sections, clips;
        for (auto& s : a.sections) sections.add (object ({ { "id", s.id }, { "type", sectionName (s.type) }, { "name", s.name }, { "start", s.startBar }, { "bars", s.bars }, { "energy", s.energy }, { "locked", s.locked }, { "seed", (juce::int64) s.seed } }));
        for (auto& c : a.clips)
        {
            juce::Array<juce::var> chain;
            for (auto& t : c.chain) { auto* o = new Obj(); o->setProperty ("op", opName (t.op)); o->setProperty ("on", t.enabled); auto* v = new Obj(); for (auto& x : t.values) v->setProperty (x.first, x.second); o->setProperty ("values", v); chain.add (o); }
            clips.add (object ({ { "id", c.id }, { "name", c.name }, { "source", c.source }, { "lane", c.lane }, { "start", c.start }, { "length", c.length }, { "sourceStart", c.sourceStart }, { "sourceLength", c.sourceLength }, { "chain", chain },
                { "gain", c.gainDb }, { "fadeIn", c.fadeIn }, { "fadeOut", c.fadeOut }, { "tail", c.tail }, { "manual", c.manual }, { "muted", c.muted }, { "purpose", c.purpose }, { "variantOf", c.variantOf }, { "engine", c.engine } }));
        }
        auto& q = a.quality;
        return object ({ { "id", a.id }, { "reference", a.reference }, { "name", a.name }, { "made", a.made.toMilliseconds() }, { "settings", settingsVar (a.settings) }, { "sections", sections }, { "clips", clips },
            { "quality", numbers<float> ({ q.energyFit, q.development, q.variety, q.identity, q.harmony, q.transitions, q.rhythm }) } });
    }
    static Arrangement arrangementFrom (const juce::var& v)
    {
        Arrangement a; a.id = v["id"].toString(); a.name = v["name"].toString(); a.reference = v["reference"].toString(); a.made = juce::Time ((juce::int64) v["made"]); a.settings = settingsFrom (v["settings"]);
        if (auto* list = v["sections"].getArray()) for (auto& x : *list)
        {
            Section s; s.id = x["id"].toString(); s.type = sectionFrom (x["type"].toString()); s.name = x["name"].toString(); s.startBar = juce::jmax (0, (int) x["start"]); s.bars = juce::jlimit (1, 512, (int) x["bars"]); s.energy = (float) (double) x["energy"]; s.locked = x["locked"]; s.seed = (juce::uint32) (juce::int64) x["seed"];
            a.sections.push_back (s);
        }
        if (auto* list = v["clips"].getArray()) for (auto& x : *list)
        {
            Clip c; c.id = x["id"].toString(); c.name = x["name"].toString(); c.source = x["source"].toString(); c.lane = x["lane"].toString();
            c.start = juce::jmax (0.0, (double) x["start"]); c.length = juce::jlimit (0.0625, 4096.0, (double) x["length"]); c.sourceStart = juce::jmax (0.0, (double) x["sourceStart"]); c.sourceLength = juce::jlimit (0.0625, 4096.0, (double) x["sourceLength"]);
            c.gainDb = juce::jlimit (-60.0f, 12.0f, (float) (double) x["gain"]); c.fadeIn = juce::jmax (0.0, (double) x["fadeIn"]); c.fadeOut = juce::jmax (0.0, (double) x["fadeOut"]); c.tail = juce::jlimit (0.0, 64.0, (double) x["tail"]);
            c.manual = x["manual"]; c.muted = x["muted"]; c.purpose = x["purpose"].toString(); c.variantOf = x["variantOf"].toString(); c.engine = x.getProperty ("engine", 1);
            if (auto* chain = x["chain"].getArray()) for (auto& y : *chain)
                for (int i = 0; i < numOps; ++i) if (y["op"].toString() == opNames[i])
                {
                    auto t = Transform::make ((Op) i); t.enabled = y.getProperty ("on", true);
                    for (auto& p : opParameters (t.op)) if (y["values"].hasProperty (p.id)) t.values[p.id] = juce::jlimit (p.low, p.high, (float) (double) y["values"][p.id]);
                    c.chain.push_back (t);
                }
            if (c.id.isEmpty()) c.id = newId();
            a.clips.push_back (c);
        }
        if (const auto q = numbersFrom<float> (v["quality"]); q.size() == 7) a.quality = { q[0], q[1], q[2], q[3], q[4], q[5], q[6] };
        if (a.id.isEmpty()) a.id = newId();
        return a;
    }

    static juce::var referenceVar (const ReferenceModel& r)
    {
        juce::Array<juce::var> list; for (auto& s : r.sections) list.add (object ({ { "type", sectionName (s.type) }, { "start", s.startBar }, { "bars", s.bars }, { "energy", s.energy }, { "confidence", s.confidence } }));
        return object ({ { "name", r.name }, { "file", r.file.getFullPathName() }, { "bpm", r.bpm }, { "seconds", r.seconds }, { "firstBeat", r.firstBeat }, { "confidence", r.confidence }, { "bars", r.bars }, { "sections", list }, { "energy", numbers (r.energy) }, { "density", numbers (r.density) }, { "low", numbers (r.low) }, { "mid", numbers (r.mid) }, { "high", numbers (r.high) }, { "peaks", numbers (r.peaks) } });
    }
    static std::shared_ptr<ReferenceModel> referenceFrom (const juce::var& r)
    {
        auto m = std::make_shared<ReferenceModel>(); m->name = r["name"].toString(); m->file = juce::File (r["file"].toString()); m->bpm = r["bpm"]; m->seconds = r["seconds"]; m->firstBeat = r["firstBeat"]; m->confidence = (float) (double) r["confidence"]; m->bars = r["bars"];
        if (auto* a = r["sections"].getArray()) for (auto& x : *a) m->sections.push_back ({ sectionFrom (x["type"].toString()), (int) x["start"], (int) x["bars"], (float) (double) x["energy"], (float) (double) x["confidence"] });
        m->energy = numbersFrom<float> (r["energy"]); m->density = numbersFrom<float> (r["density"]); m->low = numbersFrom<float> (r["low"]); m->mid = numbersFrom<float> (r["mid"]); m->high = numbersFrom<float> (r["high"]); m->peaks = numbersFrom<float> (r["peaks"]);
        return m;
    }
    void Project::addReference (std::shared_ptr<ReferenceModel> m)
    {
        reference = m; for (auto& r : references) if (r->file == m->file && m->file != juce::File()) { r = m; return; }
        references.push_back (m);
    }

    juce::var Project::toVar() const
    {
        juce::Array<juce::var> src, ver, ch, ln;
        for (auto& s : sources)
            src.add (object ({ { "id", s.id }, { "name", s.name }, { "origin", s.origin }, { "file", s.file.getFullPathName() }, { "relative", file != juce::File() ? s.file.getRelativePathFrom (file.getParentDirectory()) : juce::String() }, { "parent", s.parent },
                { "role", roleName (s.role) }, { "confidence", s.roleConfidence }, { "byHand", s.roleByHand }, { "gain", s.gainDb }, { "mute", s.mute }, { "solo", s.solo }, { "hidden", s.hidden }, { "priority", s.priority }, { "excluded", s.excluded }, { "bpm", s.bpm }, { "firstBeat", s.firstBeat }, { "colour", s.colour } }));
        for (auto& a : versions) ver.add (arrangementVar (a));
        for (auto& c : chords) ch.add (c);
        for (auto& l : lanes) ln.add (object ({ { "id", l.first }, { "gain", l.second.gainDb }, { "mute", l.second.mute }, { "solo", l.second.solo } }));
        juce::Array<juce::var> refs; for (auto& r : references) refs.add (referenceVar (*r));
        return object ({ { "app", "djs-arrangement-architect" }, { "format", projectFormat }, { "engine", engineVersion }, { "name", name }, { "bpm", bpm }, { "sourceBpm", sourceBpm }, { "bpmConfidence", bpmConfidence }, { "beatsPerBar", beatsPerBar }, { "key", key }, { "keyConfidence", keyConfidence }, { "chords", ch }, { "rate", rate },
            { "loopBars", loopBars }, { "loopStart", loopStart }, { "assets", assets.getFullPathName() }, { "settings", settingsVar (settings) }, { "sources", src }, { "versions", ver }, { "active", active }, { "compare", compare }, { "lanes", ln }, { "reference", reference != nullptr ? referenceVar (*reference) : juce::var() }, { "references", refs }, { "referenceIndex", referenceIndex() } });
    }

    std::unique_ptr<Project> Project::fromVar (const juce::var& v, const juce::File& f, juce::String& error)
    {
        if (v["app"].toString() != "djs-arrangement-architect") { error = f.getFileName() + " is not an Arrangement Architect project"; return nullptr; }
        if ((int) v["format"] > projectFormat) { error = f.getFileName() + " was made by a newer version of the app"; return nullptr; }
        auto p = std::make_unique<Project>();
        p->file = f; p->name = v["name"].toString(); p->bpm = juce::jlimit (40.0, 300.0, (double) v.getProperty ("bpm", 120)); p->sourceBpm = juce::jlimit (40.0, 300.0, (double) v.getProperty ("sourceBpm", p->bpm)); p->bpmConfidence = (float) (double) v["bpmConfidence"];
        p->beatsPerBar = juce::jlimit (2, 7, (int) v.getProperty ("beatsPerBar", 4)); p->key = v["key"].toString(); p->keyConfidence = (float) (double) v["keyConfidence"]; p->rate = juce::jlimit (8000.0, 192000.0, (double) v.getProperty ("rate", 44100));
        p->loopBars = juce::jlimit (1, 64, (int) v.getProperty ("loopBars", 8)); p->loopStart = juce::jmax (0, (int) v["loopStart"]); p->assets = juce::File (v["assets"].toString()); p->settings = settingsFrom (v["settings"]); p->active = v.getProperty ("active", -1); p->compare = v.getProperty ("compare", -1);
        if (auto* a = v["chords"].getArray()) for (auto& x : *a) p->chords.push_back (x.toString());
        if (auto* a = v["sources"].getArray()) for (auto& x : *a)
        {
            Source s; s.id = x["id"].toString(); s.name = x["name"].toString(); s.origin = x["origin"].toString(); s.parent = x["parent"].toString(); s.role = roleFrom (x["role"].toString()); s.roleConfidence = (float) (double) x["confidence"]; s.roleByHand = x["byHand"];
            s.gainDb = juce::jlimit (-60.0f, 12.0f, (float) (double) x["gain"]); s.mute = x["mute"]; s.solo = x["solo"]; s.hidden = x["hidden"]; s.priority = x["priority"]; s.excluded = x["excluded"]; s.bpm = x["bpm"]; s.firstBeat = x["firstBeat"]; s.colour = x["colour"];
            // beside the project first: the folder may have been moved
            const auto rel = x["relative"].toString();
            s.file = rel.isNotEmpty() && f != juce::File() && f.getParentDirectory().getChildFile (rel).existsAsFile() ? f.getParentDirectory().getChildFile (rel) : juce::File (x["file"].toString());
            s.missing = ! s.file.existsAsFile();
            p->sources.push_back (s);
        }
        if (auto* a = v["versions"].getArray()) for (auto& x : *a) p->versions.push_back (arrangementFrom (x));
        if (auto* a = v["lanes"].getArray()) for (auto& x : *a) p->lanes[x["id"].toString()] = { x["id"].toString(), (float) (double) x["gain"], (bool) x["mute"], (bool) x["solo"] };
        if (auto* a = v["references"].getArray()) for (auto& x : *a) p->references.push_back (referenceFrom (x));
        if (const int k = v.getProperty ("referenceIndex", -1); juce::isPositiveAndBelow (k, (int) p->references.size())) p->reference = p->references[(size_t) k];
        else if (v["reference"].isObject()) p->addReference (referenceFrom (v["reference"]));      // 0.1.0 kept only one
        if (! juce::isPositiveAndBelow (p->active, (int) p->versions.size())) p->active = p->versions.empty() ? -1 : 0;
        if (! juce::isPositiveAndBelow (p->compare, (int) p->versions.size())) p->compare = -1;
        return p;
    }

    bool Project::save (const juce::File& f, juce::String& error)
    {
        const auto old = file; file = f;
        juce::TemporaryFile temp (f);
        if (! temp.getFile().replaceWithText (juce::JSON::toString (toVar())) || ! temp.overwriteTargetFileWithTemporary()) { file = old; error = "The project could not be saved in " + f.getParentDirectory().getFullPathName(); return false; }
        return true;
    }
    std::unique_ptr<Project> Project::load (const juce::File& f, juce::String& error)
    {
        juce::var v; const auto r = juce::JSON::parse (f.loadFileAsString(), v);
        if (r.failed()) { error = f.getFileName() + " is damaged: " + r.getErrorMessage(); return nullptr; }
        return fromVar (v, f, error);
    }

    juce::StringArray Project::repair()
    {
        juce::StringArray out;
        for (auto& s : sources) { s.missing = ! s.file.existsAsFile(); if (s.missing) out.add ("Missing: " + s.file.getFileName()); }
        for (auto& a : versions)
        {
            const auto before = a.clips.size();
            std::erase_if (a.clips, [this] (auto& c) { return source (c.source) == nullptr || c.length <= 0; });
            if (a.clips.size() != before) out.add (a.name + ": " + juce::String ((int) (before - a.clips.size())) + " clips without a source removed");
            std::sort (a.sections.begin(), a.sections.end(), [] (auto& x, auto& y) { return x.startBar < y.startBar; });
            int at = 0; bool moved = false;
            for (auto& s : a.sections) { if (s.startBar != at) { s.startBar = at; moved = true; } at = s.endBar(); }
            if (moved) out.add (a.name + ": sections put back in line");
        }
        return out;
    }
}
