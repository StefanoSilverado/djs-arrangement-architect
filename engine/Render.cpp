#include "Render.h"
#include "Analysis.h"
#include <juce_dsp/juce_dsp.h>

namespace arch
{
    using Buffer = juce::AudioBuffer<float>;
    static constexpr double pi = juce::MathConstants<double>::pi;

    // ---- time-stretch: WSOLA. Stereo stays together: one offset for both channels ------------------
    static Buffer wsola (const Buffer& in, int outFrames, double step, double rate, bool percussive, bool circular);
    Buffer timeStretch (const Buffer& in, int outFrames, double rate, bool percussive, bool circular)
    {
        const int n = in.getNumSamples();
        Buffer out (2, juce::jmax (1, outFrames)); out.clear();
        if (n < 2 || outFrames < 1) return out;
        if (outFrames == n) { for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, in, c, 0, n); return out; }
        const double step = (double) n / outFrames;
        if (! circular) return wsola (in, outFrames, step, rate, percussive, false);
        // a little more than one turn: what comes after the end melts into the beginning, so it repeats without a click
        const int x = juce::jmin (outFrames / 4, (int) (rate * 0.012));
        const auto y = wsola (in, outFrames + x, step, rate, percussive, true);
        for (int c = 0; c < 2; ++c) { out.copyFrom (c, 0, y, c, 0, outFrames); for (int i = 0; i < x; ++i) { const float w = (float) i / (float) x; out.setSample (c, i, y.getSample (c, i) * w + y.getSample (c, outFrames + i) * (1 - w)); } }
        return out;
    }
    Buffer wsola (const Buffer& in, int outFrames, double step, double rate, bool percussive, bool circular)
    {
        const int n = in.getNumSamples(); Buffer out (2, outFrames); out.clear();
        const int frame = juce::jmax (256, (int) (rate * (percussive ? 0.030 : 0.060)) / 2 * 2), hop = frame / 2, reach = (int) (rate * (percussive ? 0.008 : 0.014));
        std::vector<float> mono ((size_t) n), window ((size_t) frame);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = in.getSample (0, i) + in.getSample (1, i);
        for (int i = 0; i < frame; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * pi * i / frame));
        const auto at = [&] (int i) { if (circular) return ((i % n) + n) % n; return i; };
        const auto m = [&] (int i) { i = at (i); return i >= 0 && i < n ? mono[(size_t) i] : 0.0f; };
        int previous = -hop;                      // where the last frame was taken
        for (int o = -hop; o < outFrames; o += hop)
        {
            const int nominal = (int) std::lround (o * step);
            int best = nominal;
            if (o > -hop)
            {
                const int natural = previous + hop;      // what would follow with no stretch
                double top = -1e30;
                for (int pass = 0, width = reach, stride = 4, centre = nominal; pass < 2; ++pass)
                {
                    for (int d = -width; d <= width; d += stride)
                    {
                        double dot = 0, energy = 1e-9;
                        for (int k = 0; k < hop; k += 2) { const float a = m (natural + k), b = m (centre + d + k); dot += a * b; energy += b * b; }
                        const double score = dot / std::sqrt (energy);
                        if (score > top) { top = score; best = centre + d; }
                    }
                    centre = best; width = 3; stride = 1;
                }
            }
            previous = best;
            for (int c = 0; c < 2; ++c)
            {
                const auto* s = in.getReadPointer (c); auto* d = out.getWritePointer (c);
                for (int k = 0; k < frame; ++k)
                {
                    const int to = o + k, from = at (best + k);
                    if (to >= 0 && to < outFrames && from >= 0 && from < n) d[to] += s[from] * window[(size_t) k];
                }
            }
        }
        return out;
    }

    namespace
    {
        /** Cubic resampling to a given length. */
        Buffer resampled (const Buffer& in, int outFrames, bool circular)
        {
            const int n = in.getNumSamples(); Buffer out (2, juce::jmax (1, outFrames));
            const double step = (double) n / juce::jmax (1, outFrames);
            for (int c = 0; c < 2; ++c)
            {
                // against folding when it gets faster
                std::vector<float> s (in.getReadPointer (c), in.getReadPointer (c) + n);
                if (step > 1.02) for (int k = 0; k < 2; ++k) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeLowPass (44100, 44100 * 0.45 / step)); if (circular) { auto before = s; f.processSamples (before.data(), n); } f.processSamples (s.data(), n); }
                auto* d = out.getWritePointer (c);
                const auto x = [&] (int i) { return s[(size_t) (circular ? ((i % n) + n) % n : juce::jlimit (0, n - 1, i))]; };
                for (int i = 0; i < out.getNumSamples(); ++i)
                {
                    const double p = i * step; const int k = (int) p; const float t = (float) (p - k);
                    const float a = x (k - 1), b = x (k), e = x (k + 1), f = x (k + 2);
                    d[i] = b + 0.5f * t * (e - a + t * (2 * a - 5 * b + 4 * e - f + t * (3 * (b - e) + f - a)));
                }
            }
            return out;
        }
        void edges (Buffer& b, int from, int count, int fade)
        {
            fade = juce::jmin (fade, count / 2); if (fade < 1) return;
            b.applyGainRamp (from, fade, 0, 1); b.applyGainRamp (from + count - fade, fade, 1, 0);
        }
        /** A two-pole state-variable filter, stable while its cutoff moves. */
        struct Svf
        {
            double a = 0, b = 0;
            float process (float x, double g, double k, bool high) noexcept
            {
                const double a1 = 1 / (1 + g * (g + k)), v3 = x - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3;
                a = 2 * v1 - a; b = 2 * v2 - b;
                return (float) (high ? x - k * v1 - v2 : v2);
            }
        };
        void sweep (Buffer& b, int pre, int frames, double rate, double f0, double f1, double q, bool high)
        {
            Svf s[2][2];
            const double k1 = 1 / q, k2 = 1 / 0.7071;
            double g = 0; const double top = rate * 0.46;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                if (i % 16 == 0) { const double x = juce::jlimit (0.0, 1.0, (double) (i - pre) / juce::jmax (1, frames)); g = std::tan (pi * juce::jlimit (15.0, top, f0 * std::pow (f1 / f0, x)) / rate); }
                for (int c = 0; c < 2; ++c) b.setSample (c, i, s[c][1].process (s[c][0].process (b.getSample (c, i), g, k1, high), g, k2, high));
            }
        }

        struct Renderer
        {
            const Clip& clip; const Project& project; const Source& source; const AudioData& data;
            const double rate, beat;              // frames per beat of the arrangement
            const int preroll; const bool percussive;
            const double sourceBeat, sourceFirst; // frames per beat and first frame in the source
            const int sourceFrames;               // the musical length of the source: it repeats from there

            int frames (double beats) const { return (int) std::lround (beats * beat); }
            float read (int c, juce::int64 i) const
            {
                i = ((i % sourceFrames) + sourceFrames) % sourceFrames + (juce::int64) sourceFirst;
                return i >= 0 && i < data.frames() ? data.audio.getSample (c, (int) i) : 0.0f;
            }
            /** The clip's part of the source at the arrangement's tempo, ready to repeat without a click. */
            Buffer segment() const
            {
                const auto from = (juce::int64) std::llround (clip.sourceStart * sourceBeat);
                const int want = juce::jmax (8, frames (clip.sourceLength)), take = juce::jmax (8, (int) std::lround (clip.sourceLength * sourceBeat));
                Buffer b (2, take + preroll);     // what comes just before, then the part
                for (int c = 0; c < 2; ++c) for (int i = 0; i < take + preroll; ++i) b.setSample (c, i, read (c, from - preroll + i));
                Buffer pre (2, preroll), body (2, take);
                for (int c = 0; c < 2; ++c) { pre.copyFrom (c, 0, b, c, 0, preroll); body.copyFrom (c, 0, b, c, preroll, take); }
                // the end of one pass melts into what comes before its beginning: for a whole loop that is the same audio
                const int x = juce::jmin (preroll, take / 2);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < x; ++i) { const float w = (float) (i + 1) / (float) x; auto& y = body.getWritePointer (c)[take - x + i]; y = y * (1 - w) + pre.getSample (c, preroll - x + i) * w; }
                if (want != take) return timeStretch (body, want, rate, percussive, true);
                return body;
            }

            RenderedPtr run() const
            {
                const int length = juce::jmax (8, frames (clip.length)), tail = juce::jmax (0, frames (clip.tail));
                auto b = segment();
                // what comes after the last "repeat" works on the whole clip
                int lastFill = -1; for (int i = 0; i < (int) clip.chain.size(); ++i) if (clip.chain[(size_t) i].enabled && (clip.chain[(size_t) i].op == Op::repeat || clip.chain[(size_t) i].op == Op::stutter)) lastFill = i;
                for (int i = 0; i <= lastFill; ++i)
                {
                    const auto& t = clip.chain[(size_t) i]; if (! t.enabled) continue;
                    if (t.op == Op::repeat) { if (i != lastFill) b = filled (b, length); }
                    else if (t.op == Op::stutter) b = stuttered (b, t, length);
                    else apply (t, b, 0, b.getNumSamples(), b.getNumSamples());
                }
                const bool repeats = lastFill >= 0 && clip.chain[(size_t) lastFill].op == Op::repeat && b.getNumSamples() < length;
                bool more = tail > 0; for (int i = lastFill + 1; i < (int) clip.chain.size(); ++i) more = more || clip.chain[(size_t) i].enabled;

                auto out = std::make_shared<Rendered>(); out->frames = length; out->tail = tail;
                if (repeats && ! more) { out->loop = b.getNumSamples(); out->audio = std::move (b); }
                else
                {
                    const int pre = repeats || (lastFill >= 0 && clip.chain[(size_t) lastFill].op == Op::repeat) ? juce::jmin (preroll, b.getNumSamples()) : 0;
                    Buffer whole (2, pre + length + tail); whole.clear();
                    const int n = b.getNumSamples();
                    for (int c = 0; c < 2; ++c) for (int i = -pre; i < length; ++i) if (repeats || i < n) whole.setSample (c, i + pre, b.getSample (c, ((i % n) + n) % n));
                    const int used = repeats ? length : juce::jmin (n, length);
                    if (pre == 0) whole.applyGainRamp (0, juce::jmin (64, used), 0, 1);
                    if (tail > 0 || ! repeats) { const int f = juce::jmin (preroll, used); whole.applyGainRamp (pre + used - f, f, 1, 0); }
                    for (int i = lastFill + 1; i < (int) clip.chain.size(); ++i) if (clip.chain[(size_t) i].enabled) apply (clip.chain[(size_t) i], whole, pre, length, length);
                    const int need = pre + length + tail;
                    if (whole.getNumSamples() != need) { Buffer fit (2, need); fit.clear(); for (int c = 0; c < 2; ++c) fit.copyFrom (c, 0, whole, c, 0, juce::jmin (need, whole.getNumSamples())); whole = std::move (fit); }
                    if (tail > 0) whole.applyGainRamp (need - tail / 3, tail / 3, 1, 0);
                    out->preroll = pre; out->audio = std::move (whole);
                }
                for (int at = 0; at < out->audio.getNumSamples(); at += Rendered::peakStep)
                {
                    const int n = juce::jmin (Rendered::peakStep, out->audio.getNumSamples() - at);
                    const auto l = out->audio.findMinMax (0, at, n), r = out->audio.findMinMax (1, at, n);
                    out->low.push_back (juce::jmin (l.getStart(), r.getStart())); out->high.push_back (juce::jmax (l.getEnd(), r.getEnd()));
                }
                return out;
            }

            Buffer filled (const Buffer& b, int length) const
            {
                Buffer out (2, length); const int n = b.getNumSamples();
                for (int c = 0; c < 2; ++c) for (int i = 0; i < length; ++i) out.setSample (c, i, b.getSample (c, i % n));
                return out;
            }
            Buffer stuttered (const Buffer& b, const Transform& t, int length) const
            {
                Buffer out (2, length); out.clear();
                const double from = t.get ("from"), to = t.get ("to"), steps = std::round (std::abs (std::log2 (from / to)));
                double place = 0; const double total = length / beat;
                while (place < total - 1e-6)
                {
                    const double x = place / total, size = juce::jmax (0.03125, from * std::pow (to / from, steps > 0 ? std::floor (x * (steps + 1)) / steps : 0));
                    const int start = frames (place), n = juce::jmin (frames (place + size), length) - start, take = juce::jmin (n, b.getNumSamples());
                    for (int c = 0; c < 2 && take > 0; ++c) out.copyFrom (c, start, b, c, 0, take);
                    edges (out, start, take, juce::jmin (take / 4, (int) (rate * 0.002)));
                    place += size;
                }
                return out;
            }

            /** pre: frames before the clip in b; frames: the part the sweeps run over. */
            void apply (const Transform& t, Buffer& b, int pre, int count, int main) const
            {
                const int n = b.getNumSamples();
                switch (t.op)
                {
                    case Op::repeat: case Op::stutter: break;
                    case Op::stretch:  b = timeStretch (b, juce::jmax (8, (int) std::lround (n * t.get ("ratio") / 100.0)), rate, percussive, pre == 0); break;
                    case Op::resample: b = resampled (b, juce::jmax (8, (int) std::lround (n * 100.0 / t.get ("rate"))), pre == 0); break;
                    case Op::pitch:
                    {
                        const double r = std::pow (2.0, t.get ("semitones") / 12.0);
                        if (std::abs (r - 1) > 1e-4) b = resampled (timeStretch (b, juce::jmax (8, (int) std::lround (n * r)), rate, percussive, pre == 0), n, pre == 0);
                        break;
                    }
                    case Op::reverse: b.reverse (0, n); edges (b, 0, n, (int) (rate * 0.003)); break;
                    case Op::rearrange:
                    {
                        const int slices = juce::jmax (1, (int) std::lround (n / (t.get ("division") * beat)));
                        std::vector<int> order ((size_t) slices); for (int i = 0; i < slices; ++i) order[(size_t) i] = i;
                        // slices change place only with others on the same kind of beat, and the first one stays: the groove survives
                        juce::Random random ((juce::int64) t.get ("seed") * 7919 + 13);
                        const int kind = t.get ("division") < 1 ? (int) std::lround (1 / t.get ("division")) : 2;
                        for (int i = slices - 1; i > 0; --i) { const int k = 1 + random.nextInt (i); if (k % kind == i % kind && order[(size_t) k] != 0 && order[(size_t) i] != 0) std::swap (order[(size_t) i], order[(size_t) k]); }
                        Buffer out (2, n); out.clear();
                        const auto edge = [&] (int i) { return (int) ((juce::int64) n * i / slices); };
                        const int f = juce::jmin ((int) (rate * 0.004), n / slices / 4);
                        for (int i = 0; i < slices; ++i)
                        {
                            const int to = edge (i), len = edge (i + 1) - to, from = edge (order[(size_t) i]);
                            for (int c = 0; c < 2; ++c) for (int k = -f; k < len; ++k)      // joined over the few ms before each slice
                            {
                                const int w = to + k; if (w < 0) continue;
                                const int r = ((from + k) % n + n) % n;
                                const float g = k < 0 ? (float) (k + f) / (float) f : k >= len - f && i + 1 < slices ? (float) (len - k) / (float) f : 1.0f;
                                out.addSample (c, w, b.getSample (c, r) * g);
                            }
                        }
                        b = std::move (out);
                        break;
                    }
                    case Op::lowpass:  sweep (b, pre, count, rate, t.get ("from"), t.get ("to"), t.get ("resonance"), false); break;
                    case Op::highpass: sweep (b, pre, count, rate, t.get ("from"), t.get ("to"), t.get ("resonance"), true); break;
                    case Op::gate:
                    {
                        const double step = t.get ("division") * beat, duty = t.get ("duty") / 100.0; const float closed = 1 - t.get ("depth") / 100.0f;
                        const float slow = 1 - std::exp (-1 / (float) (rate * 0.002)); float g = 1;
                        for (int i = 0; i < n; ++i)
                        {
                            const double x = std::fmod (juce::jmax (0.0, (double) (i - pre)), step) / step;
                            g += slow * ((x < duty ? 1.0f : closed) - g);
                            for (int c = 0; c < 2; ++c) b.getWritePointer (c)[i] *= g;
                        }
                        break;
                    }
                    case Op::delay:
                    {
                        const int d = juce::jmax (16, frames (t.get ("time"))); const float fb = t.get ("feedback") / 100, mix = t.get ("mix") / 100;
                        const int sendFrom = t.get ("onlyEnd") > 0 ? pre + main - frames (t.get ("onlyEnd")) : 0, sendTo = pre + main;
                        std::vector<float> line[2] { std::vector<float> ((size_t) d, 0.0f), std::vector<float> ((size_t) d, 0.0f) }; float lp[2] {}, hp[2] {};
                        const float a = 1 - std::exp ((float) (-2 * pi * 5200 / rate)), h = 1 - std::exp ((float) (-2 * pi * 220 / rate));
                        for (int i = 0, w = 0; i < n; ++i, w = (w + 1) % d)
                        {
                            const float wet[2] { line[0][(size_t) w], line[1][(size_t) w] };
                            for (int c = 0; c < 2; ++c)
                            {
                                lp[c] += a * (wet[1 - c] - lp[c]); hp[c] += h * (lp[c] - hp[c]);      // crosses over, darker and thinner each time
                                const float x = b.getSample (c, i), send = i >= sendFrom && i < sendTo ? x * juce::jmin (1.0f, (float) (i - sendFrom) / 64.0f, (float) (sendTo - i) / 64.0f) : 0;
                                line[c][(size_t) w] = send + (lp[c] - hp[c]) * fb;
                                b.setSample (c, i, x + wet[c] * mix);
                            }
                        }
                        break;
                    }
                    case Op::reverb:
                    {
                        juce::Reverb r; r.setSampleRate (rate); juce::Reverb::Parameters p; p.roomSize = 0.3f + 0.65f * t.get ("size") / 100; p.damping = 0.45f; p.wetLevel = 1; p.dryLevel = 0; p.width = 1; r.setParameters (p); r.reset();
                        Buffer wet (2, n); for (int c = 0; c < 2; ++c) wet.copyFrom (c, 0, b, c, 0, n);
                        for (int c = 0; c < 2; ++c) { juce::IIRFilter f; f.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 180)); f.processSamples (wet.getWritePointer (c), n); wet.applyGainRamp (c, 0, juce::jmin (n, 128), 0, 1); }      // no mud, no click
                        r.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), n);
                        const float m0 = t.get ("mixFrom") / 100, m1 = t.get ("mix") / 100;
                        for (int i = 0; i < n; ++i)
                        {
                            const float m = m0 + (m1 - m0) * juce::jlimit (0.0f, 1.0f, (float) (i - pre) / (float) juce::jmax (1, count));
                            for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * (1 - 0.6f * m) + wet.getSample (c, i) * m);
                        }
                        break;
                    }
                    case Op::transient:
                    {
                        const float up = t.get ("attack"), down = t.get ("sustain"); float fast = 0, slow = 0, g = 1;
                        const auto c1 = [this] (double ms) { return 1 - std::exp ((float) (-1 / (rate * ms / 1000))); };
                        const float fa = c1 (0.5), fr = c1 (25), sa = c1 (18), sr = c1 (180), sg = c1 (0.6);
                        for (int i = 0; i < n; ++i)
                        {
                            const float x = juce::jmax (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i)));
                            fast += (x > fast ? fa : fr) * (x - fast); slow += (x > slow ? sa : sr) * (x - slow);
                            const float diff = 20 * std::log10 ((fast + 1e-5f) / (slow + 1e-5f));
                            const float want = juce::Decibels::decibelsToGain (diff > 0 ? up * juce::jmin (1.0f, diff / 8) : down * juce::jmin (1.0f, -diff / 12));
                            g += sg * (want - g);
                            for (int c = 0; c < 2; ++c) b.getWritePointer (c)[i] *= g;
                        }
                        break;
                    }
                    case Op::level:
                        for (int i = 0; i < n; ++i)
                        {
                            const float x = juce::jlimit (0.0f, 1.0f, (float) (i - pre) / (float) juce::jmax (1, count));
                            const float g = juce::Decibels::decibelsToGain (t.get ("from") + (t.get ("to") - t.get ("from")) * x);
                            for (int c = 0; c < 2; ++c) b.getWritePointer (c)[i] *= g;
                        }
                        break;
                    case Op::noise:
                    {
                        // white noise, a different one in each channel; it replaces the sound, and fades out from the start of the clip
                        const double decay = t.get ("decay") * beat;
                        for (int c = 0; c < 2; ++c)
                        {
                            juce::Random r ((juce::int64) t.get ("seed") * 2 + c + 17); auto* d = b.getWritePointer (c);
                            for (int i = 0; i < n; ++i) d[i] = (r.nextFloat() * 2 - 1) * 0.35f * (decay > 0 ? (float) std::exp (-juce::jmax (0, i - pre) / (decay * 0.35)) : 1.0f);
                        }
                        break;
                    }
                    case Op::beatMute:
                    {
                        const int mask = (int) t.get ("mask"), f = preroll;
                        for (int k = 0; k < 16; ++k) if (mask & (1 << k))
                        {
                            const int from = pre + main - frames (16 - k), to = pre + main - frames (15 - k);
                            if (to <= pre || from < 0) continue;
                            for (int i = juce::jmax (0, from); i < juce::jmin (n, to); ++i)
                            {
                                const float g = juce::jmax (1 - (float) (i - from) / (float) f, k < 15 ? 1 - (float) (to - i) / (float) f : 0.0f, 0.0f);
                                for (int c = 0; c < 2; ++c) b.getWritePointer (c)[i] *= g;
                            }
                        }
                        break;
                    }
                }
            }
        };
    }

    RenderedPtr renderClip (const Clip& clip, const Project& p)
    {
        const auto* s = p.source (clip.source);
        if (s == nullptr || s->audio == nullptr || s->analysis == nullptr)      // a missing file is silence of the right length
        {
            auto none = std::make_shared<Rendered>(); none->frames = juce::jmax (8, (int) std::lround (clip.length * p.framesPerBeat())); none->loop = 64; none->audio.setSize (2, 64); none->audio.clear(); none->low = none->high = { 0.0f };
            return none;
        }
        const double sourceBeat = p.rate * 60.0 / (s->bpm > 0 ? s->bpm : p.sourceBpm);
        const int length = juce::jmax (64, (int) std::lround (s->analysis->bars * p.beatsPerBar * sourceBeat));
        return Renderer { clip, p, *s, *s->audio, p.rate, p.framesPerBeat(), prerollFrames (p.rate), isDrum (s->role), sourceBeat, std::round (s->firstBeat * p.rate), length }.run();
    }

    void addClip (const PlayClip& clip, float* left, float* right, juce::int64 position, int count) noexcept
    {
        const auto& r = *clip.sound;
        const int join = r.loop > 0 ? juce::jmin (132, r.loop) : r.preroll;      // the few ms before the start where it fades in
        const int pre = clip.fadeIn > 0 ? 0 : join;
        const auto total = (juce::int64) r.frames + r.tail;
        auto from = juce::jmax (position, clip.start - pre); const auto to = juce::jmin (position + count, clip.start + total);
        if (from >= to) return;
        const auto* l = r.audio.getReadPointer (0); const auto* x = r.audio.getReadPointer (1);
        const bool sharp = r.tail == 0; const int out = sharp ? juce::jmax (clip.fadeOut, join > 0 ? join : 132) : clip.fadeOut;
        for (; from < to; ++from)
        {
            const auto k = from - clip.start;
            float g = clip.gain;
            if (k < 0) g *= (float) (k + pre) / (float) pre;
            else if (k < clip.fadeIn) { const float v = (float) k / (float) clip.fadeIn; g *= v * (2 - v); }
            if (out > 0 && k > r.frames - out && (k < r.frames || clip.fadeOut > 0)) { const float v = juce::jmax (0.0f, (float) (r.frames - k) / (float) out); g *= clip.fadeOut > 0 ? v * (2 - v) : v; }
            juce::int64 i;
            if (r.loop > 0) { i = k % r.loop; if (i < 0) i += r.loop; } else i = k + r.preroll;
            if (i < 0 || i >= r.audio.getNumSamples()) continue;
            const auto o = from - position;
            left[o] += l[i] * g; right[o] += x[i] * g;
        }
    }

    // ---- cache and mix -----------------------------------------------------------------------------
    static juce::String cacheKey (const Clip& c, const Project& p)
    {
        const auto* s = p.source (c.source);
        return c.soundKey() + "|" + juce::String (p.bpm, 4) + "|" + juce::String (p.rate, 0) + "|" + (s != nullptr && s->audio != nullptr ? juce::String (s->bpm, 4) + "," + juce::String (s->firstBeat, 5) + "," + juce::String ((int) isDrum (s->role)) + "," + juce::String ((juce::int64) (size_t) s->audio.get()) : juce::String ("none"));
    }
    RenderedPtr RenderCache::get (const Clip& c, const Project& p)
    {
        const auto key = cacheKey (c, p);
        { const juce::ScopedLock sl (lock); if (const auto it = map.find (key); it != map.end()) return it->second; }
        auto r = renderClip (c, p);
        const juce::ScopedLock sl (lock); map[key] = r; return r;
    }
    void RenderCache::keepOnly (const std::vector<juce::String>& keys) { const juce::ScopedLock sl (lock); std::erase_if (map, [&] (auto& x) { return std::find (keys.begin(), keys.end(), x.first) == keys.end(); }); }
    size_t RenderCache::bytes() const { const juce::ScopedLock sl (lock); size_t n = 0; for (auto& x : map) n += x.second->bytes(); return n; }

    void applyLanes (Mix& m, const Project& p)
    {
        bool solo = false;
        const auto laneOf = [&] (const juce::String& id) -> Lane { const auto it = p.lanes.find (id); return it != p.lanes.end() ? it->second : Lane { id }; };
        for (auto& l : m.lanes) solo = solo || laneOf (l.lane).solo;
        for (auto& l : m.lanes)
        {
            const auto x = laneOf (l.lane); const auto* s = p.source (l.lane);
            l.gain = juce::Decibels::decibelsToGain (x.gainDb + (s != nullptr ? s->gainDb : 0.0f));
            l.audible = ! x.mute && (! solo || x.solo);
        }
    }

    juce::AudioBuffer<float> bounce (const Mix& m, int lane, juce::int64 from, juce::int64 to, const Progress& progress)
    {
        if (to < 0) to = m.frames;
        juce::AudioBuffer<float> out (2, (int) juce::jmax<juce::int64> (1, to - from)); out.clear();
        const int block = 8192; juce::AudioBuffer<float> t (2, block);
        for (int at = 0; at < out.getNumSamples(); at += block)
        {
            const int n = juce::jmin (block, out.getNumSamples() - at);
            for (int i = 0; i < (int) m.lanes.size(); ++i)
            {
                const auto& l = m.lanes[(size_t) i];
                if ((lane >= 0 && lane != i) || (lane < 0 && ! l.audible)) continue;
                t.clear();
                for (auto& c : l.clips) addClip (c, t.getWritePointer (0), t.getWritePointer (1), from + at, n);
                for (int c = 0; c < 2; ++c) out.addFrom (c, at, t, c, 0, n, l.gain * m.trim);
            }
            if (progress && (at / block) % 16 == 0 && ! progress ((float) at / (float) out.getNumSamples())) return {};
        }
        return out;
    }

    MixPtr buildMix (const Project& p, const Arrangement& a, RenderCache& cache, const Progress& progress, const std::function<void (MixPtr)>& early, float trim)
    {
        auto m = std::make_shared<Mix>();
        const double beat = p.framesPerBeat();
        m->frames = (juce::int64) std::llround (a.beats (p.beatsPerBar) * beat);
        for (auto& id : p.laneOrder (a)) { LaneMix l; l.lane = id; m->lanes.push_back (l); }
        std::vector<juce::String> keys;
        // clips are independent of each other: one core each
        std::vector<const Clip*> todo; for (auto& c : a.clips) if (! c.muted) { todo.push_back (&c); keys.push_back (cacheKey (c, p)); }
        std::atomic<int> next { 0 }, done { 0 }; std::atomic<bool> stop { false };
        {
            std::vector<std::thread> pool; const int workers = juce::jlimit (1, 8, juce::SystemStats::getNumCpus() - 2);
            for (int w = 0; w < workers; ++w) pool.emplace_back ([&] { for (int i; (i = next++) < (int) todo.size() && ! stop;) { cache.get (*todo[(size_t) i], p); ++done; } });
            while (done < (int) todo.size() && ! stop) { juce::Thread::sleep (10); if (progress && ! progress (0.8f * (float) done / (float) juce::jmax (1, (int) todo.size()))) stop = true; }
            for (auto& t : pool) t.join();
        }
        if (stop) return nullptr;
        for (auto* c : todo)
        {
            PlayClip x; x.sound = cache.get (*c, p); x.clip = c->id; x.start = (juce::int64) std::llround (c->start * beat); x.gain = juce::Decibels::decibelsToGain (c->gainDb);
            x.fadeIn = (int) std::lround (juce::jmin (c->fadeIn, c->length) * beat); x.fadeOut = (int) std::lround (juce::jmin (c->fadeOut, c->length) * beat);
            for (auto& l : m->lanes) if (l.lane == c->lane) l.clips.push_back (x);
        }
        cache.keepOnly (keys);
        applyLanes (*m, p);
        if (early) { auto first = std::make_shared<Mix> (*m); first->trim = trim; early (first); }
        // measured as it is mixed, with everything audible: mutes do not change the level of the rest
        auto all = *m; for (auto& l : all.lanes) l.audible = true;
        const auto sum = bounce (all, -1, 0, -1, [&] (float d) { return ! progress || progress (0.8f + 0.2f * d); });
        if (sum.getNumSamples() < 2 && m->frames > 2) return nullptr;
        const float peak = sum.getMagnitude (0, sum.getNumSamples()), top = juce::Decibels::decibelsToGain (ceilingDb);
        m->trim = peak > top ? top / peak : 1.0f;
        const auto f = barFeatures (sum, p.rate, 0, beat * p.beatsPerBar);
        m->energy = f.energy; m->loudness = f.loudness;
        return m;
    }

    // ---- split -------------------------------------------------------------------------------------
    std::unique_ptr<Split> splitLoop (const Buffer& in, double rate, const Progress& progress)
    {
        const int order = rate > 60000 ? 13 : 12, size = 1 << order, hop = size / 4, bins = size / 2 + 1, n = in.getNumSamples();
        const int count = (n + hop - 1) / hop + 4;
        juce::dsp::FFT fft (order);
        std::vector<float> window ((size_t) size); for (int i = 0; i < size; ++i) window[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (2 * pi * i / size));
        auto out = std::make_unique<Split>(); for (auto* b : { &out->low, &out->hits, &out->music }) { b->setSize (2, n); b->clear(); }
        using C = juce::dsp::Complex<float>;
        std::vector<C> x ((size_t) size), y ((size_t) size);
        // the masks come from both channels together, so the stereo picture does not move
        std::vector<std::vector<C>> spec[2]; std::vector<std::vector<float>> mag ((size_t) count, std::vector<float> ((size_t) bins));
        for (int c = 0; c < 2; ++c)
        {
            spec[c].assign ((size_t) count, std::vector<C> ((size_t) bins));
            for (int f = 0; f < count; ++f)
            {
                const int at = (f - 3) * hop;
                for (int i = 0; i < size; ++i) { const int k = ((at + i) % n + n) % n; x[(size_t) i] = { in.getSample (c, k) * window[(size_t) i], 0.0f }; }      // it is a loop: the end leads to the beginning
                fft.perform (x.data(), y.data(), false);
                for (int b = 0; b < bins; ++b) { spec[c][(size_t) f][(size_t) b] = y[(size_t) b]; mag[(size_t) f][(size_t) b] += std::norm (y[(size_t) b]); }
            }
        }
        if (progress && ! progress (0.3f)) return nullptr;
        for (auto& f : mag) for (auto& v : f) v = std::sqrt (v);
        const int across = 8, up = 12;
        std::vector<float> t;
        for (int f = 0; f < count; ++f)
        {
            std::vector<float> share ((size_t) bins);
            for (int b = 0; b < bins; ++b)
            {
                t.clear(); for (int k = -across; k <= across; ++k) t.push_back (mag[(size_t) juce::jlimit (0, count - 1, f + k)][(size_t) b]);
                std::nth_element (t.begin(), t.begin() + across, t.end()); const float h = t[(size_t) across];
                t.clear(); for (int k = -up; k <= up; ++k) t.push_back (mag[(size_t) f][(size_t) juce::jlimit (0, bins - 1, b + k)]);
                std::nth_element (t.begin(), t.begin() + up, t.end()); const float v = t[(size_t) up];
                share[(size_t) b] = v * v / (v * v + h * h + 1e-12f);
            }
            const int at = (f - 3) * hop;
            for (int c = 0; c < 2; ++c) for (int part = 0; part < 3; ++part)
            {
                std::fill (x.begin(), x.end(), C());
                for (int b = 0; b < bins; ++b)
                {
                    const double hz = b * rate / size; const float lo = (float) (1 / (1 + std::pow (hz / 150.0, 6)));
                    const float m = part == 0 ? lo : part == 1 ? (1 - lo) * share[(size_t) b] : (1 - lo) * (1 - share[(size_t) b]);
                    x[(size_t) b] = spec[c][(size_t) f][(size_t) b] * m; if (b > 0 && b < size / 2) x[(size_t) (size - b)] = std::conj (x[(size_t) b]);
                }
                fft.perform (x.data(), y.data(), true);
                auto& target = part == 0 ? out->low : part == 1 ? out->hits : out->music;
                for (int i = 0; i < size; ++i) { const int k = at + i; if (k >= 0 && k < n) target.addSample (c, k, y[(size_t) i].real() * window[(size_t) i] * 0.5f); }
            }
            if (progress && f % 8 == 0 && ! progress (0.3f + 0.7f * (float) f / (float) count)) return nullptr;
        }
        return out;
    }
}
