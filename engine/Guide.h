#pragma once
// How to rebuild the arrangement in a DAW. Every line comes from a clip that exists; nothing is made up.
#include "Render.h"

namespace arch
{
    enum class Ease { exact, rebuild, manual };      // copy and move / with an effect and the values given / by hand, or use the exported audio
    const char* easeName (Ease);
    struct GuideLine { Ease ease = Ease::exact; juce::String text; };
    struct GuideEntry
    {
        juce::String clip, lane, track, section, title, where, from;      // where: "Bars 17 - 24", from: "Kick, bars 1.1 - 5.1"
        double start = 0, length = 0; bool changed = false; Ease ease = Ease::exact;
        std::vector<GuideLine> lines;
    };
    struct Guide { std::vector<GuideEntry> entries; std::vector<juce::String> before; };      // before: what to do first
    Guide makeGuide (const Project&, const Arrangement&);
    juce::String guideText (const Project&, const Arrangement&, const Guide&);
    /** The operations, for other programs. */
    juce::var operationsReport (const Project&, const Arrangement&);
    bool writeGuidePdf (const juce::File&, const Project&, const Arrangement&, const Guide&, juce::String& error);
}
