# Canopy | Flight bridge handoff

This is the flight-tested right MFCD camera build of Canopy. The pilot flies the native DCS A-10C II in an airborne single-player mission while Arma 3 renders Altis outside the canopy. Continue from this version and keep a copy that can be launched for comparison. The earlier flight-only build remains available in GitHub history at c3fec38.

## What the pilot confirmed

- The cockpit, wings and live exterior view appear together. The updated mask resolved the pink edge issue in the pilot's test.
- Looking left and right, zoom, Beam Eye Tracker and borderless full screen worked. DCS owns the view and receives the pilot's normal inputs. Arma follows the camera after DCS has applied head movement.
- The preferred setup uses a 3440 × 1440 desktop with a 2580 × 1080 Arma source. Leave the original cockpit-only fallback off. The included screenshot shows the earlier 1600 × 900 view and its old edge artifact.
- In five two-second ultrawide samples, Canopy submitted 60 frames per second and captured 56.4 new Arma frames per second on average. Longer windowed results and the measurement limits are in Canopy/Tests.md. End-to-end latency and sustained ultrawide performance remain unmeasured.

## Where to start

Read Start here.md for operation, recovery and shortcuts. Read Canopy/Tests.md for the experiments, machine configuration and test results. Paths below are relative to the extracted project.

| Area | Files | Responsibility |
| --- | --- | --- |
| Windows launcher | Canopy/src/Launcher.cs and Session.cs | Start the simulators, prepare the isolated profile, assemble the two missions, manage reversible shader edits and recover after failure. |
| DCS | Canopy/DCS/Export.lua, autoexec.cfg and mission | Export the final eye pose, set test graphics and create the air start. |
| Mask and camera metadata | Canopy/DCS/compose.inc and tonemap.inc | Keep cockpit and exterior model pixels. Encode camera basis and projection tangents in nine pixels. |
| Arma | Canopy/Arma/Canopy.Altis/init.sqf and its companion files | Position the local camera, measure its projection, mark frames and report status. |
| Transport | Canopy/src/pose.h and extension.cpp | Validate local numeric packets, consume current samples and expose the Arma extension. |
| Presentation | Canopy/src/bridge.cpp, capture.h, fullscreen.h and blend.hlsl | Capture the two windows, pair frames with camera data, reproject the view and display a click-through composite owned by DCS. |
| Fallback | Canopy/DCS/Baseline/ | Retain the earlier windowed mask and shader for comparison. |
| Tests | Canopy/src/test.cpp, render_test.cpp, export_test.lua and Session.SelfTest | Check local transport, the gun export, graphics and reversible staging. |

## Integration details worth preserving

1. The DCS camera export uses north, up, east. The Arma frame uses east, north, up. The export maps the DCS starting position to approximately 10500 east and 14500 north, with altitude in metres above sea level.
2. Local UDP carries C1 pose samples to ports 49731 and 49732, Z1 zoom feedback to 49731 and A1 frame metadata to 49733. There are no remote services. The frame index wraps every 64 frames.
3. The DCS camera request did not return usable FOV in this version. The projection captured in the rendered image supplies zoom. The Arma camera uses 9% overscan for small differences in orientation. Fast turns can exhaust the margin. Translation depends on a fresh Arma frame.
4. The first presentation approach could render the right image in memory while the desktop showed a solid key color. Verify actual display, focus and click-through behavior if changing window ownership or presentation.
5. The GAU-8 is reproduced, not shared. Export.lua sends a cumulative DCS round total with the muzzle, gun line and aircraft velocity as G1 to port 49734. The extension's `gun` command returns new bursts and init.sqf creates Arma 30 mm rounds. The first live flight (2026-12-17) showed that `LoGetSelfData` heading is already map grid, so `GUN.heading` is `"grid"`; the original convergence correction put the Arma rounds 4.3° left. The bank sign was confirmed. Muzzle offset and depression are still estimates. See the GAU-8 section of Canopy/Tests.md before changing them.
6. The independent view uses the throttle directly in Canopy.exe. V3 carries zoom and a release token on the existing loopback camera socket. Arma holds a stationary surface point locally and returns R3 with its rendered camera direction and hold state. The X-56 DMS uses buttons 11/13, Warthog China Hat uses 11/12. Arma reserves every fourth frame while visible. Frame mark 9 selects the independent texture in route.hlsl. Only the compositor receives the D2 cockpit transform after a pipe on its C1 packet. The vertex shader selects the closest rendered orientation and projects the right MFCD in perspective. Keep the outside texture separate.
7. Export.lua reads every cockpit display's text with list_indication and sends P1 (shown, display number) to the compositor on 49732 five times a second. The camera follows the TGP page in A-G and the keyboard toggle overrides it until the page changes. The page tokens (`PAGE` in Export.lua) are unverified; each display's text is logged as `page <n>` to settle them.
8. Canopy draws its own display pages instead of copying DCS's. src/pages.h renders the TGP page (OSB labels, crosshair, AREA/INR, north arrow, pod position box, held-point range, grid and height) into a 512 × 512 premultiplied BGRA image on the CPU when its content changes. Display::page uploads it to t3 and blend.hlsl composites it over the camera video. Arma adds range, height and grid of the held point to R3. pages.h is portable, so Check.exe tests it.
9. WHOT and BHOT are Arma thermal. V3 carries the image mode (0 WHOT, 1 BHOT, 2 CCD) and init.sqf calls setCamUseTI on TGP frames only and turns it off for outside frames. `CB_tiGuard` discards the outside frame after each TGP frame if thermal turns out to apply one frame late. blend.hlsl no longer inverts BHOT.
10. DCS still computes flight over the Caucasus map. Altis has no collision or navigation link. The mask reduces exterior shading work, but the simulator still loads terrain and performs other world passes.

## Build and verification

Use Windows x64, Visual Studio 2022 C++ desktop tools, the Windows SDK with C++/WinRT and the .NET Framework compiler. From a fresh extracted copy, the following PowerShell commands build and exercise the project. The launcher fixture test reads the two original shaders from the locally installed, supported DCS build and makes its changes in a new temporary test directory.

~~~powershell
& '.\Canopy\Build.cmd'
& '.\Canopy\bin\Check.exe'
& '.\Canopy\bin\CheckGraphics.exe'
$fixture = Join-Path $env:TEMP ('CanopyTest-' + [guid]::NewGuid().ToString('N'))
$report = $fixture + '.txt'
& '.\Fly Canopy.exe' --selftest $fixture $report | Out-Null
Get-Content -LiteralPath $report
~~~

For a live check, keep Fly Canopy.exe beside the Canopy directory. The launcher assumes the default Steam library under Program Files (x86), Arma 3, the licensed DCS A-10C II module and an existing standard DCS profile. It checks the stock DCS 2.9.33.31054 shader hashes. No simulator assets, licensed modules, personal settings or raw game logs are embedded in the text handoff.

Use local single-player only. Keep the integrity checks, verified shader backups and checks for unrelated files. DCS may display integrity warnings while the temporary shader edits are present. Start a normal session only after exiting both games and verifying restoration. The test profile lives under %USERPROFILE%\Saved Games\DCS.Canopy. Its CanopyLogs, Logs and Altis directories hold compositor, DCS and Arma diagnostics respectively.

For regression testing, check both shoulders, canopy edges, zoom and head movement with DCS focused. Confirm that the cockpit remains clickable. Test the overlay toggles and clean shutdown. Verify the two stock shader hashes and removal of the generated Altis scenario.
