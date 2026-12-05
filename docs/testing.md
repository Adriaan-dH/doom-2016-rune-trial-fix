# Validation and future testing

## Completed checks

- The x64 MinGW build completes without warnings.
- Reward-policy fixtures accept successful eligible trials and reject failed, stale or invalid contexts.
- Console routing fixtures cover key releases, repeated keys, modifiers, literal zero and native editing.
- The DLL loads in a Windows test process and forwards creation of a real system DirectInput8 interface.
- The executable hash and all five native hook sites were checked against the installed OpenGL game.
- The DLL initialized in DOOM and logged trial success, reward saving and mission inventory loading.
- Savagery became usable after Rune Trial Select and Mission Select through the game's normal reward path. The experimental repair branch did not run.

## Remaining checks

The status command's corrected registration flags need an in-game retest. The optional repair branch needs a genuine reproducer before it can be described as a fix. The Windows MSVC CI result is separate from the locally verified MinGW build.

## Investigating a future report

1. Close DOOM and make a local backup of the entire save set, including the profile. Keep it outside Git.
2. Keep `RuneRewards=0` to collect a normal baseline. Start the supported OpenGL build.
3. Record the exact numbered campaign slot, rune name and visible lock state. Verify the selected rune's displayed name.
4. Run `runeFixStatus` if available. Preserve the diagnostic log locally.
5. Complete that exact rune's trial through Rune Trial Select on the same slot. Leave through the result screen and wait for saving to finish.
6. Reload the same slot through Continue or Mission Select. A completed campaign has Continue disabled, so Mission Select is the relevant route there.
7. Check whether the rune is equippable. Quit normally, restart and check persistence again.

Compare the native return mode, acquired-perk membership, reward-save call and loaded inventory before proposing a change. An achievement notification or trial-menu checkmark alone does not prove campaign inventory persistence.

Enable `RuneRewards=1` only to evaluate the preserved experiment against a specific reproducer. A repeat successful trial should not remove equipped runes or change another slot. Failed or incomplete trials must not qualify for a repair.
