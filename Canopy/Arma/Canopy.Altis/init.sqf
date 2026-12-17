if (isMultiplayer || !hasInterface) exitWith {};
waitUntil { !isNull player && !isNull findDisplay 46 };
enableSaving [false,false];
player allowDamage false;
player hideObject true;
player enableSimulation false;
showCinemaBorder false;
showHUD false;
0 fadeSound 0;
0 fadeMusic 0;
setViewDistance 8500;
setObjectViewDistance [4700,80];
setTerrainGrid 12.5;
enableCamShake false;
private _ready = "CanopyEye" callExtension "ready";
diag_log format ["CANOPY start %1 resolution %2",_ready,getResolution];
if (_ready != "OK") exitWith {hint "Canopy camera unavailable. Check the extension and local port in the RPT log."};

CB_camera = "camera" camCreate [10500,14500,850];
CB_camera cameraEffect ["Internal","Back"];
CB_camera camSetFocus [-1,-1];
CB_camera camSetFov 0.72;
CB_camera camCommit 0;
CB_camera setPosASL [10500,14500,850];
CB_camera setVectorDirAndUp [[0.8498,0.4249,-0.3122],[0.2792,0.1396,0.9500]];
showCinemaBorder false;
CB_zoom = 0.72;
CB_scale = 1 / (getResolution select 7);
CB_seq = 0;
CB_age = 0;
CB_lastLog = -5;
CB_lastSample = -10;
CB_desired = 78;
CB_tag = 0;
// GAU-8 rounds. DCS sends each burst with its muzzle, gun line and aircraft velocity.
// The first class found in CfgAmmo is used. Gatling_30mm_HE_Plane_CAS_01_F is the A-164 Wipeout cannon round.
CB_gunAmmo = ["Gatling_30mm_HE_Plane_CAS_01_F","B_30mm_HE_Tracer_Red","B_30mm_HE"] select {isClass (configFile >> "CfgAmmo" >> _x)} param [0,""];
CB_gunSpeed = 1010;    // m/s muzzle velocity, about that of the PGU-13 and PGU-14 rounds
CB_gunStride = 1;      // Spawn every Nth round. Raise it if Arma frame rate drops while firing.
CB_gunMax = 40;        // Rounds spawned in one Arma frame at most
CB_gunFired = 0;
CB_gunSpawned = 0;
diag_log format ["CANOPY gun ammo=%1",CB_gunAmmo];
// The frame counter pairs each captured image with the frustum measured for that render.
// The narrow index strip lies in the overscan region removed by the compositor.
disableSerialization;
private _marks = [];
for "_i" from 0 to 9 do {
    private _mark = (findDisplay 46) ctrlCreate ["RscText",-1];
    _mark ctrlSetPosition [safeZoneX + (96+5*_i)*pixelW,safeZoneY,5*pixelW,5*pixelH];
    _mark ctrlSetBackgroundColor [0,0,0,1];
    _mark ctrlCommit 0;
    _marks pushBack _mark;
};
uiNamespace setVariable ["CB_marks",_marks];

CB_frame = 0;
CB_outP = [10500,14500,850];
CB_outD = [0.8498,0.4249,-0.3122];
CB_outU = [0.2792,0.1396,0.9500];
CB_outZoom = 0.72;
CB_reclaimAt = -10;
// Arma thermal for the TGP frames only: -1 off, 0 white hot, 1 black hot (setCamUseTI modes).
CB_ti = -1;
// If outside frames ever show thermal, Arma applies the change one frame late. Setting this
// discards the outside frame after each TGP frame, at the cost of outside frame rate.
CB_tiGuard = false;
CB_tiOff = -1;
addMissionEventHandler ["EachFrame",{
    private _packet = "CanopyEye" callExtension "eye";
    if (_packet == "[]" || _packet == "") exitWith {};
    private _sample = parseSimpleArray _packet;
    if (count _sample != 6) exitWith {};
    _sample params ["_seq","_p","_d","_u","_fov","_age"];
    CB_lastSample=diag_tickTime;
    CB_seq=_seq;
    CB_age=_age;
    CB_desired=_fov;
    // Extra margin for rotation correction during quick head movement.
    CB_outZoom = ((tan (_fov / 2)) * CB_scale * 1.09) max 0.02 min 8.4;
    CB_outP = _p;
    CB_outD = _d;
    CB_outU = _u;
}];

