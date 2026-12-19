-- Local MAME diagnostic; no physical MIDI ports or synth hardware are used.
if _G.mks70_smoke_started then return end
_G.mks70_smoke_started=true
local machine=manager.machine
local cpu=assert(machine.devices[":assignercpu"])
local region=assert(machine.memory.regions[":assigner"])
local space=assert(cpu.spaces["program"])
local mode=assert(os.getenv("MKS70_EMU_MODE"))
local override=os.getenv("MKS70_EMU_SCI_OVERRIDE")=="1"
local midi_port_test=os.getenv("MKS70_EMU_MIDI_PORT_TEST")=="1"
local host_midi_test=os.getenv("MKS70_EMU_HOST_MIDI_TEST")=="1"
local host_input_started=false
local firmware=os.getenv("MKS70_EMU_ROM")

if mode~="stock" then
 local f=assert(io.open(firmware,"rb"))
 local raw=f:read("*a")
 f:close()
 assert(#raw==region.size,"wrong ROM size")
 for i=1,#raw do region:write_u8(i-1,raw:byte(i)) end
 assert(space:read_u16(0xfffe)==0xe1e0,"Vecoven reset vector mismatch")
 print("Loaded Vecoven application into emulated ROM only")
end

local pending={}
local times={}
local collecting=false
local tap = space:install_write_tap(0x13,0x13,"midi_tx",function(offset,data,mask)
 local byte=data&255
 if byte==0xf0 then
  collecting=true
  pending={byte}
  times={emu.time()}
 elseif collecting and byte==0xf7 then
  pending[#pending+1]=byte
  times[#times+1]=emu.time()
  if pending[2]==0x7d and pending[3]==0x4d and pending[4]==0x4b and pending[5]==0x53 then
   local out={}
   for i,v in ipairs(pending) do out[i]=string.format("%02X",v) end
   print("ECHO "..table.concat(out," "))
   -- The SCI is double buffered; exclude the first two gaps in the test.
   -- Log every TDR write time in emulated seconds, not wall-clock time.
   local stamps={}
   for i,t in ipairs(times) do stamps[i]=string.format("%.9f",t) end
   print("ECHO_TIMES "..table.concat(stamps," "))
  end
  collecting=false
 elseif collecting and byte<0x80 then
  pending[#pending+1]=byte
  times[#times+1]=emu.time()
 elseif collecting and byte<0xf8 then
  collecting=false
 end
end)
_G.mks70_midi_tap=tap

if midi_port_test or host_midi_test then
 -- Capture actual firmware reads of the SCI receive register only.
 _G.mks70_rx_tap=space:install_read_tap(0x12,0x12,"midi_rx",function(offset,data,mask)
  if (midi_port_test and emu.time()>=9.9) or host_input_started then
   print(string.format("RX_BYTE %.9f %02X",emu.time(),data&255))
  end
 end)
end

if midi_port_test then
 -- Observe bytes actually received by MAME's MIDI Out serial image
 -- device, rather than assuming a TDR write made it onto the wire.
 -- Its saved bit counter resets to zero on each completed 8N1 byte;
 -- 16 us sampling is twice as fast as the 32 us wire bit period.
 -- Do not open a host output port or modify any UART state.
 local out=assert(machine.devices[":mdout:midiout:midioutimg"],"MIDI Out missing")
 assert(machine.devices[":mdin:midiin:midiinimg"],"MIDI In missing")
 local count=emu.item(assert(out.items["0/m_rcv_bit_count_received"]))
 local byte=emu.item(assert(out.items["0/m_rcv_byte_received"]))
 local framing=emu.item(assert(out.items["0/m_rcv_framing_error"]))
 _G.mks70_wire_monitor=coroutine.wrap(function()
  -- ROM swap/reset has completed, and no tested display frames start yet.
  emu.wait(0.5)
  local prev=count:read(0)
  while emu.time()<15.9 do
   emu.wait(0.000016)
   local cur=count:read(0)
   if prev==8 and cur==0 then
    print(string.format("WIRE_BYTE %.9f %02X %d",emu.time(),byte:read(0),framing:read(0)))
   end
   prev=cur
  end
 end)
 _G.mks70_wire_monitor()
end

local frames=0
if mode~="stock" then machine:soft_reset() end
emu.register_frame_done(function()
 frames=frames+1
 if frames==10 and mode~="stock" and override then
  -- Diagnostic-only workaround. The firmware selects the external SCI
  -- clock (RMCR 0x0c), which stalls in this MAME machine. Internal clock
  -- mode 0x04 drains the queue but is NOT a 31.25 kbit/s timing model.
  print("SCI override: internal clock, not real MIDI timing")
  space:write_u8(0x10,0x04)
 end
 if frames==10 or frames==60 or frames==120 or frames==180 or frames==240 or frames==300 or frames==360 or frames==480 then
  local chars={}
  for i=0,31 do
   local v=space:read_u8(0x1200+i)&127
   chars[#chars+1]=(v>=32 and v<=126) and string.char(v) or "."
  end
  print(string.format("Frame %d PC=%04x SP=%04x DISPLAY=%s QW=%04x QR=%04x FREE=%04x RMCR=%02x SYSEX=%02x",
    frames,cpu.state["PC"].value,cpu.state["S"].value,table.concat(chars),
    space:read_u16(0x90),space:read_u16(0x92),space:read_u16(0x94),
    space:read_u8(0x10),space:read_u8(0x135c)))
 end
 if mode=="echo" and frames>=120 then
  if not override and space:read_u8(0x10)~=0x0c then
   print("ERROR: unexpected SCI mode; native clock test invalid")
   return
  end
  -- Deliberately synthetic input, testing the full CPU/display/MIDI path,
  -- not testing front-panel controls or an actual tone parameter change.
  local function refresh()
   space:write_u8(0x9d,space:read_u8(0x9d)|1)
  end
  local function set_screen(text)
   text=text..string.rep(" ",32-#text)
   for i=0,31 do
    space:write_u8(0x1200+i,text:byte(i+1))
    space:write_u8(0x1240+i,(i%4)<<6)
   end
   refresh()
  end
  if frames==120 then
   print("CASE initial")
   space:write_u8(0x135c,space:read_u8(0x135c)|2)
   set_screen("VCF CUTOFF  75")
  elseif frames==150 then
   print("CASE repeated_refresh")
   refresh()
  elseif frames==180 then
   print("CASE masked_bits")
   space:write_u8(0x1200,space:read_u8(0x1200)~0x80)
   space:write_u8(0x1240,space:read_u8(0x1240)~0x3f)
   refresh()
  elseif frames==210 then
   print("CASE attributes_only")
   space:write_u8(0x125f,0x40)
   refresh()
  elseif frames==240 then
   print("CASE changed_text")
   set_screen("VCF CUTOFF  90")
  elseif frames==270 then
   print("CASE same_text_again")
   set_screen("VCF CUTOFF  90")
  elseif frames==300 then
   print("CASE return_to_earlier")
   set_screen("VCF CUTOFF  75")
  elseif frames==330 then
   print("CASE channel_only")
   space:write_u8(0x135a,4)
  elseif frames==360 then
   print("CASE send_off")
   space:write_u8(0x135c,space:read_u8(0x135c)&0xfd)
   refresh()
  elseif frames==390 then
   print("CASE send_on")
   space:write_u8(0x135c,space:read_u8(0x135c)|2)
  elseif frames==420 then
   print("CASE final_refresh")
   refresh()
  elseif frames==450 then
   print("CASE rapid_updates")
   set_screen("VCF CUTOFF  80")
  elseif frames==451 then
   set_screen("VCF CUTOFF  81")
  elseif frames==452 then
   set_screen("VCF CUTOFF  82")
  elseif frames==510 and (midi_port_test or host_midi_test) then
   -- File playback begins at emulated time 10 s. Stop the synthetic
   -- screen phases before playing the input fixture.
   print("CASE midi_input")
   space:write_u8(0x135c,space:read_u8(0x135c)|1)
   if host_midi_test then
    host_input_started=true
    local ready=assert(io.open(assert(os.getenv("MKS70_EMU_HOST_READY")),"w"))
    ready:write("ready\n")
    ready:close()
   end
  end
 end
end)
