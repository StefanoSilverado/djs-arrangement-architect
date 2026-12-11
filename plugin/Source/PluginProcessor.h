#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "ListenerLink.h"

/** DJS Listener: passes the audio through untouched and, when Arrangement Architect is armed, copies it to shared memory. */
class ListenerProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    ListenerProcessor();
    ~ListenerProcessor() override { stopTimer(); }
    const juce::String getName() const override { return "djs-listener"; }
    void prepareToPlay (double sampleRate, int) override { rate = sampleRate; prepared = true; }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    juce::String typedName() const { const juce::ScopedLock sl (lock); return name; }
    void setTypedName (const juce::String&);
    juce::String shownName() const { const juce::ScopedLock sl (lock); return name.isNotEmpty() ? name : fromHost; }
    juce::String hostName() const { const juce::ScopedLock sl (lock); return fromHost; }
    juce::String identity() const { const juce::ScopedLock sl (lock); return id; }
    archlink::Writer::State linkState() const { return writer.state(); }
    archlink::AppState appState() const { return writer.appState(); }
    bool isSending() const { return writer.isSending(); }
    bool hostPlays() const { return plays; }
    int linkedCount() const { return writer.linkedCount(); }
    float takePeak() { return peak.exchange (0.0f); }
    void housekeeping() { timerCallback(); }      // for tests, which have no message loop

private:
    void timerCallback() override;
    archlink::Writer writer;
    std::atomic<bool> prepared { false }, plays { false };
    std::atomic<float> peak { 0.0f };
    std::atomic<double> rate { 44100 };
    mutable juce::CriticalSection lock;       // names and identity; never taken by the audio thread
    juce::String name, fromHost, id = juce::Uuid().toString();
    juce::uint32 colour = 0;
};
