# Sprint Lab 3.3

Optional sprint steering fix for Splinter Cell Blacklist on Windows, Steam DirectX 11 build 2425 (32-bit). This directory is a separate GPL-3.0-only project. The corresponding [launcher change](https://github.com/Avraham33333/5th-echelon-enhanced/tree/fix/high-fps-sprint-turn) adds an opt-in setting to 5th Echelon.

## What changes

At high frame rates, players can move the camera normally but struggle to steer while sprinting. For the observed sprint calculations, a spring that resets its velocity each update advances in proportion to the square of the simulation step. For short steps the plugin supplies `sqrt(dt / 60)` to the two matching calculations. It resamples a local copy of velocity history at 60 Hz. The game still calculates the target, input response and final turn limit. The plugin leaves the frame cap and original velocity history alone.

The correction is for the foreground game's local character in campaign, co-op or as a Spy in Spies vs Mercs. It skips Mercs, remote actors and unknown states. It uses processed movement input, so keyboard steering can also change. Steady 30 and 60 FPS stay native. Previous short steps may still contribute to the history during frame rate changes.

## Build and test

1. Use Visual Studio 2022 with the x86 C++ tools and Windows SDK. Open an **x86 Native Tools Command Prompt** in this folder.
2. Get the [SafetyHook v0.7.0 archive with Zydis](https://github.com/cursey/safetyhook/releases/download/v0.7.0/safetyhook-amalgamated-zydis.zip). Check the archive with `certutil -hashfile safetyhook-amalgamated-zydis.zip SHA256`. Its SHA-256 should be `505d4c07ec1c5b94a17f3906ca86afbe1264e738d8becaa244866694c6200c2c`. Extract the four files directly into `lib` beside `Build.cmd`.
3. Run `Build.cmd "C:\path\to\src\SYSTEM\Blacklist_DX11_game.exe"` using your own game installation. The script builds `build\BlacklistSprintLab.asi` and runs `NativeTests.exe`. Use the output only after the checks pass.
4. The checks cover a read-only image of the supported executable and synthetic movement and input cases. They do not launch the game. The optional `Replay.exe` accepts two local CSV files from earlier development builds. The tests have no recording requirement.

## Try it

1. Close the game. You need a compatible 32-bit ASI loader, such as [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/tag/v10.1.3), already configured for the game. Check with your server about plugin compatibility.
2. Copy `BlacklistSprintLab.asi` into `src\SYSTEM\scripts` under the Blacklist installation. Keep any previous version outside that directory.
3. In the launcher with the linked change, enable **Settings → Game → Fix slow Spy turning at high FPS**. The launcher saves a single ASCII line, `ControllerSprintTurn=1` followed by LF, in `scripts\BlacklistSprintLab.enabled`. When the file is missing the plugin stays inactive.
4. Start the DX11 game. Compare the same shallow and full sprint turns at 60 FPS and uncapped. Turn the setting off with the game closed to compare the next run. To uninstall, turn it off and remove only `BlacklistSprintLab.asi` while the game is closed.

The plugin checks the executable SHA-256 and the layout of the relevant code before making any adjustments. The published source uses SHA-256 fingerprints of the code regions. It contains no game assets or executable code from the game. It does not change files in the game installation at runtime or send telemetry.

## Credits

The local character layout draws on [ThirteenAG’s FusionFix work](https://github.com/ThirteenAG/WidescreenFixesPack/blob/6b9e2102990d71363dc02d8918e3c88aa19cb30f/source/SplinterCellBlacklist.FusionFix/Mouse.ixx#L222-L246). Sprint Lab is distributed under [GPL-3.0-only](LICENSE). SafetyHook, Zydis and the ASI loader are separate dependencies with their own licenses.
