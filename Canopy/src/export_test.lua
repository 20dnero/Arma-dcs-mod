-- Offline check of the Export.lua gun packets against a fake DCS export API.
-- Run from the Canopy directory: lua5.1 src/export_test.lua DCS/Export.lua
-- Fake DCS export environment for Export.lua.
local sent, logs = {}, {}
local T = 1000
package.loaded.socket = {gettime=function() return T end, udp=function()
  return {settimeout=function() end, sendto=function(_,m,h,p) sent[#sent+1]={m=m,p=p} end, close=function() end} end}
log = {INFO=1, write=function(_,_,t) logs[#logs+1]=t end}
local shells = 1150
local self = {Heading=0, Pitch=0, Bank=0, Position={x=-300000,y=850,z=430000}}
local vel = {x=200, y=0, z=0}
LoGetCameraPosition=function() return {p={x=-299995.55,y=851.282,z=430000},x={x=1,y=0,z=0},y={x=0,y=1,z=0}} end
LoGetPayloadInfo=function() return {Cannon={shells=shells}} end
LoGetSelfData=function() return self end
LoGetVectorVelocity=function() return vel end
-- Fake grid: true north rotated 4 degrees clockwise from grid north.
local C = math.rad(4)
LoLoCoordinatesToGeoCoordinates=function(x,z) return {latitude=x/111000, longitude=z/111000} end
LoGeoCoordinatesToLoCoordinates=function(lon,lat)
  local n,e = lat*111000, lon*111000
  return {x=n*math.cos(C)-e*math.sin(C), y=0, z=n*math.sin(C)+e*math.cos(C)} end
dofile(arg[1])
LuaExportStart()
local function step(fired) shells = shells - (fired or 0); T = T + 1/60; LuaExportAfterNextFrame() end
local function guns() local g={} for _,s in ipairs(sent) do if s.p==49734 then g[#g+1]=s.m end end return g end
local function parse(m) local t={} for w in m:gmatch("%S+") do t[#t+1]=w end return t end
local function check(ok,what) if not ok then error("FAILED "..what,2) end print("ok  "..what) end
step(); check(#guns()==1 and parse(guns()[1])[2]=="0","heartbeat with zero total")
local outside,screen
for _,s in ipairs(sent) do
    if s.p==49731 then outside=s.m elseif s.p==49732 and s.m:sub(1,3)=="C1 " then screen=s.m end
end
check(outside and not outside:find("|",1,true) and screen:sub(1,#outside)==outside,"outside stream unchanged")
check(screen:find("|D2 0.150000 0.000000 0.000000",1,true),"right display default eye")
step(); check(#guns()==1,"no packet while idle")
for i=1,10 do step(1) end
local g=guns(); local last=parse(g[#g])
check(last[2]=="10","cumulative total "..last[2])
for i=1,6 do step() end
check(#guns()==#g+3,"repeats after firing stops then idle")
-- Level, heading 0: DCS heading is already map grid, so no convergence is added. Gun line 2 degrees down.
local bx,by,bz=tonumber(last[7]),tonumber(last[8]),tonumber(last[9]) -- Arma east,north,up
check(math.abs(math.deg(math.atan2(bx,by)))<1e-3,"grid heading used without convergence")
check(math.abs(math.deg(math.asin(bz))+2)<1e-3,"depression below body axis")
check(math.abs(bx*bx+by*by+bz*bz-1)<1e-6,"unit gun line")
local mx,my,mz=tonumber(last[4]),tonumber(last[5]),tonumber(last[6])
check(math.abs(mz-(850-0.6))<1e-3 and math.abs(math.sqrt((mx-10500)^2+(my-14500)^2)-7)<1e-3,"muzzle offset in Arma frame")
check(tonumber(last[10])==0 and tonumber(last[11])==200,"velocity mapped to Arma east,north,up")
-- Body axes stay orthonormal and right-handed for arbitrary attitudes.
self.Heading, self.Pitch, self.Bank = 2.1, 0.4, -1.1
step(1); last=parse(guns()[#guns()])
check(math.abs(tonumber(last[7])^2+tonumber(last[8])^2+tonumber(last[9])^2-1)<1e-6,"unit gun line at attitude")
-- Banked 90 right, nose level: 2 degrees depression moves the gun line toward the right wing.
self.Heading, self.Pitch, self.Bank = 0, 0, math.pi/2
step(1); last=parse(guns()[#guns()])
check(math.abs(tonumber(last[9]))<1e-6 and math.abs(math.deg(math.atan2(tonumber(last[7]),tonumber(last[8])))+2)<1e-3,"right bank: canopy faces right, depression points left")
shells = shells + 500; step()
local before=parse(guns()[#guns()])[2]; step(1)
check(tonumber(parse(guns()[#guns()])[2])==tonumber(before)+1,"rearm does not count as firing")
check(#guns()>0 and not table.concat(logs,"\n"):find("gun stopped"),"no export errors")
LoGetPayloadInfo=function() error("boom") end
step(); check(table.concat(logs,"\n"):find("gun stopped") ~= nil,"gun error isolated")
local c=0 for _,s in ipairs(sent) do if s.p==49731 then c=c+1 end end
local before=c; step(); c=0 for _,s in ipairs(sent) do if s.p==49731 then c=c+1 end end
check(c==before+1,"camera continues after gun error")
-- TGP page detection. The fake displays use the list_indication layout of named elements.
local function pages() local p={} for _,s in ipairs(sent) do if s.p==49732 and s.m:sub(1,3)=="P1 " then p[#p+1]=parse(s.m) end end return p end
local function screenText(...) local t={"-----------------------------------------"}
  for _,w in ipairs({...}) do t[#t+1]="label"; t[#t+1]=w end return table.concat(t,"\n").."\n" end
local displays={}
list_indication=function(i) return displays[i] or "" end
local function settle() for i=1,15 do step() end return pages()[#pages()] end
local p=settle(); check(p[3]=="0" and p[4]=="-1","closed without a TGP page")
displays[4]=screenText("TAD","DSMS","MSG"); displays[6]=screenText("STBY","A-G","A-A","WHOT")
p=settle(); check(p[3]=="1" and p[4]=="6","opens on a TGP page with A-G")
displays[6]=screenText("STAT","TGP","MSG")
p=settle(); check(p[3]=="0","closes when the page changes")
displays[6]=screenText("A-G","CCD","NARO")
p=settle(); check(p[3]=="1","CCD also counts")
displays[6]=screenText("A-A","WHOT")
p=settle(); check(p[3]=="0","air-to-air does not open")
check(table.concat(logs,"\n"):find("page 6: ",1,true) and table.concat(logs,"\n"):find("tgp camera open (display 6)",1,true),"display text and decisions logged")
list_indication=function(i) if i==3 then error("bad display") end return displays[i] or "" end
displays[6]=screenText("A-G","WHOT")
p=settle(); check(p[3]=="1","one failing display does not stop detection")
list_indication=nil
p=settle(); check(p[3]=="0","no list_indication keeps the camera closed")
print("PASS")
