// Host tests for link.h. Build and run: tests/host/run.sh
#include "link.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <thread>
#include <vector>
using namespace mastertap;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); ++fails; } } while (0)

// Sample value that encodes its own frame number (exact in float below 2^23).
static float codeL(uint64_t f) { return (float)((f % 8000000u) + 1) / 8388608.0f; }
static float codeR(uint64_t f) { return -codeL(f); }
static int64_t decode(float l) { return (int64_t)std::llround((double)l * 8388608.0) - 1; }

struct Sim
{
    std::unique_ptr<Link> k{new Link};
    Reader r;
    uint64_t f = 0; double ns = 1e9;
    std::vector<float> L, R, oL, oR;
    int me = 0;
    Sim() { r.restart(*k); }
    bool tap(int n, double at)
    {
        std::vector<float> l((size_t)n), rr((size_t)n);
        for (int i = 0; i < n; ++i) { l[(size_t)i] = codeL(f + (uint64_t)i); rr[(size_t)i] = codeR(f + (uint64_t)i); }
        const std::vector<float> l0 = l;
        const bool ok = write(*k, &me, l.data(), rr.data(), n, (uint64_t)at);
        CHECK(l == l0);
        f += (uint64_t)n;
        return ok;
    }
    void out(int n, double at)
    {
        L.assign((size_t)n, 9.0f); R = L;
        r.read(*k, L.data(), R.data(), n, 44100.0, (uint64_t)at);
        oL.insert(oL.end(), L.begin(), L.end()); oR.insert(oR.end(), R.begin(), R.end());
    }
    // One engine cycle. order: true = tap first
    void cycle(int n, bool tapFirst, bool tapOn = true, bool outOn = true)
    {
        if (tapFirst && tapOn) tap(n, ns);
        if (outOn) out(n, ns + 1e5);
        if (!tapFirst && tapOn) tap(n, ns + 2e5);
        ns += 1e9 * n / 44100.0;
    }
    // Checks frames [from, end) are a continuous copy, delayed by exactly d.
    int badFrames(size_t from, int64_t d) const
    {
        int bad = 0;
        for (size_t i = from; i < oL.size(); ++i)
            if (decode(oL[i]) != (int64_t)i - d || oR[i] != -oL[i]) ++bad;
        return bad;
    }
};

static void constantOrderAndSize()
{
    for (int n : {32, 64, 96, 128, 192, 256, 512})
        for (bool first : {true, false})
        {
            Sim s;
            for (int i = 0; i < 3000; ++i) s.cycle(n, first);
            CHECK(s.r.state() == State::Playing);
            CHECK(s.r.count.underruns == 0 && s.r.count.resyncs == 0 && s.r.count.locks == 1);
            CHECK(s.badFrames((size_t)n * 40, n) == 0);   // exactly one block behind, whatever the order
            CHECK(s.r.count.latency == (uint32_t)n);
        }
}

static void randomOrder()
{
    std::mt19937 g(7);
    for (int n : {32, 128, 512})
    {
        Sim s;
        for (int i = 0; i < 15000; ++i) s.cycle(n, g() & 1);   // stays below the 8 M frame code
        CHECK(s.r.count.underruns == 0 && s.r.count.locks == 1);
        CHECK(s.badFrames((size_t)n * 40, n) == 0);
    }
}

// The order is constant while the reader locks and changes much later: must not glitch.
static void orderFlipsAfterLock()
{
    for (bool first : {true, false})
    {
        Sim s;
        for (int i = 0; i < 500; ++i) s.cycle(128, first);
        for (int i = 0; i < 500; ++i) s.cycle(128, !first);
        for (int i = 0; i < 500; ++i) s.cycle(128, (i % 7) == 0);
        CHECK(s.r.count.underruns == 0 && s.r.count.locks == 1);
        CHECK(s.badFrames(128 * 40, 128) == 0);
    }
}

static void splitBlocks()   // automation can split one side's block
{
    std::mt19937 g(3);
    Sim s;
    for (int i = 0; i < 20000; ++i)
    {
        if (g() & 1) { s.tap(64, s.ns); s.tap(64, s.ns); s.out(128, s.ns + 1e5); }
        else { s.out(32, s.ns); s.out(96, s.ns); s.tap(128, s.ns + 1e5); }
        s.ns += 1e9 * 128 / 44100.0;
    }
    // It may need extra locks to learn the largest split, but it must settle.
    CHECK(s.r.count.locks <= 4);
    const int64_t last = decode(s.oL.back());
    const int64_t d = (int64_t)s.oL.size() - 1 - last;
    CHECK(s.badFrames(s.oL.size() / 2, d) == 0);
    CHECK(d <= 3 * 128 + 128);
}

static double maxStep(const std::vector<float>& v, size_t a, size_t b)
{
    double m = 0; for (size_t i = a + 1; i < b; ++i) m = std::fmax(m, std::fabs((double)v[i] - v[i - 1])); return m;
}

static void tapStopsAndReturns()
{
    Sim s;
    for (int i = 0; i < 400; ++i) s.cycle(128, true);
    const size_t a = s.oL.size();
    for (int i = 0; i < 100; ++i) s.cycle(128, true, false);
    CHECK(s.r.count.underruns == 1);
    CHECK(s.r.state() == State::Waiting);
    CHECK(s.oL.back() == 0.0f && s.oR.back() == 0.0f);
    const size_t b = s.oL.size();
    for (int i = 0; i < 400; ++i) s.cycle(128, true);
    CHECK(s.r.state() == State::Playing);
    CHECK(s.r.count.underruns == 1);
    CHECK(s.r.count.latency == 128u);          // a stopped tap does not cost latency
    // Level here is about 0.006; a click would be a step of that size. Fades keep steps small.
    CHECK(maxStep(s.oL, a - 256, s.oL.size()) < 0.0003);
    CHECK(maxStep(s.oL, b, s.oL.size()) < 0.0003);
}

