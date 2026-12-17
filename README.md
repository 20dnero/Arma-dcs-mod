# Canopy

Fly the native DCS A-10C II with a live view of Arma 3’s Altis through the canopy. DCS runs the flight model, cockpit, controls, audio and head tracking. Arma 3 renders the outside view. This build includes the Arma camera on the right MFCD, a HUD direction cue, stationary surface hold and the cannon bridge. The Windows binaries and source are included.

**Local single-player only.** Canopy temporarily edits two version-checked DCS shaders and restores the originals after loading. Integrity warnings can appear. The two simulators have separate terrain, so the aircraft cannot collide with the Altis landscape.

## Right MFCD camera

The camera opens on its own when a cockpit display shows the TGP page in A-G, and closes when you leave it. This page detection is new and not yet flown. **Ctrl + Alt + F8** toggles the camera by hand. **Ctrl + Shift + F8** is the fallback. The camera starts facing forward. Pan with the Warthog mini-stick and release to hold a fixed spot on the terrain. A green diamond or edge arrow shows the camera direction. The panel draws Canopy's own TGP page: OSB labels, crosshair, AREA or INR track, north arrow, pod position box, and the held point's range, grid and height. The X-56 stick’s DMS changes zoom. China Hat Forward switches wide/narrow and Aft returns to the nose. These controls also reach DCS.

## Start a flight

1. Read [Start here](Start%20here.md) for setup, controls and recovery. This build was tested on Windows x64 with Steam, DCS 2.9.33.31054, the A-10C II module and Arma 3 2.22.
2. Download or clone the entire repository. If you downloaded a ZIP, extract it. Keep `Fly Canopy.exe` beside the `Canopy` folder.
3. With both games closed and Steam open, run `Fly Canopy.exe`. Leave borderless full screen on and the original cockpit-only fallback off. Select Beam Eye Tracker if needed.
4. Choose **Start flight**, leave Arma open and select **FLY** in DCS. Let the launcher finish cleanup after closing both games.

## Work on the bridge

- [CLAUDE.md](CLAUDE.md) explains the project structure, camera synchronization, build commands and regression checks.
- [Test results](Canopy/Tests.md) include measurements, limitations and the hardware used for both live flights.
- [Source](Canopy/src), [DCS scripts](Canopy/DCS), [Altis scenario](Canopy/Arma) and [build script](Canopy/Build.cmd) are included.
- [SHA256SUMS.txt](SHA256SUMS.txt) records the files in this build. Rebuilding the binaries can change their hashes.

## Earlier windowed flight

![A-10C II cockpit with Altis visible through the canopy](Windowed%20flight.png)

This screenshot shows the original windowed mask. The default full-screen build includes the revised canopy edges and wing visibility.
