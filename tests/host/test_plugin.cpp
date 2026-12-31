// Two instances through the VST2 interface: TAP on "Out 1/2", USB OUT on a "USB Out" bus.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "../../deps/mpc-plugin-sdk/framework/mpc_plugin.h"
#define private public                                       // to hold the helper thread off, see main()
#include "../../plugins/MasterTap/src/MasterTap.cpp"
#undef private
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++fails; } } while (0)
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { return op == audioMasterVersion ? 2400 : 0; }
static AEffect* make(int block)
{
    AEffect* e = VSTPluginMain(host);
    e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100.f); e->dispatcher(e, effSetBlockSize, 0, block, nullptr, 0);
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    e->setParameter(e, 0, 1.f); e->setParameter(e, 0, 0.f);      // what the MPC does on prepare
    return e;
}
static void run(AEffect* e, float* l, float* r, int n) { float* b[2] = {l, r}; e->processReplacing(e, b, b, n); }
static void close(AEffect* e) { e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0); e->dispatcher(e, effClose, 0, 0, nullptr, 0); }

static void set(AEffect* e, int i, float v) { e->setParameter(e, i, v); }
static float val(AEffect* e, int i) { return e->getParameter(e, i); }
static bool says(AEffect* e, int i, const char* want)
{
    char t[256] = {}; e->dispatcher(e, effGetParamDisplay, i, 0, t, 0);
    if (std::strcmp(t, want)) std::printf("  parameter %d says '%s', not '%s'\n", i, t, want);
    return !std::strcmp(t, want);
}
using M = MasterTap;
static AEffect* output(int block, int pair)
{
    AEffect* e = make(block); set(e, M::kMode, 1.f); set(e, M::kPair, (float)pair / 11.f); return e;
}
static void pick(AEffect* e, int n) { set(e, M::kPick, (float)n / 12.f); }      // 0: OFF, 1: USB 1/2, 2: USB 3/4
static std::vector<char> save(AEffect* e)
{
    void* chunk = nullptr; const VstIntPtr size = e->dispatcher(e, effGetChunk, 0, 0, &chunk, 0);
    return std::vector<char>((char*)chunk, (char*)chunk + size);
}
static void load(AEffect* e, std::vector<char> c) { e->dispatcher(e, effSetChunk, 0, (VstIntPtr)c.size(), c.data(), 0); }

