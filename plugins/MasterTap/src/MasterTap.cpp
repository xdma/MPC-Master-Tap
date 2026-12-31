// MasterTap.cpp - the finished stereo master on any MPC USB output pair.
//
// One effect, two roles, chosen with Mode:
//   MASTER   last insert of the Out 1/2 bus. Passes the audio untouched, copies it into the link (link.h) and is
//            the control panel: the USB pair is chosen here and takes effect with APPLY.
//   USB OUT  insert of a USB Out bus, put there by APPLY (helper.h) or by hand, and then set on its own screen.
//            Replaces that bus's audio with the linked master while its pair is on, and
//            passes it untouched while the pair is off.
// Every instance lives in the MPC process and in this one library, so link and board are static objects.
#include "mpc_plugin.h"
#include "board.h"
#include "diag.h"
#include "helper.h"
#include "link.h"
#include <chrono>
#include <mutex>

namespace {
mastertap::Link  gLink;
mastertap::Board gBoard;
std::once_flag   gTouched;
mastertap::Helper gHelper(gBoard);

uint64_t nowNs()    // vDSO clock on Linux: no system call
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

class MasterTap : public mpc::Plugin
{
public:
    static constexpr int kPairs = mastertap::kPairs;
    enum Params
    {
        kStatus,                          // display: one line of text. The MPC writes to parameter 0 on every prepare
        kMode,                            // MASTER / USB OUT
        kPick,                            // OFF or a USB pair, chosen on the screen, not in effect before APPLY
        kApply,                           // a press: goes back to 0 by itself
        kState,                           // display: PairState
        kPending,                         // display: 1 while APPLY has something to do
        kPair,                            // USB OUT: which pair this instance's bus is
        kApplied,                         // what is in effect: 0 off, 1 USB 1/2, 2 USB 3/4 ... (saved with the project)
        kNumParams
    };
    enum Mode { kMaster, kUsbOut };
    enum PairState { kPairOff, kPairPending, kPairStarting, kPairOn, kPairMissing, kPairLoop, kPairAdding, kPairFull, kPairFailed, kNumPairStates };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Master Tap"; i.vendor = "Shostak"; i.uniqueId = MPC_FOURCC('S', 'n', 'M', 'T');
        i.version = mastertap::kVersion; i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2;
        return i;
    }

    MasterTap() : mpc::Plugin(makeInfo())
    {
        std::vector<std::string> pairs;
        for (int p = 0; p < kPairs; ++p) pairs.push_back(pairName(p));
        std::vector<std::string> picks = pairs;
        picks.insert(picks.begin(), "OFF");
        add(mpc::floatParam("status", "Status", 0.0f, 1.0f, 0.0f));
        add(mpc::choiceParam("mode", "Mode", {"MASTER", "USB OUT"}, kMaster));
        add(mpc::choiceParam("output", "USB Output", picks, 0));
        add(mpc::boolParam("apply", "Apply", false));
        add(mpc::choiceParam("state", "State", {"OFF", "PRESS APPLY", "STARTING", "ON", "NOT ON BUS", "LOOP", "ADDING", "BUS FULL", "NOT ADDED"}, kPairOff));
        add(mpc::boolParam("pending", "Pending", false));
        add(mpc::choiceParam("pair", "Pair", pairs, 0));
        add(mpc::intParam("applied", "Applied", 0, kPairs, 0));

        std::call_once(gTouched, [] { for (auto& ch : gLink.ring) for (auto& v : ch) v.store(0.0f, std::memory_order_relaxed); });
        diag_ = mastertap::openDiag();
        if (diag_)
            for (uint32_t i = 0; i < mastertap::Diag::kSlots; ++i)
                if (diag_->slot[i].id == 0) { diag_->slot[i] = {}; diag_->slot[i].id = (uint64_t)(uintptr_t)this; slot_ = &diag_->slot[i]; slotIndex_ = i; break; }
        gHelper.join();
    }

    ~MasterTap() override
    {
        gHelper.leave();
        leaveMaster();
        if (slot_) slot_->id = 0;
    }

    void reset() override { role_ = kNoRole; ignoreApply_ = true; retellFrames_ = -1; }

