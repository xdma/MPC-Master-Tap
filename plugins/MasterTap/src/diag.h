// diag.h - optional counters in /dev/shm/mastertap, read from outside with tools/diag.py.
// Built only with MASTERTAP_DIAG. The audio thread does plain memory writes; opening is done in prepare().
#pragma once
#include <atomic>
#include <cstdint>
#if defined(MASTERTAP_DIAG) && defined(__linux__)
#include <fcntl.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace mastertap {

struct Slot                 // 128 bytes, one per live instance
{
    uint64_t id;            // instance address, 0 = free
    uint32_t role, frames;  // 0 off, 1 tap, 2 USB out; last block size
    uint64_t calls, played, silent, busyNs, maxNs;
    uint32_t underruns, resyncs, locks, state, latency, sampleRate;
    uint64_t refused;       // tap calls refused: another tap owns the link
    uint64_t pad[5];
};
struct Event { uint64_t ns; uint32_t thread; uint16_t slot, frames; uint64_t written, end; };   // 32 bytes
struct Diag
{
    static constexpr uint32_t kMagic = 0x4D544432, kSlots = 16, kEvents = 8192;
    std::atomic<uint32_t> magic; uint32_t slots, events; std::atomic<uint32_t> next;
    Slot slot[kSlots];
    Event event[kEvents];
};
static_assert(sizeof(Slot) == 128 && sizeof(Event) == 32, "tools/diag.py depends on this layout");

#if defined(MASTERTAP_DIAG) && defined(__linux__)
inline Diag* openDiag()     // not on the audio thread
{
    static Diag* d = [] () -> Diag* {
        int fd = ::open("/dev/shm/mastertap", O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) return nullptr;
        void* p = MAP_FAILED;
        if (::ftruncate(fd, 0) == 0 && ::ftruncate(fd, (off_t)sizeof(Diag)) == 0)
            p = ::mmap(nullptr, sizeof(Diag), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd, 0);
        ::close(fd);
        if (p == MAP_FAILED) return nullptr;
        Diag* q = static_cast<Diag*>(p);
        q->slots = Diag::kSlots; q->events = Diag::kEvents; q->magic.store(Diag::kMagic);
        return q;
    }();
    return d;
}
inline uint32_t threadId() { return (uint32_t)((uintptr_t)pthread_self() >> 12); }
#else
inline Diag* openDiag() { return nullptr; }
inline uint32_t threadId() { return 0; }
#endif

} // namespace mastertap
