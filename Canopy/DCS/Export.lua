-- Installed only into the isolated Canopy profile. Output only, numeric camera and gun data.
local udp, count, failed, last, clock
local function report(text)
    if log then log.write("Canopy", log.INFO, text) end
end

-- GAU-8 geometry and conventions. These are first estimates that still need an in-game check.
-- Change them here, then compare the Arma impacts with the DCS gun cross.
local GUN = {
    port = 49734,
    muzzle = {7.0, -0.6, 0.0},  -- muzzle from the LoGetSelfData origin, body metres forward, up, right
    depression = 2.0,           -- degrees the gun line points below the body forward axis
    heading = "grid",           -- "grid": LoGetSelfData heading is already map grid (confirmed in flight 2026-12-17:
                                -- heading matched track, the corrected value was 4.3 deg left and so were the rounds).
                                -- "true" would treat it as true north and add the local convergence.
    bankSign = 1,               -- 1 if a positive bank means the right wing is down (confirmed in flight)
    repeats = 3,                -- extra frames that repeat a changed total, in case a datagram is lost
    heartbeat = 1.0,            -- seconds between idle packets so Arma knows the current total
}
local gun = {}
local page = {}

function LuaExportStart()
    count, failed, last = 0, false, -1
    page = {at = -10, shown = 0, match = -1, text = {}, dumped = 0, error = false}
    gun = {fired = 0, shells = nil, repeatLeft = 0, sent = -10, conv = 0, convAt = -10,
        lastLog = -10, probeAt = -10, missing = false, error = false, track = nil, evidence = 0}
    package.path = package.path .. ";.\\LuaSocket\\?.lua"
    package.cpath = package.cpath .. ";.\\LuaSocket\\?.dll"
    local socket = require("socket")
    clock = socket.gettime
    udp = assert(socket.udp())
    udp:settimeout(0)
    report("export ready")
end

-- DCS north/up/east -> Arma east/north/up. Both positioning origins at sea level.
local function armaPoint(p)
    return 10500+(p.z-430000), 14500+(p.x+300000), p.y
end

local glass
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
    local p, d, u = view.p,view.x,view.y
    count = count + 1
    local msg = string.format("C1 %d %.6f %.3f %.3f %.3f %.7f %.7f %.7f %.7f %.7f %.7f %.4f",
        count, now, 10500+(p.z-430000), 14500+(p.x+300000), p.y,
        d.z,d.x,d.y, u.z,u.x,u.y, fov)
    udp:sendto(msg,"127.0.0.1",49731)
    -- Only the local compositor needs the cockpit transform. Keep Arma's C1 unchanged.
    local ok, extra = pcall(glass, p)
    udp:sendto(ok and extra and (msg .. "|" .. extra) or msg,"127.0.0.1",49732)
end

local function wrap(a)
    while a > math.pi do a = a - 2*math.pi end
    while a < -math.pi do a = a + 2*math.pi end
    return a
end

-- Angle from map grid north to true north, clockwise positive, at the aircraft.
local function convergence(pos)
    local geo = LoLoCoordinatesToGeoCoordinates(pos.x, pos.z)
    local lat = geo.latitude or geo.Lat or geo.lat
    local lon = geo.longitude or geo.Long or geo.lon
    local a = LoGeoCoordinatesToLoCoordinates(lon, lat)
    local b = LoGeoCoordinatesToLoCoordinates(lon, lat + 0.01)
    return math.atan2(b.z - a.z, b.x - a.x)
end

-- Body axes in DCS north/up/east from grid heading, pitch and bank.
local function bodyAxes(h, p, b)
    local ch, sh, cp, sp, cb, sb = math.cos(h), math.sin(h), math.cos(p), math.sin(p), math.cos(b), math.sin(b)
    -- Aerospace north/east/down rotation, then down is negated to give up.
    local f = {x = cp*ch, y = sp, z = cp*sh}
    local r = {x = sb*sp*ch - cb*sh, y = -sb*cp, z = sb*sp*sh + cb*ch}
    local u = {x = -(cb*sp*ch + sb*sh), y = cb*cp, z = -(cb*sp*sh - sb*ch)}
    return f, r, u
