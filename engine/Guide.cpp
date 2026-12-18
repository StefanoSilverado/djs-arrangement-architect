#include "Guide.h"
#include "Arranger.h"

namespace arch
{
    const char* easeName (Ease e) { return e == Ease::exact ? "Exact" : e == Ease::rebuild ? "Rebuild" : "By hand"; }
    static juce::String beatsWord (double b, int bpb)
    {
        if (std::abs (std::remainder (b, bpb)) < 1e-6) { const int n = juce::roundToInt (b / bpb); return juce::String (n) + (n == 1 ? " bar" : " bars"); }
        return juce::String (b, std::abs (b - std::round (b)) < 1e-6 ? 1 : 2).upToFirstOccurrenceOf (".0", false, false) + (std::abs (b - 1) < 1e-6 ? " beat" : " beats");
    }
    static juce::String whole (float v) { return juce::String (juce::roundToInt (v)); }
    static juce::String hz (float v) { return v >= 1000 ? juce::String (v / 1000, 1) + " kHz" : whole (v) + " Hz"; }
    static juce::String barsText (double from, double to, int bpb)
    {
        const bool even = std::abs (std::remainder (from, bpb)) < 1e-6 && std::abs (std::remainder (to, bpb)) < 1e-6;
        if (even) { const int a = juce::roundToInt (from / bpb) + 1, b = juce::roundToInt (to / bpb); return a == b ? "Bar " + juce::String (a) : "Bars " + juce::String (a) + " - " + juce::String (b); }
        return "From " + barText (from, bpb) + " to " + barText (to, bpb);
    }

    static GuideLine lineFor (const Transform& t, const Clip& c, int bpb)
    {
        const auto place = " from " + barText (c.start, bpb) + " to " + barText (c.end(), bpb);
        const auto sweep = [&] (const char* type) { const float a = t.get ("from"), b = t.get ("to"); return std::abs (a - b) < 1 ? juce::String ("Add a ") + type + " filter, 24 dB per octave, at " + hz (a) + "."
            : juce::String ("Add a ") + type + " filter, 24 dB per octave, and automate its cutoff" + place + ": " + hz (a) + " to " + hz (b) + ", a straight line on the filter's scale."; };
        switch (t.op)
        {
            case Op::repeat: return { Ease::exact, {} };
            case Op::stretch: return { Ease::rebuild, "Warp the clip to " + whole (t.get ("ratio")) + " % of its length." };
            case Op::pitch: return { Ease::rebuild, "Transpose the clip by " + t.text().fromFirstOccurrenceOf ("Pitch ", false, false) + ", keeping its length." };
            case Op::resample: return { Ease::rebuild, "Turn warping to Re-Pitch and play the clip at " + whole (t.get ("rate")) + " % speed." };
            case Op::reverse: return { Ease::exact, "Reverse the clip." };
            case Op::rearrange: return { Ease::manual, t.text() + ". The order is fixed but long to copy: use the exported audio of this track, or make your own order." };
            case Op::stutter:
            {
                const float a = t.get ("from"), b = t.get ("to"); const auto steps = std::abs (a - b) < 0.01f ? juce::String() : ": the slices halve in equal parts of the clip, from " + t.text().fromFirstOccurrenceOf ("from ", false, false);
                return { Ease::rebuild, std::abs (a - b) < 0.01f ? t.text() + ": cut the first " + beatsWord (a, bpb) + " and repeat it until the end of the clip." : "Make a roll from the first slice of the clip" + steps + "." };
            }
            case Op::lowpass: return { Ease::rebuild, sweep ("low-pass") };
            case Op::highpass: return { Ease::rebuild, sweep ("high-pass") };
            case Op::gate: return { Ease::rebuild, t.text() + " (open " + whole (t.get ("duty")) + " % of each step): an Auto Pan set to a square wave with phase 0, or a gate, gives the same." };
            case Op::delay: return { Ease::rebuild, t.text() + ". Cut the echoes below 220 Hz and above 5.2 kHz." + (c.tail > 0 ? " Let them ring for " + beatsWord (c.tail, bpb) + " after the clip." : juce::String()) };
            case Op::reverb: return { Ease::rebuild, t.text() + ", without what is under 180 Hz." + (c.tail > 0 ? " Let it ring for " + beatsWord (c.tail, bpb) + "." : juce::String()) + " Any reverb will do; the exact tail is in the exported audio." };
            case Op::transient: return { Ease::rebuild, t.text() + ", with a transient shaper." };
            case Op::level: return { Ease::exact, "Automate the volume" + place + ": " + t.text().fromFirstOccurrenceOf ("from ", false, false) + "." };
            case Op::noise: return { Ease::rebuild, "Use white noise (a noise generator, or a noise sample) in place of the clip's sound" + juce::String (t.get ("decay") > 0 ? ", fading out over " + beatsWord (t.get ("decay"), bpb) : "") + ". Shape it with the filters that follow." };
            case Op::beatMute:
            {
                juce::StringArray at; const int m = (int) t.get ("mask"); for (int i = 0; i < 16; ++i) if (m & (1 << i)) { const double b = c.end() - 16 + i; if (b >= c.start - 1e-6) at.add (barText (b, bpb)); }
                return { Ease::exact, "Silence the beat at " + at.joinIntoString (", ") + "." };
            }
        }
        return {};
    }

