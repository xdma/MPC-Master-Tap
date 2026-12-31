-- The controller script with a stand-in for the MPC: which bus gets the rack, in projects with other bus names.
-- Run by run.sh: lua test_script.lua <the script taken out of script.h>
local fails, sent, tracks, saved, loaded, current = 0, {}, {}, nil, nil, "Drum 001"
local function check(ok, what) if not ok then fails = fails + 1; print("FAIL " .. what) end end
local function prop(v) return { value = v } end
local function has(name) for _, t in ipairs(tracks) do if t[1] == name then return true end end return name == "Drum 001" end

masterTap = { midiOut = { SendMIDISysex = function(s) sent[#sent + 1] = s:sub(4) end }, mappings = { script = { SetHandleSysex = function() end } } }
mpc = {
    tracks = {
        SizeMasterTracks = function() return #tracks end,
        GetCurrentTrackName = function() return current end,
        SetCurrentTrack = function(n) if has(n) then current = n end end,
        masterTracks = setmetatable({}, { __index = function(_, i)
            local t = tracks[i + 1] or { "", "Drum" }
            return { Name = prop(t[1]), Type = prop(t[2]) }
        end }),
    },
    project = {
        SaveTrackFXRack = function(n) if not has(n) then return false end saved = n; return true end,
        Load = function() loaded = current; return true end,
    },
    engine = { SyncThreads = function() end },
}
dofile(arg[1])

-- What the MPC lists: submixes, returns, then the 16 outputs.
local function project(outputs)
    tracks = {}
    for i = 1, 8 do tracks[#tracks + 1] = { "Submix " .. i, "Submix" } end
    for i = 1, 4 do tracks[#tracks + 1] = { "Return " .. i, "Send" } end
    for _, n in ipairs(outputs) do tracks[#tracks + 1] = { n, "Output" } end
end
local function pairName(prefix, i) return string.format("%s %d/%d", prefix, 2 * i - 1, 2 * i) end
local function standard(analog)
    local o = {}
    for i = 1, analog do o[#o + 1] = pairName("Out", i) end
    for i = 1, 12 do o[#o + 1] = pairName("USB Out", i) end
    o[#o + 1] = "Out 31/32 <none>"
    return o
end
local function old() local o = {} for i = 1, 16 do o[i] = pairName("Outputs", i) end return o end

-- Asks for pair n (1 = USB 1/2) as the plugin does; bus nil: it has to be refused, and nothing touched.
local function expect(n, bus, what)
    local letter = string.char(64 + n)
    for _, kind in ipairs({ "S", "L" }) do
        sent, saved, loaded, current = {}, nil, nil, "Drum 001"
        masterTap.HandleMIDISysex(string.char(0x7D, 0x4D, 0x54) .. kind .. letter)
        local answer = (bus and kind:lower() or "n") .. letter
        check(#sent == 1 and sent[1] == answer, what .. " " .. kind .. ": answer " .. tostring(sent[1]))
        check((kind == "S" and saved or loaded) == bus, what .. " " .. kind .. ": bus " .. tostring(saved or loaded))
        check(current == "Drum 001", what .. ": the current track is put back")
    end
end

project(standard(3)); for n = 1, 12 do expect(n, pairName("USB Out", n), "standard " .. n) end
project(old());       for n = 1, 12 do expect(n, pairName("Outputs", n + 3), "old " .. n) end
local o = standard(3); o[5] = "To Cubase"; project(o)
expect(2, "To Cubase", "renamed"); expect(3, "USB Out 5/6", "next to a renamed one")
o = standard(4); o[6] = "Mix"; project(o); expect(2, "Mix", "renamed, four analog pairs")       -- the other names tell where USB starts
o = old(); o[5] = "Bus"; o[6] = "Bus"; project(o); expect(2, nil, "two buses with one name")
o = old(); o[5] = ""; project(o); expect(2, nil, "no name")
project({ "Outputs 1/2", "Outputs 3/4" }); expect(2, nil, "no such output")
project({}); expect(2, nil, "no outputs listed")

project(standard(3))
mpc.tracks.SizeMasterTracks = nil; expect(2, "USB Out 3/4", "no list: the usual name, as before")
mpc.project.SaveTrackFXRack = function() error("no") end
sent = {}; masterTap.HandleMIDISysex(string.char(0x7D, 0x4D, 0x54) .. "SB"); check(sent[1] == "xB", "a failed save")
sent = {}; masterTap.OnLoad(); masterTap.HandleMIDISysex(string.char(0x7D, 0x4D, 0x54) .. "H"); check(sent[1] == "h2" and sent[2] == "h2", "hello")

print(fails == 0 and "script test passed" or fails .. " FAILED")
os.exit(fails == 0)
