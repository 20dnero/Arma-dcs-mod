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
// The frame counter pairs each captured image with the frustum measured for that render.
// The narrow index strip lies in the overscan region removed by the compositor.
disableSerialization;
private _marks = [];
for "_i" from 0 to 7 do {
    private _mark = (findDisplay 46) ctrlCreate ["RscText",-1];
    _mark ctrlSetPosition [safeZoneX + (96+5*_i)*pixelW,safeZoneY,5*pixelW,5*pixelH];
    _mark ctrlSetBackgroundColor [0,0,0,1];
    _mark ctrlCommit 0;
    _marks pushBack _mark;
};
uiNamespace setVariable ["CB_marks",_marks];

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
    private _zoom = ((tan (_fov / 2)) * CB_scale * 1.09) max 0.02 min 8.4;
    if (abs (_zoom-CB_zoom)>0.0001) then {
        CB_camera camSetFov _zoom;
        CB_camera camCommit 0;
        CB_zoom = _zoom;
    };
    CB_camera setPosASL _p;
    CB_camera setVectorDirAndUp [_d,_u];
}];

// Measure the actual raster frustum. This also captures custom Arma profile aspect settings.
addMissionEventHandler ["Draw3D",{
    private _dir = vectorNormalized (screenToWorldDirection [0.5,0.5]);
    private _edge = vectorNormalized (screenToWorldDirection [0.5 + 0.49*safeZoneW,0.5]);
    private _top = vectorNormalized (screenToWorldDirection [0.5,0.5 - 0.49*safeZoneH]);
    private _right = vectorNormalized (_dir vectorCrossProduct _top);
    private _up = vectorNormalized (_right vectorCrossProduct _dir);
    private _tx = ((_edge vectorDotProduct _right) / ((_edge vectorDotProduct _dir) max 0.01)) / 0.98;
    private _ty = ((_top vectorDotProduct _up) / ((_top vectorDotProduct _dir) max 0.01)) / 0.98;
    CB_tag=(CB_tag+1) mod 64;
    {
        private _bit = if (_forEachIndex < 6) then {floor (CB_tag / (2 ^ _forEachIndex)) mod 2} else {7 - _forEachIndex};
        _x ctrlSetBackgroundColor [_bit,_bit,_bit,1];
    } forEach (uiNamespace getVariable ["CB_marks",[]]);
    private _data = [CB_tag,_tx,_ty] + _dir + _up + [CB_seq];
    "CanopyEye" callExtension ("A1 " + (_data joinString " "));
    if (diag_tickTime - CB_lastLog > 4) then {
        diag_log format ["CANOPY fps=%1 seq=%2 link_ms=%3 idle=%4 fov=%5 zoom=%6 tx=%7 ty=%8 pos=%9 dir=%10 up=%11",diag_fps,CB_seq,CB_age,diag_tickTime-CB_lastSample,CB_desired,CB_zoom,_tx,_ty,getPosASL CB_camera,_dir,_up];
        CB_lastLog=diag_tickTime;
    };
}];
addMissionEventHandler ["Ended",{
    CB_camera cameraEffect ["Terminate","Back"];
    camDestroy CB_camera;
    "CanopyEye" callExtension "close";
}];