    Guide makeGuide (const Project& p, const Arrangement& a)
    {
        Guide g; const int bpb = p.beatsPerBar;
        g.before.push_back ("Set the tempo to " + juce::String (p.bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM and the signature to " + juce::String (bpb) + "/4.");
        juce::StringArray names; for (auto& s : p.sources) if (! s.hidden) names.add (s.name);
        g.before.push_back ("Make one audio track for each of: " + names.joinIntoString (", ") + ".");
        bool fx = false; for (auto& c : a.clips) fx = fx || c.lane.startsWith ("fx"); if (fx) g.before.push_back ("Add two more audio tracks, Transitions and Impacts.");
        if (std::abs (p.bpm - p.sourceBpm) > 0.05) g.before.push_back ("Your loops are at " + juce::String (p.sourceBpm, 1) + " BPM: warp them to the new tempo.");
        if (std::any_of (p.sources.begin(), p.sources.end(), [] (auto& s) { return s.origin.startsWith ("split"); })) g.before.push_back ("The stereo loop was split in layers by this app: use the files in the project's audio folder.");
        for (auto& lane : p.laneOrder (a))
        {
            std::vector<const Clip*> list; for (auto& c : a.clips) if (c.lane == lane && ! c.muted) list.push_back (&c);
            std::sort (list.begin(), list.end(), [] (auto* x, auto* y) { return x->start < y->start; });
            double at = 0;
            for (auto* c : list)
            {
                if (! lane.startsWith ("fx") && c->start > at + 1e-6)
                {
                    GuideEntry e; e.lane = lane; e.track = p.laneName (lane); e.start = at; e.length = c->start - at; e.where = barsText (at, c->start, bpb); e.title = "Leave empty"; if (auto* s = a.sectionAt (at / bpb)) e.section = s->title();
                    e.lines.push_back ({ Ease::exact, "Nothing plays on this track. It comes back at " + barText (c->start, bpb) + "." }); g.entries.push_back (e);
                }
                at = juce::jmax (at, c->end());
                const auto* s = p.source (c->source); if (s == nullptr) continue;
                GuideEntry e; e.clip = c->id; e.lane = lane; e.track = p.laneName (lane); e.title = c->name; e.start = c->start; e.length = c->length; e.where = barsText (c->start, c->end(), bpb); if (auto* x = a.sectionAt (c->start / bpb)) e.section = x->title();
                const double own = s->analysis != nullptr ? s->analysis->bars * bpb : 0; double from = c->sourceStart; if (own > 0) from = std::fmod (from, own);
                e.from = s->name + ", " + barText (from, bpb) + " to " + barText (from + c->sourceLength, bpb);
                const bool repeats = std::any_of (c->chain.begin(), c->chain.end(), [] (auto& t) { return t.op == Op::repeat && t.enabled; });
                const bool round = own > 0 && from + c->sourceLength > own + 1e-6;
                e.lines.push_back ({ Ease::exact, "Take " + s->name + " from " + barText (from, bpb) + " to " + (round ? "its end, then from its start to " + barText (from + c->sourceLength - own, bpb) : barText (from + c->sourceLength, bpb)) + " and put it at " + barText (c->start, bpb) + "." });
                for (auto& t : c->chain)
                {
                    if (! t.enabled) continue;
                    if (t.op == Op::repeat)
                    {
                        const double times = c->length / c->sourceLength; if (c->length > c->sourceLength + 1e-6) e.lines.push_back ({ Ease::exact, "Repeat it until " + barText (c->end(), bpb) + (std::abs (times - std::round (times)) < 1e-6 ? " (" + juce::String (juce::roundToInt (times)) + " times)." : ".") });
                        else if (c->length < c->sourceLength - 1e-6) e.lines.push_back ({ Ease::exact, "Cut it at " + barText (c->end(), bpb) + "." });
                        continue;
                    }
                    auto line = lineFor (t, *c, bpb); if (line.text.isEmpty()) continue;
                    e.changed = true; if ((int) line.ease > (int) e.ease) e.ease = line.ease; e.lines.push_back (line);
                }
                if (! repeats && c->chain.empty() && c->length < c->sourceLength - 1e-6) e.lines.push_back ({ Ease::exact, "Cut it at " + barText (c->end(), bpb) + "." });
                if (std::abs (c->gainDb) > 0.05f) e.lines.push_back ({ Ease::exact, "Clip gain " + juce::String (c->gainDb > 0 ? "+" : "") + juce::String (c->gainDb, 1) + " dB." });
                if (c->fadeIn > 0) e.lines.push_back ({ Ease::exact, "Fade in over " + beatsWord (c->fadeIn, bpb) + "." });
                if (c->fadeOut > 0) e.lines.push_back ({ Ease::exact, "Fade out over the last " + beatsWord (c->fadeOut, bpb) + "." });
                e.changed = e.changed || std::abs (c->gainDb) > 0.05f || c->fadeIn > 0 || c->fadeOut > 0;
                g.entries.push_back (e);
            }
        }
        return g;
    }

    juce::String guideText (const Project& p, const Arrangement& a, const Guide& g)
    {
        juce::String t; t << p.name << " - " << a.name << "\nHow to rebuild it in your DAW\n\nFIRST\n"; for (auto& b : g.before) t << "- " << b << "\n";
        juce::String lane; for (auto& e : g.entries) { if (e.lane != lane) { lane = e.lane; t << "\n== " << e.track.toUpperCase() << "\n"; } t << "\n" << e.where << "  (" << e.section << ")  " << e.title << "\n"; int i = 0; for (auto& l : e.lines) t << "  " << ++i << ". " << l.text << "  [" << easeName (l.ease) << "]\n"; }
        return t;
    }

    juce::var operationsReport (const Project& p, const Arrangement& a)
    {
        auto v = [] (std::initializer_list<std::pair<const char*, juce::var>> l) { auto* o = new juce::DynamicObject(); for (auto& x : l) o->setProperty (x.first, x.second); return juce::var (o); };
        juce::Array<juce::var> clips, sections;
        for (auto& s : a.sections) sections.add (v ({ { "name", s.title() }, { "startBar", s.startBar + 1 }, { "bars", s.bars }, { "locked", s.locked } }));
        for (auto& c : a.clips)
        {
            juce::Array<juce::var> ops; for (auto& t : c.chain) if (t.enabled) { auto* values = new juce::DynamicObject(); for (auto& x : t.values) values->setProperty (x.first, x.second); ops.add (v ({ { "operation", opName (t.op) }, { "text", t.text() }, { "values", juce::var (values) } })); }
            clips.add (v ({ { "id", c.id }, { "name", c.name }, { "track", p.laneName (c.lane) }, { "source", p.source (c.source) != nullptr ? p.source (c.source)->name : juce::String() }, { "start", barText (c.start, p.beatsPerBar) }, { "lengthBeats", c.length }, { "sourceStart", barText (c.sourceStart, p.beatsPerBar) }, { "sourceBeats", c.sourceLength }, { "operations", ops }, { "gainDb", c.gainDb }, { "fadeInBeats", c.fadeIn }, { "fadeOutBeats", c.fadeOut }, { "purpose", c.purpose }, { "changedByHand", c.manual }, { "madeFrom", c.variantOf }, { "engineVersion", c.engine } }));
        }
        return v ({ { "project", p.name }, { "version", a.name }, { "bpm", p.bpm }, { "beatsPerBar", p.beatsPerBar }, { "engineVersion", engineVersion }, { "seed", (juce::int64) a.settings.seed }, { "sections", sections }, { "clips", clips } });
    }

    // ---- PDF ---------------------------------------------------------------------------------------
    namespace
    {
        /** A small PDF writer: A4, Helvetica, Western European text. */
        struct Pdf
        {
            static constexpr double w = 595, h = 842;
            juce::StringArray pages; juce::MemoryOutputStream page;
            static juce::String n (double v) { return juce::String (v, 2); }
            static juce::String escape (const juce::String& s) { juce::String o; for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) { const auto c = *p; if (c == '(' || c == ')' || c == '\\') o << '\\' << juce::String::charToString (c); else if (c < 32) continue; else if (c < 127) o << juce::String::charToString (c); else if (c >= 160 && c <= 255) o << '\\' << juce::String::formatted ("%03o", (int) c); else o << '?'; } return o; }
            void text (double x, double y, double size, const juce::String& s, bool bold = false, double grey = 0.1) { page << n (grey) << " g BT /" << (bold ? "F2" : "F1") << " " << n (size) << " Tf 1 0 0 1 " << n (x) << " " << n (h - y) << " Tm (" << escape (s) << ") Tj ET\n"; }
            void box (double x, double y, double bw, double bh, double r, double g, double b) { page << n (r) << " " << n (g) << " " << n (b) << " rg " << n (x) << " " << n (h - y - bh) << " " << n (bw) << " " << n (bh) << " re f\n"; }
            void turn() { pages.add (page.toString()); page.reset(); }
            /** Helvetica's widths, close enough to wrap by. */
            static double width (const juce::String& s, double size, bool bold)
            {
                double v = 0; for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) { const auto c = *p; v += juce::String ("iljI.,:;'|!").containsChar (c) ? 0.25 : juce::String (" ftr-()[]/").containsChar (c) ? 0.32 : juce::String ("mwMW%@").containsChar (c) ? 0.87 : juce::CharacterFunctions::isUpperCase (c) ? 0.69 : 0.556; }
                return v * size * (bold ? 1.06 : 1.0);
            }
            static juce::StringArray wrap (const juce::String& s, double size, double room) { juce::StringArray out; juce::String line; for (auto& word : juce::StringArray::fromTokens (s, " ", {})) { const auto longer = line.isEmpty() ? word : line + " " + word; if (width (longer, size, false) > room && line.isNotEmpty()) { out.add (line); line = word; } else line = longer; } if (line.isNotEmpty()) out.add (line); return out; }
            bool write (const juce::File& f)
            {
                if (page.getDataSize() > 0) turn();
                juce::MemoryOutputStream o; std::vector<juce::int64> at; const auto object = [&] (const juce::String& s) { at.push_back (o.getPosition()); o << (int) at.size() << " 0 obj\n" << s << "\nendobj\n"; };
                o << "%PDF-1.4\n"; juce::String kids; for (int i = 0; i < pages.size(); ++i) kids << (5 + i * 2) << " 0 R ";
                object ("<< /Type /Catalog /Pages 2 0 R >>"); object ("<< /Type /Pages /Kids [ " + kids + "] /Count " + juce::String (pages.size()) + " >>");
                object ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"); object ("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");
                for (int i = 0; i < pages.size(); ++i) { object ("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents " + juce::String (6 + i * 2) + " 0 R >>"); object ("<< /Length " + juce::String (pages[i].getNumBytesAsUTF8()) + " >>\nstream\n" + pages[i] + "\nendstream"); }
                const auto x = o.getPosition(); o << "xref\n0 " << (int) at.size() + 1 << "\n0000000000 65535 f \n"; for (auto k : at) o << juce::String::formatted ("%010lld 00000 n \n", (long long) k);
                o << "trailer\n<< /Size " << (int) at.size() + 1 << " /Root 1 0 R >>\nstartxref\n" << juce::String (x) << "\n%%EOF\n";
                return f.replaceWithData (o.getData(), o.getDataSize());
            }
        };
    }

