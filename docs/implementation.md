# Implementation and building

The DLL forwards DirectInput to the Windows system library. A timing import hook defers initialization until outside the loader lock. The exact OpenGL executable hash, native code signatures and achievement identity are verified before hooks are enabled.

## Circle achievement reconciliation

The game declares The Circle Is Complete as native enum `GAME_ACHIEVEMENT_18`, value 18, with Steam key `ach_18`. Its normal achievement definition requires twelve profile-duration earned-rune statistics. Rune ownership is stored separately in the campaign perk manager.

An inventory load queues a check. The check runs on the game's native achievement-update path after a short delay, rather than awarding from the inventory loading callback. A manual `runeFixRecheck` queues the same check with the same guards.

The check requires:

- A valid numbered campaign slot with one current native user and an initialized profile.
- Normal campaign mode, with Arcade Mode excluded, and no active Rune Trial.
- The player's canonical catalog of exactly twelve distinct base runes.
- Correct native earned-stat IDs and exact declaration names for every catalog entry.
- All twelve canonical declaration pointers present in that player's acquired-perk list.
- Available Steam achievement data showing `ach_18` is still locked.

The DLL then calls DOOM's original `idAchievementSystemWin::AchievementUnlock` with the current native user and the fixed enum value 18. DOOM handles its own profile bookkeeping and pending stats store. The DLL does not call a Steam achievement setter directly or modify rune-earned counters to manufacture a completed history.

Steam's current achievement state is read through the same imported accessor and query slot used by the game. A successful local request and a stored achievement are logged separately. The native `UserAchievementStored_t` callback is observed without changing its payload. Only `ach_18`, DOOM's game ID and zero current and maximum progress count as a full storage confirmation. This follows the [Steamworks callback contract](https://partner.steamgames.com/doc/api/ISteamUserStats#UserAchievementStored_t).

Requests are limited to three per queued check, with ten seconds between requests and a ninety-second readiness deadline. Incomplete or invalid rune catalogs never qualify. An already unlocked achievement causes no award request.

## Mission challenge reconciliation

Version 0.3.0 adds a targeted native Double Take completion repair and an independently guarded all-challenges achievement check. [Double Take findings](double-take.md) document the evidence, field changes and successful live persistence test. The existing Circle eligibility check is preserved.

## Defaults and preserved diagnostics

The release needs only the DLL. Without an INI, its defaults enable the Circle and Double Take checks, console and inventory logging, while leaving the old reward experiment disabled. The optional `doom-rune-trial-fix.ini` in the source tree is for development and is not packaged.

Press top-row **0** for the console and **Escape** to close it. `runeFixStatus` reports current ownership and achievement state. `runeFixRecheck` queues the same guarded check used automatically.

## Earlier experiment

The original trial-success, reward-save and inventory-load hooks remain available for logs. `runeFixStatus` reports ownership and Circle achievement state. Both console commands use registration flags 6, correcting the hidden-command issue from the first test build. The automatic award was verified live. Manual command execution remains a separate pending check.

`RuneRewards` remains disabled by default. It preserves the earlier optional return-mode experiment. That experiment was not needed when the game awarded Savagery normally. It is separate from the new achievement reconciliation.

## Build

On Windows with Visual Studio C++ and CMake:

```text
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

For a Linux cross build with MinGW:

```text
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
```

Run the five generated Windows test executables on Windows after cross compilation. Pass the full DLL path to `mod-loader-test.exe` for the forwarding check.

An optional local ZIP can be generated with:

```text
python tools/package.py --build build/Release
```

Use `--build build-win` for the cross build. Packaging creates exactly two files in a local ZIP, `dinput8.dll` and `README.txt`, and does not create a Git tag or GitHub release. The README includes installation instructions and the required project and MinHook license notices. CI only builds and tests source.

## Supported layout and licenses

Only the exact OpenGL executable hash in `src/build.hpp` is supported. Game addresses are relative to the loaded image. Achievement-specific addresses are in `src/circle_build.hpp` and the pure eligibility and retry policy is in `src/circle_policy.hpp`. Unsupported builds keep system DirectInput forwarding without game hooks.

The loader and console input router reuse MIT-licensed source from DOOM Offline Multiplayer. Its notice is preserved in `LICENSE`. MinHook retains its upstream license in `third_party/minhook`.
