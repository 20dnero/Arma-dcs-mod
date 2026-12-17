# Flight test and implementation notes

## Live results on this PC

The native A-10C II loaded in a custom DCS single-player air start. Arma 3 2.22 loaded a separate local Altis scenario. The pilot confirmed that the combined view, looking left and right, and zooming worked. The DCS log listed TrackIR input, a Warthog throttle and an X-56 stick. Device enumeration alone does not confirm Beam tracking.

Both flights used an RTX 4090, i9-14900KF and approximately 64 GB RAM. The two games and the external Direct3D compositor ran together.

### Borderless 3440 × 1440

The launcher started the A-10C II with the revised mask. The pilot confirmed that the wings, canopy edges, borderless display and Beam tracking worked. The compositor recorded a 3440 × 1440 DCS client at the display origin. The Altis camera rendered at 2580 × 1080 and received the live DCS camera through large changes in look direction. A 109.47° horizontal field of view in DCS produced a measured horizontal projection tangent of 1.5414 in Arma, including the 9% extra margin. Both original DCS shader files matched the stock SHA-256 hashes when checked during flight. The temporary Altis mission was absent after shutdown.

| Measurement | [Five active intervals](ultrawide.csv) |
| --- | --- |
| Average submitted composite rate | 60.0 FPS |
| Average new Arma images captured | 56.4 FPS |
| Median frame gap in each interval | 16.7 ms |
| Range of 95th-percentile frame gaps | 17.2–17.6 ms |

These results cover about ten seconds of unpaused flight across two runs within one session. Each two-second interval had 120 valid camera samples and zero invalid samples. The gaps in the CSV reflect pauses or incomplete intervals. This is a short performance check. No diagnostic images were saved for this session.

### Original 1600 × 900 window

A display check sampled 55 points in the active game window and detected no solid pink or black samples. The pilot still saw a thin pink fringe at canopy edges. The [windowed test frame](../Windowed%20flight.png) shows the earlier mask and was captured from the actual composite.

| Measurement | Result |
| --- | --- |
| Average submitted composite rate | 58.76 FPS |
| Average new Arma images captured | 55.97 FPS |
| Range of composite rates over approximately 2-second samples | 47.4–60.0 FPS |
| Average of each interval's median frame gap | 16.68 ms |
| Average of each interval's 95th-percentile gap | 18.82 ms |
| Worst interval's 95th-percentile gap | 50.1 ms |
| Horizontal FOVs observed | 61.28°, 92.92°, 100.84° |
| Time from camera export timestamp to Arma extension read | Mean 7.71 ms over 128 active spot samples |

The [timing data](timing.csv) covers 148 intervals, about five minutes, with a visible overlay, at least 90 decoded camera samples per interval and zero invalid samples in each selected interval. Menu transitions, pauses and incomplete intervals are excluded. The rate counts submitted images. The camera read time excludes simulation, graphics queues, capture and display latency. It is not a motion-to-photon measurement.

## Tested separately

