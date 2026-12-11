// The engine against material with a known answer: what goes in is written here, so every number has a truth.
#include "Analysis.h"
#include "Arranger.h"
#include "Guide.h"
#include <iostream>
#include <set>
using namespace arch;

static int failures = 0, checks = 0;
static void expect (bool ok, const juce::String& what) { ++checks; if (! ok) { ++failures; std::cout << "  FAIL  " << what << "\n"; } }
static constexpr double pi = juce::MathConstants<double>::pi;
using Buffer = juce::AudioBuffer<float>;

static Buffer empty (int n) { Buffer b (2, n); b.clear(); return b; }
static void thump (Buffer& b, int at, float gain) { double ph = 0; for (int i = 0; i < 9000; ++i) { const double f = 50 + 120 * std::exp (-i / 900.0); ph += 2 * pi * f / 44100; const float v = gain * (float) (std::sin (ph) * std::exp (-i / 2600.0)) * juce::jmin (1.0f, i / 20.0f); if (at + i < b.getNumSamples()) for (int c = 0; c < 2; ++c) b.addSample (c, at + i, v); } }
static void tick (Buffer& b, int at, float gain, juce::Random& r) { for (int i = 0; i < 2200; ++i) { const float v = gain * (r.nextFloat() * 2 - 1) * (float) std::exp (-i / 380.0); if (at + i < b.getNumSamples()) for (int c = 0; c < 2; ++c) b.addSample (c, at + i, v); } }
static void tone (Buffer& b, int at, int len, double hz, float gain, int harmonics = 4) { for (int h = 1; h <= harmonics; ++h) for (int i = 0; i < len && at + i < b.getNumSamples(); ++i) { const float e = juce::jmin (1.0f, i / 200.0f, (len - i) / 400.0f); const float v = gain / h * e * (float) std::sin (2 * pi * hz * h * i / 44100); for (int c = 0; c < 2; ++c) b.addSample (c, at + i, v); } }


/** Eight bars at a tempo: kick, hats, bass, chords, lead, vocal. A minor: Am F C G. */
static std::unique_ptr<Project> kit (double bpm = 122, int bars = 8)
{
    auto p = std::make_unique<Project>(); p->rate = 44100; juce::Random r (5);
    const double beat = 44100 * 60 / bpm; const int n = (int) std::lround (beat * 4 * bars); const double roots[] { 55, 43.65, 65.41, 49 };
    auto kick = empty (n), hats = empty (n), bass = empty (n), chords = empty (n), lead = empty (n), vocal = empty (n);
    for (int k = 0; k < bars * 4; ++k) { thump (kick, (int) (k * beat), 0.6f); tick (hats, (int) ((k + 0.5) * beat), 0.3f, r); }
    for (int k = 0; k < bars; ++k)
    {
        const double f = roots[k % 4]; const bool minor = k % 4 == 0;
        for (int j = 0; j < 4; ++j) tone (bass, (int) ((k * 4 + j + 0.5) * beat), (int) (beat * 0.4), f, 0.25f, 3);
        for (double m : { 1.0, minor ? 1.1892 : 1.2599, 1.4983 }) tone (chords, (int) (k * 4 * beat), (int) (beat * 3.8), f * 4 * m, 0.10f);
        for (int j = 0; j < 8; ++j) tone (lead, (int) ((k * 4 + j * 0.5) * beat), (int) (beat * 0.4), f * 8 * (j % 3 == 1 ? 1.4983 : 1), 0.08f);
        tone (vocal, (int) ((k * 4 + 1) * beat), (int) (beat * 1.5), f * 6, 0.12f, 8);
    }
    const auto add = [&] (const char* name, Buffer& b) { Source s; s.id = juce::String (name).toLowerCase(); s.name = name; s.origin = "file"; auto a = std::make_shared<AudioData>(); a->rate = 44100; a->audio = std::move (b); s.audio = a; p->sources.push_back (s); };
    add ("Kick", kick); add ("Hats", hats); add ("Bass", bass); add ("Piano", chords); add ("Lead", lead); add ("Vocal", vocal);
    analyseProject (*p, false, {});
    return p;
}
static double levelAt (const Buffer& b, int from, int n, double hz, double rate = 44100) { double s = 0, c = 0; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * pi * i / n), x = b.getSample (0, from + i) * w; s += x * std::sin (2 * pi * hz * i / rate); c += x * std::cos (2 * pi * hz * i / rate); } return 4 * std::sqrt (s * s + c * c) / n; }
static bool identical (const Buffer& a, const Buffer& b) { if (a.getNumSamples() != b.getNumSamples()) return false; for (int c = 0; c < 2; ++c) if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0) return false; return true; }
static double steepest (const Buffer& b, int from, int to) { double top = 0; for (int i = juce::jmax (2, from); i < juce::jmin (b.getNumSamples(), to); ++i) top = juce::jmax (top, (double) std::abs (b.getSample (0, i) - 2 * b.getSample (0, i - 1) + b.getSample (0, i - 2))); return top; }

