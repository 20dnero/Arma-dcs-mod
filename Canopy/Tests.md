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
- Direct3D 11 WARP ran the revised shader inserts inside a controlled test shader, then ran the shipping compositor. The tests covered separate cockpit and aircraft-model surfaces, the sky and water replacement, green HUD emissions, frame selection, 5° of rotation and a twofold change of the projection tangent.
- A further 1,024 synthetic edge samples tested residual color on four neutral cockpit tones at different levels of subpixel coverage. The graphics check passed. This test cannot establish visibility of every aircraft surface or the operation of the separate F2 view.

## How it works

DCS loads an isolated `-w DCS.Canopy` profile. The launcher builds its own mission and uses the normal Steam launch path. The DCS installation's `Scripts/Export.lua` documents the camera orientation and position. Its camera request returned no usable FOV in this build. A nine-pixel shader strip instead encodes forward and up vectors and the projection tangents. The compositor reads those directly on the GPU and feeds zoom back through a tiny asynchronous staging buffer. The full scene remains in GPU memory except for explicit diagnostic captures.

The Lua export sends the final eye, including translation and rotation, to loopback ports 49731 and 49732. DCS north/up/east coordinates are reordered to Arma east/north/up at a fixed origin. The [Arma extension API](https://community.bistudio.com/wiki/callExtension) returns the freshest validated numeric sample. An EachFrame handler calls setPosASL and setVectorDirAndUp. The [camera zoom command](https://community.bistudio.com/wiki/camSetFov) uses the measured profile scale from [getResolution](https://community.bistudio.com/wiki/getResolution). The Arma camera renders a 9% extra projection margin. A frame mark associates each captured image with its measured camera on loopback port 49733. The shader corrects orientation and projection against the current DCS image. Very fast rotations can exceed the margin. Spatial motion still depends on a fresh Arma render.

The compositor uses [Windows Graphics Capture for individual windows](https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow), a D3D11 shader and an owned click-through display. The first presentation path could produce a valid image in memory while the monitor still showed pink. The working version uses an owned layered window and a blit presentation path. No executable injection, driver, network service, security exception or integrity workaround is used.

## Rendering and performance

Setting `graphics.cockpitOnly=true` was confirmed in the log but still produced DCS sky and ocean. The first attempted stencil key removed the entire cockpit at tone mapping. The working material mask is therefore applied earlier, during deferred composition. The revised version retains both the model and cockpit material classes and uses a blue key with edge suppression. Selecting the original mask uses the exact earlier shader inserts and compositor shader.

The early return skips exterior deferred shading. It cannot prevent terrain loading, geometry submission or every environment pass. The test profile also lowers visibility, preload, terrain textures, water and vegetation, disables several costly post-processes and mirrors, and caps DCS at 80 FPS. The full-screen profile targets native cockpit resolution with a 2580 × 1080 Altis source on this 3440 × 1440 monitor. No isolated CPU or VRAM savings are claimed.

The only stock files changed temporarily are `Bazar/shaders/deferred/Compose.fx` and `Tonemap.fx`. Backups and hashes live under `Saved Games/DCS.Canopy/CanopyBackup`. The launcher restores both after loading and checks the hashes again. The single temporary Arma mission is `Missions/Canopy.Altis.pbo`. The extension and test profile live under the isolated profile. [Arma startup parameters](https://community.bistudio.com/wiki/Arma_3%3A_Startup_Parameters) supply the scenario, window, background simulation and profile paths.

## Rebuild

The source, Lua, SQF, configuration templates and shader inserts are included. Close the launcher and all test programs before rebuilding. Run `Build.cmd` inside this folder with Visual Studio 2022 C++ desktop tools, the Windows 10/11 SDK with C++/WinRT and the Windows .NET Framework compiler installed. Run `bin\Check.exe` for the isolated loopback tests and `bin\CheckGraphics.exe` for the off-screen rendering tests. The launcher accepts `--selftest <new-fixture-directory> <report-file>` for a local staging and recovery check. No installation scripts or execution-policy changes are required.