- The revised launcher staged 1600 × 900 and 3440 × 1440 configurations in temporary directories. It restored both source files byte-for-byte, preserved simulated third-party changes, protected an unrelated mission and generated the same Arma scenario hash as the live flight.
- The x64 extension passed 40 local transport, parsing, stale packet, ordering, zoom and projection checks.
- The cannon additions are described under [GAU-8 cannon](#gau-8-cannon).
- Direct3D 11 WARP ran the revised shader inserts inside a controlled test shader, then ran the shipping compositor. The tests covered separate cockpit and aircraft-model surfaces, the sky and water replacement, green HUD emissions, frame selection, 5° of rotation and a twofold change of the projection tangent.
- A further 1,024 synthetic edge samples tested residual color on four neutral cockpit tones at different levels of subpixel coverage. The graphics check passed. This test cannot establish visibility of every aircraft surface or the operation of the separate F2 view.

## How it works

DCS loads an isolated `-w DCS.Canopy` profile. The launcher builds its own mission and uses the normal Steam launch path. The DCS installation's `Scripts/Export.lua` documents the camera orientation and position. Its camera request returned no usable FOV in this build. A nine-pixel shader strip instead encodes forward and up vectors and the projection tangents. The compositor reads those directly on the GPU and feeds zoom back through a tiny asynchronous staging buffer. The full scene remains in GPU memory except for explicit diagnostic captures.

The Lua export sends the final eye, including translation and rotation, to loopback ports 49731 and 49732. DCS north/up/east coordinates are reordered to Arma east/north/up at a fixed origin. The [Arma extension API](https://community.bistudio.com/wiki/callExtension) returns the freshest validated numeric sample. An EachFrame handler calls setPosASL and setVectorDirAndUp. The [camera zoom command](https://community.bistudio.com/wiki/camSetFov) uses the measured profile scale from [getResolution](https://community.bistudio.com/wiki/getResolution). The Arma camera renders a 9% extra projection margin. A frame mark associates each captured image with its measured camera on loopback port 49733. The shader corrects orientation and projection against the current DCS image. Very fast rotations can exceed the margin. Spatial motion still depends on a fresh Arma render.

The compositor uses [Windows Graphics Capture for individual windows](https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow), a D3D11 shader and an owned click-through display. The first presentation path could produce a valid image in memory while the monitor still showed pink. The working version uses an owned layered window and a blit presentation path. No executable injection, driver, network service, security exception or integrity workaround is used.

## GAU-8 cannon

DCS fires the gun. Arma only reproduces the rounds. `Export.lua` reads the A-10C II cannon counter from `LoGetPayloadInfo().Cannon.shells` each frame. Rounds are counted only when DCS actually fires them, so master arm, gun arming, spin-up and an empty drum behave as in DCS. A rearm raises the counter and spawns nothing. **DCS unlimited ammunition stops the counter and therefore the Arma rounds.**

While the total changes, and for three frames afterwards, the export sends `G1 total time muzzle(3) gunline(3) velocity(3)` in the Arma frame to loopback port 49734. An idle packet follows every second. Because the total is cumulative, a lost or repeated datagram cannot duplicate rounds. The extension's `gun` command turns new totals into bursts. It ignores old, reordered or restarted totals and consumes packets older than 0.35 s without spawning them. It returns only as many bursts as fit Arma's reply buffer and keeps the rest for the next frame.

A separate EachFrame handler in `init.sqf` creates one Arma round per DCS round. It uses the first available class of `Gatling_30mm_HE_Plane_CAS_01_F`, `B_30mm_HE_Tracer_Red` and `B_30mm_HE`. Each round starts with the aircraft velocity plus 1,010 m/s along the gun line. Rounds within one DCS frame are spread evenly over that frame and advanced for the link delay, so a burst forms a stream instead of clumps. Arma then handles flight, impacts and damage. At most 40 rounds are created in one Arma frame. `CB_gunStride` can thin the stream.

The gun line uses the aircraft attitude, not the pilot's eye. `LoGetSelfData` gives heading, pitch and bank. The first flight showed that this heading is already map grid, so no convergence is added (`GUN.heading = "grid"`). The bank sign was confirmed. The muzzle offset and 2° gun depression are still estimates at the top of `Export.lua`.

Checks performed without the simulators:

- 66 new extension checks cover packet validation, baselines, repeats, reordering, restarts, stale packets, live loopback bursts, reply-buffer limits and isolation from the camera port. The whole suite passed on Linux through a small Winsock shim. The MinGW Windows build compiled cleanly. MSVC and Wine were not available.
- `src/export_test.lua` runs `Export.lua` against a fake DCS API. It checks the counter, repeats, rearm, convergence, depression, bank direction, muzzle offset, axis mapping and that a gun error never stops the camera export.

### First live gun test

1. Rebuild with `Build.cmd`. The included `CanopyEye_x64.dll` predates the gun and ignores it safely.
2. Fly level, then bank both ways. The DCS log should show `gun cal` lines. With `GUN.heading = "true"`, `grid` should match `track` within the sideslip. If `heading` matches `track` better, set `GUN.heading = "grid"`. A positive `bank_turn_evidence` confirms the bank sign. If it grows negative, set `GUN.bankSign = -1`.
3. Fire short bursts. The Arma RPT should report `CANOPY gun ammo=` with a class name and rising `gun_fired` and `gun_spawned`. Note whether the DCS log shows `gun probe` positions. If it does, a later version can fit the muzzle and gun line to DCS's own rounds.
4. Strafe a distinct Altis object at 1,000 to 1,500 m with the CCIP gun cross on it. Rounds high or low point to depression or ballistics. A constant left or right error points to heading. An error that changes with bank points to the bank sign. Adjust `GUN` in `Export.lua`, or `CB_gunSpeed` in `init.sqf`. Both are read again when a flight starts.

### Result of the first live gun test (2026-12-17)

Arma rounds landed left of the DCS impacts. In level flight the `gun cal` lines showed `heading` matching `track` (for example 63.77 vs 63.62 and 58.12 vs 58.12) while `grid` was 4.3° lower. Two logged DCS GAU-8 shells lay on a 64.6° grid line, matching the heading. `LoGetSelfData` heading is therefore already map grid, and `GUN.heading` is now `"grid"`. `bank_turn_evidence` reached +89, confirming `bankSign = 1`. Height error was not reported and depression is unchanged.

Arma's 30 mm ballistics are not DCS's. The cross may disagree at long range even with correct geometry. DCS rounds still hit only the DCS world. The Arma rounds come from no Arma unit, so AI will not know who fired.

## Independent camera checks

The 2026-12-17 04:05 flight recorded both controllers, nose follow, manual takeover, wide and narrow modes and stationary holds including at 8x. The compositor reported about 60 output frames/s with roughly 15 camera frames/s during this portion of the flight. The graphics harness checked the center diamond, edge arrow and hiding the cue when the page is closed.

The revised view starts with the native right MFCD visible. Ctrl + Alt + F8 toggles it. Ctrl + Shift + F8 is the fallback. Ctrl + Alt + F7 cycles zoom. Ctrl + Alt + F6 changes image mode. A green ON means the Warthog is readable. Amber OFF means the input is disconnected. A disconnected controller leaves the view stationary and retries automatically.

Before manual input, check the view follows the nose in turns. DMS forward and aft step zoom, China Hat forward toggles wide/narrow and aft restores nose follow. After a pan, an 80 ms centered interval requests a stationary hold. Verify LCK over terrain and no LCK when slewing into empty sky. R3 returns only direction, release token and hold status to the display. A diamond marks the center direction, changing to an arrow near the edge of the forward field. The view direction uses the throttle directly. It travels with the current camera position, so leaning can translate the viewpoint slightly. Turning the head does not steer it. A dropped control stream expires in 350 ms. Arma dedicates every fourth frame to the panel while active. The GPU discards invalid frames and keeps each good view until the next one arrives.

The local controller diagnostic (Canopy\bin\Canopy.exe --check-camera) detected JOY_X and JOY_Y at rest on the Warthog and detected the X-56 stick. CheckGraphics covers the deadzone, response curve, pan, zoom speed, image modes and GPU routing. Check.exe exercises view messages, timeout and isolation. Launcher self-tests passed both resolutions and the changed-file guard.

For a flight check, hold the stick centered, look around, then pan in each direction. Verify the picture stays inside the right bezel as you lean, turn and zoom, zoom changes only the panel and closing the panel returns all frames to the outside view. Check camera.log for glass=1 (valid cockpit transform), live panel, controller and observer frame status and errors.log for shortcut conflicts.

## Camera follows the TGP page (not yet flown)

The camera no longer needs a key. Five times a second `Export.lua` reads the text of every cockpit display through `list_indication`. A display counts as the TGP page in A-G when its text has `A-G` and one of `WHOT`, `BHOT` or `CCD`. The export sends `P1 time shown display` to the compositor, which opens the camera when the page appears and closes it when it goes. Ctrl + Alt + F8 still works and overrides the page until the page state changes. If the export stops reporting for a second, only the keyboard controls the camera.

These tokens are a guess at the A-10C II TGP page and need a flight to confirm. The DCS log records each display's text as `page <n>: ...` whenever it changes, and each decision as `tgp camera open (display n)` or `closed`. `camera.log` adds `tgp=state/display`. To check:

1. Fly with the right MFCD on another page, then select TGP and command A-G. The camera should open.
2. Switch to STBY, A-A, another page and back. The camera should close each time and reopen in A-G.
3. Show TGP on the left MFCD. Today that also opens the camera on the right glass. Once the log shows the right MFCD's number, set `PAGE.index` so only it counts.
4. If the camera opens in STBY or A-A, the page lists every mode label at once. Send the `page` lines and the match rule will be tightened.

Checks without the simulators: `export_test.lua` covers opening, closing, CCD, A-A, logging, a failing display and a missing `list_indication`. Check.exe has six new P1 parser checks. `bridge.cpp` was not compiled here because the container has no C++/WinRT headers. Build.cmd compiles it.

## Canopy TGP page (not yet flown)

The right MFCD camera now shows Canopy's own TGP page instead of the earlier corner labels. `src/pages.h` draws it in portable C++ into a 512 × 512 premultiplied image. Every symbol has a dark outline so it reads on any video. The compositor redraws and uploads it only when something visible changes, with heading and pod angles rounded to 0.5° and range to 0.1 NM. `blend.hlsl` lays it over the camera video.

- OSB row: STBY, A-G (boxed), A-A and the image mode across the top; STAT, DSMS, TGP (boxed), TAD and MSG along the bottom; FOCUS and GAIN on the left; WIDE or NARO and the zoom on the right. These are labels only. Clicks still reach the DCS page underneath.
- Centre crosshair with an open centre. AREA brackets and the AREA label while Arma holds a surface point, INR otherwise.
- North arrow relative to the camera direction, and a pod position box showing the camera's azimuth (±180°) and elevation (+30° to −90°) relative to the nose.
- Held point: slant range in NM, Arma grid in metres (E/N) and height in feet. Arma adds these four numbers to R3.
- HOTAS OFF in amber when the throttle cannot be read.

WHOT and BHOT are now Arma's own thermal imaging, so people, running engines and recently fired weapons glow as Arma models them. The compositor adds the image mode to V3 (`0` WHOT, `1` BHOT, `2` CCD), the extension passes it on, and `init.sqf` switches `setCamUseTI` on for TGP frames only and off again before the next outside frame. CCD is black-and-white visible light. The compositor no longer inverts anything.

Unverified until flown: whether Arma applies `setCamUseTI` to the frame it is set in. If the canopy view flickers in thermal about 15 times a second while the panel is open, it applies a frame late. Set `CB_tiGuard = true` in `init.sqf`. Each outside frame that follows a TGP frame is then discarded, leaving about half of Arma's frames for the outside view while the panel is open. Also note the Arma frame rate with the panel open, since thermal rendering may cost more.

Checks without the simulators: Check.exe adds R3 parsing with and without the point, the text formats, every page character, the crosshair, outline, brackets, warning, texture packing and the pod box (226 checks in total). The shader compiles with Microsoft's dxc for Linux. `render_test.cpp` is unchanged and leaves the page texture unbound, which draws nothing. `bridge.cpp` and `capture.h` could not be compiled here.

## Rendering and performance

Setting `graphics.cockpitOnly=true` was confirmed in the log but still produced DCS sky and ocean. The first attempted stencil key removed the entire cockpit at tone mapping. The working material mask is therefore applied earlier, during deferred composition. The revised version retains both the model and cockpit material classes and uses a blue key with edge suppression. Selecting the original mask uses the exact earlier shader inserts and compositor shader.

The early return skips exterior deferred shading. It cannot prevent terrain loading, geometry submission or every environment pass. The test profile also lowers visibility, preload, terrain textures, water and vegetation, disables several costly post-processes and mirrors, and caps DCS at 80 FPS. The full-screen profile targets native cockpit resolution with a 2580 × 1080 Altis source on this 3440 × 1440 monitor. No isolated CPU or VRAM savings are claimed.

The only stock files changed temporarily are `Bazar/shaders/deferred/Compose.fx` and `Tonemap.fx`. Backups and hashes live under `Saved Games/DCS.Canopy/CanopyBackup`. The launcher restores both after loading and checks the hashes again. The single temporary Arma mission is `Missions/Canopy.Altis.pbo`. The extension and test profile live under the isolated profile. [Arma startup parameters](https://community.bistudio.com/wiki/Arma_3%3A_Startup_Parameters) supply the scenario, window, background simulation and profile paths.

## Rebuild

The source, Lua, SQF, configuration templates and shader inserts are included. Close the launcher and all test programs before rebuilding. Run `Build.cmd` inside this folder with Visual Studio 2022 C++ desktop tools, the Windows 10/11 SDK with C++/WinRT and the Windows .NET Framework compiler installed. Run `bin\Check.exe` for the isolated loopback tests and `bin\CheckGraphics.exe` for the off-screen rendering tests. The launcher accepts `--selftest <new-fixture-directory> <report-file>` for a local staging and recovery check. No installation scripts or execution-policy changes are required.
