# Testing the Circle achievement fix

## Completed offline checks

The x64 MinGW build and all four local Windows test executables pass. The new policy fixtures reject each possible missing rune, duplicate or misnamed catalog entries, invalid contexts, unready retries and progress notifications that are not full achievement storage. The loader test checks system DirectInput forwarding without activating game hooks.

All ten native code signatures, the exact OpenGL executable hash, enum value 18, Steam key format and imported read-only Steam accessor were verified against the installed game. These offline checks are separate from the successful live test recorded below.

The current loaded save was inspected read-only before implementation. Its native rune mask was `0xfff`, its canonical catalog contained twelve entries, and the native profile's Circle achievement bit was unset.

## Successful live test on 2026-12-06

The player loaded a mission through Mission Select on the completed campaign slot. At 17:48:04 the log recorded all twelve runes owned, with mask `0xfff` and the reward experiment disabled. At 17:48:07 the native award path accepted the request, followed by Steam confirmation that The Circle Is Complete was fully unlocked and stored. The player independently confirmed the achievement popup. No trial replay or manual recheck was needed.

A fresh backup of all 137 save and profile files was copied and SHA-256 verified before installation. The prior DLL, settings and log were also archived locally. No save files were edited by the test setup.

## Repeating the test on another affected save

1. Close DOOM normally. Make a fresh local backup of the current save folders and profile before replacing the DLL. Keep backups outside Git.
2. Place the release DLL in the game folder. No INI is required. The built-in defaults are `CircleAchievement=1` and `RuneRewards=0`. The successful development test used those same values in an INI.
3. Launch through Steam with OpenGL. Check the mod log for initialization and the native achievement-update hook.
4. Load the same all-runes campaign slot through Mission Select, or Continue if available. No Rune Trial replay is needed.
5. Wait a few seconds and check Steam for The Circle Is Complete. Run `runeFixStatus` if needed.
6. Inspect the log for the native accepted-request message and the separate full stored-achievement confirmation. If the automatic check times out after Steam becomes ready, use `runeFixRecheck`.
7. Quit normally, restart and confirm the achievement remains unlocked in Steam.

For another affected save, report whether the achievement unlocks and whether gameplay or rune inventory changes unexpectedly. Live console-command execution and persistence after a later restart have not yet been checked in this session.

## Release verification

Version 0.2.0 retains the successful 0.2.0-dev gameplay behavior. Release changes are version labels, comments, documentation and packaging. The ZIP contains only the DLL and its README. The settings file is optional and absent from the release, so the compiled defaults apply on a new installation.

## Limits and further validation

The fixture suite verifies the guards without unlocking anything. In-game rejection on an incomplete campaign slot, the already-unlocked path, Arcade Mode exclusion and an offline Steam connection remain live checks for a later test session. Do not reset or remove an earned achievement just to repeat a test.

The earlier Savagery inventory result is recorded in [findings](findings.md). That result established normal rune ownership saving, not correct final-achievement tracking after all twelve runes.
