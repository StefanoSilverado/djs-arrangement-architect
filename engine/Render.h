#pragma once
// From a clip to audio: every transformation, the mix, and the split of a stereo loop. Deterministic, message-thread free.
#include "Model.h"

namespace arch
{
    /** The sound of a clip, without its place, gain and fades. Clips with the same soundKey share one. */
    struct Rendered
    {
        juce::AudioBuffer<float> audio;           // preroll + frames, or one pass of the loop
        int preroll = 0;                          // frames before the start, faded in to join what plays before without a click
        int loop = 0;                             // > 0: the audio is this long and repeats until the end
        int frames = 0, tail = 0;                 // length of the clip, and what rings after it
        static constexpr int peakStep = 256;
        std::vector<float> low, high;             // the waveform, one pair per peakStep frames of the audio
        size_t bytes() const { return sizeof (float) * 2 * (size_t) audio.getNumSamples(); }
    };
    using RenderedPtr = std::shared_ptr<const Rendered>;

    inline int prerollFrames (double rate) { return (int) (rate * 0.003); }
    RenderedPtr renderClip (const Clip&, const Project&);

    /** A clip ready to be mixed. */
    struct PlayClip
    {
        RenderedPtr sound; juce::int64 start = 0; float gain = 1; int fadeIn = 0, fadeOut = 0; juce::String clip;      // clip: its id
        juce::int64 first() const { return start - (sound->preroll > 0 || sound->loop > 0 ? 192 : 0); }
        juce::int64 last() const { return start + sound->frames + sound->tail; }
    };
    /** Adds the clip to a block that begins at position. No allocation, no lock: the audio thread uses it. */
    void addClip (const PlayClip&, float* left, float* right, juce::int64 position, int count) noexcept;

    /** Keeps rendered clips so that only what changed is rendered again. */
    class RenderCache
    {
    public:
        RenderedPtr get (const Clip&, const Project&);
        void keepOnly (const std::vector<juce::String>& keys);
        size_t bytes() const;
        void clear() { const juce::ScopedLock sl (lock); map.clear(); }
    private:
        mutable juce::CriticalSection lock;
        std::map<juce::String, RenderedPtr> map;
    };

    struct LaneMix { juce::String lane; std::vector<PlayClip> clips; float gain = 1; bool audible = true; };
    struct Mix
    {
        std::vector<LaneMix> lanes;
        juce::int64 frames = 0;
        float trim = 1;                           // keeps the sum under the ceiling; the same for playing and exporting
        std::vector<float> energy, loudness;      // per bar, 0..1 and dB
    };
    using MixPtr = std::shared_ptr<const Mix>;
    inline constexpr float ceilingDb = -0.5f;

    /** Renders what is missing and measures the result. Null when cancelled. early: called when it can be heard, before it is measured, with the trim given. */
    MixPtr buildMix (const Project&, const Arrangement&, RenderCache&, const Progress&, const std::function<void (MixPtr)>& early = {}, float trim = 1);
    /** Applies the lanes' gain, mute and solo of the project to a mix. */
    void applyLanes (Mix&, const Project&);
    /** lane < 0: the sum of the audible lanes; otherwise one lane. Muted lanes are silent. */
    juce::AudioBuffer<float> bounce (const Mix&, int lane, juce::int64 from = 0, juce::int64 to = -1, const Progress& = {});

    juce::AudioBuffer<float> timeStretch (const juce::AudioBuffer<float>&, int outFrames, double rate, bool percussive, bool circular);

    /** Splits a loop in three layers that add up to it exactly: low end, hits, music. */
    struct Split { juce::AudioBuffer<float> low, hits, music; };
    std::unique_ptr<Split> splitLoop (const juce::AudioBuffer<float>&, double rate, const Progress&);
}
