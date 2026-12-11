#include "ListenerLink.h"
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace archlink
{
    namespace
    {
        constexpr uint64_t staleAfter = 5000, appGoneAfter = 2000;
        uint64_t bits (double v) { uint64_t b; std::memcpy (&b, &v, 8); return b; }
        double fromBits (uint64_t b) { double v; std::memcpy (&v, &b, 8); return v; }
        Block* blocks (RingHeader* r) { return reinterpret_cast<Block*> (r + 1); }
        float* samples (RingHeader* r) { return reinterpret_cast<float*> (blocks (r) + ringBlocks); }
        std::string base()
        {
            // shm names on macOS: 31 characters at most
            const char* test = std::getenv ("DJS_ARCH_LINK_TEST");
            return "/djal" + std::to_string (version) + (test != nullptr ? std::string (test).substr (0, 6) : std::string()) + "." + std::to_string (getuid());
        }
        std::string cleanText (const char* text, size_t limit)
        {
            std::string out;
            for (size_t i = 0; i < limit && text[i] != 0; ++i) if (static_cast<unsigned char> (text[i]) >= 32) out += text[i];
            return out;
        }
        void copyText (char* to, size_t limit, const std::string& from)
        {
            auto n = std::min (limit - 1, from.size());
            while (n > 0 && n < from.size() && (static_cast<unsigned char> (from[n]) & 0xc0) == 0x80) --n;      // not in the middle of a character
            std::memcpy (to, from.data(), n);
            std::memset (to + n, 0, limit - n);
        }
        /** Name, identity and colour as one consistent set; false while they are being written. */
        bool readText (const Slot& s, Source& out)
        {
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                const auto before = s.textVersion.load (std::memory_order_acquire);
                if (before & 1) continue;
                char name[nameBytes], identity[sizeof (s.identity)];
                std::memcpy (name, s.name, sizeof (name)); std::memcpy (identity, s.identity, sizeof (identity));
                out.colour = s.colour;
                std::atomic_thread_fence (std::memory_order_acquire);
                if (s.textVersion.load (std::memory_order_relaxed) != before) continue;
                out.name = cleanText (name, sizeof (name)); out.identity = cleanText (identity, sizeof (identity));
                return true;
            }
            return false;
        }
    }

    uint64_t now() { timespec t; clock_gettime (CLOCK_MONOTONIC, &t); return static_cast<uint64_t> (t.tv_sec) * 1000 + static_cast<uint64_t> (t.tv_nsec) / 1000000; }
    bool processAlive (uint32_t pid) { return pid != 0 && (kill (static_cast<pid_t> (pid), 0) == 0 || errno == EPERM); }
    std::string registryName() { return base(); }
    std::string ringName (int slot, uint32_t generation) { return base() + "." + std::to_string (slot) + "." + std::to_string (generation % 100000); }

    // ---- Segment -----------------------------------------------------------------------------------
    bool Segment::open (const std::string& name, size_t bytes, bool create, bool exclusive)
    {
        close();
        if (exclusive) shm_unlink (name.c_str());
        const int fd = shm_open (name.c_str(), O_RDWR | (create ? O_CREAT : 0) | (exclusive ? O_EXCL : 0), 0600);
        if (fd < 0) { return false; }
        struct stat info {};
        bool ok = fstat (fd, &info) == 0 && info.st_uid == getuid();        // never map what another user made
        if (ok && info.st_size == 0 && create) ok = ftruncate (fd, static_cast<off_t> (bytes)) == 0 || (fstat (fd, &info) == 0 && info.st_size > 0);
        if (ok) ok = fstat (fd, &info) == 0 && static_cast<size_t> (info.st_size) >= bytes;
        if (ok)
        {
            void* m = mmap (nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (m != MAP_FAILED) { memory = m; size = bytes; }
            else ok = false;
        }
        ::close (fd);
        return ok;
    }

    void Segment::close() { if (memory != nullptr) munmap (memory, size); memory = nullptr; size = 0; }
    void Segment::remove (const std::string& name) { shm_unlink (name.c_str()); }

    Registry* openRegistry (Segment& segment)
    {
        if (! segment.open (registryName(), sizeof (Registry), true)) return nullptr;
        auto* r = static_cast<Registry*> (segment.data());
        uint32_t none = 0;
        if (r->magicNumber.compare_exchange_strong (none, magic)) r->protocol = version;      // a new segment is all zeros: every slot free
        else if (none != magic) { segment.close(); return nullptr; }
        return r;
    }

    void sweep (Registry& r)
    {
        for (int i = 0; i < maxSlots; ++i)
        {
            auto& s = r.slots[i];
            auto state = s.state.load();
            if (state == freeSlot) continue;
            const auto beat = s.heartbeat.load(), time = now();
            // a slot being claimed is young; a live one belongs to its process for as long as that runs. A DAW may be busy
            // for seconds (loading, saving), so a late heartbeat alone never throws an instance out.
            const bool young = beat != 0 && time - beat < staleAfter;
            if (processAlive (s.pid) && (state == live || young)) continue;
            if (state == claimed && s.pid == 0 && beat == 0) continue;
            const auto generation = s.generation.load();
            if (s.state.compare_exchange_strong (state, freeSlot)) { s.wanted = 0; Segment::remove (ringName (i, generation)); }
        }
    }

    // ---- Writer ------------------------------------------------------------------------------------
    bool Writer::claim (std::string& identity, const std::string& fresh)
    {
        if (slot >= 0) return true;
        if (registry == nullptr) registry = openRegistry (registrySegment);
        if (registry == nullptr) { status = State::blocked; return false; }
        sweep (*registry);
        for (int i = 0; i < maxSlots; ++i)
        {
            Source other;
            if (registry->slots[i].state == live && readText (registry->slots[i], other) && other.identity == identity) { identity = fresh; break; }
        }
        for (int i = 0; i < maxSlots; ++i)
        {
            auto& s = registry->slots[i];
            uint32_t expected = freeSlot;
            if (! s.state.compare_exchange_strong (expected, claimed)) continue;
            s.pid = static_cast<uint32_t> (getpid());
            s.heartbeat = now();
            s.wanted = 0;
            generation = s.generation.fetch_add (1) + 1;
            auto segment = std::make_unique<Segment>();
            if (! segment->open (ringName (i, generation), ringBytes, true, true)) { s.state = freeSlot; status = State::blocked; return false; }
            auto* r = static_cast<RingHeader*> (segment->data());
            rings.push_back (std::move (segment));
            r->frames = ringFrames; r->blocks = ringBlocks; r->protocol = version; r->written = 0; r->blocksWritten = 0; r->magicNumber = magic;
            const auto v = s.textVersion.load() | 1u;
            s.textVersion = v;
            std::atomic_thread_fence (std::memory_order_release);
            copyText (s.name, sizeof (s.name), {}); copyText (s.identity, sizeof (s.identity), identity); s.colour = 0;
            s.textVersion.store (v + 1, std::memory_order_release);
            slot = i; lastName.clear(); lastColour = 0;
            ring.store (r, std::memory_order_release);
            s.state.store (live, std::memory_order_release);
            status = State::waitingForApp;
            return true;
        }
        status = State::noFreeSlot;
        return false;
    }

    void Writer::release()
    {
        sending = false;
        ring = nullptr;
        if (slot >= 0 && registry != nullptr)
        {
            auto& s = registry->slots[slot];
            if (s.pid == static_cast<uint32_t> (getpid()) && s.generation == generation) { s.wanted = 0; s.state = freeSlot; }
            Segment::remove (ringName (slot, generation));
        }
        slot = -1;
        status = State::idle;
    }

    int Writer::linkedCount() const
    {
        int n = 0;
        if (registry != nullptr) for (auto& s : registry->slots) if (s.state == live) ++n;
        return n;
    }

    void Writer::tick (const std::string& name, uint32_t colour)
    {
        if (slot < 0 || registry == nullptr) return;
        auto& s = registry->slots[slot];
        if (s.pid != static_cast<uint32_t> (getpid()) || s.generation != generation || s.state != live) { release(); return; }     // the slot was taken away (sleep, debugger): claim again
        s.heartbeat = now();
        if (name != lastName || colour != lastColour)
        {
            const auto v = s.textVersion.load() | 1u;
            s.textVersion = v;
            std::atomic_thread_fence (std::memory_order_release);
            copyText (s.name, sizeof (s.name), name); s.colour = colour;
            s.textVersion.store (v + 1, std::memory_order_release);
            lastName = name; lastColour = colour;
        }
        const auto beat = registry->appHeartbeat.load();
        const bool there = beat != 0 && now() - beat < appGoneAfter && processAlive (registry->appPid);
        app = there ? static_cast<AppState> (std::min (2u, registry->appState.load())) : AppState::idle;
        sending = there && s.wanted != 0;
        status = there ? State::linked : State::waitingForApp;
    }

    void Writer::write (const float* left, const float* right, int frames, double sampleRate, const Transport& t) noexcept
    {
        if (! sending.load (std::memory_order_relaxed) || left == nullptr || frames <= 0 || frames > static_cast<int> (ringFrames / 4)) return;
        auto* r = ring.load (std::memory_order_acquire);
        if (r == nullptr) return;
        if (right == nullptr) right = left;
        const auto at = r->written.load (std::memory_order_relaxed);
        auto* out = samples (r);
        for (int i = 0; i < frames; ++i)
        {
            const auto k = static_cast<size_t> ((at + static_cast<uint64_t> (i)) & (ringFrames - 1)) * 2;
            out[k] = left[i]; out[k + 1] = right[i];
        }
        const auto n = r->blocksWritten.load (std::memory_order_relaxed);
        auto& b = blocks (r)[n & (ringBlocks - 1)];
        b.ringPosition.store (at, std::memory_order_relaxed); b.timeline.store (t.samples, std::memory_order_relaxed); b.beat.store (bits (t.beat), std::memory_order_relaxed);
        b.frames.store (static_cast<uint32_t> (frames), std::memory_order_relaxed); b.flags.store ((t.playing ? playing : 0u) | (t.hasTimeline ? hasTimeline : 0u) | (t.looping ? looping : 0u), std::memory_order_relaxed);
        r->sampleRate.store (bits (sampleRate), std::memory_order_relaxed);
        r->tempo.store (bits (t.tempo), std::memory_order_relaxed);
        r->signature.store (static_cast<uint32_t> (t.beatsPerBar), std::memory_order_relaxed);
        r->written.store (at + static_cast<uint64_t> (frames), std::memory_order_release);
        r->blocksWritten.store (n + 1, std::memory_order_release);
    }

    // ---- the app -----------------------------------------------------------------------------------
    std::vector<Source> Registrar::poll (AppState state)
    {
        std::vector<Source> out;
        if (reg == nullptr) reg = openRegistry (segment);
        if (reg == nullptr) return out;
        reg->appPid = static_cast<uint32_t> (getpid()); reg->appState = static_cast<uint32_t> (state); reg->appHeartbeat = now();
        sweep (*reg);
        for (int i = 0; i < maxSlots; ++i)
        {
            const auto& s = reg->slots[i];
            if (s.state.load (std::memory_order_acquire) != live) continue;
            Source x; if (! readText (s, x)) continue;
            x.slot = i; x.generation = s.generation; if (x.name.empty()) x.name = "Track " + std::to_string (i + 1);
            out.push_back (x);
        }
        return out;
    }
    void Registrar::shutdown()
    {
        if (reg != nullptr && reg->appPid == static_cast<uint32_t> (getpid())) { reg->appHeartbeat = 0; reg->appState = 0; reg->appPid = 0; }
        reg = nullptr; segment.close();
    }

    bool Reader::open (Registry* r, const Source& s)
    {
        close();
        if (r == nullptr || s.slot < 0 || s.slot >= maxSlots) return false;
        auto& slot = r->slots[s.slot];
        if (slot.state != live || slot.generation != s.generation) return false;
        if (! segment.open (ringName (s.slot, s.generation), ringBytes, false)) return false;
        auto* h = static_cast<RingHeader*> (segment.data());
        if (h->magicNumber != magic || h->protocol != version || h->frames != ringFrames || h->blocks != ringBlocks) { segment.close(); return false; }
        reg = r; ring = h; from = s; lostFrames = 0; block = h->blocksWritten.load (std::memory_order_acquire);
        slot.wanted = 1;
        return true;
    }
    void Reader::close()
    {
        if (ring != nullptr && reg != nullptr && reg->slots[from.slot].generation == from.generation) reg->slots[from.slot].wanted = 0;
        ring = nullptr; reg = nullptr; segment.close();
    }
    bool Reader::alive() const { return ring != nullptr && reg->slots[from.slot].state == live && reg->slots[from.slot].generation == from.generation; }
    double Reader::sampleRate() const { if (ring == nullptr) return 0; const auto v = fromBits (ring->sampleRate.load (std::memory_order_relaxed)); return v >= 8000 && v <= 400000 ? v : 0; }
    double Reader::tempo() const { if (ring == nullptr) return 0; const auto v = fromBits (ring->tempo.load (std::memory_order_relaxed)); return v > 20 && v < 1000 ? v : 0; }
    int Reader::beatsPerBar() const { if (ring == nullptr) return 4; const auto v = ring->signature.load (std::memory_order_relaxed); return v >= 2 && v <= 7 ? static_cast<int> (v) : 4; }

    bool Reader::next (BlockInfo& out, std::vector<float>& left, std::vector<float>& right)
    {
        if (ring == nullptr) return false;
        for (;;)
        {
            const auto count = ring->blocksWritten.load (std::memory_order_acquire);
            if (count <= block) { block = std::min (block, count); return false; }
            if (count - block > ringBlocks - 256) { lostFrames += 1; block = count - ringBlocks / 2; }
            auto& b = blocks (ring)[block & (ringBlocks - 1)];
            const auto position = b.ringPosition.load (std::memory_order_relaxed);
            out.timeline = b.timeline.load (std::memory_order_relaxed); out.beat = fromBits (b.beat.load (std::memory_order_relaxed)); out.frames = b.frames.load (std::memory_order_relaxed); out.flags = b.flags.load (std::memory_order_relaxed);
            ++block;
            if (out.frames == 0 || out.frames > ringFrames / 4) continue;                                   // rubbish
            if (! (out.beat > -1e7 && out.beat < 1e7)) { out.beat = 0; out.flags &= ~hasTimeline; }
            left.resize (out.frames); right.resize (out.frames);
            const auto* in = samples (ring);
            for (uint32_t i = 0; i < out.frames; ++i)
            {
                const auto k = static_cast<size_t> ((position + i) & (ringFrames - 1)) * 2;
                left[i] = in[k]; right[i] = in[k + 1];
                if (! (left[i] > -1000.0f && left[i] < 1000.0f)) left[i] = 0.0f;
                if (! (right[i] > -1000.0f && right[i] < 1000.0f)) right[i] = 0.0f;
            }
            std::atomic_thread_fence (std::memory_order_acquire);
            // overwritten while it was being copied: the writer is already past it
            if (ring->written.load (std::memory_order_relaxed) > position + ringFrames - ringFrames / 4 || ring->blocksWritten.load (std::memory_order_relaxed) - block > ringBlocks - 128) { lostFrames += out.frames; continue; }
            return true;
        }
    }
}
