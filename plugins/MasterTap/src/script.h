// script.h - the controller script that does for Master Tap what a plugin cannot: save and load the FX rack of a
// USB Out bus. helper.h writes it to <internal drive>/MPC Documents/Devices/Master Tap/. The MPC reads scripts when
// it starts, and only with Preferences > Enhancements > Unverified Controller Scripts on.
//
// Messages, SysEx F0 7D 4D 54 <letter> [<pair, A = 1/2 to L = 23/24>] F7. Plugin: H hello, S save the pair's rack to kRackIn, L load
// kRackOut onto the pair's bus. Script: h2 ready (h: the script of
// 0.2.0, which knows buses by their usual names only), s/l done, n no such bus in this project, x failed.
#pragma once

namespace mastertap {

constexpr const char* kRackDir = "/run/mastertap";
constexpr const char* kRackIn  = "/run/mastertap/in.xfx";
constexpr const char* kRackOut = "/run/mastertap/Master Tap.xfx";   // the MPC shows this name: "Loaded Master Tap into USB Out 1/2"

// (scriptVersion is the version of the MPC's scripting interface, not of this script: MPC 3.11 skips anything above 1.0.)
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

-- The name of the bus of USB pair n (0 = 1/2), nil if it cannot be told. Projects made on other MPCs call their outputs
-- "Outputs 1/2" and so on, and a bus can be renamed, so without the usual name the place in the list counts: the analog
-- outputs come first, then the USB pairs. Where USB starts, a bus that has its usual name tells; else as on a Live III.
local function busOf(n)
    local usual = string.format("USB Out %d/%d", 2 * n + 1, 2 * n + 2)
    local names, first, count = {}, 3, {}
    local listed = pcall(function()
        for i = 0, mpc.tracks.SizeMasterTracks() - 1 do
            local track = mpc.tracks.masterTracks[i]
            local name = track.Name.value
            count[name] = (count[name] or 0) + 1
            if track.Type.value == "Output" then
                names[#names + 1] = name
                local left = name:match("^USB Out (%d+)/%d+$")
                if left then first = #names - 1 - (tonumber(left) - 1) / 2 end
            end
        end
    end)
    if not listed or count[usual] == 1 then return usual end
    local name = names[first + n + 1]
    if name and name ~= "" and count[name] == 1 then return name end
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
    send("h2")
end

function masterTap.OnUnload()
    masterTap.mappings.script.SetHandleSysex(false)
end

function masterTap.HandleMIDISysex(s)
    if #s < 4 or s:sub(1, 3) ~= string.char(0x7D, 0x4D, 0x54) then return end
    local kind, pair = s:sub(4, 4), s:sub(5, 5)
    if kind == "H" then return send("h2") end
    local n = (pair:byte() or 0) - 65                  -- A: USB Out 1/2
    if n < 0 or n > 11 then return end
    if kind ~= "S" and kind ~= "L" then return end
    local bus = busOf(n)
    if not bus then return send("n" .. pair) end
    local ran, ok = true, false
    if kind == "S" then
        ran, ok = pcall(mpc.project.SaveTrackFXRack, bus, IN)
    else
        ran, ok = pcall(load, bus)
    end
    send((ran and ok and kind:lower() or "x") .. pair)
end
)LUA";

} // namespace mastertap