static void analysis()
{
    for (double bpm : { 95.0, 110.0, 122.0, 128.0, 140.0 })
    {
        auto p = kit (bpm);
        expect (std::abs (p->bpm - bpm) < 0.1, "tempo " + juce::String (bpm) + " heard as " + juce::String (p->bpm, 2));
        expect (p->loopBars == 8, "eight bars heard as " + juce::String (p->loopBars));
    }
    auto p = kit(); expect (p->key == "A minor" || p->key == "C major", "key of A minor: " + p->key);
    juce::StringArray c; for (auto& x : p->chords) c.add (x); expect (c.joinIntoString (" ").startsWith ("Am F C G"), "chords: " + c.joinIntoString (" "));
    const Role roles[] { Role::kick, Role::hats, Role::bass, Role::chords, Role::lead, Role::vocal }; for (size_t i = 0; i < 6; ++i) expect (p->sources[i].role == roles[i], p->sources[i].name + " is " + roleName (p->sources[i].role));
    // without names
    for (auto& s : p->sources) s.name = "Audio"; analyseProject (*p, true, {});
    expect (isDrum (p->sources[0].role) || p->sources[0].role == Role::bass, juce::String ("an unnamed kick: ") + roleName (p->sources[0].role)); expect (isDrum (p->sources[1].role), juce::String ("unnamed hats: ") + roleName (p->sources[1].role)); expect (p->sources[2].role == Role::bass, juce::String ("an unnamed bass: ") + roleName (p->sources[2].role));
    // what the user chose stays
    p->sources[0].role = Role::snare; p->sources[0].roleByHand = true; analyseProject (*p, false, {}); expect (p->sources[0].role == Role::snare, "a role chosen by hand stays");
    // a loop with its tail
    auto q = kit(); { auto a = std::make_shared<AudioData>(*q->sources[3].audio); Buffer b = empty (a->frames() * 10 / 8); for (int k = 0; k < 2; ++k) b.copyFrom (k, 0, a->audio, k, 0, a->frames()); for (int i = a->frames(); i < b.getNumSamples(); ++i) for (int k = 0; k < 2; ++k) b.setSample (k, i, 0.004f * (float) std::sin (i * 0.05)); a->audio = b; q->sources[3].audio = a; }
    analyseProject (*q, true, {}); expect (q->sources[3].analysis->bars == 8 && q->loopBars == 8, "the two bars of reverb after a loop are not music: " + juce::String (q->sources[3].analysis->bars));
    expect (tempoInName ("Loop_128bpm_Am") == 128 && tempoInName ("BPM 95 drums") == 95 && tempoInName ("Track 120") == 0, "tempo in the name");
    // nothing to hear
    Project e; Source s; s.id = "a"; s.name = "Silence"; auto a = std::make_shared<AudioData>(); a->audio = empty (44100 * 4); s.audio = a; e.sources.push_back (s); analyseProject (e, false, {}); expect (generate (e, {}, {}) == nullptr, "silence cannot be arranged");
    Project tiny; s.audio = [] { auto t = std::make_shared<AudioData>(); t->audio = empty (300); t->audio.setSample (0, 100, 0.5f); return t; }(); tiny.sources.push_back (s); analyseProject (tiny, false, {}); expect (true, "a file of 300 samples is harmless");
}