end

-- A-10C II cockpit origin from Views.lua. The three offsets below are the
-- head translation from that origin, in forward/right/up metres.
glass = function(eye)
    local a = LoGetSelfData()
    if not a or not a.Position then return end
    local f,r,u = bodyAxes(a.Heading,a.Pitch,a.Bank)
    local x,y,z = eye.x-a.Position.x, eye.y-a.Position.y, eye.z-a.Position.z
    local function dot(b) return x*b.x + y*b.y + z*b.z end
    return string.format("D2 %.6f %.6f %.6f %.7f %.7f %.7f %.7f %.7f %.7f",
        dot(f)-4.300,dot(r),dot(u)-1.282,r.z,r.x,r.y,u.z,u.x,u.y)
end

-- Calibration evidence for the in-game check, written to the DCS log every five seconds.
local function calibrate(now, self, vel, gridHeading, conv)
    local speed = math.sqrt(vel.x*vel.x + vel.z*vel.z)
    if speed < 40 then gun.track = nil; return end
    local track = math.atan2(vel.z, vel.x)
    if gun.track then
        local rate = wrap(track - gun.track.value) / math.max(now - gun.track.at, 1e-3)
        if math.abs(self.Bank) > 0.25 and math.abs(rate) > 0.02 then
            gun.evidence = gun.evidence + (self.Bank * rate > 0 and 1 or -1)
        end
    end
    gun.track = {value = track, at = now}
    if now - gun.lastLog < 5 then return end
    gun.lastLog = now
    local slip = LoGetAngleOfSideSlip and LoGetAngleOfSideSlip() or 0
    report(string.format("gun cal fired %d track %.2f heading %.2f grid %.2f conv %.2f slip %.2f pitch %.2f bank %.2f bank_turn_evidence %d",
        gun.fired, math.deg(track), math.deg(self.Heading), math.deg(gridHeading), math.deg(conv),
        math.deg(slip), math.deg(self.Pitch), math.deg(self.Bank), gun.evidence))
end

-- Log the first DCS shells in flight so the Arma trajectory can be compared later.
local function probe(now, firing)
    if not firing or now - gun.probeAt < 3 or not LoGetWorldObjects then return end
    gun.probeAt = now
    local ok, objects = pcall(LoGetWorldObjects, "ballistic")
    if not ok or type(objects) ~= "table" then
        report("gun probe unavailable " .. tostring(objects)); return
    end
    local n, shown = 0, 0
    for id, o in pairs(objects) do
        n = n + 1
        if shown < 2 and o.Position then
            shown = shown + 1
            report(string.format("gun probe %s %s pos %.1f %.1f %.1f", tostring(id), tostring(o.Name),
                o.Position.x, o.Position.y, o.Position.z))
        end
    end
    report("gun probe ballistic objects " .. n)
end

local function gunSample()
    local info = LoGetPayloadInfo and LoGetPayloadInfo()
    local shells = info and info.Cannon and info.Cannon.shells
    if type(shells) ~= "number" then
        if not gun.missing then report("gun counter unavailable"); gun.missing = true end
        return
    end
    local now = clock()
    local firing = false
    if gun.shells and shells < gun.shells then
        gun.fired = gun.fired + (gun.shells - shells)
        gun.repeatLeft = GUN.repeats + 1
        firing = true
    end
    gun.shells = shells -- A rearm raises the counter without firing.
    if gun.repeatLeft <= 0 and now - gun.sent < GUN.heartbeat then return end
    local self, vel = LoGetSelfData(), LoGetVectorVelocity()
    if not self or not self.Position or not vel then return end
    local conv = 0
    if GUN.heading == "true" then
        if now - gun.convAt > 2 then gun.conv, gun.convAt = convergence(self.Position), now end
        conv = gun.conv
    end
    local heading = self.Heading + conv
    calibrate(now, self, vel, heading, conv)
    probe(now, firing)
    local f, r, u = bodyAxes(heading, self.Pitch, GUN.bankSign * self.Bank)
    local m, pos = GUN.muzzle, self.Position
    local muzzle = {x = pos.x + f.x*m[1] + u.x*m[2] + r.x*m[3],
                    y = pos.y + f.y*m[1] + u.y*m[2] + r.y*m[3],
                    z = pos.z + f.z*m[1] + u.z*m[2] + r.z*m[3]}
    local dep = math.rad(GUN.depression)
    local bore = {x = f.x*math.cos(dep) - u.x*math.sin(dep),
                  y = f.y*math.cos(dep) - u.y*math.sin(dep),
                  z = f.z*math.cos(dep) - u.z*math.sin(dep)}
    local mx, my, mz = armaPoint(muzzle)
    udp:sendto(string.format("G1 %d %.6f %.3f %.3f %.3f %.7f %.7f %.7f %.3f %.3f %.3f",
        gun.fired, now, mx, my, mz, bore.z, bore.x, bore.y, vel.z, vel.x, vel.y), "127.0.0.1", GUN.port)
    gun.sent = now
    gun.repeatLeft = gun.repeatLeft - 1
