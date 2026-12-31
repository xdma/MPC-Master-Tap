// script.h - the controller script that does for Master Tap what a plugin cannot: save and load the FX rack of a
// USB Out bus. helper.h writes it to <internal drive>/MPC Documents/Devices/Master Tap/. The MPC reads scripts when
// it starts, and only with Preferences > Enhancements > Unverified Controller Scripts on.
//
// Messages, SysEx F0 7D 4D 54 <letter> [<pair, A = 1/2 to L = 23/24>] F7. Plugin: H hello, S save the pair's rack to kRackIn, L load
// kRackOut onto the pair's bus. Script: h ready, s/l done, x failed.
#pragma once

namespace mastertap {

constexpr const char* kRackDir = "/run/mastertap";
constexpr const char* kRackIn  = "/run/mastertap/in.xfx";
constexpr const char* kRackOut = "/run/mastertap/Master Tap.xfx";   // the MPC shows this name: "Loaded Master Tap into USB Out 1/2"

constexpr const char* kScriptIni = R"INI([info]
; Installed by the Master Tap plugin. Needs Preferences > Enhancements > Unverified Controller Scripts.
device=Master Tap
manufacturer=Shostak
input=Master Tap Link
output=Master Tap Link
script=masterTap.lua
scriptVersion=1.0
)INI";

constexpr const char* kScriptLua = R"LUA(-- masterTap.lua: installed by the Master Tap plugin, which rewrites it when it differs.
-- Puts the plugin on a USB Out bus when APPLY is pressed. Messages: plugins/MasterTap/src/script.h.

local IN, OUT = "/run/mastertap/in.xfx", "/run/mastertap/Master Tap.xfx"

local function send(text)
    masterTap.midiOut.SendMIDISysex(string.char(0x7D, 0x4D, 0x54) .. text, 0)
end

-- Loading a rack replaces the chain of the current track, so the bus has to be current, and is checked to be.
local function load(bus)
    local was = mpc.tracks.GetCurrentTrackName()
    mpc.tracks.SetCurrentTrack(bus)
    mpc.engine.SyncThreads()
    local ok = false
    if mpc.tracks.GetCurrentTrackName() == bus then
        local ran, loaded = pcall(mpc.project.Load, OUT)
        ok = ran and loaded
        mpc.engine.SyncThreads()
    end
    mpc.tracks.SetCurrentTrack(was)
    return ok
end

function masterTap.OnLoad()
    masterTap.mappings.script.SetHandleSysex(true)
    send("h")
end

function masterTap.OnUnload()
    masterTap.mappings.script.SetHandleSysex(false)
end

function masterTap.HandleMIDISysex(s)
    if #s < 4 or s:sub(1, 3) ~= string.char(0x7D, 0x4D, 0x54) then return end
    local kind, pair = s:sub(4, 4), s:sub(5, 5)
    if kind == "H" then return send("h") end
    local n = (pair:byte() or 0) - 65                  -- A: USB Out 1/2
    if n < 0 or n > 11 then return end
    local bus = string.format("USB Out %d/%d", 2 * n + 1, 2 * n + 2)
    local ran, ok = true, false
    if kind == "S" then
        ran, ok = pcall(mpc.project.SaveTrackFXRack, bus, IN)
    elseif kind == "L" then
        ran, ok = pcall(load, bus)
    else
        return
    end
    send((ran and ok and kind:lower() or "x") .. pair)
end
)LUA";

} // namespace mastertap
