-- Isolated UART/assigner endurance fixture; only the ROM and temporary MIDI
-- configuration are written. All performance data arrives at the serial port.
if _G.mks70_endurance_started then return end
_G.mks70_endurance_started=true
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
local capacity=tonumber(assert(os.getenv("MKS70_CAPACITY")))
local finish=tonumber(assert(os.getenv("MKS70_FINISH")))
local limit=0x14dd+capacity
local function dump(a,n,mask)
 local t={}
 for i=0,n-1 do t[#t+1]=string.format("%02x",space:read_u8(a+i)&(mask or 255)) end
 return table.concat(t)
end
local function screen() return dump(0x1200,32,127)..dump(0x1240,32,192) end
local function record(kind,a,d)
 print(string.format("%s %.9f %04x %02x",kind,emu.time(),a,d&255))
end
local rx=assert(io.open("rx.bin","wb"))
local minfree=capacity
local qerr=0
local configured=false
local realtime={start=0,stop=0,continue=0,clock=0}
_G.endurance_taps={}
local function tap(a,b,name,cb)
 _G.endurance_taps[#_G.endurance_taps+1]=space:install_write_tap(a,b,name,cb)
end
_G.endurance_rx=space:install_read_tap(0x12,0x12,"endurance_rx",function(o,d,m)
 if emu.time()>=9.9 and emu.time()<finish then rx:write(string.char(d&255)) end
end)
tap(0x13,0x13,"endurance_tx",function(o,d,m)
 if emu.time()>=9.9 and emu.time()<finish then
  record("TX",o,d)
  if d==0xf0 then print(string.format("TX_SCREEN %.9f %s",emu.time(),screen())) end
 end
end)
local trace_claims=os.getenv("MKS70_CLAIM_TRACE")=="1"
tap(0x78ee,0x79ed,"endurance_note",function(o,d,m)
 if emu.time()>=12 and emu.time()<finish and (d==100 or d==128) then record("NOTE",o,d) end
 if trace_claims and d==0 and emu.time()>=12 then
  record("CLEAR",o,space:read_u8(o))
 end
end)
if trace_claims then
 local pc=tonumber(os.getenv("MKS70_CLAIM_PC"),16)
 tap(0xca,0xca,"claim_value",function(o,d,m)
  if emu.time()>=12 and cpu.state.PC.value==pc then
   print(string.format("HANDLER %.9f %04x %02x %02x",emu.time(),space:read_u16(0x83),space:read_u8(0xc9),d))
  end
 end)
end
for _,a in ipairs({0x782e,0x78a4,0x781c,0x7892,0x783e,0x78b4}) do
 tap(a,a,"endurance_perf_"..a,function(o,d,m)
  if emu.time()>=12 and emu.time()<finish then record("PERF",o,d) end
 end)
end
for _,a in ipairs({0x1305,0x1340}) do
 tap(a,a,"endurance_edit_"..a,function(o,d,m)
  if emu.time()>=12 and emu.time()<finish then record("EDIT",o,d) end
 end)
end
for _,a in ipairs({0x90,0x92,0x94}) do
 tap(a+1,a+1,"endurance_queue_"..a,function(o,d,m)
  if configured then
   local v=(space:read_u8(a)<<8)|(d&255)
   if a==0x94 then
    minfree=math.min(minfree,v)
    if v>capacity then qerr=qerr+1 end
   elseif v<0x14dd or v>=limit then qerr=qerr+1 end
  end
 end)
end
-- Observe writes executed by the actual SCI realtime status handlers.
-- PC is past the instruction's operands at write-tap time.
tap(0xae,0xae,"endurance_transport",function(o,d,m)
 if emu.time()>=12 then
  local pc=cpu.state["PC"].value
  if pc==0xd799 then realtime.start=realtime.start+1
  elseif pc==0xd7a9 then realtime.stop=realtime.stop+1
  elseif pc==0xd7b6 then realtime.continue=realtime.continue+1 end
 end
end)
tap(0x7adb,0x7adb,"endurance_clock",function(o,d,m)
 if emu.time()>=12 and cpu.state["PC"].value==0xd78c then realtime.clock=realtime.clock+1 end
end)
if os.getenv("MKS70_TRACE")=="1" then
 for _,a in ipairs({0xbf,0xc1,0xc2,0xa0,0xc0,0xbe,0x14cc,0x1369,0x136e,0x1371,0x9f,0xad}) do
  tap(a,a,"endurance_trace_"..a,function(o,d,m)
   if emu.time()>=13.24 and emu.time()<13.40 then record("TRACE",o,d) end
  end)
 end
end
local next_report=20
local next_checkpoint=22.85
local settings_reported=false
local final=false
emu.register_frame_done(function()
 local t=emu.time()
 if not configured and t>=4 then
  assert(dump(0x1200,4,127)=="492d4131","did not boot")
  for a,v in pairs({[0x135a]=0,[0x135b]=3,[0x135c]=3,[0x135d]=0,
   [0x1361]=0,[0x1367]=1,[0x1369]=1,[0x136c]=1,[0x136e]=1,[0x136f]=2,
   [0x1371]=3,[0x1372]=0,[0x1373]=3,[0x1374]=3}) do space:write_u8(a,v) end
  configured=true; print("CONFIGURED")
 end
 if not configured or final then return end
 if not settings_reported and t>=12 then
  -- Patch recall reloads the per-part MIDI receive settings. Enable
  -- sustain reception on both parts after the fixture patch is recalled.
  space:write_u8(0x1369,1); space:write_u8(0x136e,1)
  print("SETTINGS "..dump(0x135a,27)); settings_reported=true
 end
 if t>=next_checkpoint and next_checkpoint<finish then
  local active=0
  for a=0x78ee,0x79ed do
   local v=space:read_u8(a)
   if v~=0 and v~=128 then active=active+1 end
  end
  print(string.format("CHECKPOINT %.9f %d %02x %02x %s",t,active,
   space:read_u8(0x782e),space:read_u8(0x78a4),screen()))
  next_checkpoint=next_checkpoint+10
 end
 if t>=next_report and next_report<finish then
  print(string.format("HEARTBEAT %.3f %04x %04x %04x %d %d",t,
   space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),minfree,qerr))
  next_report=next_report+10
 end
 if t>=finish then
  rx:flush(); rx:close()
  print(string.format("FINAL %.9f %s %s %s %s %s %04x %04x %04x %02x %d %d",
   t,dump(0x6be6,96),dump(0x6060,118),dump(0x12e3,59),dump(0x131e,59),
   screen(),space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),
   space:read_u8(0x10),minfree,qerr))
  print("FINAL_NOTES "..dump(0x78ee,256))
  print(string.format("FINAL_PEDAL %02x %02x",space:read_u8(0x782e),space:read_u8(0x78a4)))
  print(string.format("REALTIME %d %d %d %d",realtime.start,realtime.stop,realtime.continue,realtime.clock))
  final=true
 end
end)
