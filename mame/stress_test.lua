-- Full-rate MIDI and bank validation. No direct patch, edit-buffer or display writes.
if _G.mks70_stress_started then return end
_G.mks70_stress_started=true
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

local function dump(a,n,mask)
 local t={}
 for i=0,n-1 do t[#t+1]=string.format("%02x",space:read_u8(a+i)&(mask or 255)) end
 return table.concat(t)
end
local function screen()
 return dump(0x1200,32,127)..dump(0x1240,32,192)
end
local function text_screen()
 local t={}
 for i=0,31 do t[#t+1]=string.char(space:read_u8(0x1200+i)&127) end
 return table.concat(t)
end
local function log_byte(kind,addr,data)
 print(string.format("%s %.9f %04x %02x",kind,emu.time(),addr,data&255))
end
_G.stress_taps={}
local function tap(a,b,name,callback)
 _G.stress_taps[#_G.stress_taps+1]=space:install_write_tap(a,b,name,callback)
end
tap(0x13,0x13,"stress_tx",function(o,d,m)
 if emu.time()>=9.9 then
  log_byte("TX",o,d)
  if d==0xf0 then print(string.format("TX_SCREEN %.9f %s",emu.time(),screen())) end
 end
end)
_G.stress_rx=space:install_read_tap(0x12,0x12,"stress_rx",function(o,d,m)
 if emu.time()>=9.9 then log_byte("RX",o,d) end
end)
for _,a in ipairs({0x1305,0x1340,0x12b2}) do
 tap(a,a,"stress_edit_"..a,function(o,d,m)
  if emu.time()>=15.5 then log_byte("EDIT",o,d) end
 end)
end
local phase=os.getenv("MKS70_PHASE_ONLY")=="1"
local function slot(kind,o,d)
 if phase and emu.time()>=16 and emu.time()<19 then
  print(string.format("SLOT %.9f %s %04x %02x %04x",emu.time(),kind,o,d,cpu.state.PC.value))
 end
end
if phase then
 _G.note_read=space:install_read_tap(0x78ee,0x79ed,"note_read",function(o,d,m)
  if d~=0 then slot("R",o,d) end
 end)
end
tap(0x78ee,0x79ed,"stress_notes",function(o,d,m)
 slot("W",o,d)
 if emu.time()>=15.5 and (d==100 or d==128) then log_byte("NOTE",o,d) end
end)
for _,a in ipairs({0x781c,0x7892,0x783e,0x78b4}) do
 tap(a,a,"stress_performance_"..a,function(o,d,m)
  if emu.time()>=15.5 then log_byte("PERF",o,d) end
 end)
end

-- Every completed 16-bit queue update is observed via its low-byte write.
-- At callback time MAME has committed the high byte, but not the low byte.
-- Record the new value without touching any UART or timer state.
for _,a in ipairs({0x90,0x92,0x94}) do
 local low=a+1
 tap(low,low,"stress_queue_"..a,function(o,d,m)
  if emu.time()>=4.1 then
   print(string.format("QWRITE %.9f %04x %04x",emu.time(),a,
    (space:read_u8(a)<<8)|(d&255)))
  end
 end)
end

local out=assert(machine.devices[":mdout:midiout:midioutimg"])
assert(machine.devices[":mdin:midiin:midiinimg"])
local count=emu.item(assert(out.items["0/m_rcv_bit_count_received"]))
local byte=emu.item(assert(out.items["0/m_rcv_byte_received"]))
local framing=emu.item(assert(out.items["0/m_rcv_framing_error"]))
_G.stress_wire=coroutine.wrap(function()
 emu.wait(8.5)
 local prev=count:read(0)
 while emu.time()<(phase and 18.95 or 36.9) do
  emu.wait(0.000016)
  local cur=count:read(0)
  if prev==8 and cur==0 then
   print(string.format("WIRE %.9f %02x %d",emu.time(),byte:read(0),framing:read(0)))
  end
  prev=cur
 end
end)
if not phase or os.getenv("MKS70_PRIORITY_TRACE")=="1" then _G.stress_wire() end
if os.getenv("MKS70_PRIORITY_TRACE")=="1" and space:read_u16(0xd302)==0x7d16 then
 -- Times before the first protected instruction, during scans,
 -- while parked and on resuming the interrupted display.
 for _,addr in ipairs({0xe540,0xe558,0xe56a,0xe577,0xe578,0xe590,0xe5da,0xe61d,0xe476,0xe630,0xe641}) do
  _G.stress_taps[#_G.stress_taps+1]=space:install_read_tap(addr,addr,"priority"..addr,function(o,d,m)
   print(string.format("PRIO %.9f %04x %04x %02x",emu.time(),o,space:read_u16(0x94),space:read_u8(0xd8)))
  end)
 end
end

local configured=false
local last=""
emu.register_frame_done(function()
 local t=emu.time()
 if not configured and t>=4 then
  assert(dump(0x1200,4,127)=="492d4131","did not boot to I-A1")
  for a,v in pairs({[0x135a]=0,[0x135b]=3,[0x135c]=3,[0x135d]=0,
       [0x1361]=0,[0x1367]=1,[0x136c]=1,[0x136f]=2,[0x1371]=3,
       [0x1372]=0,[0x1373]=3,[0x1374]=3}) do
   space:write_u8(a,v)
  end
  configured=true; print("CONFIGURED")
 end
 if not configured then return end
 local sc=screen()
 if sc~=last then print(string.format("SCREEN %.9f %s",t,sc)); last=sc end
 if math.abs(t*4-math.floor(t*4+0.5))<0.001 then
  print(string.format("STATE %.9f %s %s %s %s %04x %04x %04x %02x",t,
   dump(0x12a0,0x43),dump(0x12e3,59),dump(0x131e,59),sc,
   space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),space:read_u8(0x10)))
 end
 if math.abs(t-14.5)<0.001 or math.abs(t-18.5)<0.001 or math.abs(t-28.5)<0.001 or math.abs(t-36.5)<0.001 then
  -- All 64 patches and 50 tones, as stored in the internal bank.
  print(string.format("BANK %.9f %s %s",t,dump(0x6be6,64*48),dump(0x6060,50*59)))
 end
end)

local ports=machine.ioport.ports
local function press(port,name)
 local key=assert(ports[port].fields[name],name)
 key:set_value(1); emu.wait(.12);key:clear_value();emu.wait(.15)
 print(string.format("PANEL %.9f %s %s",emu.time(),name,text_screen()))
end
_G.stress_panel=coroutine.wrap(function()
 -- After the load and full-rate mixed burst, use real emulated panel
 -- inputs. The driver labels SCAN0 bits 6/7 unknown; tracing the firmware
 -- shows bit 7 is the alpha-dial pulse, bit 6 its direction.
 emu.wait(18)
 assert(text_screen():sub(1,3)=="I-A","unexpected pre-dump menu")
 press(":SCAN0","Write")
 assert(text_screen():find("WRITE VOICE",1,true),"Write menu not reached")
 local pulse=assert(ports[":SCAN0"]:field(0x80),"dial pulse missing")
 local direction=assert(ports[":SCAN0"]:field(0x40),"dial direction missing")
 direction:clear_value()
 local reached=false
 for i=1,80 do
  pulse:set_value(1);emu.wait(.035);pulse:clear_value();emu.wait(.035)
  if text_screen():find("MIDI BULK DUMP INTERNAL",1,true) then
   reached=true
   print(string.format("PANEL %.9f DIAL %s",emu.time(),text_screen()))
   break
  end
 end
 assert(reached,"internal dump menu not reached")
 press(":SCAN2","Enter")
 assert(text_screen():find("CONFIRM",1,true),"dump confirmation not reached")
 print(string.format("DUMP_REQUEST %.9f",emu.time()))
 press(":SCAN2","Enter")
 print(string.format("DUMP_RETURN %.9f %s",emu.time(),text_screen()))
end)
if os.getenv("MKS70_PHASE_ONLY")~="1" then _G.stress_panel() end
