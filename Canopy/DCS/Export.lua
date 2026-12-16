-- Installed only into the isolated Canopy profile. Output only, numeric camera data.
local udp, count, failed, last, clock
local function report(text)
    if log then log.write("Canopy", log.INFO, text) end
end
function LuaExportStart()
    count, failed, last = 0, false, -1
    package.path = package.path .. ";.\\LuaSocket\\?.lua"
    package.cpath = package.cpath .. ";.\\LuaSocket\\?.dll"
    local socket = require("socket")
    clock = socket.gettime
    udp = assert(socket.udp())
    udp:settimeout(0)
    report("export ready")
end
local function sample()
    local req = LoCreateCameraRequest and LoCreateCameraRequest()
    local view = LoGetCameraPosition()
    if not view or not view.p then return end
    local fov = req and req.fov or -1
    local now = clock()
    if now - last > 5 then
        report(string.format("frame %d %s FOV %.3f eye %.3f %.3f %.3f dir %.4f %.4f %.4f up %.4f %.4f %.4f",
            count,tostring(req and req.name),fov,view.p.x,view.p.y,view.p.z,view.x.x,view.x.y,view.x.z,view.y.x,view.y.y,view.y.z))
        last = now
    end
    if fov <= 0 or fov >= 179 then fov = 78 end
    -- DCS north/up/east -> Arma east/north/up. Both positioning origins at sea level.
    local p, d, u = view.p,view.x,view.y
    count = count + 1
    local msg = string.format("C1 %d %.6f %.3f %.3f %.3f %.7f %.7f %.7f %.7f %.7f %.7f %.4f",
        count, now, 10500+(p.z-430000), 14500+(p.x+300000), p.y,
        d.z,d.x,d.y, u.z,u.x,u.y, fov)
    udp:sendto(msg,"127.0.0.1",49731)
    udp:sendto(msg,"127.0.0.1",49732)
end
function LuaExportAfterNextFrame()
    if not udp or failed then return end
    local ok,err = pcall(sample)
    if not ok then failed = true; report(tostring(err)) end
end
function LuaExportStop()
    if udp then udp:close(); udp=nil end
    report("stopped")
end