static void outputPausesAndReturns()    // host bypass on the output
{
    Sim s;
    for (int i = 0; i < 400; ++i) s.cycle(128, false);
    for (int i = 0; i < 50; ++i) s.cycle(128, false, true, false);
    s.oL.clear(); s.oR.clear();
    for (int i = 0; i < 4000; ++i) s.cycle(128, false);
    CHECK(s.r.count.resyncs == 1);         // surplus delay noticed and removed
    const int64_t behind = (int64_t)s.f - 1 - decode(s.oL.back());
    CHECK(behind == 128);                  // the tap ran after this output in the last cycle
    // A pause longer than the ring
    for (int i = 0; i < 2000; ++i) s.cycle(128, false, true, false);
    for (int i = 0; i < 200; ++i) s.cycle(128, false);
    CHECK(s.r.state() == State::Playing);
    CHECK((int64_t)s.f - 1 - decode(s.oL.back()) == 128);
}

static void twoReaders()
{
    Sim s; Reader r2; r2.restart(*s.k);
    std::vector<float> a(128), b(128);
    for (int i = 0; i < 2000; ++i)
    {
        r2.read(*s.k, a.data(), b.data(), 128, 44100, (uint64_t)s.ns);
        s.cycle(128, true);
        if (i > 100) CHECK(a == s.L || r2.state() == State::Playing);
        if (i > 100) CHECK(std::memcmp(a.data(), s.L.data(), 512) == 0);
    }
}

static void ownership()
{
    std::unique_ptr<Link> k(new Link); int a = 0, b = 0; float z[8] = {};
    CHECK(write(*k, &a, z, z, 8, 1)); CHECK(!write(*k, &b, z, z, 8, 1));
    release(*k, &b); CHECK(!write(*k, &b, z, z, 8, 1));
    release(*k, &a); CHECK(write(*k, &b, z, z, 8, 1));
    CHECK(!write(*k, &b, z, z, kMaxBlock + 1, 1));
}

// Output placed before the tap on the same bus: must refuse to play, and leave the bus alone.
static void feedbackLoop()
{
    std::unique_ptr<Link> k(new Link); Reader r; r.restart(*k); int me = 0; double ns = 1e9;
    std::vector<float> L(128), R(128); bool passed = false;
    for (int i = 0; i < 200; ++i)
    {
        for (int j = 0; j < 128; ++j) { L[(size_t)j] = 0.1f; R[(size_t)j] = -0.2f; }
        r.read(*k, L.data(), R.data(), 128, 44100, (uint64_t)ns);
        passed = L[5] == 0.1f && R[5] == -0.2f;
        write(*k, &me, L.data(), R.data(), 128, (uint64_t)ns + 1000);
        ns += 2.9e6;
    }
    CHECK(r.state() == State::Loop); CHECK(passed);
}

static void noTap()
{
    std::unique_ptr<Link> k(new Link); Reader r; r.restart(*k);
    std::vector<float> L(512, 1.f), R(512, 1.f);
    for (int i = 0; i < 1000; ++i) r.read(*k, L.data(), R.data(), 512, 44100, (uint64_t)i * 1000000);
    CHECK(r.state() == State::Waiting); CHECK(L[0] == 0.0f && L[511] == 0.0f && r.count.underruns == 0);
    r.read(*k, L.data(), R.data(), 512, 44100, 0);
    std::vector<float> big(8192, 1.f), big2 = big;
    r.read(*k, big.data(), big2.data(), 8192, 44100, 0);
    CHECK(big[8191] == 0.0f);
}

// Real threads, free running, as on the MPC's workers. Data must stay continuous and exact.
static void threads()
{
    Sim s; std::atomic<int> turn{0}; std::atomic<bool> stop{false}; const int cycles = 60000;
    std::atomic<uint64_t> go{0}, tapDone{0}, outDone{0};
    auto now = [] { return (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count(); };
    std::thread t([&] { for (uint64_t c = 1; c <= (uint64_t)cycles; ++c) { while (go < c) {} s.tap(128, (double)now()); tapDone = c; } });
    std::thread o([&] { for (uint64_t c = 1; c <= (uint64_t)cycles; ++c) { while (go < c) {} s.out(128, (double)now()); outDone = c; } });
    for (uint64_t c = 1; c <= (uint64_t)cycles; ++c) { go = c; while (tapDone < c || outDone < c) {} }
    t.join(); o.join(); (void)turn; (void)stop;
    CHECK(s.r.state() == State::Playing);
    const int64_t d = (int64_t)s.oL.size() - 1 - decode(s.oL.back());
    CHECK(s.badFrames(s.oL.size() / 2, d) == 0);
    std::printf("threads: underruns %u locks %u latency %lld frames\n", s.r.count.underruns.load(), s.r.count.locks.load(), (long long)d);
}

int main()
{
    constantOrderAndSize(); randomOrder(); orderFlipsAfterLock(); splitBlocks(); tapStopsAndReturns();
    outputPausesAndReturns(); twoReaders(); ownership(); feedbackLoop(); noTap(); threads();
    std::printf(fails ? "%d FAILED\n" : "all link tests passed\n", fails);
    return fails != 0;
}
