# Canopy flight test

This local single-player bridge pairs the DCS A-10C II with Arma 3 on Altis. DCS remains the focused game. The bridge replaces the outside view on your monitor and sends the final DCS camera to Arma. It never takes control of the aircraft.

## Start a flight

1. **Exit both games**, including any paused test. Keep Steam open. Leave the `Canopy` folder beside `Fly Canopy.exe`.
2. Double-click **Fly Canopy.exe**. Select **Start Beam Eye Tracker** if you want the launcher to open Beam through Steam. If you already have Beam running, keep it open. The launcher leaves Beam's settings and camera permissions alone.
3. Leave **Borderless full screen** checked for your 3440 × 1440 display. Leave **Use the original cockpit-only mask** off. That fallback selects the original 1600 × 900 window and the earlier mask with visible color fringing.
4. Click **Start flight**. Arma starts first and must remain open and unminimized. If Steam asks, select the regular desktop DCS launch. Let the first shader compilation finish. It took several minutes here.
5. In DCS, select **FLY**. The key color can appear in the briefing or a dimmed pause screen. It should disappear from the canopy once the simulation runs. Use your DCS controls, mouse and head tracker. Keep DCS focused.
6. Exit both simulators normally when done. Leave the launcher open until it reports cleanup. Closing it during setup minimizes it so the recovery worker can finish.

| Shortcut | Function |
| --- | --- |
| Ctrl + Alt + F11 | Toggle the borderless game window while connected |
| Ctrl + Alt + F9 | Hide or show the composited image |
| Ctrl + Alt + F10 | End only the compositor. Reconnect from the launcher to resume. |
| F1 | Return to the native cockpit with the default DCS view bindings |

For the sharpest full-screen result, launch with full screen selected. Expanding a session that started at 1600 × 900 cannot add native detail. Avoid exclusive fullscreen and keep both games on the same GPU.

## Beam and aircraft visibility

Beam should be tracking before DCS loads. Use Beam's normal head-tracking device emulation. Center it in your usual position using your configured Beam hotkey. DCS receives the head pose through its normal tracking input. Only DCS positions the view. Do not add a second tracker to the Arma camera. If DCS does not respond, confirm tracking in Beam and check the A-10C II head-tracking axes in DCS. See [Beam setup](https://beam.eyeware.tech/get-started/) and [game connection help](https://beam.eyeware.tech/support/).

The revised mode retains both DCS cockpit and exterior model pixels. Look over each shoulder to check the wings. DCS decides which parts it draws in the pilot view. A surface the simulator omits cannot be recovered by the compositor. The default DCS F2 external view is useful for checking the whole model if available. F1 returns to flying.

## Troubleshooting and recovery

- **Solid blue or pink outside during flight** — Confirm that Arma is running the Altis scenario, both windows are unminimized, and DCS is in the test mission. Toggle Ctrl + Alt + F9 once. Use **Reconnect** if the compositor has stopped. If a normal DCS world appears, exit both games and start again through the launcher.
- **Tracker or controls** — The isolated profile copies DCS input and view files on first use. Subsequent changes in your normal profile are independent. Bind any later changes in the test profile as needed. Your usual SRS export is untouched.
- **After a crash** — Close both games, open the launcher and click **Restore files**. It restores only known modified shaders from verified backups and removes only the matching generated scenario. A conflict or a game update stops replacement. Never overwrite an unrelated shader with an old backup.
- **Diagnostics** — The optional capture box saves three composite PNGs about 2, 10 and 23 seconds after the view appears. The session folder under `%USERPROFILE%\Saved Games\DCS.Canopy\CanopyLogs` also contains `frames.log` and `errors.log`. Arma reports are in `Altis` and the DCS log is in `Logs` within that profile.
- **Remove the bridge** — Close both games and click **Restore files**. You can then remove this package and the separate `DCS.Canopy` profile if you no longer need its copied inputs, settings and logs. Do not remove your ordinary `Saved Games\DCS` folder.

## Limits

**Use only in local single-player.** Temporary edits to two DCS shader sources trigger integrity warnings. No security or integrity mechanism is disabled. Do not join a server with this session, even after restoration. Restart the standard game for normal use. Steam and the simulators still perform their own license checks.

The native flight starts at about 850 m over open water on the Caucasus map. Arma starts west of the Altis airfield. One meter of motion maps to one meter in Arma. **Arma terrain has no physical collision with the aircraft.** Stay clear visually. The cockpit maps, navigation, lighting, physical ground and air data still come from DCS. You can fly beyond the island. The scenario adds no combat, AI traffic or multiplayer integration.

This build targets the tested Steam layout on this machine and checks the exact original DCS 2.9.33.31054 shader hashes. It is a single-monitor, non-VR prototype. See [test results and implementation notes](Canopy/Tests.md).