static void sound()
{
    // stretch: length exact, pitch kept
    Buffer b = empty (88200); tone (b, 0, 88200, 440, 0.4f, 1);
    for (double r : { 0.7, 0.9, 1.1, 1.5 }) { const int n = (int) (88200 * r); const auto s = timeStretch (b, n, 44100, false, false); const double k = levelAt (s, n / 4, 16384, 440), off = juce::jmax (levelAt (s, n / 4, 16384, 440 * r), levelAt (s, n / 4, 16384, 440 / r)); expect (s.getNumSamples() == n && k > 0.3 && off < 0.02, "stretch to " + juce::String (r) + ": 440 Hz at " + juce::String (k, 3) + ", elsewhere " + juce::String (off, 3)); }
    // the three layers add up to what was split
    auto p = kit(); Buffer mix = empty (p->sources[0].audio->frames()); for (auto& s : p->sources) for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, s.audio->audio, c, 0, mix.getNumSamples());
    const auto parts = splitLoop (mix, 44100, {}); double worst = 0; for (int i = 4096; i < mix.getNumSamples() - 4096; ++i) worst = juce::jmax (worst, (double) std::abs (parts->low.getSample (0, i) + parts->hits.getSample (0, i) + parts->music.getSample (0, i) - mix.getSample (0, i)));
    expect (worst < 1e-3, "the split adds up to the original: worst sample off by " + juce::String (worst, 6));
    double edge = 0; for (int i = 0; i < mix.getNumSamples(); ++i) if (i < 4096 || i > mix.getNumSamples() - 4096) edge = juce::jmax (edge, (double) std::abs (parts->low.getSample (0, i) + parts->hits.getSample (0, i) + parts->music.getSample (0, i) - mix.getSample (0, i)));
    expect (edge < 1e-3, "also at its ends: " + juce::String (edge, 6));
    // clips
    const auto render = [&] (const Clip& c) { Arrangement a; a.clips = { c }; Section s; s.bars = 32; a.sections = { s }; RenderCache cache; auto m = buildMix (*p, a, cache, {}); return bounce (*m, -1); };
    const auto clip = [&] (const char* id, double start, double length, std::vector<Transform> chain) { Clip c; c.id = "x"; c.source = c.lane = id; c.start = start; c.length = length; c.sourceLength = 32; c.chain = std::move (chain); return c; };
    const auto rep = Transform::make (Op::repeat);
    {
        const auto o = render (clip ("piano", 0, 64, { rep })); const auto& src = p->sources[3].audio->audio; const int n = src.getNumSamples();
        double d = 0; for (int i = 500; i < n - 500; ++i) d = juce::jmax (d, (double) std::abs (o.getSample (0, i) - src.getSample (0, i)), (double) std::abs (o.getSample (0, i + n) - src.getSample (0, i)));
        expect (d < 1e-5, "a plain clip is the source itself, twice: " + juce::String (d, 7));
        const double inside = steepest (src, 2000, n - 2000), join = steepest (o, n - 400, n + 400); expect (join < inside * 2, "no click where it repeats: " + juce::String (join, 4) + " against " + juce::String (inside, 4));
    }
    {   // a held tone cut anywhere must not click
        Source s; s.id = "hum"; s.name = "Pad"; auto a = std::make_shared<AudioData>(); a->audio = empty (p->sources[0].audio->frames()); for (int i = 0; i < a->audio.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) a->audio.setSample (c, i, 0.5f * (float) std::sin (2 * pi * 100 * i / 44100)); s.audio = a; s.bpm = 122; p->sources.push_back (s); p->sources.back().analysis = analyseSource (p->sources.back(), *p);
        const double own = steepest (a->audio, 10, 40000);
        const std::vector<std::pair<const char*, std::vector<Transform>>> chains { { "repeat", { rep } }, { "cut", {} }, { "gate", { rep, Transform::make (Op::gate) } }, { "reorder", { Transform::make (Op::rearrange, { { "division", 0.5f }, { "seed", 9 } }), rep } }, { "beat mute", { rep, Transform::make (Op::beatMute, { { "mask", 0x8421 } }) } }, { "low-pass", { rep, Transform::make (Op::lowpass) } }, { "reverse", { Transform::make (Op::reverse), rep } }, { "pitch", { Transform::make (Op::pitch, { { "semitones", 7 } }), rep } }, { "delay", { rep, Transform::make (Op::delay) } }, { "reverb", { rep, Transform::make (Op::reverb) } } };
        for (auto& [name, chain] : chains) for (double len : { 7.5, 13.3 }) { auto c = clip ("hum", 3.7, len, chain); c.sourceStart = 1.37; c.sourceLength = 5.21; const auto o = render (c); const double k = steepest (o, 0, o.getNumSamples()); expect (k < own * 60 && k < 0.02, juce::String (name) + " does not click: " + juce::String (k, 5) + [&] { if (k < 0.02) return juce::String(); for (int i = 2; i < o.getNumSamples(); ++i) if (steepest (o, i, i + 1) > k * 0.99) return " at beat " + juce::String (i / p->framesPerBeat() - 3.7, 3); return juce::String(); }()); bool finite = true; for (int i = 0; i < o.getNumSamples(); ++i) finite = finite && std::isfinite (o.getSample (0, i)); expect (finite, juce::String (name) + " is finite"); }
        const auto up = render (clip ("hum", 0, 16, { Transform::make (Op::pitch, { { "semitones", 12 } }), rep })); expect (levelAt (up, 44100, 32768, 200) > 0.35 && levelAt (up, 44100, 32768, 100) < 0.03, "an octave up is an octave up");
        p->sources.pop_back();
    }
    for (int op = 0; op < numOps; ++op) for (float at : { 0.0f, 0.5f, 1.0f })      // every control at its ends
    {
        auto t = Transform::make ((Op) op); for (auto& x : opParameters ((Op) op)) t.values[x.id] = x.low + (x.high - x.low) * at;
        const auto o = render (clip ("piano", 4, 18, { t, rep })); const auto q = render (clip ("piano", 4, 18, { rep, t })); bool ok = true; for (auto* b2 : { &o, &q }) for (int i = 0; i < b2->getNumSamples(); ++i) ok = ok && std::isfinite (b2->getSample (0, i)) && std::abs (b2->getSample (0, i)) < 8; expect (ok, juce::String (opName ((Op) op)) + " at " + juce::String (at) + " stays in bounds");
    }
    // a tempo change keeps the bars
    p->bpm = 128; { const auto o = render (clip ("kick", 0, 32, { rep })); const double beat = p->framesPerBeat(); int hit = 0; for (int k = 0; k < 32; ++k) hit += o.getMagnitude (0, (int) (k * beat), 2000) > 0.25f; expect (hit == 32, "at another tempo every kick is on its beat: " + juce::String (hit) + " of 32"); }
    // looping audio: block size cannot matter
    { p->bpm = 122; auto c = clip ("piano", 2.5, 41, { rep }); c.fadeIn = 3; c.fadeOut = 5; Arrangement a; a.clips = { c }; Section s; s.bars = 12; a.sections = { s }; RenderCache cache; auto m = buildMix (*p, a, cache, {}); const auto whole = bounce (*m, -1); Buffer o = empty (whole.getNumSamples()); juce::Random r (2); for (int at = 0; at < o.getNumSamples();) { const int n = juce::jmin (1 + r.nextInt (900), o.getNumSamples() - at); for (auto& l : m->lanes) for (auto& x : l.clips) addClip (x, o.getWritePointer (0) + at, o.getWritePointer (1) + at, at, n); at += n; } expect (identical (o, whole), "the same in any block size"); }
}

