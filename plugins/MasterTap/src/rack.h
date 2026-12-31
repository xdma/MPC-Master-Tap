// rack.h - puts Master Tap into a saved FX rack (.xfx), the chain of insert effects of one mixer channel.
//
// The file is five header lines and one JSON object. Only the list of effects is touched; everything else, the
// other effects and their settings included, stays byte for byte. Pure text work, no MPC needed (tests/host).
#pragma once

#include "board.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace mastertap {

constexpr int kSlots = 4;                                    // insert slots of one channel
constexpr uint32_t kUid = 0x536E4D54;                        // "SnMT"
constexpr int kVersion = 210;                                // 0.2.1.0, as in plugin.json: a test compares them

// The settings an output starts with, as the MPC keeps them: an FXB bank around the SDK's state, in JUCE's base64.
inline std::string outputState(int pair)
{
    std::string c = "MPCP";
    auto u32 = [](std::string& s, uint32_t v) { for (int i = 0; i < 4; ++i) s += (char)(v >> (8 * i)); };
    auto be32 = [](std::string& s, uint32_t v) { for (int i = 3; i >= 0; --i) s += (char)(v >> (8 * i)); };
    auto value = [&](const char* id, float plain, float normalised) {
        c += (char)std::strlen(id); c += id;
        uint32_t b; std::memcpy(&b, &plain, 4); u32(c, b); std::memcpy(&b, &normalised, 4); u32(c, b);
    };
    u32(c, 2); u32(c, 2);                                    // format 2, two values; the rest keeps its default
    value("mode", 1.0f, 1.0f);                               // USB OUT
    value("pair", (float)pair, (float)pair / (float)(kPairs - 1));
    u32(c, 0);                                               // no extra state

    std::string b = "CcnK"; be32(b, 0); b += "FBCh"; be32(b, 1); be32(b, kUid); be32(b, kVersion); be32(b, 1);
    b.append(128, '\0'); be32(b, (uint32_t)c.size()); b += c;

    static const char* digits = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
    std::string out = std::to_string(b.size()) + ".";
    for (size_t bit = 0; bit < b.size() * 8; bit += 6)
    {
        int v = 0;
        for (size_t i = 0; i < 6 && bit + i < b.size() * 8; ++i) v |= ((unsigned char)b[(bit + i) / 8] >> ((bit + i) % 8) & 1) << i;
        out += digits[v];
    }
    return out;
}

inline std::string quoted(const std::string& s)
{
    std::string o = "\"";
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
    return o + "\"";
}

// One effect of a rack: Master Tap, Mode USB OUT, for this pair. library: this plugin's own file on the MPC.
inline std::string outputEntry(int slot, int pair, const std::string& library)
{
    return "{\"index\": " + std::to_string(slot) + ", \"plugin\": {\"version\": 2, \"is64Bits\": "
         + (sizeof(void*) == 8 ? "true" : "false") + ", \"description\": {\"version\": 1, \"name\": \"Master Tap\", "
           "\"descriptiveName\": \"Master Tap\", \"pluginFormatName\": \"VST\", \"category\": \"Effect\", "
           "\"manufacturerName\": \"Shostak\", \"fileOrIdentifier\": " + quoted(library) + ", \"uid\": " + std::to_string(kUid)
         + ", \"isInstrument\": false, \"numInputChannels\": 2, \"numOutputChannels\": 2}, \"state\": \"" + outputState(pair)
         + "\", \"programNumber\": 0, \"presetName\": \"Default\", \"presetEdited\": false}, \"enable\": true}";
}

