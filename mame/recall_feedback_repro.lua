-- Real MIDI input replay. Only ROM and MIDI configuration are written here.
-- All patch/tone loads, recalls and edits enter via MAME's MIDI serial input.
if _G.mks70_recall_repro then return end
_G.mks70_recall_repro=true
local machine=manager.machine
local cpu=assert(machine.devices[":assignercpu"])
local space=assert(cpu.spaces.program)
local region=assert(machine.memory.regions[":assigner"])
local f=assert(io.open(assert(os.getenv("MKS70_FUNCTIONAL_ROM")),"rb"))
local raw=f:read("*a"); f:close()
assert(#raw==region.size)
for i=1,#raw do region:write_u8(i-1,raw:byte(i)) end
assert(space:read_u16(0xfffe)==0xe1e0)
machine:soft_reset()
local finish=tonumber(os.getenv("MKS70_REPRO_FINISH"))
local edit_display=tonumber(os.getenv("MKS70_REPRO_EDIT_DISPLAY"))
local gu_mode=tonumber(os.getenv("MKS70_REPRO_GU280")) or 0
local ipr_mode=tonumber(os.getenv("MKS70_REPRO_IPR_MODE")) or 3
local patched=os.getenv("MKS70_REPRO_PATCHED")=="yes"
local function dump(a,n,mask)
 local t={}
 for i=0,n-1 do t[#t+1]=string.format("%02x",space:read_u8(a+i)&(mask or 255)) end
 return table.concat(t)
end
local function screen() return dump(0x1200,32,127)..dump(0x1240,32,192) end
_G.repro_taps={}
local function tap(a,b,name,callback) _G.repro_taps[#_G.repro_taps+1]=space:install_write_tap(a,b,name,callback) end
tap(0x13,0x13,"repro_tx",function(o,d,m)
 if emu.time()>=9.9 then print(string.format("TX %.9f %02x",emu.time(),d&255)) end
end)
_G.repro_rx=space:install_read_tap(0x12,0x12,"repro_rx",function(o,d,m)
 if emu.time()>=9.9 then print(string.format("RX %.9f %02x",emu.time(),d&255)) end
end)
if patched then
 for _,a in ipairs({0x162c,0x162d,0x162e}) do
  tap(a,a,"repro_echo_"..a,function(o,d,m)
   if emu.time()>=15.9 and space:read_u8(o)~=(d&255) then
    print(string.format("FLAG %.9f %04x %02x",emu.time(),o,d&255))
   end
  end)
 end
end
local out=assert(machine.devices[":mdout:midiout:midioutimg"])
local count=emu.item(assert(out.items["0/m_rcv_bit_count_received"]))
local byte=emu.item(assert(out.items["0/m_rcv_byte_received"]))
local framing=emu.item(assert(out.items["0/m_rcv_framing_error"]))
_G.repro_wire=coroutine.wrap(function()
 emu.wait(9.8)
 local prev=count:read(0)
 while emu.time()<finish-.1 do
  emu.wait(0.000016)
  local cur=count:read(0)
  if prev==8 and cur==0 then print(string.format("WIRE %.9f %02x %d",emu.time(),byte:read(0),framing:read(0))) end
  prev=cur
 end
end)
_G.repro_wire()
local configured=false
local last=""
local sample=-1
local lastmeta=""
emu.register_frame_done(function()
 local t=emu.time()
 if not configured and t>=4 then
  assert(dump(0x1200,4,127)=="492d4131","did not boot to I-A1")
  -- Known functional-fixture settings, but control channel 3 (zero-based 2).
  -- 0x136f=2 is the existing emulator fixture setting for SysEx edit display.
  for a,v in pairs({[0x135a]=2,[0x135b]=3,[0x135c]=3,[0x135d]=0,
       [0x1361]=0,[0x1367]=1,[0x136c]=1,[0x136f]=edit_display,[0x1371]=3,
       [0x1372]=0,[0x1373]=3,[0x1374]=ipr_mode}) do space:write_u8(a,v) end
  -- Emulator-only synthetic enhanced-display state: ROM $8023 selects
  -- $80EB when the setting is nonzero and the native cookie is $F44F.
  -- This deliberately avoids enabling the mode on the physical instrument.
  if gu_mode~=0 then
   space:write_u8(0x1376,gu_mode)
   space:write_u8(0x7ffe,0xf4);space:write_u8(0x7fff,0x4f)
  end
  configured=true
  print("CONFIGURED "..dump(0x135a,29).." COOKIE "..dump(0x7ffe,2))
 end
 if not configured then return end
 local metadata=dump(0x1282,14,127)
 if metadata~=lastmeta then print(string.format("META %.9f %s %s %02x %s",t,metadata,dump(0x1290,14,127),space:read_u8(0x1376),dump(0x7ffe,2)));lastmeta=metadata end
 local s=screen()
 if s~=last then print(string.format("SCREEN %.9f %s",t,s)); last=s end
 if t<15.9 then return end
 local interval=math.floor(t*10)
 if interval~=sample then
  sample=interval
  print(string.format("STATE %.9f %s %02x %02x %02x %02x %02x %04x %04x %04x %02x %02x %02x %02x %02x",t,s,
   space:read_u8(0x9d),space:read_u8(0xab),space:read_u8(0xac),space:read_u8(0xd5),space:read_u8(0x135c),
   space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),
   space:read_u8(0x162c),space:read_u8(0x162d),space:read_u8(0x162e),space:read_u8(0x1305),space:read_u8(0x1340)))
 end
end)