    void process(mpc::ProcessContext& ctx) override
    {
        const uint64_t t0 = nowNs();
        const int mode = getInt(kMode);
        const int pair = getInt(kPair);
        const bool on = mode == kUsbOut && gBoard.wanted.load(std::memory_order_acquire) == pair;
        const int role = mode == kMaster ? kTap : on ? kPlay : kPass;
        if (role != role_)
        {
            if (role != kTap) { leaveMaster(); trying_ = 0; }
            if (role == kPlay) reader_.restart(gLink);
            role_ = role;
        }
        float* L = ctx.outputs[0];
        float* R = ctx.outputs[1];
        const int n = ctx.numFrames;
        for (int c = 0; c < 2; ++c)
            if (ctx.inputs[c] != ctx.outputs[c]) std::memcpy(ctx.outputs[c], ctx.inputs[c], sizeof(float) * (size_t)n);

        if (role == kTap)
        {
            busy_ = !mastertap::write(gLink, this, L, R, n, t0);
            stepMaster(t0);
        }
        else
        {
            if (role == kPlay) reader_.read(gLink, L, R, n, ctx.sampleRate, t0);
            mastertap::report(gBoard, pair, reader_.count.state.load(std::memory_order_relaxed), t0);
            line_.store(role == kPass ? kLineOutOff : lineOf(reader_.state()), std::memory_order_relaxed);
        }
        tell(n, ctx.sampleRate);
        if (slot_) trace(role, n, ctx.sampleRate, t0);
    }

    bool formatValue(int index, float, std::string& out) override
    {
        if (index != kStatus) return false;
        const int line = line_.load(std::memory_order_relaxed), applied = getInt(kApplied);
        out = kLineText[line];
        if (line == kLineApply) out = applied ? "Now on " + pairName(applied - 1) + ". Press APPLY" : "Press APPLY to switch it on";
        if (line == kLineOn && applied) out = "The master is on " + pairName(applied - 1);
        return true;
    }

private:
    enum Role { kNoRole, kTap, kPlay, kPass };
    enum Line { kLineChoose, kLineApply, kLineOn, kLineStarting, kLineMissing, kLineLoop, kLineSecond, kLineAdding, kLineFull, kLineFailed, kLineNoScript, kLineScriptOff, kLineNoBus,
                kLineOutOff, kLineOutPlaying, kLineOutNoMaster, kLineOutLoop, kNumLines };
    static constexpr const char* kLineText[kNumLines] = {   // 31 characters at most: the framework cuts the rest
        "Off. Choose a USB output",
        "Press APPLY",
        "The master is on USB",
        "Starting",
        "Press APPLY to put it back",
        "Feedback: check the USB routing",
        "Two masters: set one to USB OUT",
        "Adding Master Tap to the bus",
        "No free insert slot on the bus",
        "Not added. Try APPLY again",
        "Restart the MPC, then APPLY",
        "No script. Add USB copy by hand",
        "Bus not found. Add it by hand",
        "Off. Choose it on Out 1/2",
        "Playing the master",
        "No master on Out 1/2",
        "Feedback: check the USB routing",
    };

    static std::string pairName(int p) { return "USB " + std::to_string(2 * p + 1) + "/" + std::to_string(2 * p + 2); }

    void add(mpc::Param p) { p.automatable = false; addParam(p); }

    static int lineOf(mastertap::State s)
    {
        return s == mastertap::State::Playing ? kLineOutPlaying : s == mastertap::State::Loop ? kLineOutLoop : kLineOutNoMaster;
    }

    // This instance is not the master any more: its pair goes off, so that the bus passes its own audio again.
    void leaveMaster()
    {
        if (gLink.owner.load(std::memory_order_relaxed) == this) gBoard.wanted.store(-1, std::memory_order_release);
        mastertap::release(gLink, this);
    }

