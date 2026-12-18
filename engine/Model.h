#pragma once
// The project: source tracks, arrangements (versions), sections, clips and their transformations. No interface code.
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace arch
{
    inline constexpr int engineVersion = 1;       // part of every clip: the same version renders the same audio
    inline constexpr int projectFormat = 1;

    using Progress = std::function<bool (float done)>;      // returns false to cancel

    // ---- audio -------------------------------------------------------------------------------------
    struct AudioData
    {
        juce::AudioBuffer<float> audio;           // always stereo
        double rate = 44100;
        int frames() const { return audio.getNumSamples(); }
        double seconds() const { return frames() / rate; }
    };
    using AudioPtr = std::shared_ptr<const AudioData>;
    AudioPtr loadAudio (const juce::File&, double wantedRate, juce::String& error);      // wantedRate 0 = as it is
    bool saveWav (const juce::File&, const juce::AudioBuffer<float>&, double rate, int bits, juce::String& error);

    // ---- roles of the tracks -----------------------------------------------------------------------
    enum class Role { kick, snare, hats, percussion, bass, chords, pad, lead, arp, vocal, fx, unclassified };
    inline constexpr int numRoles = 12;
    const char* roleName (Role);
    Role roleFrom (const juce::String&);
    inline bool isDrum (Role r) { return r == Role::kick || r == Role::snare || r == Role::hats || r == Role::percussion; }
    inline bool isTonal (Role r) { return r == Role::bass || r == Role::chords || r == Role::pad || r == Role::lead || r == Role::arp || r == Role::vocal; }

    struct Hit { double beat = 0; float strength = 0; };
    struct SourceAnalysis
    {
        double bars = 0;                          // length on the project's grid
        int patternBars = 0;                      // how many bars before it repeats
        std::vector<float> barLevel;              // rms of each bar, dB
        std::vector<float> barDensity;            // onsets in each bar
        std::vector<int> barGroup;                // bars that sound the same share a number
        std::vector<Hit> hits;
        float low = 0, mid = 0, high = 0;         // share of the energy
        float percussive = 0, tonal = 0;          // 0..1
        float loudness = -90;                     // dB rms of what is not silence
        float peak = 0;
        int strongestHit = -1;                    // index into hits
    };

    struct Source
    {
        juce::String id, name, origin;            // origin: "file", "capture", "split of <name>"
        juce::File file;
        juce::String parent;                      // the source it was split from
        Role role = Role::unclassified; float roleConfidence = 0; bool roleByHand = false;
        float gainDb = 0; bool mute = false, solo = false, hidden = false;       // hidden: replaced by its split parts
        int priority = 0;                         // -1 rarely used, 0 normal, 1 featured
        bool excluded = false;                    // never used by the engine
        double bpm = 0;                           // its own tempo
        double firstBeat = 0;                     // seconds to its first downbeat
        int colour = 0;
        bool missing = false;
        std::shared_ptr<SourceAnalysis> analysis;
        AudioPtr audio;                           // at the project's rate
    };

    // ---- transformations ---------------------------------------------------------------------------
    enum class Op { stretch, pitch, reverse, rearrange, stutter, repeat, resample, lowpass, highpass, gate, delay, reverb, transient, level, beatMute, noise };
    inline constexpr int numOps = 16;
    const char* opName (Op);
    struct OpParameter { const char* id; const char* name; const char* unit; float low, high, standard; };
    const std::vector<OpParameter>& opParameters (Op);

    struct Transform
    {
        Op op = Op::repeat;
        std::map<juce::String, float> values;
        bool enabled = true;
        float get (const char* id) const;
        static Transform make (Op, std::initializer_list<std::pair<const char*, float>> = {});
        juce::String text() const;                // "Low-pass 300 Hz > 18 kHz"
        bool operator== (const Transform& o) const { return op == o.op && values == o.values && enabled == o.enabled; }
    };

    // ---- arrangement -------------------------------------------------------------------------------
    enum class SectionType { intro, mainIntro, groove, theme, breakdown, buildUp, drop, mainDrop, variation, outro };
    inline constexpr int numSectionTypes = 10;
    const char* sectionName (SectionType);
    SectionType sectionFrom (const juce::String&);

    struct Section
    {
        juce::String id; SectionType type = SectionType::intro;
        juce::String name;                        // empty = the type's
        int startBar = 0, bars = 8;
        float energy = 0.5f;                      // the energy it was planned with
        bool locked = false;
        juce::uint32 seed = 0;
        int endBar() const { return startBar + bars; }
        juce::String title() const { return name.isNotEmpty() ? name : juce::String (sectionName (type)); }
    };

    struct Clip
    {
        juce::String id, name, source, lane;      // lane: a source id, or "fx1" / "fx2" for transitions
        double start = 0, length = 16;            // beats in the arrangement
        double sourceStart = 0, sourceLength = 16;// beats in the source
        std::vector<Transform> chain;
        float gainDb = 0; double fadeIn = 0, fadeOut = 0, tail = 0;     // beats; tail: what delay and reverb leave after the end
        bool manual = false, muted = false;
        juce::String purpose;                     // why the engine put it there
        juce::String variantOf;                   // the clip it was made from
        int engine = engineVersion;
        double end() const { return start + length; }
        juce::String soundKey() const;            // everything that changes its sound, except gain and place
    };

    struct Settings
    {
        double minutes = 5; int profile = 1;      // 0 conservative, 1 progressive, 2 creative
        int shape = 0;                            // 0 club, 1 song, 2 short edit, 3 reference
        float density = 0.6f, variation = 0.5f, fidelity = 0.6f;      // simple
        float complexity = 0.5f, transforms = 0.5f, drums = 0.5f, bass = 0.5f, music = 0.5f, vocals = 0.5f;  // advanced
        int breaks = 1;                           // 0 none, 1 automatic, 2 more
        bool buildUps = true;
        juce::uint32 seed = 1;
        bool operator== (const Settings&) const = default;
    };

    struct Quality { float energyFit = 0, development = 0, variety = 0, identity = 0, harmony = 0, transitions = 0, rhythm = 0; float total() const; };

    struct Lane { juce::String id; float gainDb = 0; bool mute = false, solo = false; };

    struct Arrangement
    {
        juce::String id, name;
        juce::Time made;
        Settings settings;
        juce::String reference;                   // the song whose structure it follows; empty = none
        std::vector<Section> sections;
        std::vector<Clip> clips;
        Quality quality;
        int bars() const { int b = 0; for (auto& s : sections) b = juce::jmax (b, s.endBar()); return b; }
        double beats (int beatsPerBar) const;      // the end of the last clip or section
        const Section* sectionAt (double bar) const;
        Clip* clip (const juce::String& id);
        const Clip* clip (const juce::String& id) const;
    };

    // ---- reference ---------------------------------------------------------------------------------
    struct ReferenceSection { SectionType type = SectionType::intro; int startBar = 0, bars = 8; float energy = 0, confidence = 0; };
    struct ReferenceModel
    {
        juce::String name; juce::File file;
        double bpm = 0, seconds = 0, firstBeat = 0; float confidence = 0;
        int bars = 0;
        std::vector<ReferenceSection> sections;
        std::vector<float> energy, density, low, mid, high;        // per bar, 0..1
        std::vector<float> peaks;                                  // the waveform, for the picture
    };

    // ---- project -----------------------------------------------------------------------------------
    struct Project
    {
        juce::File file;                          // the .djsarch file; empty until saved
        juce::File assets;                        // where captured and split audio goes
        juce::String name { "Untitled" };
        double bpm = 120, sourceBpm = 120; float bpmConfidence = 0;
        int beatsPerBar = 4;
        juce::String key; float keyConfidence = 0;
        std::vector<juce::String> chords;         // one per bar of the loop
        double rate = 44100;
        int loopBars = 8, loopStart = 0;          // the part of the material the engine works on
        Settings settings;
        std::vector<Source> sources;
        std::vector<Arrangement> versions;
        int active = -1, compare = -1;
        std::vector<std::shared_ptr<ReferenceModel>> references;      // every song opened
        std::shared_ptr<ReferenceModel> reference;                   // the one followed, one of them
        int referenceIndex() const { for (size_t i = 0; i < references.size(); ++i) if (references[i] == reference) return (int) i; return -1; }
        /** In place of the one of the same file, or after the others. It becomes the one followed. */
        void addReference (std::shared_ptr<ReferenceModel>);
        std::map<juce::String, Lane> lanes;

        Arrangement* arrangement() { return juce::isPositiveAndBelow (active, (int) versions.size()) ? &versions[(size_t) active] : nullptr; }
        const Arrangement* arrangement() const { return juce::isPositiveAndBelow (active, (int) versions.size()) ? &versions[(size_t) active] : nullptr; }
        Source* source (const juce::String& id);
        const Source* source (const juce::String& id) const;
        double framesPerBeat() const { return rate * 60.0 / bpm; }
        juce::String laneName (const juce::String& lane) const;
        /** The lanes of an arrangement, in the order of the timeline. */
        std::vector<juce::String> laneOrder (const Arrangement&) const;

        juce::var toVar() const;
        static std::unique_ptr<Project> fromVar (const juce::var&, const juce::File&, juce::String& error);
        bool save (const juce::File&, juce::String& error);
        static std::unique_ptr<Project> load (const juce::File&, juce::String& error);
        /** Files that are not there any more, clips without a source, clips that overlap. Returns what was repaired. */
        juce::StringArray repair();
    };

    juce::String newId();
    juce::String barText (double beat, int beatsPerBar);      // 33.1
}
