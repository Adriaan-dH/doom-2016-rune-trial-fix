# DOOM Rune Trial Fix

One DLL for two DOOM (2016) progress bugs, using the game's native systems to award achievements you have earned:

- **The Circle Is Complete** when all twelve runes are owned but the achievement stays locked.
- **What Else Ya Got?** when ARC's Double Take challenge is stuck at 1/2 in Mission Select despite showing 2/2 in the mission. Repairs that challenge and checks that all mission challenges are complete before awarding the achievement.

## Install

1. Download the ZIP from [Releases](https://github.com/Adriaan-dH/doom-2016-rune-trial-fix/releases/latest).
2. Close DOOM and place `dinput8.dll` beside `DOOMx64.exe` and `DOOMx64vk.exe` in the game folder.
3. Launch with **OpenGL** and load your affected campaign slot through Continue or Mission Select. For Double Take, load **Advanced Research Complex**.

Everything runs automatically. No settings file or console commands are needed. Tested on the Steam OpenGL build, including Double Take staying at 2/2 after restarting.

[Build instructions](docs/implementation.md) and [test results](docs/testing.md).
