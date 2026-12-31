// Putting Master Tap on a bus: the rack file, and the steps with a stand-in for the MPC's script.
#include "../../plugins/MasterTap/src/MasterTap.cpp"
#include <cstdio>
#include <fstream>
#include <sstream>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++fails; } } while (0)
using namespace mastertap;
static int count(const std::string& s, const std::string& w) { int n = 0; for (size_t i = 0; (i = s.find(w, i)) != std::string::npos; ++i) ++n; return n; }
static std::string rack(const std::string& effects, const char* on = "true")
{
    return "ACVS\n3.11.0.12\nSerialisableInsertStripData\njson\nLinux\n{\n  \"data\": {\n \"version\": 2, \"inserts\": {\"insertsEnabled\": " + std::string(on)
         + ",\n \"effects\": [" + effects + "]\n}, \"qlinkFXRackMode\": [{\"name\": \"a ] } \\\" effects\"}]\n}\n}\n";
}
static std::string fx(int slot, const char* name = "AIR Delay", long uid = 1632650348)
{
    return "{\"index\": " + std::to_string(slot) + ", \"plugin\": {\"description\": {\"name\": \"" + name + "\", \"uid\": " + std::to_string(uid) + "}, \"state\": \"x]}\\\"\"}, \"enable\": true}";
}
static int slotOfMine(const std::string& s)
{
    const size_t i = s.find("\"name\": \"Master Tap\""); if (i == std::string::npos) return -1;
    return std::atoi(s.c_str() + s.rfind("\"index\": ", i) + 9);
}

