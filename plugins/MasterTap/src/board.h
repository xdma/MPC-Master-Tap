// board.h - what the instances of one process tell each other, next to the audio link (link.h).
//
// The master (Mode MASTER, on Out 1/2) says which USB pair it plays on. Each output (Mode USB OUT, on a USB
// Out bus) says that it runs, and how. Plain atomics: written and read on the audio threads.
#pragma once

#include <atomic>
#include <cstdint>

namespace mastertap {

constexpr int      kPairs = 12;                 // USB 1/2 to 23/24
constexpr uint64_t kGoneNs = 500000000ull;      // an output not called for this long is off its bus, or bypassed

// What became of the wish to put an output on a pair's bus (helper.h).
// NoScript: the script was written just now, the MPC reads it at its next start. ScriptOff: it is there and silent.
enum Ask : uint32_t { kAskNone, kAskWaiting, kAskFull, kAskFailed, kAskNoScript, kAskScriptOff, kAskNoBus };

struct Board
{
    struct Out
    {
        std::atomic<uint64_t> seenNs{0};        // when this pair's output was last called
        std::atomic<uint32_t> state{0};         // link.h State
    };
    std::atomic<int> wanted{-1};                // the pair that is on, -1: none
    Out out[kPairs];
    std::atomic<uint32_t> ask[kPairs] = {};     // Ask: set to Waiting by APPLY, answered by the helper thread
};

inline bool present(const Board& b, int pair, uint64_t nowNs)
{
    const uint64_t t = b.out[pair].seenNs.load(std::memory_order_relaxed);
    return t != 0 && (nowNs < t || nowNs - t < kGoneNs);
}

inline void report(Board& b, int pair, uint32_t state, uint64_t nowNs)
{
    b.out[pair].state.store(state, std::memory_order_relaxed);
    b.out[pair].seenNs.store(nowNs, std::memory_order_relaxed);
}

} // namespace mastertap
