-- Isolated live MIDI session; no synthetic screen writes.
if _G.mks70_live_started then return end
_G.mks70_live_started=true
local machine=manager.machine
local cpu=assert(machine.devices[":assignercpu"])
local space=assert(cpu.spaces["program"])
local mode=assert(os.getenv("MKS70_LIVE_MODE"))
local enable=os.getenv("MKS70_LIVE_SYSEX")=="1"
assert(machine.devices[":mdin:midiin:midiinimg"],"MIDI In device missing; rebuild local MAME")
assert(machine.devices[":mdout:midiout:midioutimg"],"MIDI Out device missing; rebuild local MAME")

if mode~="stock" then
 local region=assert(machine.memory.regions[":assigner"])
 local f=assert(io.open(assert(os.getenv("MKS70_LIVE_ROM")),"rb"))
 local raw=f:read("*a")
 f:close()
 assert(#raw==region.size,"wrong ROM size")
 for i=1,#raw do region:write_u8(i-1,raw:byte(i)) end
 assert(space:read_u16(0xfffe)==0xe1e0,"unexpected Vecoven reset vector")
 machine:soft_reset()
end

local frames=0
local ready=false
emu.register_frame_done(function()
 frames=frames+1
 if ready or frames<10 then return end
 if mode=="stock" then
  print("Stock ROM running with MIDI ports attached (full boot not verified).")
  ready=true
  return
 end
 local screen={}
 for i=0,3 do screen[#screen+1]=string.char(space:read_u8(0x1200+i)&127) end
 if space:read_u8(0x10)==0x0c and table.concat(screen)=="I-A1" then
  if enable then
   space:write_u8(0x135c,space:read_u8(0x135c)|3)
   print("Global SysEx SEND/RECEIVE enabled in temporary emulator RAM.")
  end
  print("Vecoven initial patch screen reached; MIDI session ready.")
  ready=true
 elseif frames==120 then
  print("Warning: initial Vecoven patch screen not observed; SysEx flags not changed.")
 end
end)
