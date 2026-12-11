#pragma once
// Audio from the DJS Listener plugins to the app, through shared memory on this Mac. From djs-mix-link, with one addition:
// every block carries its place on the DAW's timeline, so the app can line up the tracks to the sample.
// Plain C++ and POSIX. The plugin never waits; the app finds out by itself when it was too slow. Nobody trusts the other side.
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace archlink
{
    inline constexpr uint32_t magic = 0x444a414c;          // "DJAL"
    inline constexpr uint32_t version = 1;
    inline constexpr int maxSlots = 64;
    inline constexpr uint32_t ringFrames = 1u << 18;       // 5.5 s at 48 kHz, 2 MB
    inline constexpr uint32_t ringBlocks = 1u << 13;
    inline constexpr int nameBytes = 64;
    static_assert (std::atomic<uint64_t>::is_always_lock_free && std::atomic<uint32_t>::is_always_lock_free);

    enum SlotState : uint32_t { freeSlot = 0, claimed = 1, live = 2 };
    enum class AppState : uint32_t { idle = 0, armed = 1, recording = 2 };

    struct Slot
    {
        std::atomic<uint32_t> state, pid, generation, wanted;
        std::atomic<uint64_t> heartbeat;                           // milliseconds, the same clock for every process
        std::atomic<uint32_t> textVersion;                         // odd while the text is being written
        uint32_t colour;
        char name[nameBytes];
        char identity[40];
    };
    struct Registry
    {
        std::atomic<uint32_t> magicNumber, protocol, appPid, appState;
        std::atomic<uint64_t> appHeartbeat;
        Slot slots[maxSlots];
    };

    enum BlockFlags : uint32_t { playing = 1, hasTimeline = 2, looping = 4 };
    /** One block as the DAW gave it. Written after its audio, read through the count in the header. */
    struct Block
    {
        std::atomic<uint64_t> ringPosition;                        // frames since the plugin started
        std::atomic<int64_t> timeline;                             // samples on the DAW's timeline
        std::atomic<uint64_t> beat;                                // position in quarter notes, a double as bits
        std::atomic<uint32_t> frames, flags;
    };
    struct RingHeader
    {
        std::atomic<uint32_t> magicNumber, protocol, frames, blocks;
        std::atomic<uint64_t> written, blocksWritten, sampleRate, tempo;
        std::atomic<uint32_t> signature, channels; char padding[8];
    };
    static_assert (sizeof (RingHeader) == 64 && sizeof (Block) == 32);
    inline constexpr size_t ringBytes = sizeof (RingHeader) + size_t (ringBlocks) * sizeof (Block) + size_t (ringFrames) * 2 * sizeof (float);

    uint64_t now();
    bool processAlive (uint32_t pid);

    class Segment
    {
    public:
        Segment() = default;
        ~Segment() { close(); }
        Segment (const Segment&) = delete;
        Segment& operator= (const Segment&) = delete;
        bool open (const std::string& name, size_t bytes, bool create, bool exclusive = false);
        void close();
        static void remove (const std::string& name);
        void* data() const { return memory; }
    private:
        void* memory = nullptr; size_t size = 0;
    };

    /** DJS_ARCH_LINK_TEST in the environment gives tests a world of their own. */
    std::string registryName();
    std::string ringName (int slot, uint32_t generation);
    Registry* openRegistry (Segment&);
    void sweep (Registry&);

    struct Transport { bool playing = false, hasTimeline = false, looping = false; int64_t samples = 0; double beat = 0, tempo = 0; int beatsPerBar = 4; };

    /** The plugin side. Everything except write() belongs to the message thread. */
    class Writer
    {
    public:
        enum class State { idle, linked, waitingForApp, noFreeSlot, blocked };
        ~Writer() { release(); rings.clear(); }
        bool claim (std::string& identity, const std::string& newIdentityIfTaken);
        void release();
        void tick (const std::string& name, uint32_t colour);
        State state() const { return status; }
        AppState appState() const { return app; }
        bool isClaimed() const { return slot >= 0; }
        int linkedCount() const;
        bool isSending() const { return sending; }
        void write (const float* left, const float* right, int frames, double sampleRate, const Transport&) noexcept;
    private:
        Segment registrySegment;
        std::vector<std::unique_ptr<Segment>> rings;       // kept mapped until the end: the audio thread may hold the last one
        Registry* registry = nullptr;
        std::atomic<RingHeader*> ring { nullptr };
        std::atomic<bool> sending { false };
        int slot = -1; uint32_t generation = 0;
        State status = State::idle; AppState app = AppState::idle;
        std::string lastName; uint32_t lastColour = 0;
    };

    struct Source { int slot = -1; uint32_t generation = 0; std::string name, identity; uint32_t colour = 0; bool operator== (const Source& o) const { return slot == o.slot && generation == o.generation; } };

    /** The app's view of the registry. */
    class Registrar
    {
    public:
        ~Registrar() { shutdown(); }
        std::vector<Source> poll (AppState);
        void shutdown();
        Registry* registry() const { return reg; }
    private:
        Segment segment; Registry* reg = nullptr;
    };

    struct BlockInfo { int64_t timeline = 0; double beat = 0; uint32_t frames = 0, flags = 0; };
    /** One plugin, read block by block. */
    class Reader
    {
    public:
        ~Reader() { close(); }
        bool open (Registry*, const Source&);
        void close();
        bool alive() const;
        double sampleRate() const;
        double tempo() const;
        int beatsPerBar() const;
        /** The next block and its audio; false when there is none yet. lost() counts the frames that were overwritten before. */
        bool next (BlockInfo&, std::vector<float>& left, std::vector<float>& right);
        uint64_t lost() const { return lostFrames; }
        const Source& source() const { return from; }
    private:
        Segment segment; Registry* reg = nullptr; RingHeader* ring = nullptr; Source from; uint64_t block = 0, lostFrames = 0;
    };
}