int main()
{
    const std::string lib = "/nvme/VST2 Plugins/Shostak - VST - Master Tap/VST/master-tap-arm64.so";
    struct { std::string effects; int slot; } good[] = {
        {"", 0}, {" \n ", 0}, {fx(0), 1}, {fx(0) + ", " + fx(2), 3}, {fx(3), 2}, {fx(0) + "," + fx(1) + "," + fx(3), 2},
        {fx(0) + "," + fx(1, "Master Tap", kUid) + "," + fx(3), 1}};
    for (auto& g : good)
    {
        const std::string before = rack(g.effects); std::string s = before;
        CHECK(addOutput(s, 1, lib) == RackResult::Added);
        CHECK(slotOfMine(s) == g.slot && count(s, "\"Master Tap\", \"descriptiveName\"") == 1 && count(s, "AIR Delay") == count(before, "AIR Delay"));
        CHECK(s.find(lib) != std::string::npos && s.substr(s.find("\"qlinkFXRackMode\"")) == before.substr(before.find("\"qlinkFXRackMode\"")));
        std::string again = s; CHECK(addOutput(again, 1, lib) == RackResult::Added && again == s);       // twice is once
    }
    std::string full = rack(fx(0) + "," + fx(1) + "," + fx(2) + "," + fx(3)), was = full;
    CHECK(addOutput(full, 0, lib) == RackResult::Full && full == was);
    std::string off = rack("", "false"); addOutput(off, 0, lib); CHECK(off.find("\"insertsEnabled\": true") != std::string::npos);
    off = rack(fx(0), "false"); addOutput(off, 0, lib); CHECK(off.find("\"insertsEnabled\": false") != std::string::npos);
    for (std::string bad : {std::string(), std::string("ACVS\n"), rack("").substr(0, 120), rack(fx(7)), rack("{}"), rack(fx(0)).substr(0, 200)})
    { const std::string b = bad; CHECK(addOutput(bad, 0, lib) == RackResult::Broken && bad == b); }

    // The steps. The script answers as told; the files are real.
    const std::string dir = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/mastertap-test";
    mkdir(dir.c_str(), 0777);
    Board b; Adder a; a.library = lib; a.in = dir + "/in.xfx"; a.out = dir + "/out.xfx";
    std::string sent; a.send = [&](const std::string& m) { sent += m + " "; };
    uint64_t t = 1000000000; auto tick = [&](double s = 0.02) { t += (uint64_t)(s * 1e9); a.tick(b, t); }; auto hear = [&](const char* m) { a.received(m, (double)t * 1e-9); };
    b.ask[0] = kAskWaiting; tick(); CHECK(b.ask[0] == kAskScriptOff && sent.empty());                     // installed long ago, silent: scripts are off
    a.fresh = true; b.ask[0] = kAskWaiting; tick(); CHECK(b.ask[0] == kAskNoScript && sent.empty());      // installed just now: the MPC has not read it
    hear("h2"); b.ask[0] = b.ask[2] = kAskWaiting; tick(); CHECK(sent == "SA " && b.ask[0] == kAskWaiting);
    hear("sC"); hear("lA"); CHECK(sent == "SA ");                                                        // not what was asked
    writeFile(a.in, rack(fx(0))); hear("sA"); CHECK(sent == "SA LA ");
    { std::string o; CHECK(readRack(a.out, o) && slotOfMine(o) == 1 && o.find(outputState(0)) != std::string::npos); }
    hear("lA"); tick(); CHECK(b.ask[0] == kAskWaiting); report(b, 0, 0, t); tick(); CHECK(b.ask[0] == kAskNone);
    tick(); CHECK(sent == "SA LA SC "); writeFile(a.in, was); hear("sC"); CHECK(b.ask[2] == kAskFull);
    b.ask[1] = kAskWaiting; tick(); hear("xB"); CHECK(b.ask[1] == kAskFailed);
    b.ask[1] = kAskWaiting; tick(); std::remove(a.in.c_str()); hear("sB"); CHECK(b.ask[1] == kAskFailed);
    b.ask[1] = kAskWaiting; tick(); writeFile(a.in, rack("")); hear("sB"); hear("lB"); tick(6); CHECK(b.ask[1] == kAskFailed);   // loaded, never ran
    b.ask[1] = kAskWaiting; tick(); hear("nB"); CHECK(b.ask[1] == kAskNoBus);
    hear("h2"); b.ask[1] = kAskWaiting; tick(); hear("xB"); CHECK(b.ask[1] == kAskFailed);
    hear("h"); b.ask[1] = kAskWaiting; tick(); hear("xB"); CHECK(b.ask[1] == kAskNoScript);               // 0.2.0's script still runs: a restart helps
    hear("h2");
    b.ask[1] = kAskWaiting; tick(); tick(9); CHECK(b.ask[1] == kAskNoScript && !a.script());              // the script went

    // The state an output starts with is one this plugin reads: undo the base64 and the FXB header.
    for (int pair = 0; pair < kPairs; ++pair)
    {
        const std::string s = outputState(pair), al = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
        std::string raw((size_t)std::atoi(s.c_str()), '\0'); size_t bit = 0;
        for (size_t i = s.find('.') + 1; i < s.size(); ++i) for (int k = 0; k < 6; ++k, ++bit)
            if (bit / 8 < raw.size() && (al.find(s[i]) >> k & 1)) raw[bit / 8] = (char)(raw[bit / 8] | 1 << (bit % 8));
        MasterTap m; std::string c = raw.substr(160);
        CHECK(m.internalLoadState((const uint8_t*)c.data(), c.size()) && m.getInt(MasterTap::kMode) == 1 && m.getInt(MasterTap::kPair) == pair);
    }
    { std::ifstream f("plugins/MasterTap/plugin.json"); std::stringstream j; j << f.rdbuf();             // one version everywhere
      CHECK(j.str().find("\"" + std::to_string(kVersion / 1000) + "." + std::to_string(kVersion / 100 % 10) + "." + std::to_string(kVersion / 10 % 10) + "\"") != std::string::npos);
      CHECK(MasterTap().info().version == kVersion); }
    CHECK(std::string(kScriptIni).find("scriptVersion=1.0\n") != std::string::npos);                     // the MPC skips a higher one
    // The script is installed once and repaired when it differs.
    const std::string lua = dir + "/Devices/Master Tap/masterTap.lua"; std::string got;
    std::remove(lua.c_str()); CHECK(installScript(dir)); CHECK(readRack(lua, got) && got == kScriptLua); CHECK(!installScript(dir)); writeFile(lua, "old"); CHECK(installScript(dir)); CHECK(readRack(lua, got) && got == kScriptLua);
    std::printf(fails ? "%d FAILED\n" : "helper test passed\n", fails);
    return fails != 0;
}