// One main render per tick. The independent camera rides along at the current
// position, but has its own world orientation, horizon and zoom.
CB_viewFrame = false;
CB_viewDir = [0,1,0];
CB_viewHold = [];
CB_viewToken = 0;
// Pick a stationary point once per stick release. Arma surface queries are
// limited to 5 km per segment. Stop at the water plane when over the sea.
CB_viewPick = {
    params ["_origin","_dir"];
    private _limit = 8500;
    private _sea = -1;
    if ((_dir select 2) < -0.0001) then {
        _sea = -(_origin select 2) / (_dir select 2);
        if (_sea > 0) then {_limit = _limit min _sea};
    };
    private _point = [];
    for "_offset" from 0 to _limit step 4400 do {
        private _a = _origin vectorAdd (_dir vectorMultiply _offset);
        private _b = _origin vectorAdd (_dir vectorMultiply ((_offset + 4400) min _limit));
        private _hits = lineIntersectsSurfaces [_a,_b,player,objNull,true,1,"VIEW","GEOM"];
        if !(_hits isEqualTo []) exitWith {_point = (_hits select 0) select 0};
    };
    if (_point isEqualTo [] && _sea > 0 && _sea <= 8500) then {
        _point = _origin vectorAdd (_dir vectorMultiply _sea);
    };
    _point
};
addMissionEventHandler ["EachFrame",{
    CB_frame = CB_frame + 1;
    CB_viewFrame = false;
    private _zoom = CB_outZoom;
    private _orientation = [CB_outD,CB_outU];
    if (CB_frame mod 4 == 0) then {
        private _raw = "CanopyEye" callExtension "view";
        if (_raw != "" && _raw != "[]") then {
            private _view = parseSimpleArray _raw;
            if (count _view >= 4) then {
                _view params ["_yaw","_pitch","_level","_token",["_image",2]];
                CB_viewFrame = true;
                CB_viewDir = [sin _yaw * cos _pitch,cos _yaw * cos _pitch,sin _pitch];
                if (_token != CB_viewToken) then {
                    CB_viewToken = _token;
                    CB_viewHold = if (_token > 0) then {[CB_outP,CB_viewDir] call CB_viewPick} else {[]};
                };
                if !(CB_viewHold isEqualTo []) then {
                    private _v = CB_viewHold vectorDiff CB_outP;
                    if (vectorMagnitude _v > 0.1) then {
                        CB_viewDir = vectorNormalized _v;
                        _yaw = (CB_viewDir select 0) atan2 (CB_viewDir select 1);
                        _pitch = asin ((CB_viewDir select 2) max -1 min 1);
                    };
                };
                _orientation = [CB_viewDir,[-sin _yaw * sin _pitch,-cos _yaw * sin _pitch,cos _pitch]];
                _zoom = 0.36 / _level;
                private _wanted = [-1,_image] select (_image < 2);
                if (_wanted != CB_ti) then {
                    if (_wanted < 0) then {false setCamUseTI 0} else {true setCamUseTI _wanted};
                    CB_ti = _wanted;
                };
            };
        };
    };
    // The outside view is never thermal.
    if (!CB_viewFrame && CB_ti >= 0) then {false setCamUseTI 0; CB_ti = -1; CB_tiOff = CB_frame};
    CB_camera setPosASL CB_outP;
    CB_camera setVectorDirAndUp _orientation;
    if (abs (_zoom - CB_zoom) > 0.000001) then {
        CB_camera camSetFov _zoom;
        CB_camera camCommit 0;
        CB_zoom = _zoom;
    };
}];

// Cannon. Kept apart from the camera handler so a missing camera sample never drops rounds.
if (CB_gunAmmo != "") then {
    addMissionEventHandler ["EachFrame",{
        private _packet = "CanopyEye" callExtension "gun";
        if (_packet == "[]" || _packet == "") exitWith {};
        private _spawned = 0;
        {
            _x params ["_n","_m","_b","_v","_age","_span"];
            for "_k" from 0 to (_n - 1) do {
                CB_gunFired = CB_gunFired + 1;
                if (CB_gunFired mod CB_gunStride == 0 && _spawned < CB_gunMax) then {
                    // Rounds left the muzzle evenly across the span, oldest first.
                    // Each is placed where it would be now, starting from the muzzle at its own firing time.
                    private _flight = _age + _span * (_n - 1 - _k) / _n;
                    private _vel = _v vectorAdd (_b vectorMultiply CB_gunSpeed);
                    private _pos = (_m vectorAdd (_b vectorMultiply (CB_gunSpeed * _flight))) vectorAdd (_v vectorMultiply _age);
                    _pos set [2, (_pos select 2) - 4.905 * _flight * _flight];
                    _vel set [2, (_vel select 2) - 9.81 * _flight];
                    private _round = createVehicle [CB_gunAmmo, [0,0,1000], [], 0, "CAN_COLLIDE"];
                    _round setPosASL _pos;
                    _round setVectorDir _vel;
                    _round setVelocity _vel;
                    _spawned = _spawned + 1;
                };
            };
        } forEach (parseSimpleArray _packet);
        CB_gunSpawned = CB_gunSpawned + _spawned;
    }];
};