static bool sane (const Project& p, const Arrangement& a, juce::String& why)
{
    int at = 0; for (auto& s : a.sections) { if (s.startBar != at || s.bars < 1) { why = "sections do not follow each other"; return false; } at = s.endBar(); }
    std::map<juce::String, std::vector<const Clip*>> lanes; std::set<juce::String> ids;
    for (auto& c : a.clips)
    {
        if (p.source (c.source) == nullptr) { why = "a clip without a source"; return false; }
        if (c.length <= 0 || c.start < 0 || c.end() > a.bars() * p.beatsPerBar + 0.01) { why = c.name + " is out of place: " + juce::String (c.start) + " + " + juce::String (c.length); return false; }
        const auto& s = *p.source (c.source); if (c.sourceStart < -0.01 || c.sourceStart >= s.analysis->bars * p.beatsPerBar + 0.01) { why = c.name + " begins after its source"; return false; }
        if (! ids.insert (c.id).second) { why = "two clips with one id"; return false; }
        lanes[c.lane].push_back (&c);
    }
    for (auto& [id, list] : lanes) { std::sort (list.begin(), list.end(), [] (auto* x, auto* y) { return x->start < y->start; }); for (size_t i = 1; i < list.size(); ++i) if (list[i]->start < list[i - 1]->end() - 1e-4) { why = "clips overlap on " + p.laneName (id); return false; } }
    return true;
}
static juce::String music (const Arrangement& a) { juce::String s; for (auto& c : a.clips) s << c.lane << c.start << c.soundKey() << c.gainDb << "\n"; return s; }

