# DOOM Rune Trial Fix

Fixes **The Circle Is Complete** achievement in DOOM (2016) when you own all twelve runes but the achievement stays locked. It checks the loaded campaign inventory and uses the game's native achievement system to unlock it. Confirmed working on an affected completed save.

## Install

1. Download the ZIP from [Releases](https://github.com/Adriaan-dH/doom-2016-rune-trial-fix/releases/latest).
2. Close DOOM and place `dinput8.dll` beside `DOOMx64.exe` and `DOOMx64vk.exe` in your DOOM installation folder.
3. Launch with **OpenGL** and load your all-runes campaign slot. Use **Mission Select** if you have finished the campaign.

The check runs automatically. No settings file or console command is needed. This version supports the verified Steam OpenGL build.

[Build instructions](docs/implementation.md) and [test results](docs/testing.md).
