// helper.h - puts Master Tap on a USB Out bus when APPLY asks for a pair whose bus has none.
//
// One thread per process, alive while an instance is. It opens the ALSA port "Master Tap Link", which the script
// (script.h) binds to, and works through the asked pairs one by one: the script saves the bus's rack, addOutput()
// (rack.h) puts Master Tap in, the script loads it back. The audio threads only set and read the atomics of Board.
#pragma once

#include "board.h"
#include "rack.h"
#include "script.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <functional>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>

namespace mastertap {

// ---- files -------------------------------------------------------------------------------------------------

// Reads a file; gzip is unpacked by the system's zlib, which passes plain files through.
inline bool readRack(const std::string& path, std::string& out)
{
    using Open = void* (*)(const char*, const char*); using Read = int (*)(void*, void*, unsigned); using Close = int (*)(void*);
    static void* z = [] { void* h = nullptr; for (const char* n : {"libz.so.1", "libz.1.dylib", "/usr/lib/libz.1.dylib"}) if (!h) h = dlopen(n, RTLD_NOW); return h; }();
    if (!z) return false;
    const auto open = (Open)dlsym(z, "gzopen"); const auto read = (Read)dlsym(z, "gzread"); const auto close = (Close)dlsym(z, "gzclose");
    if (!open || !read || !close) return false;
    void* f = open(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buffer[16384];
    int n;
    while ((n = read(f, buffer, sizeof buffer)) > 0 && out.size() < (16u << 20)) out.append(buffer, (size_t)n);
    close(f);
    return n == 0 && !out.empty();
}

inline bool writeFile(const std::string& path, const std::string& text)
{
    const std::string tmp = path + ".new";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) != 0 || !ok || std::rename(tmp.c_str(), path.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
    return true;
}

// True when it wrote something, which the MPC reads at its next start.
inline bool installScript(const std::string& documents)
{
    struct stat st;
    if (stat(documents.c_str(), &st) != 0) return false;
    bool wrote = false;
    const std::string devices = documents + "/Devices", dir = devices + "/Master Tap";
    mkdir(devices.c_str(), 0777); mkdir(dir.c_str(), 0777);
    for (const auto& f : {std::pair<const char*, const char*>{"/masterTap.lua", kScriptLua}, {"/masterTap.ini", kScriptIni}})
    {
        std::string have;
        if (!readRack(dir + f.first, have) || have != f.second) wrote |= writeFile(dir + f.first, f.second);
    }
    return wrote;
}

inline std::string ownLibrary()
{
    Dl_info info;
    return dladdr((void*)&ownLibrary, &info) && info.dli_fname ? info.dli_fname : "";
}

// ---- the steps (no thread, no ALSA: tested on the Mac) -----------------------------------------------------

class Adder
{
public:
    std::function<void(const std::string&)> send;            // letter and pair
    std::string in = kRackIn, out = kRackOut, library;
    bool fresh = false;                                      // the script was written after the MPC started

    void received(const std::string& m, double now)
    {
        if (m.empty()) return;
        if (m[0] == 'h') { script_ = true; old_ = m == "h"; return; }
        if (m.size() < 2 || pair_ < 0 || m[1] != digit()) return;
        if (m[0] == 'n') { finish(kAskNoBus); return; }
        if (m[0] == 'x') { finish(old_ ? kAskNoScript : kAskFailed); return; }       // (the new script starts with the MPC)
        if (m[0] == 's' && step_ == kSaving)
        {
            std::string rack;
            if (!readRack(in, rack)) { finish(kAskFailed); return; }
            const RackResult r = addOutput(rack, pair_, library);
            if (r != RackResult::Added) { finish(r == RackResult::Full ? kAskFull : kAskFailed); return; }
            if (!writeFile(out, rack)) { finish(kAskFailed); return; }
            go(kLoading, 'L', now + 20.0);
        }
        else if (m[0] == 'l' && step_ == kLoading) { step_ = kWaiting; deadline_ = now + 5.0; }
    }

    void tick(Board& b, uint64_t nowNs)
    {
        board_ = &b;
        const double now = (double)nowNs * 1e-9;
        if (pair_ >= 0)
        {
            if (step_ == kWaiting && present(b, pair_, nowNs)) finish(kAskNone);
            else if (now >= deadline_) { if (step_ == kSaving) script_ = false; finish(step_ == kSaving ? silent() : kAskFailed); }
            return;
        }
        for (int p = 0; p < kPairs; ++p)
            if (b.ask[p].load(std::memory_order_acquire) == kAskWaiting)
            {
                pair_ = p;
                if (!script_) finish(silent());
                else go(kSaving, 'S', now + 8.0);
                return;
            }
    }

    bool script() const { return script_; }

private:
    enum Step { kSaving, kLoading, kWaiting };
    uint32_t silent() const { return fresh ? kAskNoScript : kAskScriptOff; }        // why no script answers
    char digit() const { return (char)('A' + pair_); }
    void go(Step s, char kind, double deadline) { step_ = s; deadline_ = deadline; send(std::string{kind, digit()}); }
    void finish(uint32_t result) { board_->ask[pair_].store(result, std::memory_order_release); pair_ = -1; }

    Board* board_ = nullptr;
    bool script_ = false, old_ = false;                      // it answers; it is the script of 0.2.0
    int pair_ = -1;
    Step step_ = kSaving;
    double deadline_ = 0;
};

// ---- the ALSA sequencer, loaded at run time (the toolchain has no ALSA headers) -----------------------------

struct SeqEvent                                              // snd_seq_event_t, 28 bytes on 32 and 64 bit
{
    unsigned char type, flags, tag, queue;
    unsigned int time[2];
    unsigned char sourceClient, sourcePort, destClient, destPort;
    unsigned char data[12];                                  // SysEx: unsigned length, then the pointer, packed
};
static_assert(sizeof(SeqEvent) == 28, "snd_seq_event_t");

class Port
{
public:
    bool open()
    {
        void* lib = dlopen("libasound.so.2", RTLD_NOW);
        if (!lib) return false;
        auto f = [lib](auto& fn, const char* name) { fn = (std::remove_reference_t<decltype(fn)>)dlsym(lib, name); return fn != nullptr; };
        int (*openSeq)(void**, const char*, int, int); int (*setName)(void*, const char*); int (*nonblock)(void*, int);
        int (*createPort)(void*, const char*, unsigned, unsigned);
        if (!f(openSeq, "snd_seq_open") || !f(setName, "snd_seq_set_client_name") || !f(nonblock, "snd_seq_nonblock")
            || !f(createPort, "snd_seq_create_simple_port") || !f(close_, "snd_seq_close") || !f(input_, "snd_seq_event_input")
            || !f(output_, "snd_seq_event_output_direct")) return false;
        if (openSeq(&seq_, "default", 3 /* duplex */, 0) < 0) { seq_ = nullptr; return false; }
        setName(seq_, "Master Tap");
        nonblock(seq_, 1);
        // Read, write and both subscriptions; a generic MIDI port of an application.
        port_ = createPort(seq_, "Link", 1u | 2u | 32u | 64u, 2u | 1u << 20);
        if (port_ < 0) { close(); return false; }
        return true;
    }
    void close() { if (seq_) close_(seq_); seq_ = nullptr; }

    void send(const std::string& text)
    {
        if (!seq_) return;
        std::string m = "\xF0\x7D\x4D\x54" + text + "\xF7";
        SeqEvent e = {};
        const unsigned length = (unsigned)m.size();
        const void* p = m.data();
        e.type = 130; e.flags = 4; e.queue = 253;            // SysEx, variable length, direct
        e.sourcePort = (unsigned char)port_; e.destClient = 254; e.destPort = 253;   // to the subscribers
        std::memcpy(e.data, &length, 4); std::memcpy(e.data + 4, &p, sizeof p);
        output_(seq_, &e);
    }

    template <class F> void receive(F&& got)
    {
        SeqEvent* e = nullptr;
        for (int n = 0; seq_ && n < 256 && input_(seq_, (void**)&e) >= 0 && e; ++n)
        {
            if (e->type != 130) continue;
            unsigned length; const unsigned char* p;
            std::memcpy(&length, e->data, 4); std::memcpy(&p, e->data + 4, sizeof p);
            for (unsigned i = 0; p && i < length; ++i)       // (a message may come in pieces)
            {
                if (p[i] == 0xF0) in_.clear();
                else if (p[i] != 0xF7) { if (in_.size() < 64) in_ += (char)p[i]; }
                else if (in_.compare(0, 3, "\x7D\x4D\x54") == 0) got(in_.substr(3));
            }
        }
    }

private:
    void* seq_ = nullptr;
    int port_ = -1;
    std::string in_;
    int (*close_)(void*) = nullptr;
    int (*input_)(void*, void**) = nullptr;
    int (*output_)(void*, void*) = nullptr;
};

// ---- the thread --------------------------------------------------------------------------------------------

class Helper
{
public:
    explicit Helper(Board& b) : board_(b) {}

    void join()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (members_++ > 0) return;
        quit_.store(false);
        try { thread_ = std::thread([this] { run(); }); } catch (...) {}
    }
    void leave()
    {
        std::thread t;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (--members_ > 0) return;
            quit_.store(true);
            t.swap(thread_);
        }
        if (t.joinable()) t.join();
    }

private:
    void run()
    {
        wrote_ = installScript("/nvme/MPC Documents") || wrote_;                // the internal drive of the MPCs measured so far
        mkdir(kRackDir, 0777);
        Port port;
        port.open();
        Adder adder;
        adder.library = ownLibrary();
        adder.fresh = wrote_;
        adder.send = [&](const std::string& m) { port.send(m); };
        port.send("H");
        while (!quit_.load())
        {
            const uint64_t t = (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            port.receive([&](const std::string& m) { adder.received(m, (double)t * 1e-9); });
            adder.tick(board_, t);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        port.close();
        for (auto& a : board_.ask) if (a.load() == kAskWaiting) a.store(kAskFailed);
    }

    Board& board_;
    std::mutex mutex_;
    int members_ = 0;
    std::atomic<bool> quit_{false};
    bool wrote_ = false;                                     // helper thread
    std::thread thread_;
};

} // namespace mastertap