int main()
{
    // The helper thread would answer APPLY by itself (there is no script here), sooner or later than a check looks. Run it
    // once, then keep it from starting: from here on the test answers.
    close(make(128)); gHelper.members_ = 1;

    AEffect* tap = make(512); AEffect* out = output(512, 0);
    std::vector<float> a(128, 0.1f), b(128, 0.1f), u(128, 0.5f), v(128, 0.5f);
    auto step = [&](AEffect* t, AEffect* o, int times) {
        for (int i = 0; i < times; ++i) { run(t, a.data(), b.data(), 128); std::fill(u.begin(), u.end(), 0.5f); v = u; if (o) run(o, u.data(), v.data(), 128); }
    };
    // Nothing is applied: the USB bus keeps its own audio. Choosing changes nothing before APPLY.
    step(tap, out, 40);
    CHECK(u[5] == 0.5f && says(tap, M::kPick, "OFF") && says(tap, M::kState, "OFF") && says(tap, 0, "Off. Choose a USB output") && says(out, 0, "Off. Choose it on Out 1/2"));
    pick(tap, 12); CHECK(says(tap, M::kPick, "USB 23/24"));
    pick(tap, 1); step(tap, out, 40);
    CHECK(u[5] == 0.5f && says(tap, M::kPick, "USB 1/2") && says(tap, M::kState, "PRESS APPLY") && val(tap, M::kPending) == 1.f && says(tap, 0, "Press APPLY to switch it on"));
    // APPLY: a press that goes back by itself.
    set(tap, M::kApply, 1.f); step(tap, out, 40);
    CHECK(u[5] == 0.1f && val(tap, M::kApply) == 0.f && val(tap, M::kPending) == 0.f);
    CHECK(says(tap, M::kState, "ON") && says(tap, 0, "The master is on USB 1/2") && says(out, 0, "Playing the master"));
    // Turning on to another pair leaves the sound alone; APPLY moves it, and the first bus gets its own audio back.
    pick(tap, 2); step(tap, out, 5);
    CHECK(u[5] == 0.1f && says(tap, 0, "Now on USB 1/2. Press APPLY"));
    AEffect* second = output(512, 1); std::vector<float> w(128, 0.5f), x(128, 0.5f);
    for (int i = 0; i < 40; ++i) { step(tap, out, 1); std::fill(w.begin(), w.end(), 0.5f); x = w; run(second, w.data(), x.data(), 128); if (i == 2) set(tap, M::kApply, 1.f); }
    CHECK(u[5] == 0.5f && w[5] == 0.1f && says(tap, 0, "The master is on USB 3/4") && says(out, 0, "Off. Choose it on Out 1/2"));
    close(second);
    // A bus without an output: it is asked for.
    pick(tap, 12); set(tap, M::kApply, 1.f); step(tap, out, 1);
    CHECK(says(tap, M::kState, "ADDING"));
    // Off, and on again: it locks again.
    pick(tap, 0); set(tap, M::kApply, 1.f); step(tap, out, 3);
    CHECK(u[5] == 0.5f && says(tap, M::kState, "OFF"));
    pick(tap, 1); set(tap, M::kApply, 1.f); step(tap, out, 40);
    CHECK(u[5] == 0.1f);
    // A bus with no free slot: the pair that plays goes on, and the reason stays until another choice.
    pick(tap, 12); set(tap, M::kApply, 1.f); step(tap, out, 40);
    CHECK(u[5] == 0.1f && says(tap, M::kState, "ADDING") && val(tap, M::kPending) == 0.f);
    gBoard.ask[11].store(mastertap::kAskFull); step(tap, out, 40);
    CHECK(u[5] == 0.1f && says(tap, M::kState, "BUS FULL") && says(tap, 0, "No free insert slot on the bus") && val(tap, M::kPending) == 1.f);
    pick(tap, 3); step(tap, out, 2);
    CHECK(u[5] == 0.1f && says(tap, M::kState, "PRESS APPLY") && says(tap, 0, "Now on USB 1/2. Press APPLY"));
    pick(tap, 1); step(tap, out, 2);
    CHECK(u[5] == 0.1f && says(tap, M::kState, "ON") && val(tap, M::kPending) == 0.f);
    // The output arrives on its bus: only now does the sound move.
    pick(tap, 3); set(tap, M::kApply, 1.f); step(tap, out, 5);
    CHECK(u[5] == 0.1f && says(tap, M::kState, "ADDING"));
    second = output(512, 2); std::fill(w.begin(), w.end(), 0.5f); x = w; run(second, w.data(), x.data(), 128);
    gBoard.ask[2].store(mastertap::kAskNone);
    for (int i = 0; i < 40; ++i) { step(tap, out, 1); std::fill(w.begin(), w.end(), 0.5f); x = w; run(second, w.data(), x.data(), 128); }
    CHECK(u[5] == 0.5f && w[5] == 0.1f && says(tap, 0, "The master is on USB 5/6"));
    close(second);
    pick(tap, 1); set(tap, M::kApply, 1.f); step(tap, out, 40);
    CHECK(u[5] == 0.1f);

    // Every block size the MPC offers, changed on the fly.
    for (int n : {32, 64, 96, 128, 192, 256, 512})
    {
        std::vector<float> l((size_t)n), r = l, u = l, v = l, pl = l; int good = 0, same = 0;
        uint32_t s = 99;
        for (int i = 0; i < 3000; ++i)
        {
            pl = l;
            for (int j = 0; j < n; ++j) { s = s * 1664525u + 1013904223u; l[(size_t)j] = (float)(int32_t)s / 4.3e9f; r[(size_t)j] = -l[(size_t)j]; }
            const auto l0 = l, r0 = r;
            for (auto& x : u) x = 0.5f;                       // something else routed to the USB bus
            const bool tapFirst = (i % 3) != 0;
            if (tapFirst) run(tap, l.data(), r.data(), n);
            run(out, u.data(), v.data(), n);
            if (!tapFirst) run(tap, l.data(), r.data(), n);
            CHECK(l == l0 && r == r0);                        // the master is bit-identical
            if (i > 2000) { ++good; same += u == pl; }        // one block behind, bit-identical, 0.5 is gone
        }
        std::printf("block %d: %d of %d blocks identical\n", n, same, good);
        CHECK(same == good);
    }
    // A project keeps the role, the pair and what was applied; a press of APPLY in it is not a press.
    {
        pick(tap, 5); set(tap, M::kApply, 1.f);
        const std::vector<char> master = save(tap), output1 = save(out);
        close(tap); close(out);
        CHECK(gBoard.wanted.load() == -1 && gLink.owner.load() == nullptr);
        AEffect* o2 = make(128); load(o2, output1); AEffect* t2 = make(128); load(t2, master);
        CHECK(val(o2, M::kMode) == 1.f && val(o2, M::kPair) == 0.f);
        step(t2, o2, 40);
        CHECK(u[5] == 0.1f && says(t2, M::kState, "PRESS APPLY") && says(t2, 0, "Now on USB 1/2. Press APPLY"));
        // A second master is refused, changes nothing, and takes over when the first one goes.
        AEffect* t3 = make(128); set(t3, M::kApply, 1.f); step(t3, nullptr, 1); set(t3, M::kApply, 1.f); step(t3, nullptr, 1);
        CHECK(says(t3, 0, "Two masters: set one to USB OUT") && gBoard.wanted.load() == 0 && val(t3, M::kApply) == 0.f);
        close(t3); CHECK(gBoard.wanted.load() == 0);
        t3 = make(128); close(t2); CHECK(gBoard.wanted.load() == -1);
        step(t3, o2, 40);
        CHECK(u[5] == 0.5f && says(t3, 0, "Off. Choose a USB output"));
        close(t3); close(o2);
    }
    // By hand, without the script: the copy on the USB bus starts as a second master and is set on its own screen.
    for (const bool copyFirst : {false, true})
    {
        const int at = copyFirst ? 8 : 5; const std::string name = "USB " + std::to_string(2 * at + 1) + "/" + std::to_string(2 * at + 2);
        AEffect* first = make(128); step(first, nullptr, 1);
        AEffect* later = make(128); step(later, nullptr, 1);
        CHECK(says(later, 0, "Two masters: set one to USB OUT"));
        AEffect* copy = copyFirst ? first : later; AEffect* t = copyFirst ? later : first;
        // The script is off, and the first APPLY comes before the copy is set.
        pick(t, at + 1); step(t, copy, 2); if (copyFirst) { set(copy, M::kMode, 1.f); step(t, copy, 2); }
        set(t, M::kApply, 1.f); step(t, nullptr, 1); std::this_thread::sleep_for(std::chrono::milliseconds(80));
        gBoard.ask[at].store(mastertap::kAskScriptOff); step(t, nullptr, 2);
        CHECK(says(t, 0, "No script. Add USB copy by hand") && val(t, M::kPending) == 1.f);
        set(copy, M::kMode, 1.f); set(copy, M::kPair, (float)at / 11.f); step(t, copy, 5);
        CHECK(u[5] == 0.5f && says(copy, M::kPair, name.c_str()) && says(copy, 0, "Off. Choose it on Out 1/2"));
        CHECK(says(t, 0, "Press APPLY to switch it on"));
        set(t, M::kApply, 1.f); step(t, copy, 40);
        CHECK(u[5] == 0.1f && says(t, 0, ("The master is on " + name).c_str()) && says(copy, 0, "Playing the master"));
        // The copy keeps its place in the project. Set back by mistake, it stops, and nothing else changes.
        const std::vector<char> kept = save(copy); AEffect* again = make(128); load(again, kept);
        CHECK(val(again, M::kMode) == 1.f && says(again, M::kPair, name.c_str())); close(again);
        set(copy, M::kMode, 0.f); step(t, copy, 3);
        CHECK(u[5] == 0.5f && says(copy, 0, "Two masters: set one to USB OUT") && gBoard.wanted.load() == at);
        set(copy, M::kMode, 1.f); step(t, copy, 40);
        CHECK(u[5] == 0.1f);
        close(t); close(copy);
    }
    // Master and outputs on different threads, as in the MPC, with presses in between.
    {
        gHelper.members_ -= 1;                               // with the real helper again
        AEffect* t = make(128); AEffect* o[3] = {output(128, 0), output(128, 1), output(128, 2)};
        std::atomic<bool> stop{false};
        std::vector<std::thread> th;
        for (AEffect* e : {t, o[0], o[1], o[2]}) th.emplace_back([e, &stop] {
            std::vector<float> x(128), y(128); while (!stop) { run(e, x.data(), y.data(), 128); std::this_thread::sleep_for(std::chrono::microseconds(200)); } });
        for (int i = 0; i < 300; ++i) { pick(t, i % 4); set(t, M::kApply, 1.f); char s[256]; t->dispatcher(t, effGetParamDisplay, 0, 0, s, 0); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        stop = true; for (auto& x : th) x.join();
        close(t); for (AEffect* e : o) close(e);
    }
    std::printf(fails ? "%d FAILED\n" : "plugin test passed\n", fails);
    return fails != 0;
}
