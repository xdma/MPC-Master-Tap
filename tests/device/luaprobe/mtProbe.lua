-- TEST ONLY. Every message from the luaprobe program runs /run/mtprobe/c.lua. Output goes to the journal.
function mtProbe.OnLoad()
    mtProbe.mappings.script.SetHandleSysex(true)
    print("MTPROBE ready")
end

function mtProbe.OnUnload()
    mtProbe.mappings.script.SetHandleSysex(false)
end

function mtProbe.HandleMIDISysex(s)
    if #s < 2 or s:byte(1) ~= 0x7D then return end
    local ok, err = pcall(dofile, "/run/mtprobe/c.lua")
    print("MTPROBE " .. (ok and "ok" or ("error: " .. tostring(err))))
end
