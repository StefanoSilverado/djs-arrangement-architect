#include "Player.h"

namespace arch::app
{
    Player::~Player() { playing = false; devices.removeAudioCallback (this); devices.closeAudioDevice(); }

    // ---- what is played ----------------------------------------------------------------------------
    void Player::setMix (int s, MixPtr m, double r)
    {
        mixes[(size_t) s] = m;
        if (m != nullptr) kept.push_back (m);
        ownRate = r;
        if (s == slot) publish();
    }
    void Player::select (int s) { if (s == slot) return; slot = s; publish(); }
    void Player::publish()
    {
        const juce::SpinLock::ScopedLockType sl (swap);
        next = mixes[(size_t) slot]; changed = true; rate = ownRate;
    }
    void Player::tidy() { std::erase_if (kept, [] (auto& x) { return x.use_count() == 1; }); }
    void Player::seek (juce::int64 f) { f = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, length()), f); jump = f; heard = f; }
    void Player::setLoop (bool on, juce::int64 from, juce::int64 to) { loopFrom = from; loopTo = to; loop = on && to > from + 2048; }
    juce::String Player::play (bool on)
    {
        if (! on) { playing = false; return {}; }
        if (mixes[(size_t) slot] == nullptr) return {};
        juce::String error; if (! deviceOpen || devices.getCurrentAudioDevice() == nullptr) error = applyConfig();
        if (! deviceOpen) return error;
        if (heard >= length() - 64) seek (loop ? loopFrom.load() : 0);
        playing = true; return error;
    }

    // ---- the device --------------------------------------------------------------------------------
    juce::StringArray Player::deviceNames()
    {
        auto* type = devices.getCurrentDeviceTypeObject();
        if (type == nullptr && ! devices.getAvailableDeviceTypes().isEmpty()) type = devices.getAvailableDeviceTypes().getFirst();
        if (type == nullptr) return {};
        type->scanForDevices(); return type->getDeviceNames (false);
    }
    juce::String Player::applyConfig()
    {
        devices.removeAudioCallback (this);
        const auto names = deviceNames(); const bool there = config.output.isEmpty() || names.contains (config.output);
        if (devices.getCurrentAudioDevice() == nullptr) devices.initialise (0, 2, nullptr, true, there ? config.output : juce::String());
        auto setup = devices.getAudioDeviceSetup();
        if (there && config.output.isNotEmpty()) setup.outputDeviceName = config.output;
        else if (auto* type = devices.getCurrentDeviceTypeObject(); type != nullptr && ! names.isEmpty()) setup.outputDeviceName = names[juce::jmax (0, type->getDefaultDeviceIndex (false))];
        setup.inputDeviceName = {}; setup.useDefaultOutputChannels = setup.useDefaultInputChannels = false; setup.inputChannels.clear(); setup.outputChannels.clear();
        setup.outputChannels.setRange (config.output.isEmpty() || ! there ? 0 : config.outputFirst, 2, true);
        if (config.rate > 0) setup.sampleRate = config.rate;
        if (config.buffer > 0) setup.bufferSize = config.buffer;
        auto error = devices.setAudioDeviceSetup (setup, true);
        deviceOpen = devices.getCurrentAudioDevice() != nullptr;
        if (deviceOpen) devices.addAudioCallback (this); else if (error.isEmpty()) error = "No audio device could be opened";
        if (error.isEmpty() && ! there) error = config.output + " is not connected: using " + setup.outputDeviceName;
        return error;
    }
    juce::String Player::setAudio (const AudioConfig& c) { config = c; const bool was = playing; playing = false; auto e = applyConfig(); if (was && deviceOpen) playing = true; return e; }

    // ---- audio thread ------------------------------------------------------------------------------
    void Player::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int samples, const juce::AudioIODeviceCallbackContext&)
    {
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], samples);
        if (numOut < 1 || out[0] == nullptr) return;
        float* left = out[0]; float* right = numOut > 1 && out[1] != nullptr ? out[1] : nullptr; std::array<float, maximum> spare;
        for (int k = 0; k < samples;)
        {
            const int n = juce::jmin (samples - k, maximum); auto* r = right != nullptr ? right + k : spare.data();
            renderBlock (left + k, r, n);
            if (right == nullptr) for (int i = 0; i < n; ++i) left[k + i] = 0.5f * (left[k + i] + r[i]);
            k += n;
        }
        if (int remaining = toneLeft.load(); remaining > 0)
        {
            const int total = (int) deviceRate.load(), edge = total / 20; const double step = juce::MathConstants<double>::twoPi * 440 / total;
            for (int i = 0; i < samples && remaining > 0; ++i, --remaining) { const float g = 0.1f * (float) juce::jlimit (0.0, 1.0, juce::jmin ((double) remaining, (double) (total - remaining)) / edge); for (auto* x : { left, right }) if (x != nullptr) x[i] += g * (float) std::sin (tone); tone += step; }
            toneLeft = remaining;
        }
    }

    /** The mix from a place on, with no loop. */
    void Player::fetch (const Mix& m, float* left, float* right, juce::int64 from, int count) noexcept
    {
        juce::FloatVectorOperations::clear (left, count); juce::FloatVectorOperations::clear (right, count);
        for (size_t i = 0; i < m.lanes.size(); ++i)
        {
            const auto& l = m.lanes[i]; if (! l.audible) continue;
            bool any = false; for (auto& c : l.clips) any = any || (c.first() < from + count && c.last() > from);
            if (! any) continue;
            juce::FloatVectorOperations::clear (laneL.data(), count); juce::FloatVectorOperations::clear (laneR.data(), count);
            for (auto& c : l.clips) addClip (c, laneL.data(), laneR.data(), from, count);
            const float g = l.gain * m.trim;
            juce::FloatVectorOperations::addWithMultiply (left, laneL.data(), g, count); juce::FloatVectorOperations::addWithMultiply (right, laneR.data(), g, count);
            if (i < lanePeaks.size()) { const auto a = juce::FloatVectorOperations::findMinAndMax (laneL.data(), count); lanePeaks[i].store (juce::jmax (lanePeaks[i].load (std::memory_order_relaxed), g * juce::jmax (-a.getStart(), a.getEnd())), std::memory_order_relaxed); }
        }
    }
    /** The next frames at the project's rate; follows the loop and moves on. */
    void Player::produce (float* left, float* right, int count) noexcept
    {
        for (int done = 0; done < count;)
        {
            int n = count - done; const bool round = loop && at < loopTo; const auto end = loopTo.load();
            if (round) n = (int) juce::jmin<juce::int64> (n, end - at);
            fetch (*current, left + done, right + done, at, n);
            if (round)      // two milliseconds at each side of the seam
            {
                const auto from = loopFrom.load();
                for (int i = 0; i < n; ++i) { const auto d = juce::jmin (at + i - from, end - 1 - (at + i)); if (d >= 0 && d < 96 && (at + i >= end - 96 || rewind)) { const float g = (float) d / 96.0f; left[done + i] *= g; right[done + i] *= g; } }
            }
            at += n; done += n;
            if (round && at >= end) { at = loopFrom; rewind = true; } else if (! round || at > loopFrom + 96) rewind = false;
        }
    }

    void Player::renderBlock (float* left, float* right, int n)
    {
        juce::ScopedNoDenormals noDenormals;
        juce::FloatVectorOperations::clear (left, n); juce::FloatVectorOperations::clear (right, n);
        bool swapNow = false;
        if (shade <= 0)      // only in silence: the sound fades out first
        {
            if (const auto j = jump.exchange (-1); j >= 0) { at = j; fraction = 0; pastL.fill (0); pastR.fill (0); }
        }
        if (const juce::SpinLock::ScopedTryLockType sl (swap); sl.isLocked() && changed) { swapNow = true; changed = false; }
        if (swapNow && (current == nullptr || next == nullptr || shade <= 0)) { current = next; swapNow = false; }      // "kept" still holds the old one: nothing is freed here
        const bool wanted = playing && jump.load() < 0;
        if (current == nullptr || (! wanted && shade <= 0)) { shade = 0; if (! playing) heard.store (at, std::memory_order_relaxed); return; }

        const double ratio = juce::jlimit (0.2, 6.0, rate.load() / juce::jmax (8000.0, deviceRate.load()));
        const bool direct = std::abs (ratio - 1) < 1e-9;
        const auto place = at; const double part = fraction; const auto keptL = pastL, keptR = pastR;
        const auto run = [&] (float* l, float* r)
        {
            if (direct) { produce (l, r, n); return; }
            // cubic, reading a little ahead of itself
            const int need = (int) std::floor (fraction + n * ratio);
            for (size_t i = 0; i < 4; ++i) { inL[i] = pastL[i]; inR[i] = pastR[i]; }
            produce (inL.data() + 4, inR.data() + 4, need);
            for (int i = 0; i < n; ++i)
            {
                const double p = fraction + i * ratio; const auto k = (size_t) p; const float t = (float) (p - (double) k);
                for (int c = 0; c < 2; ++c) { const auto* x = (c == 0 ? inL : inR).data() + k; const float a = x[0], b = x[1], e = x[2], f = x[3]; (c == 0 ? l : r)[i] = b + 0.5f * t * (e - a + t * (2 * a - 5 * b + 4 * e - f + t * (3 * (b - e) + f - a))); }
            }
            fraction = fraction + n * ratio - need;
            for (size_t i = 0; i < 4; ++i) { pastL[i] = inL[(size_t) need + i]; pastR[i] = inR[(size_t) need + i]; }
        };
        run (left, right);
        if (swapNow)      // from one mix to the other within this block
        {
            std::copy (left, left + n, oldL.data()); std::copy (right, right + n, oldR.data());
            current = next; at = place; fraction = part; pastL = keptL; pastR = keptR;
            if (current != nullptr) run (left, right);
            for (int i = 0; i < n; ++i) { const float w = (float) (i + 1) / (float) n; left[i] = left[i] * w + oldL[(size_t) i] * (1 - w); right[i] = right[i] * w + oldR[(size_t) i] * (1 - w); }
        }
        const float v = volume, step = 1.0f / (float) juce::jmax (64.0, deviceRate * 0.006);
        for (int i = 0; i < n; ++i)
        {
            shade = juce::jlimit (0.0f, 1.0f, shade + (wanted ? step : -step)); lastVolume += 0.002f * (v - lastVolume);
            const float g = shade * lastVolume; left[i] *= g; right[i] *= g;
        }
        if (shade < 1e-6f) shade = 0;
        for (int c = 0; c < 2; ++c) { const auto r = juce::FloatVectorOperations::findMinAndMax (c == 0 ? left : right, n); peaks[(size_t) c].store (juce::jmax (peaks[(size_t) c].load (std::memory_order_relaxed), -r.getStart(), r.getEnd()), std::memory_order_relaxed); }
        if (jump.load() < 0) heard.store (at, std::memory_order_relaxed);
        if (current != nullptr && ! loop && at >= current->frames + (juce::int64) (rate * 0.05)) { playing = false; shade = 0; at = current->frames; heard.store (at); }
    }
}
