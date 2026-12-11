#pragma once
// The engine that turns material into an arrangement. Same material, settings and seed: same arrangement.
#include "Model.h"

namespace arch
{
    /** Sections for a length, a shape and a profile. Uses the reference when the settings ask for it. */
    std::vector<Section> planSections (const Project&, const Settings&);
    /** A new arrangement: several attempts, the best one kept. Null when there is nothing to arrange or it is cancelled. */
    std::unique_ptr<Arrangement> generate (const Project&, const Settings&, const Progress&);

    struct Scope { juce::String section, lane; };      // empty = everything
    /** Does part of an arrangement again. Locked sections and clips changed by hand stay. Returns how many clips are new. */
    int regenerate (const Project&, Arrangement&, const Scope&, juce::uint32 seed);

    Quality judge (const Project&, const Arrangement&);
    /** The energy a section of this type usually has. */
    float usualEnergy (SectionType);
    /** The part of a source that repeats, in beats. */
    juce::Range<double> material (const Project&, const Source&);
    /** Another version of a clip, with transformations that suit its track and section. */
    Clip variant (const Project&, const Arrangement&, const Clip&, juce::uint32 seed);
}
