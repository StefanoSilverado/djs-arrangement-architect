#include "Arranger.h"
#include <set>

namespace arch
{
    using T = SectionType;
    namespace
    {
        // how much each role belongs in each section. 0: only if there is nothing else
        constexpr float fit[numSectionTypes][numRoles] {
            // kick snare hats perc bass chords pad lead arp vocal fx  unclassified
            { .85f, .25f, .80f, .75f, .10f, .30f, .45f, .05f, .30f, .10f, 0, .30f },      // intro
            { 1.0f, .70f, .90f, .90f, .55f, .50f, .50f, .15f, .40f, .15f, 0, .40f },      // main intro
            { 1.0f, .90f, .90f, .90f, 1.0f, .65f, .40f, .30f, .50f, .30f, 0, .55f },      // groove
            { 1.0f, .90f, .80f, .80f, 1.0f, .95f, .60f, .75f, .60f, .75f, 0, .70f },      // theme
            { 0.0f, .05f, .20f, .25f, .10f, 1.0f, 1.0f, .65f, .70f, .95f, 0, .60f },      // breakdown
            { .12f, .45f, .75f, .60f, .10f, .85f, .70f, .50f, .80f, .50f, 0, .55f },      // build-up
            { 1.0f, 1.0f, .95f, .90f, 1.0f, .90f, .50f, 1.0f, .70f, .75f, 0, .80f },      // drop
            { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, .80f, 1.0f, .90f, .90f, 0, .90f },      // main drop
            { 1.0f, .90f, .85f, .90f, .95f, .55f, .70f, .45f, 1.0f, .55f, 0, .60f },      // variation
            { 1.0f, .50f, .90f, .85f, .30f, .20f, .40f, .02f, .12f, .05f, 0, .20f } };    // outro
        constexpr float usual[] { .28f, .42f, .58f, .70f, .30f, .62f, .92f, 1.0f, .82f, .30f };
        constexpr float weight[] { 1.0f, .5f, .45f, .4f, .9f, .6f, .4f, .5f, .4f, .5f, .2f, .5f };      // how much a role adds to the energy

        struct Dice
        {
            juce::Random r; explicit Dice (juce::int64 seed) : r (seed) { r.nextInt(); }
            float f() { return r.nextFloat(); }
            bool chance (float p) { return r.nextFloat() < p; }
            int pick (int n) { return r.nextInt (juce::jmax (1, n)); }
        };
        juce::int64 mixSeed (juce::uint32 a, int b) { return (juce::int64) a * 2654435761LL + (juce::int64) b * 40503LL + 12345; }

