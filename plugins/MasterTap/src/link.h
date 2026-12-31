// link.h - lock-free stereo link between plugin instances in one process.
//
// One tap (writer) copies the master bus into a preallocated ring. Any number of outputs (readers) copy it
// out, each with its own read position. Nothing here allocates, locks, makes a system call or waits.
//
// The MPC runs its audio graph on several worker threads, so a tap and an output may run in either order,
// or at the same time, within one engine cycle. A reader therefore reads the block of the PREVIOUS cycle:
// always complete, whatever the order. It learns the order by watching the write position for kSyncCalls
// calls before it starts (see Reader::tryLock).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

namespace mastertap {

constexpr uint32_t kCapacity = 32768;          // frames, power of two
constexpr uint32_t kMask = kCapacity - 1;
constexpr int      kMaxBlock = 4096;           // larger blocks are not linked (MPC maximum: 512)
constexpr int      kSyncCalls = 16;            // reader calls spent watching before it plays
constexpr int      kFade = 64;                 // frames of fade in, and of the tail after a dropout
constexpr int      kCheckCalls = 1024;         // how often a reader checks for surplus delay
constexpr float    kCanary = 9.3132257e-10f;   // 2^-30, about -180 dBFS: below one 24-bit step
constexpr int      kCanaryLen = 4;

struct Link
{
    std::atomic<float>       ring[2][kCapacity];
    std::atomic<uint64_t>    written{0};       // frames written since load, never goes back
    std::atomic<uint64_t>    lastWriteNs{0};   // when the last tap call began
    std::atomic<const void*> owner{nullptr};   // the instance that writes
    std::atomic<uint32_t>    canaries{0};      // times a tap saw a reader's canary: output feeds the tap
};

// ---- tap --------------------------------------------------------------------------------------------------

inline bool acquire(Link& k, const void* me)
{
    const void* cur = k.owner.load(std::memory_order_relaxed);
    if (cur == me) return true;
    if (cur != nullptr) return false;
    return k.owner.compare_exchange_strong(cur, me, std::memory_order_acq_rel);
}

inline void release(Link& k, const void* me)
{
    const void* cur = me;
    k.owner.compare_exchange_strong(cur, nullptr, std::memory_order_acq_rel);
}

// Returns false when another tap owns the link or the block is too large. Never touches L and R.
inline bool write(Link& k, const void* me, const float* L, const float* R, int n, uint64_t nowNs)
{
    if (n <= 0 || n > kMaxBlock || !acquire(k, me)) return false;
    if (n >= kCanaryLen)
    {
        bool hit = true;
        for (int i = 0; i < kCanaryLen; ++i) hit = hit && L[i] == kCanary && R[i] == -kCanary;
        if (hit) k.canaries.fetch_add(1, std::memory_order_release);
    }
    const uint64_t w = k.written.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const uint32_t p = (uint32_t)(w + (uint64_t)i) & kMask;
        k.ring[0][p].store(L[i], std::memory_order_relaxed);
        k.ring[1][p].store(R[i], std::memory_order_relaxed);
    }
    k.lastWriteNs.store(nowNs, std::memory_order_relaxed);
    k.written.store(w + (uint64_t)n, std::memory_order_release);
    return true;
}

// ---- output -------------------------------------------------------------------------------------------------

enum class State : uint32_t { Waiting, Playing, Loop };

struct Counters
{
    std::atomic<uint64_t> calls{0}, played{0}, silent{0};   // calls; frames played; frames of silence
    std::atomic<uint32_t> underruns{0}, resyncs{0}, locks{0};
    std::atomic<uint32_t> state{0}, latency{0};             // latency: frames behind the tap at the last lock
};

class Reader
{
public:
    void restart(const Link& k)
    {
        beginSync();
        margin_ = 0;
        afterUnderrun_ = false;
        canarySeen_ = k.canaries.load(std::memory_order_acquire);
        tailL_ = tailR_ = 0.0f;
        setState(State::Waiting);
    }

    // Writes n frames. Returns false in the Loop state: the caller must then leave its buffers alone.
    bool read(const Link& k, float* L, float* R, int n, double sampleRate, uint64_t nowNs)
    {
        count.calls.fetch_add(1, std::memory_order_relaxed);
        if (state_ == State::Loop) return false;
        if (n > kMaxBlock) { silence(L, R, n); return true; }

        const uint64_t w = k.written.load(std::memory_order_acquire);

        if (state_ == State::Playing)
        {
            if (n > maxN_)                                       // a larger block than it locked with: lock again
            {
                count.resyncs.fetch_add(1, std::memory_order_relaxed);
                stop(k, L, R, n);
                return true;
            }
            if (w < pos_ + (uint64_t)n)                          // the tap stopped or is late
            {
                count.underruns.fetch_add(1, std::memory_order_relaxed);
                stop(k, L, R, n);
                afterUnderrun_ = true;
                return true;
            }
            const uint64_t left = w - pos_ - (uint64_t)n;
            if (left > kCapacity / 2) { count.resyncs.fetch_add(1, std::memory_order_relaxed); stop(k, L, R, n); return true; }
            if (left < minLeft_) minLeft_ = left;
            if (++checkCalls_ >= kCheckCalls)
            {
                // Surplus delay after a stall of this instance: go back to the normal distance.
                const bool surplus = minLeft_ >= (uint64_t)n * (uint64_t)(2 + margin_);
                checkCalls_ = 0; minLeft_ = ~0ull;
                if (surplus) { count.resyncs.fetch_add(1, std::memory_order_relaxed); stop(k, L, R, n); return true; }
            }
            copy(k, L, R, n);
            return true;
        }

        silence(L, R, n);
        tryLock(k, w, L, R, n, sampleRate, nowNs);
        return true;
    }