static void arranging()
{
    auto p = kit(); juce::String why; int made = 0;
    for (int profile : { 0, 1, 2 }) for (int shape : { 0, 1, 2 }) for (double minutes : { 0.7, 1.5, 3.0, 5.0, 8.0 }) for (juce::uint32 seed : { 1u, 7u, 99u })
    {
        Settings s; s.profile = profile; s.shape = shape; s.minutes = minutes; s.seed = seed; auto a = generate (*p, s, {}); ++made;
        const auto what = "profile " + juce::String (profile) + " shape " + juce::String (shape) + " " + juce::String (minutes) + " min seed " + juce::String ((int) seed);
        expect (a != nullptr && sane (*p, *a, why), what + ": " + why); if (a == nullptr) continue;
        const double got = a->bars() * 4 / p->bpm; const bool capped = shape == 2 && minutes > 2; if (! capped) expect (std::abs (got - minutes) < juce::jmax (0.45, minutes * 0.12), what + ": " + juce::String (got, 2) + " minutes long");
        expect (a->quality.total() > 0.6f, what + ": quality " + juce::String (a->quality.total(), 2));
        std::set<juce::String> used; for (auto& c : a->clips) used.insert (c.source); if (minutes >= 3) expect (used.size() == p->sources.size(), what + ": every track is used (" + juce::String ((int) used.size()) + ")");
        int holes = 0; for (int b = 0; b < a->bars(); ++b) { bool any = false; for (auto& c : a->clips) any = any || (c.start < (b + 1) * 4 - 0.1 && c.end() > b * 4 + 0.1); holes += ! any; } expect (holes == 0, what + ": " + juce::String (holes) + " empty bars");
    }
    Settings s; auto a = generate (*p, s, {}), b = generate (*p, s, {}); expect (music (*a) == music (*b), "the same settings give the same arrangement"); s.seed = 2; auto c = generate (*p, s, {}); expect (music (*a) != music (*c), "another seed gives another");
    { Settings x, y; x.profile = 0; y.profile = 2; const auto changed = [&] (const Settings& z) { auto g = generate (*p, z, {}); int n = 0; for (auto& k : g->clips) n += k.chain.size() > 1; return n / (double) g->clips.size(); }; expect (changed (y) > changed (x), "creative changes more than conservative: " + juce::String (changed (y), 2) + " against " + juce::String (changed (x), 2)); }
    { Settings x; x.breaks = 0; auto g = generate (*p, x, {}); bool any = false; for (auto& q : g->sections) any = any || q.type == SectionType::breakdown; expect (! any, "no breakdowns when none are wanted"); x.breaks = 1; x.buildUps = false; g = generate (*p, x, {}); any = false; for (auto& q : g->sections) any = any || q.type == SectionType::buildUp; expect (! any, "no build-ups when none are wanted"); }
    { auto q = kit(); q->sources[4].excluded = true; auto g = generate (*q, {}, {}); bool any = false; for (auto& k : g->clips) any = any || k.source == "lead"; expect (! any, "an excluded track is not used"); }
    for (size_t only = 0; only < 6; ++only) { auto q = kit(); Project one; one.rate = q->rate; one.sources = { q->sources[only] }; analyseProject (one, false, {}); auto g = generate (one, {}, {}); expect (g != nullptr && sane (one, *g, why), "one track alone, " + q->sources[only].name + ": " + why); }

    // locked sections, clips made by hand
    auto g = generate (*p, {}, {}); g->sections[4].locked = true; g->clips[10].manual = true; g->clips[10].name = "mine"; const auto mine = g->clips[10];
    const auto in = [&] (const Arrangement& x, const Section& sec) { juce::String r; for (auto& k : x.clips) if (k.start >= sec.startBar * 4 && k.start < sec.endBar() * 4) r << k.id << k.lane << k.start << k.length << k.soundKey() << "\n"; return r; };
    for (juce::uint32 seed = 1; seed < 25; ++seed)
    {
        const auto locked = in (*g, g->sections[4]); regenerate (*p, *g, {}, seed); expect (sane (*p, *g, why), "regenerated " + juce::String ((int) seed) + ": " + why);
        expect (in (*g, g->sections[4]) == locked, "a locked section stays as it was"); const auto* k = g->clip (mine.id); expect (k != nullptr && k->start == mine.start && k->length == mine.length && k->name == "mine", "a clip made by hand stays");
        const auto& sec = g->sections[6]; juce::String others; for (auto& x : g->sections) if (x.id != sec.id) others << in (*g, x); auto two = *g; const int fresh = regenerate (*p, two, { sec.id, {} }, seed + 100); juce::String after; for (auto& x : two.sections) if (x.id != sec.id) after << in (two, x); expect (after == others && fresh > 0 && sane (*p, two, why), "only the section asked for changes " + why);
        auto three = *g; regenerate (*p, three, { {}, "piano" }, seed + 200); juce::String l1, l2; for (auto& x : g->clips) if (x.lane != "piano") l1 << x.id << x.start; for (auto& x : three.clips) if (x.lane != "piano") l2 << x.id << x.start; expect (l1 == l2 && sane (*p, three, why), "only the track asked for changes " + why);
    }
    for (juce::uint32 k = 0; k < 40; ++k) { const auto& old = g->clips[k % g->clips.size()]; const auto v = variant (*p, *g, old, k); expect (v.start == old.start && v.length == old.length && v.lane == old.lane && v.variantOf == old.id && v.manual, "a variant takes the place of the clip"); expect (renderClip (v, *p) != nullptr, "and renders"); }

    // a reference
    auto m = std::make_shared<ReferenceModel>(); for (auto [t, bars, e] : { std::tuple { SectionType::intro, 16, 0.2f }, { SectionType::breakdown, 16, 0.3f }, { SectionType::drop, 32, 1.0f }, { SectionType::outro, 16, 0.1f } }) { m->sections.push_back ({ t, m->bars, bars, e, 1 }); m->bars += bars; } m->name = "One"; p->addReference (m); { auto o = std::make_shared<ReferenceModel> (*m); o->name = "Two"; p->references.push_back (o); }
    Settings r; r.shape = 3; r.minutes = 80 * 4 / 122.0; auto f = generate (*p, r, {}); expect (f->sections.size() == 4 && f->bars() == 80 && f->sections[2].bars == 32 && f->sections[2].type == SectionType::drop && f->reference == "One", "the structure of the reference is followed");

    // the mix
    RenderCache cache; auto mix = buildMix (*p, *g, cache, {}); const auto master = bounce (*mix, -1); expect (master.getMagnitude (0, master.getNumSamples()) <= juce::Decibels::decibelsToGain (ceilingDb) + 1e-4f, "nothing goes over the ceiling");
    Buffer sum = empty (master.getNumSamples()); for (int i = 0; i < (int) mix->lanes.size(); ++i) { const auto one = bounce (*mix, i); for (int k = 0; k < 2; ++k) sum.addFrom (k, 0, one, k, 0, sum.getNumSamples()); } double d = 0; for (int i = 0; i < sum.getNumSamples(); ++i) d = juce::jmax (d, (double) std::abs (sum.getSample (0, i) - master.getSample (0, i))); expect (d < 1e-5, "the stems add up to the master: " + juce::String (d, 7));
    expect (identical (bounce (*buildMix (*p, *g, cache, {}), -1), master), "the same again"); { RenderCache fresh; expect (identical (bounce (*buildMix (*p, *g, fresh, {}), -1), master), "and from nothing"); }
    p->lanes["kick"] = { "kick", 0, true, false }; auto muted = *mix; applyLanes (muted, *p); int kick = -1; for (int i = 0; i < (int) muted.lanes.size(); ++i) if (muted.lanes[(size_t) i].lane == "kick") kick = i; expect (kick >= 0 && ! muted.lanes[(size_t) kick].audible, "mute"); p->lanes["kick"] = { "kick", 0, false, true }; applyLanes (muted, *p); int audible = 0; for (auto& l : muted.lanes) audible += l.audible; expect (audible == 1, "solo");
    bool stopped = false; { RenderCache fresh; stopped = buildMix (*p, *g, fresh, [] (float) { return false; }) == nullptr; } expect (stopped && generate (*p, {}, [] (float) { return false; }) == nullptr, "both can be cancelled");

    // the guide
    const auto guide = makeGuide (*p, *g); std::set<juce::String> covered; for (auto& e : guide.entries) if (e.clip.isNotEmpty()) covered.insert (e.clip); expect (covered.size() == g->clips.size(), "every clip is in the guide: " + juce::String ((int) covered.size()) + " of " + juce::String ((int) g->clips.size()));
    for (auto& e : guide.entries) { if (e.clip.isEmpty()) continue; const auto* k = g->clip (e.clip); expect (k != nullptr && k->start == e.start && ! e.lines.empty(), "a guide entry tells of a clip that exists"); bool changed = false; for (auto& t : k->chain) changed = changed || (t.enabled && t.op != Op::repeat); if (changed) expect (e.changed, "a changed clip is marked: " + k->name); int said = 0; for (auto& t : k->chain) if (t.enabled && t.op != Op::repeat) ++said; expect ((int) e.lines.size() >= juce::jmin (1, said), "and its steps are told"); }
    const auto report = operationsReport (*p, *g); expect (report["clips"].size() == (int) g->clips.size() || report.isObject(), "the report");
    juce::String error; const auto dir = juce::File::createTempFile ("arch"); dir.createDirectory(); expect (writeGuidePdf (dir.getChildFile ("g.pdf"), *p, *g, guide, error) && dir.getChildFile ("g.pdf").getSize() > 2000 && dir.getChildFile ("g.pdf").loadFileAsString().startsWith ("%PDF"), "the PDF");

    // saving
    for (auto& x : p->sources) { x.file = dir.getChildFile ("audio/" + x.name + ".wav"); saveWav (x.file, x.audio->audio, 44100, 24, error); }
    p->versions = { *g, *f }; p->active = 1; p->name = juce::String::fromUTF8 ("Canción \"1\" – è"); expect (p->save (dir.getChildFile ("p.djsarch"), error), error); auto q = Project::load (dir.getChildFile ("p.djsarch"), error); expect (q != nullptr, error);
    expect (q->name == p->name && q->versions.size() == 2 && q->active == 1 && music (q->versions[0]) == music (*g) && q->versions[0].sections[4].locked && q->sources.size() == 6 && q->reference != nullptr && q->reference->sections.size() == 4 && q->references.size() == 2 && q->referenceIndex() == 0 && q->references[1]->name == "Two" && q->lanes["kick"].solo, "what was saved comes back");
    expect (juce::JSON::toString (q->toVar()) == juce::JSON::toString (p->toVar()), "to the letter");
    const auto moved = juce::File::createTempFile ("moved"); dir.moveFileTo (moved); q = Project::load (moved.getChildFile ("p.djsarch"), error); bool found = q != nullptr; if (found) for (auto& x : q->sources) found = found && ! x.missing; expect (found, "a project moved with its folder finds its audio"); moved.getChildFile ("audio/Kick.wav").deleteFile(); q = Project::load (moved.getChildFile ("p.djsarch"), error); expect (q->repair().size() == 1 && q->sources[0].missing, "a missing file is said");
    { RenderCache x; expect (buildMix (*q, q->versions[0], x, {}) != nullptr, "and the rest still plays"); }
    for (const char* bad : { "", "{", "[]", "{\"app\":\"other\"}", "{\"app\":\"djs-arrangement-architect\",\"format\":99}", "null" }) { moved.getChildFile ("bad.djsarch").replaceWithText (bad); error = {}; expect (Project::load (moved.getChildFile ("bad.djsarch"), error) == nullptr && error.isNotEmpty(), juce::String ("a broken project is refused: ") + bad); }
    moved.getChildFile ("odd.djsarch").replaceWithText ("{\"app\":\"djs-arrangement-architect\",\"bpm\":-4,\"versions\":[{\"clips\":[{\"start\":-9,\"length\":0}],\"sections\":[{\"bars\":-3}]}],\"sources\":[{}],\"active\":77}"); q = Project::load (moved.getChildFile ("odd.djsarch"), error); if (q != nullptr) q->repair(); expect (q != nullptr && q->bpm >= 40, "odd values are put right");
    moved.deleteRecursively();
    std::cout << "        " << made << " arrangements made\n";
}