        struct Track
        {
            const Source* s; juce::Range<double> part; bool kick = false, oneShot = false, riser = false;
            Role role() const { return s->role; }
        };
        std::vector<Track> tracksOf (const Project& p)
        {
            std::vector<Track> out;
            for (auto& s : p.sources)
            {
                if (s.hidden || s.excluded || s.audio == nullptr || s.analysis == nullptr || s.analysis->loudness < -70) continue;
                Track t { &s, material (p, s) };
                t.kick = s.role == Role::kick || (isDrum (s.role) && s.analysis->low > 0.45f) || (s.origin.startsWith ("split") && s.role == Role::bass);
                t.oneShot = s.role == Role::fx;
                const auto& l = s.analysis->barLevel; t.riser = t.oneShot && l.size() >= 2 && l.back() > l.front() + 1.5f;
                out.push_back (t);
            }
            std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return (int) a.role() < (int) b.role(); });
            return out;
        }

        struct Planner
        {
            const Project& p; const Settings& s; std::vector<Section> sections; std::vector<Track> tracks; std::vector<Clip> clips;
            const int bpb; const float crea, vary, faith;

            Planner (const Project& project, const Settings& set, std::vector<Section> plan) : p (project), s (set), sections (std::move (plan)), tracks (tracksOf (project)), bpb (project.beatsPerBar),
                crea ((float) set.profile * 0.5f), vary (juce::jlimit (0.0f, 1.0f, set.variation * (0.6f + 0.4f * (float) set.profile))), faith (set.fidelity) {}

            float amount (Role r) const { return isDrum (r) ? s.drums : r == Role::bass ? s.bass : r == Role::vocal ? s.vocals : s.music; }
            /** Whether a transformation is used: more with variation and complexity, less with fidelity, for the kind of track. */
            bool wants (Dice& d, Role r, float base) const { return d.chance (juce::jlimit (0.0f, 0.97f, base * (0.35f + 1.3f * vary) * (1.25f - 0.6f * faith) * (0.4f + 1.2f * amount (r)) * (0.5f + s.transforms))); }

            Clip make (const Track& t, double start, double length, const juce::String& purpose) const
            {
                Clip c; c.id = {}; c.source = t.s->id; c.lane = t.s->id; c.start = start; c.length = length; c.sourceStart = t.part.getStart(); c.sourceLength = t.part.getLength();
                c.purpose = purpose; c.chain.push_back (Transform::make (Op::repeat));
                return c;
            }
            /** Any track that plays: a clip needs a source, white noise does not use it. */
            const Track* anyTrack() const { for (auto& t : tracks) if (! t.oneShot) return &t; return nullptr; }
            /** Filtered white noise: the only sound of risers, rolls, swells, impacts and fills, so they never clash with the material. */
            Clip noiseClip (const Track& t, Dice& d, double start, double length, const juce::String& purpose, float decay, std::vector<Transform> shape) const
            {
                Clip c = make (t, start, length, purpose); c.sourceStart = 0; c.sourceLength = length;
                c.chain = { Transform::make (Op::noise, { { "seed", (float) (1 + d.pick (998)) }, { "decay", decay } }) };
                for (auto& x : shape) c.chain.push_back (std::move (x));
                return c;
            }
            void place (Clip c, const juce::String& name) { if (c.length < 0.01) return; c.name = name; clips.push_back (std::move (c)); }

            // ---- which tracks play in each phrase ---------------------------------------------------
            struct Phrase { double start, length; float energy; std::vector<int> active; };
            std::vector<Phrase> phrasesOf (size_t index, Dice& d) const
            {
                const auto& sec = sections[index]; std::vector<Phrase> out;
                const int size = sec.bars >= 16 ? 8 : sec.bars >= 8 ? 4 : juce::jmax (1, sec.bars);
                const float before = index > 0 ? sections[index - 1].energy : sec.energy * 0.5f, after = index + 1 < sections.size() ? sections[index + 1].energy : 0.05f;
                for (int at = 0; at < sec.bars; at += size)
                {
                    const float x = sec.bars > size ? (float) at / (float) (sec.bars - size) : 0.5f;
                    // within a section the energy leans towards where it is going
                    float e = sec.energy;
                    if (sec.type == T::intro) e += (x - 0.6f) * 0.28f; else if (sec.type == T::outro) e -= (x - 0.3f) * 0.30f;
                    else if (sec.type == T::buildUp) e += (x - 0.5f) * 0.2f; else if (sec.type == T::breakdown) e += (x - 0.7f) * 0.18f;
                    else e += (x - 0.5f) * 0.12f * (after > before ? 1.0f : 0.4f);
                    out.push_back ({ (double) at * bpb, (double) juce::jmin (size, sec.bars - at) * bpb, juce::jlimit (0.05f, 1.0f, e), {} });
                }
                std::vector<int> players; for (int i = 0; i < (int) tracks.size(); ++i) if (! tracks[(size_t) i].oneShot) players.push_back (i);
                if (players.empty()) return out;
                const bool high = sec.type == T::drop || sec.type == T::mainDrop;
                std::vector<float> luck; for (auto& t : tracks) { juce::ignoreUnused (t); luck.push_back (d.f()); }
                std::vector<int> last;
                for (auto& ph : out)
                {
                    std::vector<std::pair<float, int>> score; std::map<Role, int> same;
                    for (int i : players)
                    {
                        const auto& t = tracks[(size_t) i]; float v = fit[(int) sec.type][(int) t.role()];
                        if (t.kick && ! isDrum (t.role())) v = juce::jmin (v, fit[(int) sec.type][0]);
                        if (t.kick && (sec.type == T::breakdown || sec.type == T::buildUp)) v = juce::jmin (v, 0.06f);
                        if (v > 0.02f) v += 0.14f * (float) t.s->priority + (luck[(size_t) i] - 0.5f) * (0.14f + 0.30f * vary) + (std::find (last.begin(), last.end(), i) != last.end() ? 0.22f : 0.0f);
                        score.push_back ({ v, i });
                    }
                    std::sort (score.begin(), score.end(), [] (auto& a, auto& b) { return a.first > b.first; });
                    // a second track of the same kind waits for the fuller moments
                    for (auto& x : score) { const int k = same[tracks[(size_t) x.second].role()]++; x.first -= (float) k * (high ? 0.10f : 0.28f); }
                    std::sort (score.begin(), score.end(), [] (auto& a, auto& b) { return a.first > b.first; });
                    const int n = (int) players.size();
                    int want = juce::roundToInt ((float) n * (0.16f + 0.84f * ph.energy) * (0.70f + 0.55f * s.density));
                    want = juce::jlimit (juce::jmin (n, ph.energy > 0.35f ? 2 : 1), n, want);
                    for (auto& [v, i] : score) if ((int) ph.active.size() < want && (v >= 0.12f || ph.active.empty())) ph.active.push_back (i);
                    if (ph.energy > 0.5f && (high || sec.type == T::groove || sec.type == T::theme || sec.type == T::variation))      // a groove needs its floor
                        for (bool bass : { false, true })
                        {
                            const auto is = [&] (int i) { return bass ? tracks[(size_t) i].role() == Role::bass : tracks[(size_t) i].kick; };
                            if (std::none_of (ph.active.begin(), ph.active.end(), is)) for (int i : players) if (is (i)) { ph.active.push_back (i); break; }
                        }
                    std::sort (ph.active.begin(), ph.active.end());
                    last = ph.active;
                }
                return out;
            }

            const Track* find (std::initializer_list<Role> roles, Dice* d = nullptr) const
            {
                for (auto r : roles) { std::vector<const Track*> f; for (auto& t : tracks) if (t.role() == r && ! t.oneShot) f.push_back (&t); if (! f.empty()) return f[d != nullptr ? (size_t) d->pick ((int) f.size()) : 0]; }
                return nullptr;
            }
            /** One hit of a track, cut from just before its attack. */
            Clip hit (const Track& t, double start, double length, double take, const juce::String& purpose) const
            {
                auto c = make (t, start, length, purpose); c.chain.clear();
                const auto& a = *t.s->analysis; double at = 0;
                if (a.strongestHit >= 0) at = a.hits[(size_t) a.strongestHit].beat;
                const auto& hs = a.hits; float top = 0;      // the strongest in the part being used
                for (auto& h : hs) if (t.part.contains (h.beat) && h.strength > top) { top = h.strength; at = h.beat; }
                const double grid = std::round (at * 4) / 4; c.sourceStart = std::abs (grid - at) < 0.06 ? grid : at; c.sourceLength = take;
                return c;
            }

            // ---- the clips of a section ------------------------------------------------------------
            void section (size_t index, const std::vector<std::vector<Phrase>>& all)
            {
                const auto& sec = sections[index]; const auto& phrases = all[index];
                Dice d (mixSeed (sec.seed, 1000 + (int) sec.type));
                const double start = sec.startBar * bpb, length = sec.bars * bpb, end = start + length;
                const bool isLast = index + 1 == sections.size();
                const T next = isLast ? T::outro : sections[index + 1].type;
                const bool intoDrop = next == T::drop || next == T::mainDrop, intoBreak = next == T::breakdown;
                // silence before a drop: a beat, or half a bar
                const double gap = sec.type == T::buildUp && intoDrop && d.chance (0.35f + 0.35f * crea) ? (d.chance (0.5f) ? 1.0 : 2.0) : 0.0;

                for (int ti = 0; ti < (int) tracks.size(); ++ti)
                {
                    const auto& t = tracks[(size_t) ti]; if (t.oneShot) continue;
                    Dice td (mixSeed (sec.seed, 31 * ti + 7));
                    const auto playing = [&] (int ph) { return ph >= 0 && ph < (int) phrases.size() && std::find (phrases[(size_t) ph].active.begin(), phrases[(size_t) ph].active.end(), ti) != phrases[(size_t) ph].active.end(); };
                    const auto before = [&] { return index > 0 && ! all[index - 1].empty() && std::find (all[index - 1].back().active.begin(), all[index - 1].back().active.end(), ti) != all[index - 1].back().active.end(); };
                    bool heard = false; for (size_t k = 0; k < index; ++k) for (auto& ph : all[k]) heard = heard || std::find (ph.active.begin(), ph.active.end(), ti) != ph.active.end();
                    for (int a = 0; a < (int) phrases.size(); ++a)
                    {
                        if (! playing (a)) continue;
                        int b = a; while (playing (b + 1)) ++b;
                        const double from = start + phrases[(size_t) a].start, to = start + phrases[(size_t) b].start + phrases[(size_t) b].length;
                        stretchOf (t, td, sec, from, to, a == 0 ? before() : false, heard || a > 0, b + 1 == (int) phrases.size(), next, intoDrop, intoBreak, isLast, gap, end);
                        heard = true; a = b;
                    }
                }
                transitions (index, d, start, end, gap, intoDrop, intoBreak, isLast);
            }

            /** One track playing without a break from "from" to "to" in a section: one or more clips. */
            void stretchOf (const Track& t, Dice& d, const Section& sec, double from, double to, bool wasPlaying, bool heard, bool toTheEnd, T next, bool intoDrop, bool intoBreak, bool isLast, double gap, double sectionEnd)
            {
                const auto role = t.role(); const auto name = t.s->name; const auto where = sec.title();
                const bool drum = isDrum (role), tonal = isTonal (role) || role == Role::unclassified;
                double stop = to; if (toTheEnd && gap > 0 && role != Role::vocal) stop = sectionEnd - gap;
                const double bar = bpb;

                // a fill takes the last bar (or half of it) before the section changes
                double fill = 0; Clip fillClip; juce::String fillName;
                if (toTheEnd && ! isLast && gap == 0 && stop - from >= 8 * bar)
                {
                    if (t.kick && wants (d, role, 1.1f)) { fill = crea > 0.4f && d.chance (0.5f) ? bar : bar / 2; fillName = {}; }      // the kick steps out
                    else if ((role == Role::snare || role == Role::percussion || role == Role::hats) && s.profile > 0 && wants (d, role, 0.55f))
                    {
                        // a roll of filtered noise, brighter for the hats
                        fill = bar; const bool hats = role == Role::hats;
                        fillClip = noiseClip (t, d, stop - fill, fill, "Fill into " + juce::String (sectionName (next)), hats ? 0.12f : 0.25f,
                            { Transform::make (Op::stutter, { { "from", 1.0f }, { "to", hats ? 0.125f : 0.25f } }),
                              Transform::make (Op::highpass, { { "from", hats ? 5000.0f : 700.0f }, { "to", hats ? 8000.0f : 2500.0f } }),
                              Transform::make (Op::lowpass, { { "from", hats ? 12000.0f : 6000.0f }, { "to", hats ? 16000.0f : 12000.0f }, { "resonance", 0.9f } }),
                              Transform::make (Op::level, { { "from", -16.0f }, { "to", -6.0f } }) });
                        fillName = "Noise roll";
                    }
                }
                const double bodyEnd = stop - fill;

                // long stretches are cut where the phrase turns, so every piece can be different
                const double piece = sec.bars >= 16 && s.complexity > 0.3f ? 8 * bar : 16 * bar;
                int n = 0; const bool sweepIn = tonal && role != Role::vocal && ! heard && (sec.type == T::intro || sec.type == T::mainIntro || sec.type == T::groove);
                std::vector<Transform> lastChain;
                for (double at = from; at < bodyEnd - 1e-6; at += piece, ++n)
                {
                    const double len = juce::jmin (piece, bodyEnd - at); const bool first = n == 0, last = at + len >= bodyEnd - 1e-6;
                    auto c = make (t, at, len, where); juce::String label = name + " - " + where; auto& chain = c.chain;
                    // the loop turns with the section, also when the track enters later
                    const double period = t.part.getLength(); double shift = std::fmod (at - sec.startBar * bar, period); if (shift < 0) shift += period;
                    const bool wraps = t.s->analysis->bars * bpb <= period + 0.01;
                    c.sourceStart = t.part.getStart() + shift; c.sourceLength = wraps ? period : period - shift;
                    if (! wraps && c.sourceLength < juce::jmin (len, period) - 0.01) { c.sourceLength = juce::jmin (c.sourceLength, len); }

                    // ---- the shape of the sound in this section
                    const bool low = sec.type == T::intro || sec.type == T::outro || sec.type == T::breakdown || sec.type == T::buildUp;
                    if (sec.type == T::buildUp)
                    {
                        if (drum && ! t.kick) { chain.push_back (Transform::make (Op::highpass, { { "from", 60 }, { "to", 420.0f + 500 * vary } })); label = name + " - rising"; c.purpose = "Thins out towards the drop"; }
                        else if (t.kick || role == Role::bass) { chain.push_back (Transform::make (Op::highpass, { { "from", 30 }, { "to", 260 } })); c.purpose = "The lows go away before the drop"; }
                        else if (role != Role::vocal)
                        {
                            chain.push_back (Transform::make (Op::highpass, { { "from", 40 }, { "to", 320.0f + 300 * vary } }));
                            if (s.profile > 0) chain.push_back (Transform::make (Op::lowpass, { { "from", 1800 }, { "to", 16000 }, { "resonance", 1.2f } }));
                            if (s.profile > 0 && wants (d, role, 0.6f)) chain.push_back (Transform::make (Op::gate, { { "division", len > 4 * bar ? 0.5f : 0.25f }, { "depth", 55.0f + 35 * vary }, { "duty", 55 } }));
                            c.purpose = "Opens up towards the drop";
                        }
                    }
                    else if (sweepIn && first)
                    {
                        chain.push_back (Transform::make (Op::lowpass, { { "from", role == Role::bass ? 120.0f : 320.0f }, { "to", role == Role::bass ? 900.0f : 5000.0f + 9000 * sec.energy }, { "resonance", 1.0f } }));
                        c.fadeIn = juce::jmin (4 * bar, len / 2); c.purpose = "First heard, filtered"; label = name + " - opening";
                    }
                    else if (sec.type == T::breakdown && first)
                    {
                        if (drum && ! t.kick) { chain.push_back (Transform::make (Op::highpass, { { "from", 350 }, { "to", 350 } })); c.gainDb = -3; c.purpose = "Only the top of the drums"; }
                        else if (t.kick || role == Role::bass) { chain.push_back (Transform::make (Op::highpass, { { "from", 220 }, { "to", 220 } })); chain.push_back (Transform::make (Op::reverb, { { "size", 70 }, { "mixFrom", 25 }, { "mix", 35 } })); c.gainDb = -2; c.purpose = "The same part without its lows"; }
                        else if (s.profile > 0 && role != Role::vocal) { chain.push_back (Transform::make (Op::reverb, { { "size", 80 }, { "mixFrom", 12 }, { "mix", 22.0f + 26 * vary } })); c.purpose = "Wider in the breakdown"; }
                    }
                    else if (sec.type == T::breakdown && tonal && last && role != Role::vocal && role != Role::bass && next == T::buildUp && wants (d, role, 0.8f)) { chain.push_back (Transform::make (Op::lowpass, { { "from", 16000 }, { "to", 1800 }, { "resonance", 1.1f } })); c.purpose = "Closes before the build-up opens it again"; }
                    else if (sec.type == T::outro && last)
                    {
                        if (drum || t.kick) { if (! t.kick) { chain.push_back (Transform::make (Op::highpass, { { "from", 30 }, { "to", 500 } })); } c.fadeOut = t.kick ? 0 : juce::jmin (len, 4 * bar); }
                        else { chain.push_back (Transform::make (Op::lowpass, { { "from", 14000 }, { "to", 350 } })); c.fadeOut = juce::jmin (len, 8 * bar); }
                        c.purpose = "Leaves";
                    }
                    else if (sec.type == T::intro && role == Role::hats && first && ! heard) { c.fadeIn = juce::jmin (len, 4 * bar); c.purpose = "Comes in slowly"; }

                    // ---- variations of what has been heard already
                    if (heard && ! low && role != Role::vocal)
                    {
                        const bool var = sec.type == T::variation; const float more = var ? 1.0f : 0.45f;
                        if (tonal && role != Role::bass && s.profile > 0)
                        {
                            if ((role == Role::chords || role == Role::pad) && wants (d, role, 0.6f * more)) { chain.push_back (Transform::make (Op::gate, { { "division", 0.5f }, { "depth", 45.0f + 40 * vary }, { "duty", 60 } })); label = name + " - gated"; c.purpose = "Same chords, chopped rhythm"; }
                            else if ((role == Role::arp || role == Role::lead) && wants (d, role, 0.5f * more)) { chain.push_back (Transform::make (Op::delay, { { "time", 0.75f }, { "feedback", 35.0f + 20 * vary }, { "mix", 18.0f + 16 * vary } })); label = name + " - echoes"; c.purpose = "The same line with echoes"; }
                            if (s.profile == 2 && (role == Role::arp || role == Role::lead || role == Role::chords) && wants (d, role, 0.5f * more)) { chain.insert (chain.begin(), Transform::make (Op::rearrange, { { "division", role == Role::chords ? 2.0f : 1.0f }, { "seed", (float) (1 + d.pick (98)) } })); label = name + " - cut up"; c.purpose = "The same sounds in another order"; }
                        }
                        if (drum && ! t.kick && s.profile > 0 && wants (d, role, 0.35f * more)) { chain.push_back (Transform::make (Op::transient, { { "attack", 2.0f + 3 * vary }, { "sustain", -3.0f - 6 * vary } })); label = name + " - tight"; c.purpose = "Shorter and sharper"; }
                        else if (role == Role::percussion && ! t.kick && s.profile == 2 && wants (d, role, 0.5f * more)) { chain.insert (chain.begin(), Transform::make (Op::rearrange, { { "division", 0.5f }, { "seed", (float) (1 + d.pick (98)) } })); label = name + " - cut up"; c.purpose = "Same hits, another pattern"; }
                        if (role == Role::bass && s.profile > 0 && wants (d, role, 0.28f * more)) { chain.push_back (Transform::make (Op::beatMute, { { "mask", (float) (1 << 15) } })); c.purpose = "A breath at the end of the phrase"; }
                    }
                    // a small breath at the end of each phrase
                    if (t.kick && ! last && ! low && wants (d, role, 0.55f)) { chain.push_back (Transform::make (Op::beatMute, { { "mask", (float) (d.chance (0.6f) ? 1 << 15 : (1 << 14) | (1 << 15)) } })); c.purpose = "The kick leaves room at the end of the phrase"; }
                    // the last word, thrown into space
                    if (last && toTheEnd && intoBreak && (role == Role::lead || role == Role::vocal || role == Role::arp) && s.profile > 0 && wants (d, role, 0.8f)) { chain.push_back (Transform::make (Op::delay, { { "time", 0.75f }, { "feedback", 62 }, { "mix", 38 }, { "onlyEnd", (float) bpb } })); c.tail = 2 * bar; c.purpose = "Its echo falls into the breakdown"; label = name + " - thrown"; }
                    // the same again joins the previous piece instead of making a new one
                    if (n > 0 && ! clips.empty() && clips.back().lane == c.lane && chain.size() == 1 && clips.back().chain.size() == 1 && clips.back().fadeOut <= 0 && std::abs (clips.back().end() - c.start) < 1e-6 && c.fadeOut <= 0 && wraps && std::abs (std::fmod (clips.back().length, period)) < 1e-6) { clips.back().length += c.length; continue; }
                    place (c, label);
                }
                if (fill > 0 && fillName.isNotEmpty()) place (fillClip, name + " - " + fillName.toLowerCase());
                juce::ignoreUnused (wasPlaying, intoDrop);
            }

            void transitions (size_t index, Dice& d, double start, double end, double gap, bool intoDrop, bool intoBreak, bool isLast)
            {
                const auto& sec = sections[index]; const double bar = bpb; const bool arrival = sec.type == T::drop || sec.type == T::mainDrop;
                std::vector<const Track*> shots; for (auto& t : tracks) if (t.oneShot) shots.push_back (&t);
                // ---- into the next section
                if (sec.type == T::buildUp)
                {
                    const double len = juce::jmin (sec.bars * bar, sec.bars >= 8 ? 8 * bar : 4 * bar);
                    if (const auto* t = anyTrack())
                    {
                        auto c = noiseClip (*t, d, end - gap - len, len, "A roll of noise that speeds up into the drop", 0.3f,
                            { Transform::make (Op::stutter, { { "from", 1.0f }, { "to", s.profile == 0 ? 0.5f : s.profile == 1 ? 0.25f : 0.125f } }),
                              Transform::make (Op::highpass, { { "from", 300 }, { "to", 1200.0f + 1800 * vary } }),
                              Transform::make (Op::lowpass, { { "from", 3000 }, { "to", 12000 }, { "resonance", 1.0f } }),
                              Transform::make (Op::level, { { "from", -22 }, { "to", -8 } }) });
                        c.lane = "fx2"; place (c, t->s->name + " - noise roll");
                        const double rise = juce::jmin (sec.bars * bar, 8 * bar);
                        auto r = noiseClip (*t, d, end - gap - rise, rise, "A noise riser, ending on the drop", 0.0f,
                            { Transform::make (Op::highpass, { { "from", 200 }, { "to", 2500 }, { "resonance", 0.8f } }),
                              Transform::make (Op::lowpass, { { "from", 900 }, { "to", 16000 }, { "resonance", 1.6f } }),
                              Transform::make (Op::level, { { "from", -30 }, { "to", -8 } }) });
                        r.lane = "fx1"; place (r, t->s->name + " - noise riser");
                    }
                }
                const bool swell = ! isLast && (intoDrop || intoBreak || sections[index + 1].type == T::theme || sections[index + 1].type == T::variation || sections[index + 1].type == T::outro);
                if (swell && ! (sec.type == T::buildUp && intoDrop) && (intoDrop || d.chance (0.35f + 0.5f * vary)))
                    if (const auto* t = anyTrack())
                    {
                        const double len = intoDrop ? 2 * bar : bar;
                        auto c = noiseClip (*t, d, end - gap - len, len, intoDrop ? "A swell of noise into the drop" : "A swell of noise into the next section", 0.0f,
                            { Transform::make (Op::highpass, { { "from", 220 }, { "to", 220 } }),
                              Transform::make (Op::lowpass, { { "from", 500 }, { "to", 9000 }, { "resonance", 1.0f } }),
                              Transform::make (Op::level, { { "from", -28 }, { "to", -9 } }) });
                        c.lane = "fx2"; place (c, t->s->name + " - noise swell");
                    }
                // ---- arriving
                if (index == 0) return;
                const bool marks = arrival || sec.type == T::theme || sec.type == T::breakdown || sec.type == T::variation || sec.type == T::outro;
                if (marks && ! shots.empty())
                {
                    const auto& t = *shots[(size_t) d.pick ((int) shots.size())]; const double own = juce::jmin (t.s->analysis->bars * bpb, 4 * bar);
                    auto c = make (t, start, own, "Marks the start of the section"); c.sourceStart = 0; c.sourceLength = own; c.chain.clear(); if (! arrival) c.gainDb = -4; place (c, t.s->name + " - accent");
                }
                else if (arrival || (sec.type == T::breakdown && s.profile > 0))
                    if (const auto* t = anyTrack())
                    {
                        auto c = noiseClip (*t, d, start, bar, arrival ? "An impact of noise" : "A burst of noise falling into the breakdown", 1.5f,
                            { Transform::make (Op::highpass, { { "from", 120 }, { "to", 120 } }),
                              Transform::make (Op::lowpass, { { "from", 12000 }, { "to", 400 }, { "resonance", 0.8f } }),
                              Transform::make (Op::reverb, { { "size", 95 }, { "mixFrom", 55 }, { "mix", 60 } }) });
                        c.lane = "fx2"; c.tail = 2 * bar; c.gainDb = arrival ? -4.0f : -8.0f;
                        place (c, t->s->name + " - noise impact");
                    }
                // the highs of the drums fall away into a breakdown
                if (sec.type == T::breakdown && s.profile > 0 && d.chance (0.3f + 0.5f * vary))
                    if (const auto* t = find ({ Role::hats, Role::percussion, Role::snare }))
                    {
                        auto c = make (*t, start, 2 * bar, "The drums sink into the breakdown"); c.lane = "fx1"; c.chain.push_back (Transform::make (Op::lowpass, { { "from", 9000 }, { "to", 250 }, { "resonance", 1.3f } })); c.chain.push_back (Transform::make (Op::reverb, { { "size", 80 }, { "mixFrom", 20 }, { "mix", 60 } })); c.fadeOut = 2 * bar; c.gainDb = -3;
                        place (c, t->s->name + " - falling");
                    }
            }

            /** Clips of one lane never play over each other. */
            void tidy()
            {
                std::stable_sort (clips.begin(), clips.end(), [] (auto& a, auto& b) { return a.lane != b.lane ? a.lane < b.lane : a.start < b.start; });
                std::vector<Clip> out;
                for (auto& c : clips)
                {
                    if (! out.empty() && out.back().lane == c.lane && out.back().end() > c.start + 1e-6)
                    {
                        if (c.start - out.back().start < 0.24) out.pop_back(); else { out.back().length = c.start - out.back().start; out.back().fadeOut = juce::jmin (out.back().fadeOut, out.back().length); }
                    }
                    out.push_back (c);
                }
                clips = std::move (out);
                // names follow from place and content, so the same arrangement always gets the same ones
                std::map<juce::String, int> used;
                for (auto& c : clips) { const auto base = juce::String::toHexString ((juce::int64) (c.lane + "|" + juce::String (c.start, 3) + "|" + c.soundKey()).hashCode64()); const int k = used[base]++; c.id = "c" + base + (k > 0 ? "-" + juce::String (k) : juce::String()); }
            }

            void run()
            {
                std::vector<std::vector<Phrase>> all;
                for (size_t i = 0; i < sections.size(); ++i) { Dice d (mixSeed (sections[i].seed, 1)); all.push_back (phrasesOf (i, d)); }
                for (size_t i = 0; i < sections.size(); ++i) section (i, all);
                tidy();
            }
        };
    }

    float usualEnergy (SectionType t) { return usual[(int) t]; }

    juce::Range<double> material (const Project& p, const Source& s)
    {
        const double bars = s.analysis != nullptr ? s.analysis->bars : p.loopBars;
        if (bars <= p.loopBars) return { 0.0, bars * p.beatsPerBar };
        const double start = juce::jlimit (0.0, juce::jmax (0.0, bars - p.loopBars), (double) p.loopStart);
        return { start * p.beatsPerBar, juce::jmin (bars, start + p.loopBars) * p.beatsPerBar };
    }

    // ---- the plan ----------------------------------------------------------------------------------
    std::vector<Section> planSections (const Project& p, const Settings& s)
    {
        struct Item { T type; float energy; int least, most, order; bool on = false; };      // order: 0 always there, then the order in which they are added
        const double wanted = s.minutes * p.bpm / p.beatsPerBar;
        std::vector<Section> out;
        const auto add = [&] (T type, int bars, float energy) { Section x; x.id = "s" + juce::String ((int) out.size() + 1); x.type = type; x.bars = bars; x.energy = energy; x.startBar = out.empty() ? 0 : out.back().endBar(); x.seed = (juce::uint32) (mixSeed (s.seed, (int) out.size() * 17 + 3) & 0x7fffffff); out.push_back (x); };

        if (s.shape == 3 && p.reference != nullptr && ! p.reference->sections.empty())
        {
            // the reference gives proportions and energy, never audio
            int total = 0; for (auto& r : p.reference->sections) total += r.bars;
            for (auto& r : p.reference->sections) { const int step = r.bars * wanted / total >= 12 ? 8 : 4; add (r.type, juce::jmax (4, juce::roundToInt (r.bars * wanted / total / step) * step), juce::jlimit (0.08f, 1.0f, 0.15f + 0.85f * r.energy)); }
            return out;
        }
        std::vector<Item> items;
        const bool none = s.breaks == 0, more = s.breaks == 2;
        if (s.shape == 1)      // a song: shorter sections, two returns of the theme
            items = { { T::intro, .25f, 4, 8, 0 }, { T::mainIntro, .42f, 4, 8, 3 }, { T::theme, .62f, 8, 16, 0 }, { T::buildUp, .70f, 4, 8, 2 }, { T::drop, .92f, 8, 16, 0 }, { T::variation, .68f, 8, 16, 4 }, { T::breakdown, .30f, 8, 16, none ? 99 : 1 }, { T::buildUp, .66f, 4, 8, none ? 99 : 1 }, { T::mainDrop, 1.0f, 8, 16, 0 }, { T::theme, .72f, 8, 16, more ? 2 : 5 }, { T::outro, .25f, 4, 8, 0 } };
        else if (s.shape == 2) // a short edit
            items = { { T::intro, .30f, 4, 8, 0 }, { T::groove, .60f, 8, 16, 1 }, { T::breakdown, .35f, 4, 8, none ? 99 : 2 }, { T::buildUp, .70f, 4, 8, none ? 99 : 0 }, { T::drop, 1.0f, 8, 16, 0 }, { T::variation, .80f, 8, 16, 3 }, { T::outro, .30f, 4, 8, 0 } };
        else                   // a club track: long ends for the mix, two waves
            items = { { T::intro, .26f, 8, 32, 0 }, { T::mainIntro, .44f, 8, 16, 2 }, { T::groove, .58f, 8, 32, 0 }, { T::theme, .70f, 8, 32, 3 }, { T::breakdown, .30f, 8, 24, none ? 99 : 1 }, { T::buildUp, .62f, 4, 8, none || ! s.buildUps ? 99 : 1 }, { T::drop, .92f, 8, 32, 0 }, { T::variation, .80f, 8, 32, 4 },
                      { T::breakdown, .34f, 8, 16, none ? 99 : more ? 5 : 6 }, { T::buildUp, .66f, 4, 8, none || ! s.buildUps ? 99 : more ? 5 : 6 }, { T::mainDrop, 1.0f, 8, 32, 5 }, { T::outro, .28f, 8, 32, 0 } };
        if (! s.buildUps) for (auto& x : items) if (x.type == T::buildUp) x.order = 99;
        // as many sections as fit at a comfortable length, then each grows until the length is right
        double sum = 0; for (auto& x : items) if (x.order == 0) { x.on = true; sum += x.least; }
        const float comfort = s.shape == 0 ? 1.55f : 1.25f;
        for (int o = 1; o < 99; ++o) { double extra = 0; for (auto& x : items) if (x.order == o) extra += x.least; if (extra > 0 && (sum + extra) * comfort <= wanted + 6) { for (auto& x : items) if (x.order == o) x.on = true; sum += extra; } }
        std::vector<Item> list; for (auto& x : items) if (x.on) list.push_back (x);
        const T growth[] { T::drop, T::groove, T::mainDrop, T::breakdown, T::theme, T::intro, T::outro, T::variation, T::mainIntro, T::buildUp };
        for (bool grew = true; grew && sum + 4 <= wanted;)
        {
            grew = false;
            for (auto type : growth) for (auto& x : list)
                if (x.type == type)
                {
                    const int step = x.least >= 8 ? 8 : 4;
                    if (x.least + step <= x.most && sum + step <= wanted + step / 2.0) { x.least += step; sum += step; grew = true; }
                }
        }
        // longer than everything: another wave before the end
        while (sum + 24 <= wanted && s.shape != 2)
        {
            const auto at = list.end() - 1; std::vector<Item> wave; if (! none) wave.push_back ({ T::breakdown, .36f, 8, 16, 0 }); wave.push_back ({ T::variation, .84f, 16, 16, 0 }); double w = 0; for (auto& x : wave) w += x.least;
            list.insert (at, wave.begin(), wave.end()); sum += w;
        }
        while (sum + 8 <= wanted) { list.back().least += 4; list.front().least += 4; sum += 8; }
        for (auto& x : list) add (x.type, x.least, x.energy);
        return out;
    }

    Quality judge (const Project& p, const Arrangement& a)
    {
        Quality q; const int bars = a.bars(), bpb = p.beatsPerBar; if (bars < 4 || a.clips.empty()) return q;
        std::vector<float> energy ((size_t) bars); std::vector<juce::String> who ((size_t) bars); float all = 1e-6f; double clean = 0, total = 1e-9; int harmonic = 0, harmonicOk = 0, onGrid = 0;
        for (auto& s : p.sources) if (! s.hidden && ! s.excluded && s.role != Role::fx) all += weight[(int) s.role];
        for (auto& c : a.clips)
        {
            const auto* s = p.source (c.source); if (s == nullptr || c.muted) continue;
            int changed = 0; for (auto& t : c.chain) if (t.enabled && t.op != Op::repeat) ++changed;
            total += c.length; clean += changed == 0 ? c.length : changed == 1 ? c.length * 0.6 : c.length * 0.25;
            if (isTonal (s->role)) { ++harmonic; bool ok = true; for (auto& t : c.chain) if (t.op == Op::pitch && t.enabled && std::fmod (std::abs (t.get ("semitones")), 12.0f) > 0.01f) ok = false; harmonicOk += ok; }
            if (std::abs (c.start * 4 - std::round (c.start * 4)) < 0.01) ++onGrid;
            if (c.lane != c.source) continue;
            for (int b = juce::jmax (0, (int) (c.start / bpb)); b < juce::jmin (bars, (int) std::ceil (c.end() / bpb - 1e-6)); ++b) { energy[(size_t) b] += weight[(int) s->role] / all; who[(size_t) b] << c.source.substring (0, 6) << changed; }
        }
        double miss = 0; for (int b = 0; b < bars; ++b) if (const auto* s = a.sectionAt (b)) miss += std::abs (juce::jmin (1.0f, energy[(size_t) b]) - (0.12f + 0.88f * s->energy));
        q.energyFit = (float) juce::jlimit (0.0, 1.0, 1 - 1.6 * miss / bars);
        int longest = 0, run = 0, empty = 0; std::set<juce::String> kinds; for (int b = 0; b < bars; ++b) { run = b > 0 && who[(size_t) b] == who[(size_t) b - 1] ? run + 1 : 1; longest = juce::jmax (longest, run); if (who[(size_t) b].isEmpty()) ++empty; kinds.insert (who[(size_t) b]); }
        q.variety = juce::jlimit (0.0f, 1.0f, 1 - (float) juce::jmax (0, longest - 8) / 24.0f) * juce::jmin (1.0f, (float) kinds.size() / juce::jmax (4.0f, (float) a.sections.size())) * (1 - (float) empty / (float) bars);
        int joins = 0, marked = 0, rises = 0, pairs = 0;
        for (size_t i = 1; i < a.sections.size(); ++i)
        {
            ++joins; const double at = a.sections[i].startBar * bpb; bool device = false, change = false;
            for (auto& c : a.clips) { if ((c.lane.startsWith ("fx") || c.chain.size() > 1) && (std::abs (c.end() - at) <= 2 || std::abs (c.start - at) < 0.1)) device = true; }
            change = who[(size_t) juce::jmin (bars - 1, a.sections[i].startBar)] != who[(size_t) a.sections[i].startBar - 1];
            if (device || change) marked += device && change ? 2 : 1;
            const auto mean = [&] (const Section& s) { float m = 0; for (int b = s.startBar; b < juce::jmin (bars, s.endBar()); ++b) m += energy[(size_t) b]; return m / (float) juce::jmax (1, s.bars); };
            const float de = a.sections[i].energy - a.sections[i - 1].energy; if (std::abs (de) > 0.08f) { ++pairs; rises += (mean (a.sections[i]) - mean (a.sections[i - 1])) * de > 0.005f; }
        }
        q.transitions = joins > 0 ? (float) marked / (float) (2 * joins) : 0; q.development = pairs > 0 ? (float) rises / (float) pairs : 0.5f;
        const float wanted = 0.45f + 0.5f * a.settings.fidelity; q.identity = juce::jlimit (0.0f, 1.0f, 1 - 1.2f * std::abs ((float) (clean / total) - wanted));
        q.harmony = harmonic > 0 ? (float) harmonicOk / (float) harmonic : 1; q.rhythm = (float) onGrid / (float) a.clips.size();
        return q;
    }

    static std::vector<Clip> clipsFor (const Project& p, const Settings& s, const std::vector<Section>& plan) { Planner x (p, s, plan); x.run(); return std::move (x.clips); }

    std::unique_ptr<Arrangement> generate (const Project& p, const Settings& s, const Progress& progress)
    {
        if (tracksOf (p).empty()) return nullptr;
        std::unique_ptr<Arrangement> best; const int tries = 16;
        for (int i = 0; i < tries; ++i)
        {
            if (progress && ! progress ((float) i / tries)) return nullptr;
            auto a = std::make_unique<Arrangement>(); a->settings = s;
            auto local = s; local.seed = s.seed * 131 + (juce::uint32) i;
            a->sections = planSections (p, local); a->clips = clipsFor (p, local, a->sections);
            a->quality = judge (p, *a);
            if (best == nullptr || a->quality.total() > best->quality.total() + 1e-4f) best = std::move (a);
        }
        // an id that does not depend on chance would clash between versions: these two are new each time, the music is not
        best->id = newId(); best->made = juce::Time::getCurrentTime(); if (s.shape == 3 && p.reference != nullptr) best->reference = p.reference->name;
        return best;
    }

    int regenerate (const Project& p, Arrangement& a, const Scope& scope, juce::uint32 seed)
    {
        auto plan = a.sections; int k = 0;
        for (auto& s : plan) { ++k; if (! s.locked && (scope.section.isEmpty() || s.id == scope.section)) s.seed = (juce::uint32) (mixSeed (seed, k * 29 + 5) & 0x7fffffff); }
        const auto fresh = clipsFor (p, a.settings, plan);
        const auto inScope = [&] (const Clip& c) { const Section* s = a.sectionAt (c.start / p.beatsPerBar); if (s == nullptr) return scope.section.isEmpty(); return ! s->locked && (scope.section.isEmpty() || s->id == scope.section) && (scope.lane.isEmpty() || c.lane == scope.lane); };
        std::vector<Clip> kept; for (auto& c : a.clips) if (c.manual || ! inScope (c)) kept.push_back (c);
        int added = 0;
        for (auto c : fresh)
        {
            if (! inScope (c)) continue;
            // a clip made by hand wins over a new one in the same place
            bool hidden = false;
            for (auto& m : kept) if (m.manual && m.lane == c.lane && m.start < c.end() - 1e-6 && m.end() > c.start + 1e-6)
            {
                if (m.start <= c.start + 1e-6 && m.end() >= c.end() - 1e-6) { hidden = true; break; }
                if (m.start > c.start) c.length = m.start - c.start; else { const double cut = m.end() - c.start; c.start += cut; c.length -= cut; const double period = juce::jmax (0.25, c.sourceLength); if (c.chain.size() == 1) c.sourceStart += std::fmod (cut, period); }
            }
            // and nothing reaches into a locked section
            for (auto& s : a.sections) if (s.locked) { const double from = s.startBar * p.beatsPerBar; if (c.start < from && c.end() > from + 1e-6) c.length = from - c.start; }
            if (hidden || c.length < 0.1) continue;
            while (std::any_of (kept.begin(), kept.end(), [&] (auto& x) { return x.id == c.id; })) c.id << "r";
            kept.push_back (c); ++added;
        }
        for (size_t i = 0; i < a.sections.size(); ++i) a.sections[i].seed = plan[i].seed;
        a.clips = std::move (kept); a.quality = judge (p, a);
        return added;
    }

    Clip variant (const Project& p, const Arrangement& a, const Clip& old, juce::uint32 seed)
    {
        Clip c = old; Dice d (mixSeed (seed, 77)); const auto* s = p.source (c.source); if (s == nullptr) return c;
        juce::ignoreUnused (a);
        c.chain = { Transform::make (Op::repeat) }; c.variantOf = old.id; c.manual = true; c.tail = 0; c.name = s->name + " - variant";
        if (isDrum (s->role)) switch (d.pick (4))
        {
            case 0: c.chain.insert (c.chain.begin(), Transform::make (Op::rearrange, { { "division", 0.5f }, { "seed", (float) (1 + d.pick (98)) } })); c.purpose = "Same hits, another pattern"; break;
            case 1: c.chain.push_back (Transform::make (Op::transient, { { "attack", 4 }, { "sustain", -8 } })); c.purpose = "Shorter and sharper"; break;
            case 2: c.chain.push_back (Transform::make (Op::highpass, { { "from", 300 }, { "to", 300 } })); c.purpose = "Without its lows"; break;
            default: c.chain.push_back (Transform::make (Op::gate, { { "division", 0.25f }, { "depth", 70 }, { "duty", 45 } })); c.purpose = "Chopped in sixteenths"; break;
        }
        else switch (d.pick (6))
        {
            case 0: c.chain.push_back (Transform::make (Op::gate, { { "division", 0.5f }, { "depth", 85 }, { "duty", 50 } })); c.purpose = "Chopped rhythm"; break;
            case 1: c.chain.insert (c.chain.begin(), Transform::make (Op::rearrange, { { "division", 1 }, { "seed", (float) (1 + d.pick (98)) } })); c.purpose = "The same sounds in another order"; break;
            case 2: c.chain.push_back (Transform::make (Op::lowpass, { { "from", 500 }, { "to", 14000 }, { "resonance", 1.3f } })); c.purpose = "Opens slowly"; break;
            case 3: if (s->role == Role::bass) { c.chain.push_back (Transform::make (Op::beatMute, { { "mask", 136 } })); c.purpose = "With breaths"; } else { c.chain.insert (c.chain.begin(), Transform::make (Op::pitch, { { "semitones", 12 } })); c.purpose = "An octave up"; } break;
            case 4: c.chain.push_back (Transform::make (Op::delay, { { "time", 0.75f }, { "feedback", 50 }, { "mix", 32 } })); c.purpose = "With echoes"; break;
            default: c.chain.insert (c.chain.begin(), Transform::make (Op::reverse)); c.chain.push_back (Transform::make (Op::reverb, { { "size", 80 }, { "mixFrom", 25 }, { "mix", 40 } })); c.purpose = "Backwards"; break;
        }
        return c;
    }
}
