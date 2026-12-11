#pragma once
// What the material is like: tempo, key, energy, what each track plays, where it repeats; and the structure of a reference.
#include "Model.h"

namespace arch
{
    struct BarFeatures { int bars = 0; std::vector<float> loudness, energy, density, low, mid, high; };      // loudness in dB, the rest 0..1
    /** One value per bar. energy mixes loudness, onsets, spread and lows: a break can be quiet and still full. */
    BarFeatures barFeatures (const juce::AudioBuffer<float>&, double rate, double firstBar, double framesPerBar);

    struct Tempo { double bpm = 0; float confidence = 0; double firstBeat = 0; juce::String how; };
    /** name: a tempo in the file's name is believed first. loop: its length is probably a whole number of bars. */
    Tempo estimateTempo (const juce::AudioBuffer<float>&, double rate, const juce::String& name, bool loop, int beatsPerBar);
    double tempoInName (const juce::String&);

    struct KeyResult { juce::String name; float confidence = 0; };
    using Chroma = std::array<float, 12>;
    Chroma chromaOf (const juce::AudioBuffer<float>&, double rate, int from, int to);
    KeyResult keyOf (const Chroma&);
    juce::String chordOf (const Chroma&);

    /** Everything about one source. Sets its role unless the user chose one. */
    std::shared_ptr<SourceAnalysis> analyseSource (Source&, const Project&);
    /** Tempo, key, chords and the part of the material to work on, from all sources together. keepTempo: the user set it. */
    void analyseProject (Project&, bool keepTempo, const Progress&);

    std::shared_ptr<ReferenceModel> analyseReference (const juce::AudioBuffer<float>&, double rate, const juce::String& name, const Progress&, juce::String& error);
}
