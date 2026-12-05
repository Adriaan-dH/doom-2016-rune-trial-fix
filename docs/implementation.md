# Implementation and building

The DLL forwards DirectInput to the normal Windows system library. A startup timing hook defers initialization until outside the loader lock. The executable hash and hook-site bytes must match the supported build before any game hooks are enabled.

## Diagnostics

Three native functions are observed:

- `EndChallenge` decides trial success and updates normal gameplay state.
- `SaveCompletedRuneTrialData` reloads the selected slot's campaign inventory, grants the current trial's missing reward and queues a native inventory save.
- `LoadPlayerInventoryInfo` restores inventory when loading a campaign or replayed mission.

The log reports the selected campaign slot, native trial state and owned-rune bitmask. Ownership means membership in the native acquired-perk list. A return from the save function does not prove that its asynchronous disk write has finished.

`runeFixStatus` uses the same inventory reader. Its registration flags were corrected after the gameplay test. Compilation and DLL loading pass, but that command correction has not been verified in a running game. The console opening and closing behavior was verified.

## Optional reward experiment

`RuneRewards` is off by default, both in the settings file and when the file is absent.

When enabled, the experiment observes a successful native trial transition from state 3 or 4 to state 5. It also requires a matching current trial, a reward declaring an earned-rune stat, a valid campaign slot, a recognized trial return mode and the normal result-screen exit path.

If all conditions pass and the slot is not already in mode 3, the experiment sets only that slot's return mode to 3. The result screen then uses the original reward-save function. It does not call Steam achievement setters, alter trial objectives or edit serialized saves directly.

This branch was never needed during the observed Blood Fueled and Savagery trials. Both already returned in mode 3. Its usefulness as a repair remains unproven. See [findings](findings.md).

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

Run the three generated Windows test executables on Windows after cross compilation. For the forwarding test, pass the full DLL path to `mod-loader-test.exe`.

An optional local package can be generated with:

```text
python tools/package.py --build build/Release
```

Use `--build build-win` for the cross build. Packaging creates a ZIP locally. It does not create a Git tag or GitHub release. CI builds and tests source without publishing binaries.

## Supported layout and licenses

Only the exact OpenGL executable hash in `src/build.hpp` is supported. Addresses are relative to the loaded image, so ASLR is supported. Unknown builds keep system DirectInput forwarding without game hooks.

The loader and console input router reuse MIT-licensed source from DOOM Offline Multiplayer. Its notice is preserved in `LICENSE`. MinHook retains its upstream license in `third_party/minhook`.