    bool writeGuidePdf (const juce::File& f, const Project& p, const Arrangement& a, const Guide& g, juce::String& error)
    {
        Pdf d; const double left = 48, right = Pdf::w - 48; double y = 0; int number = 0;
        const auto foot = [&] { d.text (left, Pdf::h - 28, 7.5, p.name + "  |  " + a.name, false, 0.5); d.text (right - 12, Pdf::h - 28, 8, juce::String (++number), false, 0.4); };
        const auto need = [&] (double room) { if (y + room > Pdf::h - 52) { foot(); d.turn(); y = 56; } };
        d.box (0, 0, Pdf::w, 132, 0.08, 0.085, 0.10); d.page << "1 g\n"; d.text (left, 54, 9, "DJS ARRANGEMENT ARCHITECT", false, 0.65); d.text (left, 84, 24, p.name, true, 1); d.text (left, 108, 12, a.name + "   -   how to rebuild it in your DAW", false, 0.78);
        y = 160; const int bpb = p.beatsPerBar, bars = juce::jmax (1, a.bars()); const double seconds = a.beats (bpb) * 60 / p.bpm;
        d.text (left, y, 10, juce::String (p.bpm, 1) + " BPM    " + juce::String (bars) + " bars    " + juce::String ((int) seconds / 60) + ":" + juce::String ((int) seconds % 60).paddedLeft ('0', 2) + (p.key.isNotEmpty() ? "    " + p.key : juce::String()), false, 0.3); y += 24;
        // the map: sections over the tracks
        const double mapLeft = left + 84, scale = (right - mapLeft) / bars;
        for (auto& s : a.sections) { const double x = mapLeft + s.startBar * scale, bw = s.bars * scale - 1; d.box (x, y, bw, 15, 0.30 - 0.18 * s.energy, 0.52 - 0.14 * s.energy, 0.80 + 0.1 * s.energy); if (Pdf::width (s.title(), 6, true) < bw - 3) d.text (x + 2.5, y + 10, 6, s.title(), true, 1); }
        y += 19;
        for (auto& lane : p.laneOrder (a)) { auto name = p.laneName (lane); while (Pdf::width (name, 7, false) > 80 && name.length() > 4) name = name.dropLastCharacters (1); d.text (left, y + 7, 7, name, false, 0.25); d.box (mapLeft, y, right - mapLeft, 9, 0.95, 0.955, 0.965); for (auto& c : a.clips) if (c.lane == lane && ! c.muted) { const bool plain = c.chain.size() <= 1; d.box (mapLeft + c.start / bpb * scale, y, juce::jmax (1.0, c.length / bpb * scale - 0.6), 9, plain ? 0.35 : 0.95, plain ? 0.6 : 0.58, plain ? 0.95 : 0.3); } y += 12; }
        d.box (mapLeft, y + 4, 7, 7, 0.35, 0.6, 0.95); d.text (mapLeft + 11, y + 10, 7, "as in your material", false, 0.35); d.box (mapLeft + 96, y + 4, 7, 7, 0.95, 0.58, 0.3); d.text (mapLeft + 107, y + 10, 7, "transformed", false, 0.35); y += 34;
        d.text (left, y, 13, "First", true); y += 18;
        for (auto& b : g.before) { const auto lines = Pdf::wrap (b, 9.5, right - left - 14); need (lines.size() * 13.0 + 4); d.text (left, y, 9.5, "-"); for (auto& l : lines) { d.text (left + 12, y, 9.5, l); y += 13; } y += 2; }
        y += 8; d.text (left, y, 8.5, "Exact: copy, move, cut, fade.   Rebuild: an effect, with the values to set.   By hand: use the exported audio of the track.", false, 0.4); y += 12;
        juce::String lane;
        for (auto& e : g.entries)
        {
            if (e.lane != lane) { lane = e.lane; need (96); y += 16; d.box (left, y - 13, 3, 16, 0.14, 0.41, 0.8); d.text (left + 10, y, 15, e.track, true); y += 20; }
            double room = 32; std::vector<juce::StringArray> texts; for (auto& l : e.lines) { texts.push_back (Pdf::wrap (l.text, 9, right - left - 84)); room += texts.back().size() * 12; }
            need (juce::jmin (room, 300.0));
            d.text (left, y, 9.5, e.where, true); d.text (left + 108, y, 9.5, e.title, true, e.clip.isEmpty() ? 0.5 : 0.1); d.text (right - Pdf::width (e.section, 8, false), y, 8, e.section, false, 0.45); y += 13;
            for (size_t i = 0; i < e.lines.size(); ++i) { need (14); d.text (left + 12, y, 9, juce::String ((int) i + 1) + ".", false, 0.45); if (e.lines[i].ease != Ease::exact) d.text (right - 42, y, 7.5, easeName (e.lines[i].ease), true, 0.45); for (auto& l : texts[i]) { need (12); d.text (left + 26, y, 9, l, false, 0.2); y += 12; } }
            y += 8;
        }
        foot();
        if (! d.write (f)) { error = "Cannot write " + f.getFileName(); return false; }
        return true;
    }
}
