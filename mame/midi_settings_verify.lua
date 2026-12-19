-- Map and verify the 21 physical menu captures using the actual emulated UI.
-- No real hardware I/O; settings are temporary emulated RAM only.
if _G.mks70_settings_verify then return end
_G.mks70_settings_verify=true
local machine=manager.machine
local cpu=assert(machine.devices[":assignercpu"])
local space=assert(cpu.spaces.program)
local region=assert(machine.memory.regions[":assigner"])
local f=assert(io.open(assert(os.getenv("MKS70_FUNCTIONAL_ROM")),"rb"))
local raw=f:read("*a");f:close();assert(#raw==region.size)
for i=1,#raw do region:write_u8(i-1,raw:byte(i)) end
machine:soft_reset()
local function screen()
 local t={};for i=0,31 do local v=space:read_u8(0x1200+i)&127;t[#t+1]=v<10 and tostring(v) or string.char(v) end;return table.concat(t)
end
local reads={};local watching=false
_G.mks70_settings_tap=space:install_read_tap(0x135a,0x1376,"midi_settings_reads",function(o,d,mask)
 if watching and cpu.state["PC"].value==0xbec2 then reads[o]=true end
end)
local ports=machine.ioport.ports
local function press(port,name)
 local key=assert(ports[port].fields[name]);reads={};watching=true
 key:set_value(1);emu.wait(.12);key:clear_value();emu.wait(.15);watching=false
 local addresses={};for a in pairs(reads) do addresses[#addresses+1]=string.format("%04x",a) end;table.sort(addresses)
 print("MENU "..table.concat(addresses,",").." |"..screen().."|")
end
_G.mks70_settings_walk=coroutine.wrap(function()
 emu.wait(4)
 for addr,value in os.getenv("MKS70_REPRO_SETTINGS"):gmatch("(%x+):(%x+)") do space:write_u8(tonumber(addr,16),tonumber(value,16)) end
 press(":SCAN1","MIDI")
 for i=1,20 do press(":SCAN1","Forward") end
end)
_G.mks70_settings_walk()