end

-- Opens the right MFCD camera when a cockpit display shows the TGP page in A-G.
-- DCS exposes each display's text through list_indication. The tokens below are a first
-- guess at the A-10C II TGP page. Every change of display text is written to the DCS log
-- as "page <n>", so one flight shows the real text and the right MFCD's number.
local PAGE = {
    port = 49732,
    every = 0.2,               -- seconds between checks
    index = nil,               -- list_indication number of the right MFCD once known; nil checks every display
    last = 24,                 -- highest display number searched
    need = {"A-G"},            -- every one of these must appear
    any = {"WHOT", "BHOT", "CCD"}, -- and at least one of these
    dumps = 300,               -- display texts logged per flight at most
}

local function words(text)
    local set = {}
    for line in text:gmatch("[^\n]+") do
        local trimmed = line:match("^%s*(.-)%s*$")
        if trimmed ~= "" then set[trimmed] = true end
        for w in line:gmatch("%S+") do set[w] = true end
    end
    return set
end

local function isTargetingPod(set)
    for _, w in ipairs(PAGE.need) do if not set[w] then return false end end
    for _, w in ipairs(PAGE.any) do if set[w] then return true end end
    return false
end

local function pageSample()
    local now = clock()
    if now - page.at < PAGE.every then return end
    page.at = now
    local shown, match = 0, -1
    if list_indication then
        local first, final = PAGE.index or 0, PAGE.index or PAGE.last
        for i = first, final do
            local ok, text = pcall(list_indication, i)
            text = ok and type(text) == "string" and text or ""
            if text ~= page.text[i] then
                page.text[i] = text
                if page.dumped < PAGE.dumps and text ~= "" then
                    page.dumped = page.dumped + 1
                    report("page " .. i .. ": " .. text:gsub("%s*\n%s*", " | "):sub(1, 900))
                end
            end
            if text ~= "" and shown == 0 and isTargetingPod(words(text)) then shown, match = 1, i end
        end
    end
    if shown ~= page.shown or match ~= page.match then
        report(string.format("tgp camera %s (display %d)", shown == 1 and "open" or "closed", match))
        page.shown, page.match = shown, match
    end
    udp:sendto(string.format("P1 %.6f %d %d", now, shown, match), "127.0.0.1", PAGE.port)
end

function LuaExportAfterNextFrame()
    if not udp or failed then return end
    local ok,err = pcall(sample)
    if not ok then failed = true; report(tostring(err)) end
    -- Page detection is independent too. Without it the keyboard toggle still works.
    if not page.error then
        ok,err = pcall(pageSample)
        if not ok then page.error = true; report("page detection stopped " .. tostring(err)) end
    end
    -- The gun is independent: an error here never stops the camera.
    if not gun.error then
        ok,err = pcall(gunSample)
        if not ok then gun.error = true; report("gun stopped " .. tostring(err)) end
    end
end
function LuaExportStop()
    if udp then udp:close(); udp=nil end
    report("stopped")
end
