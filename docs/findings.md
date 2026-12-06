# Investigation findings

## Initial inventory outcome

The reported mismatch was between two different rune names. Blood Fueled was already present in the campaign inventory. The locked entry visible in the Runes menu was Savagery.

Completing Savagery through Rune Trial Select, leaving through its result screen and loading a mission through Mission Select awarded the rune correctly. The game had already selected its normal reward-saving return mode before the prototype examined it. The experimental repair branch never ran.

This establishes that no repair was needed for the observed case. It does not establish that every reported Rune Trial issue is a misunderstanding. A separate test without the diagnostic DLL was not performed.

## Recorded evidence

The acquired-rune mask includes one bit for each native earned-rune stat, starting at `0x359`.

| Event | Native return mode | Acquired-rune mask |
| --- | --- | --- |
| Campaign inventory before Savagery | 0 | `0x15f` |
| Successful Savagery trial | 3 | `0x020` in the temporary trial inventory |
| Campaign inventory loaded by the reward-save function | 3 | `0x15f` |
| Native reward-save function returned | 3 | `0x17f` |
| Mission Select loaded the mission | 0 | `0x17f` |

The added bit, `0x020`, represents Savagery. Blood Fueled is bit `0x100` and was present beforehand. The player confirmed that Savagery became usable after Mission Select.

No repair-write messages occurred in the log. The source writes the return mode only when it is not already 3, which rules out this experimental branch as the cause of the successful award.

## Useful native layout

All addresses below are RVAs for the exact OpenGL build named in `src/build.hpp`. Field names describe the observed behavior and are not a recovered SDK.

| Function or object | RVA | Observation |
| --- | --- | --- |
| Trial success callback | `0xb95560` | `EndChallenge` accepts states 3 or 4 and sets successful state 5 |
| Campaign reward save | `0x3b32e0` | `SaveCompletedRuneTrialData` uses `player_inventory.dat` |
| Campaign inventory load | `0x39ea40` | `LoadPlayerInventoryInfo` restores saved inventory |
| Acquired-perk check | `0xb8e930` | Compares declaration pointers in the acquired-perk list |
| Equipped-perk check | `0xb8e8b0` | Uses the equipped-perk list |
| Rune widget data setter | `0xbc19d0` | Stores perk, player and equipped, unlocked and mastered flags |
| Rune list construction | `0xbb8690` | Supplies the acquired-perk check result as the unlocked flag |
| Rune widget refresh | `0xbc1bd0` | Uses the stored unlocked flag when showing the locked description |

The primary player's perk manager is at `player + 0x45b80`. Its acquired-perk pointer array is at manager offset `0x28`, with count at `0x30`. The equipped list is at `0x58`, with count at `0x60` and a 16-byte stride.

A campaign profile stores three slot records of size `0x108`. Its record array pointer is at `0xb410` and count at `0xb418`. The return mode is at record offset `0x08`. The trial runtime state is a different enum and must not be confused with that return mode.

Blood Fueled uses `perk/zion/player/sp/enviroment_suit/speed_boost_on_glory_kill`. Savagery uses `perk/zion/player/sp/enviroment_suit/glory_kill_speed`. The spelling of `enviroment` matches the game's declarations.

These observations are retained for future diagnostics. No save data, personal logs or proprietary game files are included in the repository.

## Follow-up: all runes owned but final achievement missing

A later test case is different from the initial rune-name mix-up. The loaded campaign had all twelve canonical runes, confirmed by native ownership mask `0xfff` and a twelve-entry rune catalog. The player reported The Circle Is Complete still locked, and the native profile's achievement bit for enum 18 was unset.

The game definition for `GAME_ACHIEVEMENT_18` requires one each of the twelve `STAT_RUNE_*_EARNED` values with `DUR_PROFILE`. Inventory ownership and those rule values are distinct. We have not established which profile value or missed notification caused the discrepancy. The new implementation reconciles the achievement with verified current ownership without rewriting the history counters.

The exact native enum table maps `GAME_ACHIEVEMENT_18` to 18. DOOM formats its Steam key as `ach_%i`, so the target is `ach_18`.

| Native function or object | RVA or field | Observation |
| --- | --- | --- |
| Windows achievement award | `0x1ad09a0` | Takes achievement-system self, native user and enum ID |
| Pending stats store | `0x1ad0dd0` | Flushes the game's pending store flag |
| Stored-achievement callback | `0x1ad0db0` | Receives the Steam stored-achievement payload |
| Achievement-system vtable | `0x29274d0` | Used to validate the current system object |
| Achievement-system pointer | Session field `0x348c8` | Current platform achievement object |
| Native game-mode getter | `0x156bd40` | Reads the shell's mode string |
| Native Arcade check | `0x156e0c0` | Reads shell field `0x1276c` |
| Current canonical rune catalog | Player definition fields `0x6e8` and `0x6f0` | Twelve base-rune declaration pointers and their count |

The new achievement path passed a live test on 2026-12-06. Mission Select loaded all twelve runes at 17:48:04. Three seconds later the native award request was accepted and the Steam callback confirmed the full achievement was stored. The player confirmed the popup. The old reward experiment was disabled throughout. This establishes success for this affected save, separately from the earlier inventory test. The original cause of the missing achievement remains undiagnosed.

## External reports

[Bethesda documents a Circle achievement failure associated with entering Arcade Mode before campaign progress](https://help.bethesda.net/app/answers/detail/a_id/36182/). That is an acknowledged scenario, not a confirmed diagnosis for this save. No save deletion was performed.

[A Steam community guide describes a New Game Plus workaround](https://steamcommunity.com/sharedfiles/filedetails/?id=3603827611). It also grants upgrades and starts a new game. The present implementation instead verifies current rune ownership and targets the single existing achievement.
