# Testing

## Automated checks

All five local Windows test executables pass. They cover the exact twelve-rune catalog, every missing mission challenge, duplicate and unknown history entries, invalid contexts, the two required ARC runes, restored progress guards, bounded retries, Steam callback filtering, console input and forwarding to system DirectInput.

The x64 MinGW build is clean. Native code signatures, the exact supported OpenGL executable hash, achievement enum values 18 and 27, Steam key format, the imported read-only Steam accessor and the map-challenge update vtable slot were checked against the installed game. All 36 canonical challenge names were checked against the twelve native campaign map definitions. Formatting and whitespace checks pass.

## The Circle Is Complete

On 2026-12-06, Mission Select loaded a completed campaign with all twelve runes. The mod requested the achievement through DOOM's native routine. Steam confirmed it was fully unlocked and stored, and the player confirmed the popup. No Rune Trial replay or manual command was needed. A later launch observed the already-unlocked path normally.

## Double Take and What Else Ya Got?

On 2026-12-07, the baseline contained 35/36 recorded challenge names, specifically missing ARC's Double Take. Loading ARC with the new DLL re-armed the earned native completion event. The original routine inserted the 36th entry and Steam confirmed the achievement was fully unlocked and stored. The player confirmed both the popup and Double Take at 2/2 in Mission Select.

After quitting normally and relaunching, the player confirmed 2/2 in Mission Select before loading any mission. This verifies the menu correction survived a full restart without being reapplied. The new explicit fallback award request was not needed in this case because the native completion and stat pipeline triggered the achievement.

See [Double Take findings](double-take.md) for the native layout and the separate limit on persistence of the in-memory completion-name list.

## Release verification

Version 0.3.0 preserves the successful 0.3.0-dev gameplay behavior. Final preparation changes version labels, readability, documentation and packaging. The ZIP contains only `dinput8.dll` and `README.txt`, which includes the required license notices. No settings file is packaged. Compiled defaults enable both fixes and keep the earlier reward-saving experiment disabled.

Before each deployment, DOOM was closed and 137 save/profile files were copied and SHA-256 verified locally. The installed DLL, settings and log were also archived. Test setup did not edit serialized saves. Only DOOM performed save/profile writes during the live test.

## Repeating a live test

1. Close DOOM and back up the affected save and profile before installation.
2. Place the release DLL beside the game executables and launch with OpenGL.
3. For Circle, load the campaign slot owning all twelve runes. For Double Take, load ARC on the affected slot.
4. Check the achievement and the log. Return to Mission Select to verify Double Take reads 2/2.
5. Quit normally, restart and check Mission Select before loading a mission.

Optional diagnostics are available through top-row **0**. `runeFixStatus` reports the two checks and `runeFixRecheck` queues guarded achievement checks. **Escape** closes the console.

The two fixes have been verified on one affected campaign. Incomplete-save rejection, Arcade exclusion, duplicate suppression on a later ARC load and offline Steam behavior are covered by policy fixtures or remain additional live checks. Manual console command execution has not been retested in this build. Do not reset or remove an earned achievement to repeat a test.