    // The panel: take APPLY, publish what is on, work out what the screen says.
    void stepMaster(uint64_t t0)
    {
#ifdef MASTERTAP_TEST_PRESS                       // device test build: a press saved in a rack counts, a second after loading
        ignoreApply_ = false;
        if (getBool(kApply) && retellFrames_ == 0)
#else
        if (getBool(kApply))
#endif
        {
            if (!ignoreApply_ && !busy_) apply(t0);
            show(kApply, 0);
        }
        ignoreApply_ = false;                     // (a press saved in a project is not a press)
        const int pick = getInt(kPick);
        uint32_t ask = trying_ ? gBoard.ask[trying_ - 1].load(std::memory_order_acquire) : (uint32_t)mastertap::kAskNone;
        if (trying_ && ask == mastertap::kAskNone) { set(kApplied, (float)trying_); trying_ = 0; }     // it is on its bus: move there
        if (trying_ && ask != mastertap::kAskWaiting && (pick != trying_ || mastertap::present(gBoard, trying_ - 1, t0)))
            trying_ = 0;                          // another choice, or an output was put there by hand: the error is over
        const int applied = getInt(kApplied), pair = applied - 1;
        if (!busy_ && gBoard.wanted.load(std::memory_order_relaxed) != pair) gBoard.wanted.store(pair, std::memory_order_release);

        const auto s = pair < 0 ? mastertap::State::Waiting : (mastertap::State)gBoard.out[pair].state.load(std::memory_order_relaxed);
        const int st = busy_                                 ? kPairOff
                     : trying_ && pick == trying_            ? (ask == mastertap::kAskWaiting ? kPairAdding : ask == mastertap::kAskFull ? kPairFull : kPairFailed)
                     : pick != applied                       ? kPairPending
                     : pair < 0                              ? kPairOff
                     : mastertap::present(gBoard, pair, t0)
                           ? (s == mastertap::State::Playing ? kPairOn : s == mastertap::State::Loop ? kPairLoop : kPairStarting)
                     : retellFrames_ != 0                    ? kPairStarting      // the project is still loading
                                                             : kPairMissing;
        static constexpr int kLineOf[kNumPairStates] = {kLineChoose, kLineApply, kLineStarting, kLineOn, kLineMissing, kLineLoop, kLineAdding, kLineFull, kLineFailed};
        show(kState, st);
        show(kPending, st == kPairPending || st == kPairMissing || st == kPairFull || st == kPairFailed ? 1 : 0);
        line_.store(busy_ ? kLineSecond : st != kPairFailed ? kLineOf[st] : ask == mastertap::kAskNoScript ? kLineNoScript
                    : ask == mastertap::kAskScriptOff ? kLineScriptOff : ask == mastertap::kAskNoBus ? kLineNoBus : kLineFailed, std::memory_order_relaxed);
    }

    // Take the choice over. If the chosen bus has no output yet, have the helper put one there first: what plays goes on
    // until it is there, and goes on if there is no room for it.
    void apply(uint64_t t0)
    {
        const int pick = getInt(kPick);
        trying_ = 0;
        if (pick == 0 || mastertap::present(gBoard, pick - 1, t0)) { set(kApplied, (float)pick); return; }
        trying_ = pick;
        gBoard.ask[pick - 1].store(mastertap::kAskWaiting, std::memory_order_release);      // (no change if the helper is at it)
    }

    // A value this plugin changes itself: the MPC redraws it only when told.
    void show(int index, int value)
    {
        if (getInt(index) == value) return;
        set(index, (float)value);
        notifyHostParameterChanged(index);
    }

    void tell(int n, double sampleRate)
    {
        const int line = line_.load(std::memory_order_relaxed) * 100 + getInt(kApplied);     // (what the text depends on)
        if (retellFrames_ < 0) { told_ = -1; retellFrames_ = (int)sampleRate; }     // once more a second after a load
        else if (retellFrames_ > 0 && (retellFrames_ -= n) <= 0)
        {
            retellFrames_ = 0; told_ = -1;
            for (int i = kState; i <= kPending; ++i) notifyHostParameterChanged(i);
        }
        if (line != told_) { told_ = line; notifyHostParameterChanged(kStatus); }
    }

    void trace(int role, int n, double sampleRate, uint64_t t0)
    {
        mastertap::Slot& s = *slot_;
        const auto& c = reader_.count;
        s.role = role == kTap ? 1u : role == kPlay ? 2u : 0u; s.frames = (uint32_t)n; s.sampleRate = (uint32_t)sampleRate; ++s.calls;
        s.played = c.played; s.silent = c.silent; s.underruns = c.underruns; s.resyncs = c.resyncs;
        s.locks = c.locks; s.state = c.state; s.latency = c.latency;
        if (role == kTap && busy_) ++s.refused;
        const uint64_t w = gLink.written.load(std::memory_order_relaxed);
        mastertap::Event& e = diag_->event[diag_->next.fetch_add(1, std::memory_order_relaxed) % mastertap::Diag::kEvents];
        const uint64_t t1 = nowNs();
        e = {t0, mastertap::threadId(), (uint16_t)slotIndex_, (uint16_t)n, w, t1};
        s.busyNs += t1 - t0; if (t1 - t0 > s.maxNs) s.maxNs = t1 - t0;
    }

    mastertap::Reader reader_;
    std::atomic<int> line_{kLineChoose};
    int role_ = kNoRole, told_ = -1, retellFrames_ = -1;   // audio thread
    int trying_ = 0;                                       // audio thread: the choice whose output is asked for, 0: none
    bool busy_ = false, ignoreApply_ = true;
    mastertap::Diag* diag_ = nullptr;
    mastertap::Slot* slot_ = nullptr;
    uint32_t slotIndex_ = 0;
};

MPC_PLUGIN_ENTRY(MasterTap)