static void files()
{
    const auto dir = juce::File::createTempFile ("arch"); dir.createDirectory(); juce::String error; Buffer b = empty (48000); for (int i = 0; i < 48000; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.5f * (float) std::sin (2 * pi * 1000 * i / 48000));
    for (int bits : { 16, 24, 32 }) { const auto f = dir.getChildFile ("a" + juce::String (bits) + ".wav"); expect (saveWav (f, b, 48000, bits, error), error); auto a = loadAudio (f, 0, error); expect (a != nullptr && a->rate == 48000 && a->frames() == 48000 && std::abs (a->audio.getSample (0, 1234) - b.getSample (0, 1234)) < 1e-4f, juce::String (bits) + " bit"); }
    auto r = loadAudio (dir.getChildFile ("a24.wav"), 44100, error); expect (r != nullptr && std::abs (r->frames() - 44100) < 2 && levelAt (r->audio, 8000, 16384, 1000) > 0.49 && r->audio.getMagnitude (0, 44100) < 0.52f, "48 kHz becomes 44.1 at the same pitch and level"); { double top = 0; for (int i = 200; i < 40000; ++i) top = juce::jmax (top, (double) std::abs (r->audio.getSample (0, i) - 0.5 * std::sin (2 * pi * 1000 * i / 44100))); expect (top < 0.03, "and in time: " + juce::String (top, 4)); }
    dir.getChildFile ("t.wav").replaceWithText ("not audio"); expect (loadAudio (dir.getChildFile ("t.wav"), 0, error) == nullptr && error.isNotEmpty(), "what is not audio is refused"); expect (loadAudio (dir.getChildFile ("none.wav"), 0, error) == nullptr, "what is not there too");
    dir.deleteRecursively();
}

int main()
{
    files(); analysis(); sound(); arranging();
    std::cout << checks - failures << " / " << checks << (failures == 0 ? " engine checks passed\n" : " engine checks, FAILED\n");
    return failures == 0 ? 0 : 1;
}