    State state() const { return state_; }
    Counters count;

private:
    void setState(State s) { state_ = s; count.state.store((uint32_t)s, std::memory_order_relaxed); }

    void beginSync() { syncCalls_ = 0; maxN_ = 0; consumed_ = 0; phaseMin_ = INT64_MAX; phaseMax_ = INT64_MIN; early_ = 0; }

    // phase = frames written minus frames this reader has been asked for. With both called once per cycle it
    // takes one value (fixed order) or two values one block apart (the order changes from cycle to cycle).
    // The smallest one belongs to "output ran first", when the newest complete block is the previous cycle's.
    void tryLock(const Link& k, uint64_t w, float* L, float* R, int n, double sampleRate, uint64_t nowNs)
    {
        if (w == lastW_)   // no tap, or it has not run since the last call: do not count, but allow one repeat
        {
            if (++stalled_ > 2) { beginSync(); return; }
        }
        else
        {
            stalled_ = 0;
            if (afterUnderrun_ && margin_ < 2) ++margin_;   // the tap was late, not gone: keep one block more
        }
        afterUnderrun_ = false;
        lastW_ = w;
        if (n > maxN_) maxN_ = n;

        const int64_t phase = (int64_t)w - (int64_t)consumed_;
        if (phase < phaseMin_) phaseMin_ = phase;
        if (phase > phaseMax_) phaseMax_ = phase;
        const uint64_t half = (uint64_t)(0.5e9 * n / sampleRate);
        const uint64_t t = k.lastWriteNs.load(std::memory_order_relaxed);
        if (nowNs < t || nowNs - t < half) ++early_;
        consumed_ += (uint64_t)n;

        if (n >= kCanaryLen)
            for (int i = 0; i < kCanaryLen; ++i) { L[i] = kCanary; R[i] = -kCanary; }

        if (++syncCalls_ < kSyncCalls) return;

        if (k.canaries.load(std::memory_order_acquire) != canarySeen_) { setState(State::Loop); return; }

        // Fixed order and the tap runs first: count from the block before, so that a later change is harmless.
        const bool tapFirst = phaseMin_ == phaseMax_ && early_ * 2 > kSyncCalls;
        const int64_t base = phaseMin_ - (int64_t)maxN_ * (1 + (tapFirst ? 1 : 0) + margin_);
        const int64_t start = (int64_t)consumed_ + base;
        if (start < 0) { beginSync(); return; }
        pos_ = (uint64_t)start;
        fadeIn_ = 0;
        checkCalls_ = 0; minLeft_ = ~0ull;
        count.locks.fetch_add(1, std::memory_order_relaxed);
        count.latency.store((uint32_t)(maxN_ * (1 + margin_)), std::memory_order_relaxed);
        setState(State::Playing);
    }

    void copy(const Link& k, float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const uint32_t p = (uint32_t)(pos_ + (uint64_t)i) & kMask;
            float l = k.ring[0][p].load(std::memory_order_relaxed);
            float r = k.ring[1][p].load(std::memory_order_relaxed);
            if (fadeIn_ < kFade) { const float g = (float)++fadeIn_ / (float)kFade; l *= g; r *= g; }
            L[i] = l; R[i] = r;
        }
        tailL_ = L[n - 1]; tailR_ = R[n - 1];
        pos_ += (uint64_t)n;
        count.played.fetch_add((uint64_t)n, std::memory_order_relaxed);
    }

    // From the last sample down to zero, then silence.
    void silence(float* L, float* R, int n)
    {
        std::memset(L, 0, sizeof(float) * (size_t)n);
        std::memset(R, 0, sizeof(float) * (size_t)n);
        const int m = n < kFade ? n : kFade;
        if (tailL_ != 0.0f || tailR_ != 0.0f)
            for (int i = 0; i < m; ++i) { const float g = 1.0f - (float)(i + 1) / (float)m; L[i] = tailL_ * g; R[i] = tailR_ * g; }
        tailL_ = tailR_ = 0.0f;
        count.silent.fetch_add((uint64_t)n, std::memory_order_relaxed);
    }

    void stop(const Link& k, float* L, float* R, int n)
    {
        silence(L, R, n);
        beginSync();
        stalled_ = 0; lastW_ = k.written.load(std::memory_order_relaxed);
        canarySeen_ = k.canaries.load(std::memory_order_acquire);
        setState(State::Waiting);
    }

    State    state_ = State::Waiting;
    uint64_t pos_ = 0, consumed_ = 0, lastW_ = ~0ull, minLeft_ = ~0ull;
    int64_t  phaseMin_ = 0, phaseMax_ = 0;
    int      syncCalls_ = 0, stalled_ = 0, early_ = 0, fadeIn_ = kFade, checkCalls_ = 0, margin_ = 0, maxN_ = 0;
    bool     afterUnderrun_ = false;
    uint32_t canarySeen_ = 0;
    float    tailL_ = 0.0f, tailR_ = 0.0f;
};

} // namespace mastertap
