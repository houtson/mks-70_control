-- Optional MAME-only taps. The only substituted reads supply
-- captured preset 83 during the native banked Tone copy, if requested.
local cpu = manager.machine.devices[":assignercpu"]
local space = cpu.spaces.program
local taps = {}
_G.echo_audit_taps = taps
local function observe(kind,first,last,cb)
 local install = kind=="R" and space.install_read_tap or space.install_write_tap
 taps[#taps+1]=install(space,first,last,"audit"..kind..first,cb)
end
local function pc() return cpu.state.PC.value end
local preset=os.getenv("MKS70_PRESET83")
local hits=0
if preset then
 -- The setup BLDs set the modified-bank dot ($CD24). Match the clean
 -- bank in the captures once, before loading A1. No measured-phase writes.
 _G.clean_bank=coroutine.wrap(function()
  emu.wait(11.5)
  assert(emu.time()<13)
  local v=space:read_u8(0x7ffd)
  print(string.format("SETUP bank %02x",v))
  space:write_u8(0x7ffd,v&127)
 end)
 _G.clean_bank()
 local first=0x8000+32*59
 assert(#preset==118)
 observe("R",first,first+58,function(o,d,m)
  if pc()==0xcdc1 then
   hits=hits+1
   local i=2*(o-first)+1
   return tonumber(preset:sub(i,i+1),16)
  end
 end)
end
local tail={}
for _,kind in ipairs({"R","W"}) do
 observe(kind,0x1620,0x1690,function(o,d,m)
  local key=kind..string.format(" %04x",pc())
  local row=tail[key] or {65536,0,0}
  row[1]=math.min(o,row[1]); row[2]=math.max(o,row[2]); row[3]=row[3]+1
  tail[key]=row
 end)
end
local low=0x1800
observe("W",0x1691,0x17ff,function(o,d,m)
 if o<low and pc()~=0xe1f4 then low=o end
end)
local counters={}
local function count(key)
 counters[key]=(counters[key] or 0)+1
end
local function at(addr,cb)
 observe("R",addr,addr,function(o,d,m)
  if emu.time()>=15.9 then cb() end
 end)
end
-- Count executed scanner paths for the full-rate burst and its drain.
-- MAME 63701 instruction cycles, excluding native callback bodies, IRQs
-- and dispatcher work. Only enable for stock and the pinned r7/r8 layouts.
local r8=space:read_u16(0xd302)==0x7d16
if r8 or space:read_u16(0xd303)==0xe480 or space:read_u16(0x8009)==0xa8e0 then
 local r7=r8 or space:read_u16(0xd303)==0xe480
 local function cost(addr,name,n)
  at(addr,function()
   if emu.time()>=16 and emu.time()<18.95 then
    count("note "..name)
    local key="note cycles"
    counters[key]=(counters[key] or 0)+n
   end
  end)
 end
 cost(0xd302,"scan",r8 and 825 or r7 and 812 or 3854)
 if r8 then
  cost(0xe540,"tagged",0)
  cost(0xe630,"parked",-6)
 end
 cost(r7 and 0xe4ca or 0xd310,"occupied",r7 and 43 or 23)
 if r7 then
  for i=0,3 do
   -- Replace the empty group's four pair probes and skip with the
   -- actual probes, walk from the first hit and return to boundary.
   cost(0xe4aa+4*i,"pair"..i,8*(i+1)-32+6+22*(8-i*2)+7)
  end
  cost(0xe500,"check",6+7)
  cost(0xe508,"pending",7)
  cost(0xe50d,"repeated",7)
  cost(0xe512,"space",7)
  cost(0xe517,"dispatch",3)
  cost(0xe51a,"resume",5)
 end
end
local start,phase
-- Time just the wrapper following the native display call. Includes any
-- interrupts during that interval. The outer JSR replaces a native JSR.
local function begin() start=emu.time();phase="guard" end
local function finish()
 if start then
  local cycles=math.floor((emu.time()-start)*2000000+0.5)
  count("cycles "..phase.." "..cycles)
  start=nil
 end
end
local service=space:read_u16(0xe2c5)
if space:read_u16(0x8009)>=0xe340 then
 if service>=0xe340 then
  at(service+3,begin)
  at(0xe2c7,finish)
 else
  -- Timed from the first instruction after JSR $A8E0 until
  -- the native display service resumes at $800B.
  at(r8 and 0xe358 or 0xe356,begin)
  at(0x800b,finish)
 end
 at(0xe340,function() count("mark") end)
 at(space:read_u16(0x8009),function() count("tick") end)
 observe("W",0x162c,0x162c,function(o,d,m)
  if start and d==0 then phase="compare" end
 end)
 observe("W",0x162d,0x162d,function(o,d,m)
  if start and d==14 then phase="send" end
 end)
end
for _,addr in ipairs({0x8000,0x804a,0x80eb,0x80a1,0x806c,0x80d5,0x9d8d,0x9d97,0xb24d,0xb539,0xdf28,0xe2c4}) do
 at(addr,function() count(string.format("entry %04x",addr)) end)
end
_G.echo_audit_report=coroutine.wrap(function()
 emu.wait(tonumber(os.getenv("MKS70_AUDIT_END"))-.06)
 print(string.format("AUDIT low %04x preset %d",low,hits))
 for k,row in pairs(tail) do print(string.format("TAIL %s %04x %04x %d",k,table.unpack(row))) end
 for k,n in pairs(counters) do print("AUDIT "..k.." "..n) end
end)
_G.echo_audit_report()