namespace json {
inline size_t blank(const std::string& s, size_t i) { while (i < s.size() && std::strchr(" \t\r\n", s[i])) ++i; return i; }

// The end of the value that starts at i, or npos.
inline size_t end(const std::string& s, size_t i)
{
    int depth = 0;
    for (; i < s.size(); ++i)
    {
        const char c = s[i];
        if (c == '"')
        {
            for (++i; i < s.size() && s[i] != '"'; ++i) if (s[i] == '\\') ++i;
            if (i >= s.size()) return std::string::npos;
            if (depth == 0) return i + 1;
        }
        else if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') { if (depth == 0) return i; if (--depth == 0) return i + 1; }
        else if (depth == 0 && (c == ',' || std::strchr(" \t\r\n", c))) return i;
    }
    return std::string::npos;
}

// Where the value of a member of the object at `at` starts, or npos.
inline size_t member(const std::string& s, size_t at, const char* name)
{
    if (at >= s.size() || s[at] != '{') return std::string::npos;
    const std::string want = quoted(name);
    size_t i = blank(s, at + 1);
    while (i < s.size() && s[i] == '"')
    {
        const size_t keyEnd = end(s, i);
        if (keyEnd == std::string::npos) return keyEnd;
        size_t v = blank(s, keyEnd);
        if (v >= s.size() || s[v] != ':') return std::string::npos;
        v = blank(s, v + 1);
        if (s.compare(i, keyEnd - i, want) == 0) return v;
        i = end(s, v);
        if (i == std::string::npos) return i;
        i = blank(s, i);
        if (i >= s.size() || s[i] != ',') return std::string::npos;
        i = blank(s, i + 1);
    }
    return std::string::npos;
}
} // namespace json

enum class RackResult { Added, Full, Broken };

// Adds the output after the last effect; if the last slot is taken, in the free slot nearest to the end. A Master
// Tap that is there already, switched off or set differently, is replaced in its slot.
inline RackResult addOutput(std::string& file, int pair, const std::string& library)
{
    if (file.compare(0, 5, "ACVS\n") != 0 || file.find("SerialisableInsertStripData") == std::string::npos) return RackResult::Broken;
    const size_t root = file.find('{');
    if (root == std::string::npos) return RackResult::Broken;
    const size_t strip = json::member(file, json::member(file, root, "data"), "inserts");
    const size_t list = json::member(file, strip, "effects");
    const size_t enabled = json::member(file, strip, "insertsEnabled");
    if (list == std::string::npos || file[list] != '[' || enabled == std::string::npos) return RackResult::Broken;

    bool used[kSlots] = {};
    int last = -1, mine = -1;
    std::vector<std::string> keep;
    size_t i = json::blank(file, list + 1);
    while (i < file.size() && file[i] != ']')
    {
        const size_t e = json::end(file, i);
        const size_t slotAt = json::member(file, i, "index");
        if (e == std::string::npos || slotAt == std::string::npos) return RackResult::Broken;
        const int slot = std::atoi(file.c_str() + slotAt);
        if (slot < 0 || slot >= kSlots) return RackResult::Broken;
        const size_t uid = json::member(file, json::member(file, json::member(file, i, "plugin"), "description"), "uid");
        if (uid != std::string::npos && std::strtoll(file.c_str() + uid, nullptr, 10) == (long long)kUid) { if (mine < 0) mine = slot; }
        else { keep.push_back(file.substr(i, e - i)); used[slot] = true; if (slot > last) last = slot; }
        i = json::blank(file, e);
        if (i < file.size() && file[i] == ',') i = json::blank(file, i + 1);
    }
    if (i >= file.size()) return RackResult::Broken;

    int slot = mine >= 0 ? mine : last + 1;
    if (slot >= kSlots) { slot = kSlots - 1; while (slot >= 0 && used[slot]) --slot; }
    if (slot < 0) return RackResult::Full;

    // The chain itself may be switched off. Alone on it, Master Tap switches it on; other effects stay as they are.
    std::string effects = "[";
    for (const std::string& k : keep) effects += k + ", ";
    effects += outputEntry(slot, pair, library) + "]";
    file.replace(list, i + 1 - list, effects);
    if (keep.empty())
    {
        const size_t on = json::member(file, json::member(file, json::member(file, root, "data"), "inserts"), "insertsEnabled");
        file.replace(on, json::end(file, on) - on, "true");
    }
    return RackResult::Added;
}

} // namespace mastertap
