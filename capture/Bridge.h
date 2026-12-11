#pragma once
// DJS Local Bridge: one capture session, from "armed" to finished files. A thread of the app; nothing here touches the interface.
#include "ListenerLink.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>

namespace arch
{
    class Bridge : private juce::Thread
    {
    public:
        enum class State { idle, armed, recording, paused, finalizing, imported, failed };
        struct Track { juce::String name, identity; int slot = -1; juce::uint32 colour = 0; bool alive = true; float level = 0; juce::int64 frames = 0; juce::uint64 lost = 0; bool timeline = true; juce::File file; };
        struct Status
        {
            State state = State::idle; juce::String message; std::vector<Track> tracks;
            double seconds = 0, rate = 0, tempo = 0, startBeat = 0; int beatsPerBar = 4;
            bool appears (State s) const { return state == s; }
        };
        static const char* stateName (State);

        Bridge();
        ~Bridge() override;
        /** The plugins there are now, and the state of the session. Any thread. */
        Status status() const;
        /** Arms every plugin. Recording begins when the DAW plays and audio really arrives. */
        juce::String arm (const juce::File& folder);
        /** Ends now: what was recorded is finished, or the waiting ends. */
        void stop();
        /** Throws the session away. */
        void cancel();
        void reset();
        std::function<void()> onChange;      // called on the bridge's thread

        static constexpr double startWindow = 0.35, resumeWindow = 1.2;      // seconds: to agree on a start; a pause shorter than this is a pause

    private:
        struct Lane
        {
            archlink::Reader reader; Track track; std::unique_ptr<juce::AudioFormatWriter> writer; juce::File file;
            struct Piece { juce::int64 at; std::vector<float> left, right; };
            std::deque<Piece> waiting;                 // until the common start is known
            juce::int64 written = 0;                   // frames in the file: also the place of the next one
            juce::int64 freeRun = -1;                  // for a host without a timeline
        };
        void run() override;
        void poll();
        void session();
        bool openFiles();
        void put (Lane&, juce::int64 place, const std::vector<float>&, const std::vector<float>&);
        void finish();
        void set (State, const juce::String& = {});
        mutable juce::CriticalSection lock;
        Status now; archlink::Registrar registrar; std::vector<std::unique_ptr<Lane>> lanes; juce::File folder;
        std::atomic<bool> wantArm { false }, wantStop { false }, wantCancel { false }, wantReset { false };
        juce::int64 origin = -1; juce::uint32 firstSeen = 0, stoppedAt = 0; double startBeat = 0, rate = 0, tempo = 0; int bpb = 4; juce::String session_;
    };
}
