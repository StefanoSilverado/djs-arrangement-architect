#pragma once
#include "Render.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace arch::app
{
    struct AudioConfig { juce::String output; int outputFirst = 0; double rate = 0; int buffer = 0; };

    /** Plays an arrangement clip by clip, as it would be exported. Two can be loaded: changing between them is immediate and
        keeps the place. The audio thread never allocates, locks or frees. */
    class Player : private juce::AudioIODeviceCallback
    {
    public:
        Player() = default;
        ~Player() override;
        /** slot 0: the arrangement; 1: the one it is compared with; 2: a source on its own. */
        void setMix (int slot, MixPtr, double projectRate);
        MixPtr mix (int slot) const { return mixes[(size_t) slot]; }
        void select (int slot);
        int selected() const { return slot; }
        juce::String play (bool);
        bool isPlaying() const { return playing; }
        /** In frames at the project's rate. */
        juce::int64 position() const { return heard; }
        juce::int64 length() const { return mixes[(size_t) slot] != nullptr ? mixes[(size_t) slot]->frames : 0; }
        void seek (juce::int64 frame);
        void setLoop (bool on, juce::int64 from, juce::int64 to);
        void setVolume (float v) { volume = v; }
        float takePeak (int c) { return peaks[(size_t) c].exchange (0.0f); }
        float takeLanePeak (int lane) { return juce::isPositiveAndBelow (lane, (int) lanePeaks.size()) ? lanePeaks[(size_t) lane].exchange (0.0f) : 0.0f; }
        /** Frees what the audio thread has let go. A few times a second. */
        void tidy();

        juce::AudioDeviceManager& deviceManager() { return devices; }
        const AudioConfig& audio() const { return config; }
        void useConfig (const AudioConfig& c) { config = c; }
        juce::String setAudio (const AudioConfig&);
        juce::StringArray deviceNames();
        void playTestTone() { toneLeft = (int) deviceRate.load(); }

        /** For the tests: blocks without a device. */
        void prepareWithoutDevice (double rate) { deviceRate = rate; }
        void forcePlaying (bool on) { playing = on; }
        void renderBlock (float* left, float* right, int samples);

    private:
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice* d) override { deviceRate = d->getCurrentSampleRate(); }
        void audioDeviceStopped() override {}
        juce::String applyConfig();
        void publish();
        void fetch (const Mix&, float* left, float* right, juce::int64 at, int count) noexcept;
        void produce (float* left, float* right, int count) noexcept;

        static constexpr int maximum = 512, room = 4096;
        std::array<MixPtr, 3> mixes; int slot = 0; std::vector<MixPtr> kept; AudioConfig config; bool deviceOpen = false; double ownRate = 44100;
        juce::AudioDeviceManager devices;

        juce::SpinLock swap; MixPtr next; bool changed = false, rewind = false; std::atomic<juce::int64> jump { -1 };      // the audio thread only tries the lock

        // audio thread
        MixPtr current; juce::int64 at = 0; double fraction = 0; float shade = 0, lastVolume = 1;
        std::array<float, room> inL {}, inR {}, laneL {}, laneR {}, oldL {}, oldR {}; std::array<float, 4> pastL {}, pastR {};
        double tone = 0;

        std::atomic<bool> playing { false }, loop { false };
        std::atomic<juce::int64> heard { 0 }, loopFrom { 0 }, loopTo { 0 };
        std::atomic<double> deviceRate { 44100 }, rate { 44100 };
        std::atomic<float> volume { 1 };
        std::atomic<int> toneLeft { 0 };
        std::array<std::atomic<float>, 2> peaks {}; std::array<std::atomic<float>, 64> lanePeaks {};
    };
}
