-- Functional validation: only ROM and MIDI settings are written by Lua.
-- Patch/Tone data, recall, parameter changes and note events arrive via MIDI In.
if _G.mks70_functional_started then return end
_G.mks70_functional_started=true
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

local function dump(a,n,mask)
 local t={}
 for i=0,n-1 do t[#t+1]=string.format("%02x",space:read_u8(a+i)&(mask or 255)) end
 return table.concat(t)
end
local function log_byte(kind,addr,data)
 print(string.format("%s %.9f %04x %02x",kind,emu.time(),addr,data&255))
end
_G.func_taps={}
local function tap(a,b,name,callback)
 _G.func_taps[#_G.func_taps+1]=space:install_write_tap(a,b,name,callback)
end
tap(0x13,0x13,"functional_tx",function(o,d,m)
 log_byte("TX",o,d)
 if d==0xf0 and emu.time()>=9.9 then
  print(string.format("TX_SCREEN %.9f %s",emu.time(),
   dump(0x1200,32,127)..dump(0x1240,32,192)))
 end
end)
_G.func_rx=space:install_read_tap(0x12,0x12,"functional_rx",function(o,d,m)
 if emu.time()>=9.9 then log_byte("RX",o,d) end
end)
for _,a in ipairs({0x1305,0x1340,0x12b2}) do
 tap(a,a,"functional_edit_"..a,function(o,d,m)
  if emu.time()>=9.9 then log_byte("EDIT",o,d) end
 end)
end
tap(0x78ee,0x79ed,"functional_notes",function(o,d,m)
 if emu.time()>=19.9 and (d==100 or d==128) then log_byte("NOTE",o,d) end
end)

for _,a in ipairs({0x781c,0x7892,0x783e,0x78b4}) do
 tap(a,a,"functional_performance_"..a,function(o,d,m)
  if emu.time()>=19.9 then log_byte("PERF",o,d) end
 end)
end

-- Sample the actual MIDI Out UART receiver, not just the CPU register.
local out=assert(machine.devices[":mdout:midiout:midioutimg"])
assert(machine.devices[":mdin:midiin:midiinimg"])
local count=emu.item(assert(out.items["0/m_rcv_bit_count_received"]))
local byte=emu.item(assert(out.items["0/m_rcv_byte_received"]))
local framing=emu.item(assert(out.items["0/m_rcv_framing_error"]))
_G.func_wire=coroutine.wrap(function()
 emu.wait(8.5)
 local prev=count:read(0)
 while emu.time()<25.9 do
  emu.wait(0.000016)
  local cur=count:read(0)
  if prev==8 and cur==0 then
   print(string.format("WIRE %.9f %02x %d",emu.time(),byte:read(0),framing:read(0)))
  end
  prev=cur
 end
end)
_G.func_wire()

local configured=false
local last=""
emu.register_frame_done(function()
 local t=emu.time()
 if not configured and t>=4 then
  assert(dump(0x1200,4,127)=="492d4131","did not boot to I-A1")
  -- Explicit temporary MIDI menu configuration, decoded from 3.24:
  -- control/upper/lower channel 1, patch PC both directions, SysEx/APR/IPR
  -- both directions, compatibility OFF, edit display includes SysEx.
  for a,v in pairs({[0x135a]=0,[0x135b]=3,[0x135c]=3,[0x135d]=0,
       [0x1361]=0,[0x1367]=1,[0x136c]=1,[0x136f]=2,[0x1371]=3,[0x1372]=0,[0x1373]=3,[0x1374]=3}) do
   space:write_u8(a,v)
  end
  configured=true
  print("CONFIGURED")
 end
 if not configured then return end
 -- A frame-rate display observation (read-only) includes native glyphs
 -- and attributes; report every change and all periodic state samples.
 local screen=dump(0x1200,32,127)..dump(0x1240,32,192)
 if screen~=last then
  print(string.format("SCREEN %.9f %s",t,screen)); last=screen
 end
 local qw,qr,free=space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94)
 print(string.format("QUEUE %.9f %04x %04x %04x %02x",t,qw,qr,free,space:read_u8(0x10)))
 if math.abs(t*4-math.floor(t*4+0.5))<0.001 then
  print(string.format("STATE %.9f %s %s %s %s %s %s",t,
   dump(0x12a0,0x43),dump(0x12e3,59),dump(0x131e,59),screen,
   dump(0x6be6,96),dump(0x6060,118)))
 end
end)
