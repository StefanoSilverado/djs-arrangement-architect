#include "Analysis.h"
#include <juce_dsp/juce_dsp.h>

namespace arch
{
    using Buffer = juce::AudioBuffer<float>;
    static float clamp01 (double v) { return (float) juce::jlimit (0.0, 1.0, v); }
    static float percentile (std::vector<float> v, double p) { if (v.empty()) return 0; std::sort (v.begin(), v.end()); return v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) std::lround (p * ((double) v.size() - 1)))]; }

    namespace
    {
        /** Magnitudes of a mono mix, frame by frame. */
        struct Spectrogram
        {
            int size = 2048, hop = 512, frames = 0, bins = 1024; double rate = 44100;
            std::vector<float> mags;
            const float* at (int f) const { return mags.data() + (size_t) f * (size_t) bins; }
            int bin (double hz) const { return juce::jlimit (1, bins - 1, (int) std::lround (hz * size / rate)); }
            double seconds (int f) const { return (f * (double) hop + size * 0.5) / rate; }
        };
        Spectrogram spectrogram (const Buffer& b, double rate, int hop = 512)
        {
            Spectrogram s; s.rate = rate; s.hop = hop; const int order = 11, n = b.getNumSamples();
            juce::dsp::FFT fft (order); std::vector<float> w ((size_t) s.size), x ((size_t) s.size * 2);
            for (int i = 0; i < s.size; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / s.size)) * 4.0f / (float) s.size;
            // half a window of silence in front: a hit on the first sample is seen too
            s.frames = juce::jmax (1, n / hop); s.mags.resize ((size_t) s.frames * (size_t) s.bins);
            const auto* l = b.getReadPointer (0); const auto* r = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);
            for (int f = 0; f < s.frames; ++f)
            {
                std::fill (x.begin(), x.end(), 0.0f); const int from = f * hop - s.size / 2;
                for (int i = 0; i < s.size; ++i) if (const int k = from + i; k >= 0 && k < n) x[(size_t) i] = 0.5f * (l[k] + r[k]) * w[(size_t) i];
                fft.performFrequencyOnlyForwardTransform (x.data(), true);
                std::copy (x.begin(), x.begin() + s.bins, s.mags.begin() + (long) f * s.bins);
            }
            return s;
        }
        /** How much new energy appears in each frame, in three bands (lows, mids, highs). A lone kick has few bins: it needs its own band. */
        std::array<std::vector<float>, 3> flux (const Spectrogram& s)
        {
            std::array<std::vector<float>, 3> out; for (auto& o : out) o.assign ((size_t) s.frames, 0.0f);
            const int edges[4] { s.bin (30), s.bin (160), s.bin (3500), s.bin (15000) };
            for (int f = 0; f < s.frames; ++f)
                for (int band = 0; band < 3; ++band)
                {
                    float sum = 0;
                    for (int b = edges[band]; b < edges[band + 1]; ++b)
                    {
                        const float now = std::log1p (80 * s.at (f)[b]), before = f == 0 ? 0 : std::log1p (80 * juce::jmax (s.at (f - 1)[b - 1], s.at (f - 1)[b], s.at (f - 1)[b + 1]));
                        sum += juce::jmax (0.0f, now - before);
                    }
                    out[(size_t) band][(size_t) f] = sum / (float) juce::jmax (1, edges[band + 1] - edges[band]);
                }
            return out;
        }
        struct Onset { int frame; float strength; };
        std::vector<Onset> onsets (const std::array<std::vector<float>, 3>& fl, double framesPerSecond)
        {
            const int n = (int) fl[0].size(); std::vector<float> mark ((size_t) n, 0.0f);
            const float floors[3] { 0.10f, 0.06f, 0.05f };
            for (size_t band = 0; band < 3; ++band)
            {
                const auto& v = fl[band]; const int w = (int) (framesPerSecond * 0.15);
                for (int f = 0; f < n; ++f)
                {
                    const float x = v[(size_t) f];
                    if ((f > 0 && v[(size_t) f - 1] > x) || (f + 1 < n && v[(size_t) f + 1] >= x && f + 1 < n)) continue;
                    std::vector<float> around (v.begin() + juce::jmax (0, f - w), v.begin() + juce::jmin (n, f + w + 1));
                    const float middle = percentile (std::move (around), 0.5);
                    if (x > middle * 1.6f + floors[band]) mark[(size_t) f] = juce::jmax (mark[(size_t) f], x - middle);
                }
            }
            std::vector<Onset> out; const int gap = juce::jmax (1, (int) (framesPerSecond * 0.045));
            for (int f = 0; f < n; ++f) if (mark[(size_t) f] > 0)
            {
                if (! out.empty() && f - out.back().frame < gap) { if (mark[(size_t) f] > out.back().strength) out.back() = { f, mark[(size_t) f] }; }
                else out.push_back ({ f, mark[(size_t) f] });
            }
            return out;
        }
    }

    BarFeatures barFeatures (const Buffer& b, double rate, double firstBar, double framesPerBar)
    {
        BarFeatures f; const int n = b.getNumSamples();
        f.bars = juce::jmax (1, (int) std::floor ((n - firstBar) / framesPerBar + 0.02));
        if (framesPerBar < 1024 || n < 4096) { f.bars = 1; for (auto* v : { &f.loudness, &f.energy, &f.density, &f.low, &f.mid, &f.high }) v->assign (1, 0.0f); f.loudness[0] = -90; return f; }
        const auto s = spectrogram (b, rate, 1024); const auto fl = flux (s); const auto on = onsets (fl, rate / s.hop);
        for (auto* v : { &f.loudness, &f.energy, &f.density, &f.low, &f.mid, &f.high }) v->assign ((size_t) f.bars, 0.0f);
        std::vector<float> spread ((size_t) f.bars);
        const int lo = s.bin (150), md = s.bin (2500), hi = s.bin (14000);
        for (int bar = 0; bar < f.bars; ++bar)
        {
            const int from = (int) (firstBar + bar * framesPerBar), to = juce::jmin (n, (int) (firstBar + (bar + 1) * framesPerBar));
            double sum = 0; for (int c = 0; c < 2; ++c) if (to > juce::jmax (0, from)) { const double v = b.getRMSLevel (c, juce::jmax (0, from), to - juce::jmax (0, from)); sum += v * v / 2; }
            f.loudness[(size_t) bar] = (float) juce::jmax (-90.0, 10 * std::log10 (sum + 1e-12));
            double e[3] {}; int used = 0;
            for (int k = juce::jmax (0, from / s.hop); k < juce::jmin (s.frames, to / s.hop); ++k, ++used)
                for (int x = 2; x < hi; ++x) e[x < lo ? 0 : x < md ? 1 : 2] += s.at (k)[x] * s.at (k)[x];
            for (int k = 0; k < 3; ++k) (k == 0 ? f.low : k == 1 ? f.mid : f.high)[(size_t) bar] = (float) juce::jmax (-90.0, 10 * std::log10 (e[k] / juce::jmax (1, used) + 1e-12));
            for (int k = 0; k < 3; ++k) spread[(size_t) bar] += clamp01 (((k == 0 ? f.low : k == 1 ? f.mid : f.high)[(size_t) bar] + (k == 2 ? 75 : 60)) / 40) / 3;
        }
        for (auto& o : on) { const int bar = (int) std::floor ((o.frame * (double) s.hop - firstBar + 256) / framesPerBar); if (bar >= 0 && bar < f.bars) f.density[(size_t) bar] += juce::jmin (1.0f, 0.4f + o.strength); }
        // relative to the track itself, without giving a quiet bar the weight of silence
        const auto scale = [] (std::vector<float>& v, float window) { const float top = percentile (v, 0.95); for (auto& x : v) x = clamp01 (1 + (x - top) / window); };
        auto loud = f.loudness; scale (loud, 18); for (auto* v : { &f.low, &f.mid, &f.high }) scale (*v, 24);
        const float top = juce::jmax (1.0f, percentile (f.density, 0.95)); for (auto& d : f.density) d = clamp01 (d / top);
        for (size_t i = 0; i < (size_t) f.bars; ++i) f.energy[i] = clamp01 (0.36 * loud[i] + 0.22 * f.density[i] + 0.20 * f.low[i] + 0.10 * f.high[i] + 0.12 * spread[i]);
        return f;
    }

    // ---- tempo -------------------------------------------------------------------------------------
    double tempoInName (const juce::String& name)
    {
        // "122 BPM", "122bpm", "BPM 122", "bpm_122"
        const auto s = name.toLowerCase();
        for (int at = s.indexOf ("bpm"); at >= 0; at = s.indexOf (at + 3, "bpm"))
        {
            int e = at; while (e > 0 && (s[e - 1] == ' ' || s[e - 1] == '_' || s[e - 1] == '-')) --e;
            int b = e; while (b > 0 && (juce::CharacterFunctions::isDigit (s[b - 1]) || s[b - 1] == '.')) --b;
            const double left = s.substring (b, e).getDoubleValue(); if (left >= 60 && left <= 220) return left;
            int x = at + 3; while (x < s.length() && (s[x] == ' ' || s[x] == '_' || s[x] == '-')) ++x;
            const double right = s.substring (x).getDoubleValue(); if (right >= 60 && right <= 220) return right;
        }
        return 0;
    }

    Tempo estimateTempo (const Buffer& b, double rate, const juce::String& name, bool loop, int beatsPerBar)
    {
        Tempo t;
        const double seconds = b.getNumSamples() / rate;
        if (seconds < 0.4) return t;
        Buffer part; const Buffer* use = &b;
        if (seconds > 240) { part.setSize (2, (int) (rate * 240)); for (int c = 0; c < 2; ++c) part.copyFrom (c, 0, b, c, 0, part.getNumSamples()); use = &part; }
        const auto s = spectrogram (*use, rate); const auto fl = flux (s); const double fps = rate / s.hop; const int n = s.frames;
        std::vector<double> env ((size_t) n); double mean = 0;
        for (int i = 0; i < n; ++i) mean += env[(size_t) i] = 1.4 * fl[0][(size_t) i] + fl[1][(size_t) i] + 0.8 * fl[2][(size_t) i];
        mean /= juce::jmax (1, n); for (auto& v : env) v = juce::jmax (0.0, v - mean);
        double norm = 1e-9; for (auto v : env) norm += v * v;
        // how well a tempo explains the hits: correlation at one, two and four beats
        const auto correlate = [&] (double lag) { const int k = (int) lag; const double x = lag - k; if (k + 1 >= n) return 0.0; double sum = 0; for (int i = k + 1; i < n; ++i) sum += env[(size_t) i] * (env[(size_t) (i - k)] * (1 - x) + env[(size_t) (i - k - 1)] * x); return sum / norm; };
        const auto fit = [&] (double bpm) { const double lag = fps * 60 / bpm; double f = correlate (lag), w = 1; for (auto [m, g] : { std::pair { 2.0, 0.6 }, { 4.0, 0.5 } }) if (lag * m < n * 0.75) { f += g * correlate (lag * m); w += g; } const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 122) / 0.55, 2)); return f / w * (0.6 + 0.4 * prior); };
        double best = 0, top = -1;
        for (double bpm = 70; bpm <= 185; bpm *= 1.004) if (const double f = fit (bpm); f > top) { top = f; best = bpm; }
        for (double bpm = best * 0.996; bpm <= best * 1.004; bpm += 0.02) if (const double f = fit (bpm); f > top) { top = f; best = bpm; }

        // over a long piece a constant grid shows errors of a hundredth: it walks off the beats
        if (seconds > 25)
        {
            const auto grid = [&] (double bpm) { const double l = fps * 60 / bpm; double most = 0; for (double ph = 0; ph < l; ph += 1) { double v = 0; for (double x = ph; x < n - 1; x += l) { const int i = (int) x; v += juce::jmax (env[(size_t) i], env[(size_t) i + 1]); } most = juce::jmax (most, v); } return most / (n / l); };
            const double around = best; double g0 = -1;
            for (double bpm = around * 0.99; bpm <= around * 1.01; bpm += 0.04) if (const double g = grid (bpm); g > g0) { g0 = g; best = bpm; }
            if (const double whole = std::round (best); std::abs (whole - best) < 0.3 && grid (whole) > g0 * 0.9) best = whole;
            top = fit (best);
        }

        const double named = tempoInName (name);
        double byLength = 0, lengthFit = -1;
        if (loop) for (int bars : { 1, 2, 4, 6, 8, 12, 16, 24, 32, 64 })
        {
            const double bpm = bars * beatsPerBar * 60.0 / seconds; if (bpm < 70 || bpm > 185) continue;
            const bool agrees = std::abs (bpm / best - 1) < 0.012;
            const double f = fit (bpm) * (agrees ? 1.35 : 1) * (std::abs (bpm - std::round (bpm)) < 0.03 ? 1.25 : 1) * (bars == 4 || bars == 8 || bars == 16 ? 1.1 : 1);
            if (f > lengthFit) { lengthFit = f; byLength = bpm; }
        }
        if (named > 0) { t.bpm = named; t.confidence = 0.97f; t.how = "from the file name"; }
        else if (byLength > 0 && (lengthFit > top * 0.8 || std::abs (byLength / best - 1) < 0.012))
        {
            t.bpm = std::abs (byLength - std::round (byLength)) < 0.06 ? std::round (byLength) : byLength;
            t.confidence = std::abs (byLength / best - 1) < 0.012 ? 0.9f : 0.65f; t.how = "from the length of the loop";
        }
        else { t.bpm = std::abs (best - std::round (best)) < 0.25 ? std::round (best) : best; t.confidence = clamp01 (0.25 + top * 0.6); t.how = "from the hits"; }

        // where the beats fall, the kick counting most
        const double lag = fps * 60 / t.bpm; double phase = 0, p0 = -1;
        for (double p = 0; p < lag; p += 0.5) { double sum = 0; for (double x = p; x < n; x += lag) { const int i = (int) std::lround (x); if (i < n) sum += env[(size_t) i] + 3 * fl[0][(size_t) i]; } if (sum > p0) { p0 = sum; phase = p; } }
        double bar = 0, b0 = -1;
        for (int k = 0; k < beatsPerBar; ++k) { double sum = 0; for (double x = phase + k * lag; x < n; x += lag * beatsPerBar) { const int i = (int) std::lround (x); if (i < n) { sum += env[(size_t) i] + 2 * fl[0][(size_t) i]; } } if (sum > b0 * 1.05) { b0 = sum; bar = phase + k * lag; } }
        t.firstBeat = bar / fps;
        const double lengthInBars = seconds * t.bpm / 60 / beatsPerBar;
        if (loop && (std::abs (lengthInBars - std::round (lengthInBars)) < 0.02 || named > 0 || seconds < 60)) t.firstBeat = 0;      // a loop starts on its one
        return t;
    }

    // ---- harmony -----------------------------------------------------------------------------------
    Chroma chromaOf (const Buffer& b, double rate, int from, int to)
    {
        Chroma out {}; const int order = 13, size = 1 << order; juce::dsp::FFT fft (order); std::vector<float> x ((size_t) size * 2);
        from = juce::jmax (0, from); to = juce::jmin (b.getNumSamples(), to);
        const int lo = juce::jmax (3, (int) (55 * size / rate)), hi = (int) (2200 * size / rate);
        for (int at = from; at < to; at += size / 2)
        {
            std::fill (x.begin(), x.end(), 0.0f);
            const int n = juce::jmin (size, to - at); if (n < size / 4) break;
            for (int i = 0; i < n; ++i) x[(size_t) i] = 0.5f * (b.getSample (0, at + i) + b.getSample (1, at + i)) * (float) (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / n));
            fft.performFrequencyOnlyForwardTransform (x.data(), true);
            float top = 0; for (int k = lo; k < hi; ++k) top = juce::jmax (top, x[(size_t) k]);
            for (int k = lo; k < hi; ++k)      // each peak goes whole to the note nearest its true frequency
            {
                const float m = x[(size_t) k], l = x[(size_t) k - 1], r = x[(size_t) k + 1];
                if (m <= l || m < r || m < top * 0.04f) continue;
                const double d = 0.5 * (std::log (l + 1e-9) - std::log (r + 1e-9)) / (std::log (l + 1e-9) - 2 * std::log (m + 1e-9) + std::log (r + 1e-9));
                const int note = (int) std::lround (69 + 12 * std::log2 ((k + d) * rate / size / 440));
                out[(size_t) (((note % 12) + 12) % 12)] += std::sqrt (m);
            }
        }
        float sum = 1e-9f; for (auto v : out) sum += v; for (auto& v : out) v /= sum;
        return out;
    }
    static const char* notes[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    KeyResult keyOf (const Chroma& c)
    {
        static const double major[] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, minor[] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        std::vector<std::pair<double, juce::String>> all;
        for (int root = 0; root < 12; ++root) for (int m = 0; m < 2; ++m)
        {
            const auto* p = m ? minor : major; double mp = 0, mc = 1.0 / 12, sum = 0, a = 1e-12, b = 1e-12; for (int i = 0; i < 12; ++i) mp += p[i] / 12;
            for (int i = 0; i < 12; ++i) { const double x = p[i] - mp, y = c[(size_t) ((root + i) % 12)] - mc; sum += x * y; a += x * x; b += y * y; }
            all.push_back ({ sum / std::sqrt (a * b), juce::String (notes[root]) + (m ? " minor" : " major") });
        }
        std::sort (all.begin(), all.end(), [] (auto& x, auto& y) { return x.first > y.first; });
        if (all[0].first < 0.3) return {};
        return { all[0].second, clamp01 ((all[0].first - 0.3) * 0.9 + (all[0].first - all[1].first) * 2) };
    }
    juce::String chordOf (const Chroma& c)
    {
        double top = 0; juce::String name;
        for (int root = 0; root < 12; ++root) for (int m = 0; m < 2; ++m)
        {
            std::array<double, 12> t {}; for (int tone : { 0, m ? 3 : 4, 7 }) for (auto [h, g] : { std::pair { 0, 1.5 }, { 7, 0.33 }, { 4, 0.2 } }) t[(size_t) ((root + tone + h) % 12)] += g;
            double sum = 0, a = 0, b = 1e-12; for (size_t i = 0; i < 12; ++i) { sum += t[i] * c[i]; a += t[i] * t[i]; b += c[i] * (double) c[i]; }
            if (const double f = sum / std::sqrt (a * b); f > top) { top = f; name = juce::String (notes[root]) + (m ? "m" : ""); }
        }
        return top > 0.75 ? name : juce::String();
    }

    // ---- sources -----------------------------------------------------------------------------------
    namespace
    {
        bool has (const juce::String& s, std::initializer_list<const char*> words) { for (auto* w : words) if (s.contains (w)) return true; return false; }
        /** Whole words and the parts of CamelCase or_underscored names; digits separate. */
        juce::String wordsOf (const juce::String& name)
        {
            juce::String out (" "); juce::juce_wchar last = ' ';
            for (auto c : name) { const bool letter = juce::CharacterFunctions::isLetter (c); if (letter && juce::CharacterFunctions::isUpperCase (c) && juce::CharacterFunctions::isLowerCase (last)) out << ' '; out << (letter ? juce::String::charToString (juce::CharacterFunctions::toLowerCase (c)) : juce::String (" ")); last = c; }
            return out + " ";
        }
        Role roleInName (const juce::String& name)
        {
            const auto s = wordsOf (name);
            if (has (s, { " vocal", " vox", " acapella", " voice", " voc ", " choir" })) return Role::vocal;
            if (has (s, { "fx ", " riser", " impact", " sweep", " crash", " uplifter", " downlifter", " noise", "upfilter", " fill", " reverse" })) return Role::fx;
            if (has (s, { " kick", " bd ", " bassdrum" })) return Role::kick;
            if (has (s, { " clap", " snare", " rim", " sd ", " snap" })) return Role::snare;
            if (has (s, { " hat", " hh ", " oh ", " ch ", " ride", " shaker", " cymbal", " top" })) return Role::hats;
            if (has (s, { " perc", " conga", " bongo", " tom", " tamb", " drum", " beat", " break", " groove" })) return Role::percussion;
            if (has (s, { "bass", " sub ", " low end" })) return Role::bass;
            if (has (s, { " arp", " sequence", " seq " })) return Role::arp;
            if (has (s, { " pad", " string", " atmos", " drone", " ambien" })) return Role::pad;
            if (has (s, { " lead", " sax", " melody", " solo", " flute", " trumpet", " violin" })) return Role::lead;
            if (has (s, { " chord", " piano", " rhodes", " keys", " organ", " stab", " guitar", " music", " synth" })) return Role::chords;
            if (has (s, { " pluck" })) return Role::arp;
            return Role::unclassified;
        }
    }

    std::shared_ptr<SourceAnalysis> analyseSource (Source& s, const Project& p)
    {
        auto a = std::make_shared<SourceAnalysis>();
        if (s.audio == nullptr) return a;
        const auto& b = s.audio->audio; const double rate = s.audio->rate;
        if (s.bpm <= 0) s.bpm = p.sourceBpm;
        const double beat = rate * 60 / s.bpm, bar = beat * p.beatsPerBar, first = s.firstBeat * rate, n = b.getNumSamples();
        // within a few percent of a whole number of bars it is that number; a tail or a few spare ms do not make a bar
        const double raw = (n - first) / bar;
        a->bars = raw < 0.9 ? 1 : std::abs (raw - std::round (raw)) < 0.06 ? std::round (raw) : std::floor (raw);
        // a loop exported with its reverb: 8 bars that play and 2 that ring. The ringing is not part of what repeats
        {
            std::vector<float> level; for (int i = 0; i < (int) a->bars; ++i) { const int from = juce::jlimit (0, (int) n, (int) (first + i * bar)), to = juce::jlimit (0, (int) n, (int) (first + (i + 1) * bar)); level.push_back (to > from ? juce::Decibels::gainToDecibels (juce::jmax (b.getRMSLevel (0, from, to - from), b.getRMSLevel (1, from, to - from)), -90.0f) : -90.0f); }
            auto sorted = level; std::nth_element (sorted.begin(), sorted.begin() + (long) sorted.size() / 2, sorted.end()); const float usual = sorted[sorted.size() / 2];
            const auto regular = [] (int x) { return x % 4 == 0 || x == 1 || x == 2; };
            int keep = (int) level.size(); while (keep > 1 && ! regular (keep) && level[(size_t) keep - 1] < usual - 10) --keep;
            if (regular (keep)) a->bars = keep;
        }
        a->peak = b.getMagnitude (0, b.getNumSamples());
        const int bars = (int) a->bars;

        const auto sp = spectrogram (b, rate, 256); const auto fl = flux (sp); const auto on = onsets (fl, rate / sp.hop);
        for (auto& o : on) { const double x = (o.frame * (double) sp.hop - first) / beat; if (x > -0.05 && x < a->bars * p.beatsPerBar) a->hits.push_back ({ juce::jmax (0.0, x), o.strength }); }
        // the strongest hit with room after it: what fills and impacts are made from
        float top = 0; for (int i = 0; i < (int) a->hits.size(); ++i) { const double next = i + 1 < (int) a->hits.size() ? a->hits[(size_t) i + 1].beat - a->hits[(size_t) i].beat : 1.0; const float v = a->hits[(size_t) i].strength * (float) juce::jmin (1.0, 0.5 + next); if (v > top) { top = v; a->strongestHit = i; } }

        double e[3] {}; const int lo = sp.bin (150), md = sp.bin (3000);
        for (int f = 0; f < sp.frames; f += 2) for (int k = 1; k < sp.bins; ++k) e[k < lo ? 0 : k < md ? 1 : 2] += sp.at (f)[k] * sp.at (f)[k] * (k < lo ? 1 : k < md ? 2 : 6);      // the ear gives the highs more than their power
        const double sum = e[0] + e[1] + e[2] + 1e-12; a->low = (float) (e[0] / sum); a->mid = (float) (e[1] / sum); a->high = (float) (e[2] / sum);
        // hits against held sounds: the spectrum of a drum is spread over frequency, that of a note over time
        double perc = 0, all = 1e-12; std::vector<float> t;
        for (int f = 8; f + 8 < sp.frames; f += 6) for (int k = 3; k < sp.bins - 8; k += 3)
        {
            t.clear(); for (int j = -8; j <= 8; j += 2) t.push_back (sp.at (f + j)[k]); std::nth_element (t.begin(), t.begin() + 4, t.end()); const float h = t[4];
            t.clear(); for (int j = -8; j <= 8; j += 2) t.push_back (sp.at (f)[juce::jmax (0, k + j)]); std::nth_element (t.begin(), t.begin() + 4, t.end()); const float v = t[4];
            const float m = sp.at (f)[k] * sp.at (f)[k]; perc += m * v * v / (v * v + h * h + 1e-12f); all += m;
        }
        a->percussive = (float) (perc / all);
        const auto ch = chromaOf (b, rate, 0, b.getNumSamples()); float peak = 0; for (auto v : ch) peak = juce::jmax (peak, v); a->tonal = clamp01 ((peak - 1.0 / 12) * 4);

        // bars that sound alike
        std::vector<std::vector<float>> rows; double loud = 0; int heard = 0;
        for (int i = 0; i < bars; ++i)
        {
            const int from = juce::jmin ((int) n, (int) (first + i * bar)), to = juce::jmin ((int) n, (int) (first + (i + 1) * bar));
            double v = 0; for (int c = 0; c < 2; ++c) if (to > from) { const double r = b.getRMSLevel (c, from, to - from); v += r * r / 2; }
            const float db = (float) juce::jmax (-90.0, 10 * std::log10 (v + 1e-12)); a->barLevel.push_back (db); if (db > -60) { loud += v; ++heard; }
            std::vector<float> row (16 * 12, 0.0f);
            for (int k = from / sp.hop; k < juce::jmin (sp.frames, to / sp.hop); ++k)
            {
                const int step = juce::jlimit (0, 15, (int) ((k * (double) sp.hop - first - i * bar) / bar * 16));
                for (int x = 1; x < sp.bins; ++x) row[(size_t) (step * 12 + juce::jlimit (0, 11, (int) (std::log2 (x * rate / sp.size / 30) * 1.25)))] += sp.at (k)[x] * sp.at (k)[x];
            }
            for (auto& x : row) x = std::sqrt (std::sqrt (x));
            rows.push_back (row);
        }
        a->loudness = heard > 0 ? (float) (10 * std::log10 (loud / heard + 1e-12)) : -90;
        a->barDensity.assign ((size_t) bars, 0.0f); for (auto& h : a->hits) if (const int i = (int) (h.beat / p.beatsPerBar); i < bars) ++a->barDensity[(size_t) i];
        const auto alike = [&] (int x, int y) { double d = 0, u = 1e-12, v = 1e-12; for (size_t i = 0; i < rows[0].size(); ++i) { const double r = rows[(size_t) x][i], q = rows[(size_t) y][i]; d += r * q; u += r * r; v += q * q; } if (u < 1e-9 && v < 1e-9) return 1.0; return d / std::sqrt (u * v); };
        a->barGroup.assign ((size_t) bars, -1); int groups = 0;
        for (int i = 0; i < bars; ++i) { for (int k = 0; k < i && a->barGroup[(size_t) i] < 0; ++k) if (alike (i, k) > 0.985) a->barGroup[(size_t) i] = a->barGroup[(size_t) k]; if (a->barGroup[(size_t) i] < 0) a->barGroup[(size_t) i] = groups++; }
        a->patternBars = bars;
        for (int q : { 1, 2, 4, 8, 16 }) if (q < bars) { bool same = true; for (int i = 0; i + q < bars && same; ++i) same = alike (i, i + q) > 0.975; if (same) { a->patternBars = q; break; } }

        if (! s.roleByHand)
        {
            const float density = (float) a->hits.size() / (float) juce::jmax (1, heard);
            s.role = roleInName (s.name); s.roleConfidence = 0.95f;
            if (s.role == Role::unclassified)
            {
                const float p1 = a->percussive;
                if (a->loudness < -70) { s.roleConfidence = 0; }
                else if (p1 > 0.5f && a->tonal < 0.65f)
                {
                    s.role = a->low > 0.75f ? Role::kick : a->high > 0.6f ? Role::hats : a->low < 0.15f && density <= 3 ? Role::snare : Role::percussion;
                    s.roleConfidence = clamp01 (0.35 + (p1 - 0.5));
                }
                else if (a->low > 0.6f) { s.role = density <= 5 && p1 > 0.35f && a->tonal < 0.3f ? Role::kick : Role::bass; s.roleConfidence = 0.6f; }
                else if (density < 1.6f) { s.role = Role::pad; s.roleConfidence = 0.45f; }
                else if (density > 7) { s.role = Role::arp; s.roleConfidence = 0.4f; }
                else if (a->low + a->mid > 0.3f) { s.role = Role::chords; s.roleConfidence = 0.35f; }
                else s.roleConfidence = 0.2f;
            }
        }
        return a;
    }

    void analyseProject (Project& p, bool keepTempo, const Progress& progress)
    {
        std::vector<Source*> list; for (auto& s : p.sources) if (s.audio != nullptr && ! s.hidden) list.push_back (&s);
        if (list.empty()) return;
        if (! keepTempo)
        {
            // a name wins; then the most certain of the tracks, where drums know best
            Tempo best; for (auto* s : list) { Tempo t = estimateTempo (s->audio->audio, s->audio->rate, s->file.getFileNameWithoutExtension() + " " + s->name, s->audio->seconds() < 70, p.beatsPerBar); if (t.confidence > best.confidence + 0.02f) best = t; if (progress && ! progress (0.3f * (float) (&s - &list[0] + 1) / (float) list.size())) return; }
            if (best.bpm > 0) { p.sourceBpm = p.bpm = best.bpm; p.bpmConfidence = best.confidence; }
            for (auto* s : list) { s->bpm = p.sourceBpm; if (s->origin != "capture" && s->parent.isEmpty()) { const auto t = estimateTempo (s->audio->audio, s->audio->rate, {}, s->audio->seconds() < 70, p.beatsPerBar); const bool whole = std::abs (std::remainder (s->audio->seconds() * p.sourceBpm / 60 / p.beatsPerBar, 1.0)) < 0.03; s->firstBeat = whole || list.size() > 1 ? 0 : t.firstBeat; } }
        }
        int i = 0;
        for (auto& s : p.sources) if (s.audio != nullptr)
        {
            if (s.bpm <= 0) s.bpm = p.sourceBpm;
            s.analysis = analyseSource (s, p);
            if (progress && ! progress (0.3f + 0.5f * (float) ++i / (float) p.sources.size())) return;
        }
        // the part to work on: short loops whole; of a long take, the 16 bars where most is playing
        double longest = 1; for (auto* s : list) if (s->role != Role::fx) longest = juce::jmax (longest, s->analysis->bars);
        p.loopStart = 0; p.loopBars = longest <= 16 ? juce::jlimit (1, 16, juce::nextPowerOfTwo ((int) longest)) : 16;
        if (longest > 16)
        {
            double top = -1; for (int start = 0; start + 16 <= longest; start += 4)
            {
                double v = 0; for (auto* s : list) { const auto& l = s->analysis->barLevel; for (int k = start; k < start + 16 && k < (int) l.size(); ++k) v += l[(size_t) k] > s->analysis->loudness - 18 ? 1.0 : 0.0; }
                if (v > top + 0.5) { top = v; p.loopStart = start; }
            }
        }
        // harmony, from the tracks that have one
        const double bar = p.rate * 60 / p.sourceBpm * p.beatsPerBar; Chroma whole {}; p.chords.clear();
        std::vector<Source*> tonal; for (auto* s : list) if (isTonal (s->role) || s->role == Role::unclassified || list.size() == 1) tonal.push_back (s);
        for (int k = 0; k < p.loopBars && ! tonal.empty(); ++k)
        {
            Chroma c {};
            for (auto* s : tonal) { if (s->role == Role::vocal && tonal.size() > 1) continue; const int own = juce::jmax (1, (int) s->analysis->bars), at = own <= p.loopBars ? k % own : p.loopStart + k; if (at < (int) s->analysis->barLevel.size() && s->analysis->barLevel[(size_t) at] < -60) continue; const auto x = chromaOf (s->audio->audio, s->audio->rate, (int) (s->firstBeat * p.rate + at * bar), (int) (s->firstBeat * p.rate + (at + 1) * bar)); const float g = juce::Decibels::decibelsToGain (s->analysis->loudness * 0.5f); for (size_t q = 0; q < 12; ++q) c[q] += x[q] * g; }
            float total = 1e-9f; for (auto v : c) total += v; for (size_t q = 0; q < 12; ++q) { c[q] /= total; whole[q] += c[q] / (float) p.loopBars; }
            p.chords.push_back (chordOf (c));
        }
        const auto key = tonal.empty() ? KeyResult() : keyOf (whole); p.key = key.name; p.keyConfidence = key.confidence;
        if (progress) progress (1);
    }

    // ---- reference ---------------------------------------------------------------------------------
    std::shared_ptr<ReferenceModel> analyseReference (const Buffer& b, double rate, const juce::String& name, const Progress& progress, juce::String& error)
    {
        const double seconds = b.getNumSamples() / rate;
        if (seconds < 45) { error = "A reference needs at least 45 seconds: its structure is what is read"; return nullptr; }
        auto m = std::make_shared<ReferenceModel>(); m->name = name; m->seconds = seconds;
        const auto tempo = estimateTempo (b, rate, name, false, 4); m->bpm = tempo.bpm; m->confidence = tempo.confidence;
        if (progress && ! progress (0.4f)) return nullptr;
        const double bar = rate * 240 / m->bpm; double first = std::fmod (tempo.firstBeat * rate, bar);
        const auto f = barFeatures (b, rate, first, bar); const int n = f.bars;
        if (progress && ! progress (0.8f)) return nullptr;
        m->firstBeat = first / rate; m->bars = n; m->energy = f.energy; m->density = f.density; m->low = f.low; m->mid = f.mid; m->high = f.high;
        for (int i = 0; i < 1200; ++i) { const int at = (int) ((juce::int64) b.getNumSamples() * i / 1200), len = juce::jmax (1, b.getNumSamples() / 1200); m->peaks.push_back (b.getMagnitude (at, juce::jmin (len, b.getNumSamples() - at))); }
        if (n < 16) { error = "Too short to find sections"; return nullptr; }

        // novelty: how different the bars after a point are from the bars before it
        const auto change = [&] (int at, int w) { double d = 0; for (auto* v : { &f.energy, &f.density, &f.low, &f.mid, &f.high }) { double x = 0, y = 0; int nx = 0, ny = 0; for (int k = 1; k <= w; ++k) { if (at - k >= 0) { x += (*v)[(size_t) (at - k)]; ++nx; } if (at + k - 1 < n) { y += (*v)[(size_t) (at + k - 1)]; ++ny; } } if (nx > 0 && ny > 0) d += std::abs (x / nx - y / ny) * (v == &f.low ? 1.6 : 1.0); } return d; };
        std::vector<double> nov ((size_t) n); for (int i = 1; i < n; ++i) nov[(size_t) i] = change (i, 4) + 0.6 * change (i, 8);
        // sections change on a four-bar grid: the one that collects the most change
        int anchor = 0; double top = -1; for (int k = 0; k < 4; ++k) { double v = 0; for (int i = k; i < n; i += 4) v += nov[(size_t) i]; if (v > top) { top = v; anchor = k; } }
        double mean = 0; int cells = 0; for (int i = anchor; i < n; i += 4) { mean += nov[(size_t) i]; ++cells; } mean /= juce::jmax (1, cells);
        std::vector<int> cuts { 0 }; std::vector<std::pair<double, int>> order; for (int i = anchor; i < n; i += 4) if (i >= 4) order.push_back ({ nov[(size_t) i], i });
        std::sort (order.rbegin(), order.rend());
        for (auto& [v, i] : order) { if (v < mean * 1.15) break; bool far = n - i >= 4; for (int c : cuts) far = far && std::abs (c - i) >= 8; if (far) cuts.push_back (i); }
        std::sort (cuts.begin(), cuts.end()); cuts.push_back (n);
        const auto average = [&] (const std::vector<float>& v, int x, int y) { double s = 0; for (int i = x; i < y; ++i) s += v[(size_t) i]; return (float) (s / juce::jmax (1, y - x)); };
        const float e0 = percentile (f.energy, 0.08), e1 = percentile (f.energy, 0.92);
        for (size_t i = 0; i + 1 < cuts.size(); ++i) { ReferenceSection s; s.startBar = cuts[i]; s.bars = cuts[i + 1] - cuts[i]; s.energy = clamp01 ((average (f.energy, cuts[i], cuts[i + 1]) - e0) / juce::jmax (0.05f, e1 - e0)); m->sections.push_back (s); }
        auto& list = m->sections; bool dropped = false;
        for (size_t i = 0; i < list.size(); ++i)
        {
            auto& s = list[i]; const float low = average (f.low, s.startBar, s.startBar + s.bars), next = i + 1 < list.size() ? list[i + 1].energy : 0, before = i > 0 ? list[i - 1].energy : 0;
            const int half = s.startBar + s.bars / 2; const float slope = average (f.energy, half, s.startBar + s.bars) - average (f.energy, s.startBar, half);
            s.confidence = 0.6f;
            if (i == 0) { s.type = SectionType::intro; s.confidence = 0.9f; }
            else if (i + 1 == list.size() && s.energy < before + 0.1f) { s.type = SectionType::outro; s.confidence = 0.85f; }
            else if (next > s.energy + 0.15f && slope > 0.03f && s.bars <= 16 && s.energy > 0.2f) { s.type = SectionType::buildUp; s.confidence = 0.55f; }
            else if (s.energy < 0.5f && low < 0.72f) { s.type = SectionType::breakdown; s.confidence = 0.7f; }
            else if (s.energy > 0.75f) { s.type = before < 0.6f ? (dropped ? SectionType::mainDrop : SectionType::drop) : dropped ? SectionType::variation : SectionType::theme; s.confidence = before < 0.6f ? 0.75f : 0.5f; dropped = dropped || before < 0.6f; }
            else s.type = dropped ? SectionType::variation : i == 1 ? SectionType::mainIntro : SectionType::groove;
            if (s.type == SectionType::variation || s.type == SectionType::groove) s.confidence = 0.45f;
        }
        if (progress) progress (1);
        return m;
    }
}