// Measure the actual raster frustum. This also captures custom Arma profile aspect settings.
addMissionEventHandler ["Draw3D",{
    private _dir = vectorNormalized (screenToWorldDirection [0.5,0.5]);
    private _edge = vectorNormalized (screenToWorldDirection [0.5 + 0.49*safeZoneW,0.5]);
    private _top = vectorNormalized (screenToWorldDirection [0.5,0.5 - 0.49*safeZoneH]);
    private _right = vectorNormalized (_dir vectorCrossProduct _top);
    private _up = vectorNormalized (_right vectorCrossProduct _dir);
    private _tx = ((_edge vectorDotProduct _right) / ((_edge vectorDotProduct _dir) max 0.01)) / 0.98;
    private _ty = ((_top vectorDotProduct _up) / ((_top vectorDotProduct _dir) max 0.01)) / 0.98;
    // Watchdog: the rendered view must be the Canopy camera. Reclaim it if anything took it.
    if ((_dir vectorDotProduct (vectorDir CB_camera)) < 0.98 && diag_tickTime - CB_reclaimAt > 1) then {
        CB_reclaimAt = diag_tickTime;
        CB_camera cameraEffect ["Internal","Back"];
        showCinemaBorder false;
        diag_log format ["CANOPY main view reclaimed: rendered %1, camera %2",_dir,vectorDir CB_camera];
    };
    // Mark only renders pointing in the requested direction.
    private _expected = [CB_outD,CB_viewDir] select CB_viewFrame;
    private _valid = (_dir vectorDotProduct _expected) > 0.999;
    if (CB_tiGuard && !CB_viewFrame && CB_frame == CB_tiOff) then {_valid = false};
    if (_valid && CB_viewFrame) then {
        private _held = [1,0] select (CB_viewHold isEqualTo []);
        // For the TGP page: slant range, height above sea level and grid of the held point.
        private _point = if (CB_viewHold isEqualTo []) then {[-1,0,0,0]} else {
            [CB_outP vectorDistance CB_viewHold, CB_viewHold select 2, CB_viewHold select 0, CB_viewHold select 1]
        };
        "CanopyEye" callExtension ("R3 " + (([CB_viewToken] + _dir + [_held] + _point) joinString " "));
    };
    if (_valid && !CB_viewFrame) then {CB_tag=(CB_tag+1) mod 64};
    {
        private _bit = if (_forEachIndex < 6) then {floor (CB_tag / (2 ^ _forEachIndex)) mod 2} else {
            [0,1] select ((_forEachIndex == 6 && _valid) || (_forEachIndex == 9 && CB_viewFrame))
        };
        _x ctrlSetBackgroundColor [_bit,_bit,_bit,1];
    } forEach (uiNamespace getVariable ["CB_marks",[]]);
    if (_valid && !CB_viewFrame) then {
        private _data = [CB_tag,_tx,_ty] + _dir + _up + [CB_seq];
        "CanopyEye" callExtension ("A1 " + (_data joinString " "));
    };
    if (diag_tickTime - CB_lastLog > 4) then {
        diag_log format ["CANOPY fps=%1 seq=%2 link_ms=%3 idle=%4 fov=%5 zoom=%6 tx=%7 ty=%8 pos=%9 dir=%10 up=%11 gun_fired=%12 gun_spawned=%13 view_frame=%14",diag_fps,CB_seq,CB_age,diag_tickTime-CB_lastSample,CB_desired,CB_zoom,_tx,_ty,getPosASL CB_camera,_dir,_up,CB_gunFired,CB_gunSpawned,CB_viewFrame];
        CB_lastLog=diag_tickTime;
    };
}];
addMissionEventHandler ["Ended",{
    CB_camera cameraEffect ["Terminate","Back"];
    camDestroy CB_camera;
    "CanopyEye" callExtension "close";
}];
