# DOOM Rune Trial Investigation

A diagnostic prototype for DOOM (2016) that logs Rune Trial completion, campaign inventory saves and rune ownership through the game's native systems. It also preserves an optional reward-save experiment for future investigation.

**Status:** No fix was needed in the tested case. Savagery unlocked normally and the experimental patch never ran. The patch is disabled by default.

## Install

[Build the DLL](docs/implementation.md#build), then close DOOM. Put `dinput8.dll` and `doom-rune-trial-fix.ini` beside `DOOMx64.exe` and `DOOMx64vk.exe` in the DOOM folder. Only the verified **OpenGL** build is supported.

## Use

Press top-row **0**, enter `runeFixStatus`, then press **Escape** to close the console. Output also goes to `doom-rune-trial-fix.log` beside the DLL. The corrected status command still needs an in-game retest.

## Settings

Restart DOOM after changing the settings file.

| Setting | Default behavior |
| --- | --- |
| `RuneRewards=0` | Logs trial results without changing reward eligibility |
| `Console=1` | Enables the console shortcut and status command |
| `TraceInventory=1` | Logs native inventory loading |

[Findings](docs/findings.md) and [testing notes](docs/testing.md) explain the evidence and remaining checks. There is no published release.
