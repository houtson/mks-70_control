-- MIDI replay. See echo_audit.lua for optional bank and preset setup.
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
if os.getenv("MKS70_ECHO_AUDIT") then dofile(os.getenv("MKS70_ECHO_AUDIT")) end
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
 if d==0xf0 and emu.time()>=15.9 then print(string.format("TX_SCREEN %.9f %s",emu.time(),screen())) end
 if emu.time()>=9.9 then print(string.format("TX %.9f %02x",emu.time(),d&255)) end
end)
_G.repro_rx=space:install_read_tap(0x12,0x12,"repro_rx",function(o,d,m)
 if emu.time()>=9.9 then print(string.format("RX %.9f %02x",emu.time(),d&255)) end
end)
if patched and not os.getenv("MKS70_ECHO_AUDIT") then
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
-- Optional diagnostic investigation; only reads native RAM unless an explicit
-- emulator-only guard fault is requested.
local guard=os.getenv("MKS70_FAULT_GUARD") or ""
local ranges={}
for a,b in (os.getenv("MKS70_FAULT_WINDOWS") or ""):gmatch("([%d.]+):([%d.]+)") do
 ranges[#ranges+1]={tonumber(a),tonumber(b)}
end
local function in_fault()
 local t=emu.time()
 for _,r in ipairs(ranges) do if t>=r[1] and t<r[2] then return true end end
 return false
end
local traces={}
local function note(k)
 traces[k]=(traces[k] or 0)+1
end
if os.getenv("MKS70_GUARD_TRACE")=="yes" then
 for _,a in ipairs({0x9d,0xab,0xac,0xd5,0x162d}) do
  tap(a,a,"native_guard_writer_"..a,function(o,d,m)
   if emu.time()>=15.9 and space:read_u8(o)~=(d&255) then
    note(string.format("WRITE %04x PC %04x %02x>%02x",o,cpu.state.PC.value,space:read_u8(o),d&255))
   end
  end)
 end
 local addresses={activity=0x9d,ab=0xab,ac=0xac,d5=0xd5,hold=0x162d,dirty=0x162c,queue=0x92,free=0x94}
 local pcs={activity=0xe394,ab=0xe399,ac=0xe39e,d5=0xe3a3,hold=0xe3a8,dirty=0xe380,queue=0xe3ae,free=0xe3b2}
 for key,v in (os.getenv("MKS70_GUARD_PCS") or ""):gmatch("(%w+):(%x+)") do pcs[key]=tonumber(v,16) end
 local guard_end=tonumber(os.getenv("MKS70_GUARD_END") or "e3bf",16)
 for key,a in pairs(addresses) do
  _G.repro_taps[#_G.repro_taps+1]=space:install_read_tap(a,key=="free" and a+1 or a,"guard_read_"..key,function(o,d,m)
   local pc=cpu.state.PC.value
   if emu.time()>=15.9 and pc>=0xe340 and pc<guard_end then
    note(string.format("READ %s PC %04x %02x",key,pc,d&255))
    if guard==key and pc==pcs[key] and in_fault() then
     note("FORCED "..key)
     if key=="activity" then return d|0x80 end
     if key=="dirty" or key=="free" then return 0 end
     if key=="queue" then return d~1 end
     return 1
    end
   end
  end)
 end
 _G.guard_trace_report=coroutine.wrap(function()
  emu.wait(finish-.05)
  for k,n in pairs(traces) do print("GUARDTRACE "..k.." "..n) end
 end)
 _G.guard_trace_report()
end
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
  for addr,value in (os.getenv("MKS70_REPRO_SETTINGS") or ""):gmatch("(%x+):(%x+)") do
   space:write_u8(tonumber(addr,16),tonumber(value,16))
  end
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
 -- Avoid recording Lua sample reads as CPU RAM accesses during an audit.
 if t<15.9 or os.getenv("MKS70_ECHO_AUDIT") then return end
 local interval=math.floor(t*10)
 if interval~=sample then
  sample=interval
  print(string.format("STATE %.9f %s %02x %02x %02x %02x %02x %04x %04x %04x %02x %02x %02x %02x %02x",t,s,
   space:read_u8(0x9d),space:read_u8(0xab),space:read_u8(0xac),space:read_u8(0xd5),space:read_u8(0x135c),
   space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),
   space:read_u8(0x162c),space:read_u8(0x162d),space:read_u8(0x162e),space:read_u8(0x1305),space:read_u8(0x1340)))
 end
end)
