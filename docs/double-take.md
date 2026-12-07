# Double Take investigation

## Reported problem

Advanced Research Complex can show Double Take as 2/2 inside the mission while Mission Select stays at 1/2. Both rune stones may already be gone. The all-mission-challenges achievement can remain locked.

The same discrepancy appears in a [Steam discussion](https://steamcommunity.com/app/379720/discussions/0/353916184357781829/) and a [Reddit report](https://www.reddit.com/r/Doom/comments/fkie16/doom_2016_challenge_bug/). These reports establish that other players have seen it, not a universal cause for every achievement failure.

## Evidence from this campaign

A read-only inspection found 35 distinct saved mission challenge names. All were expected campaign entries. The single missing name was `challenges/mapspecific/bfg_division_challenge_2`, Double Take. The native profile's achievement bit 27 was unset.

The player was on another mission during this inspection. A subsequent ARC load verified the native restored 2/2 and both associated runes. The guarded native completion then inserted Double Take as the 36th entry. No memory or save writes were made by the external diagnostic probe.

## Native behavior

ARC uses the internal map name `bfg_division`. Its three challenge declarations include Double Take as the second entry. That entry requires two `STAT_RUNE_TRIAL_FOUND_FIRST` events. The map's `perksRequiredHack` names Blood Fueled and Intimacy Is Best, and restores their stats when those runes are owned during Mission Select.

The map-challenge initialization code can set a rule's completed flag from restored progress without passing through the native completion routine. The update loop skips rules whose completed flag is already set. The completion routine normally reports changed progress to level stats, grants the challenge's native reward and inserts its name into the serialized campaign completion list. This is a concrete code path consistent with the reported mismatch. The live test reached the guarded repair path and the original completion routine recorded the missing entry.

There are twelve campaign maps with three challenges each. The UAC has none. The 36-name catalog in `src/challenge_policy.hpp` was verified against all twelve map-specific entity definitions. Unused `electro_tower` challenge declarations are excluded because those definitions do not reference them.

The all-mission-challenges achievement is native enum `GAME_ACHIEVEMENT_27`, value 27, Steam key `ach_27`. Its normal rule requires twelve completed mission challenge sets. This differs from the 36 individual challenge names.

## Implementation

The DLL observes the original map-challenge update on the normal game thread. It re-arms Double Take only when all of the following are true:

- The current numbered slot, local player and profile identify a normal campaign outside a Rune Trial or Arcade Mode.
- The current entity and all three rule declarations identify ARC.
- The exact Double Take condition is one native rule requiring two rune-stone events.
- The canonical rune catalog is valid and both associated runes are owned.
- The native rule is already marked complete with restored progress exactly 2.
- The validated completion history does not already contain Double Take.

The repair changes three transient bookkeeping fields. It restores pending-completion status, the initial-completion count and the progress-change cache. The next original native update recomputes the real progress and delivers the normal completion event. Partial field writes are rolled back. An attempt is bounded to one per entity and inventory-load generation.

The DLL does not write serialized save files or add arbitrary names to the history list. Native completion and saving remain owned by DOOM. Persistence of the Mission Select result must be verified separately from observing an in-memory history insertion. That result survived the test restart as recorded below.

After inventory loading or a successful native repair, a separate check verifies all 36 distinct canonical challenge names before requesting only achievement 27 through DOOM's native award routine. Duplicate, unknown or missing entries do not qualify. Steam readiness uses the same bounded retry policy as the Circle fix. Full stored-achievement callbacks are distinguished from progress notifications.

## Verified layout

All RVAs use the same exact OpenGL executable hash as the original mod.

| Native item | RVA or field |
| --- | --- |
| Map-challenge initialization | `0xe60f20` |
| Map-challenge update | `0xe62a40` |
| Native rule completion | `0xe62dd0` |
| Completed-name reader | `0xe61a00` |
| Completed-name writer | `0xe661d0` |
| Map-challenge entity vtable | `0x22cfb08` |
| Entity update vtable slot | `0x880` |
| Current entity pointer in game | `0x29a0e8` |
| Completed-name list and count in game | `0x51f500`, `0x51f508` |
| Entity rule array and count | `0xc90`, `0xc98` |
| Entity current player pointer | `0xcb0` |
| Entity initial completed count | `0xce0` |
| Rule stride | `0x50` |
| Rule progress array and count | `0x30`, `0x38` |
| Rule completed flag | `0x49` |
| Achievement 27 enum metadata | `0x3583400` |

## Successful live test on 2026-12-07

The log recorded the native repair and completion-history insertion at 09:55:27, immediately followed by Steam confirmation that What Else Ya Got? was fully unlocked and stored. The player confirmed the popup. There was no explicit fallback award-request message, so DOOM's normal completion and stat pipeline triggered this unlock.

A read-only probe confirmed all 36 entries in the current campaign history, Double Take at native progress 2 with its completed flag set, and achievement bit 27 set. The player then returned to Mission Select and confirmed Double Take showed 2/2. After quitting normally and launching a new game process, the player confirmed 2/2 in Mission Select before loading any mission. That verifies the menu correction persisted without the repair running again.

The setup backed up and SHA-256 verified 137 current save/profile files before installation, and archived the previous DLL, settings and log outside Git. Only DOOM performed save/profile writes during the test.

The native completion-name insertion was observed in memory. The active slot's `player_inventory.dat` content had not changed at the post-restart comparison, so durable storage of that separate name list has not been established. The durable Mission Select result and stored Steam achievement were verified independently.

## Testing another affected save

With DOOM closed, make and verify a fresh local save/profile backup before installing the new DLL. Load ARC on the affected slot and wait for the normal update. Check for the native completion-history insertion and, if all 36 entries are now present, the achievement storage callback.

Return to Mission Select and check Double Take reads 2/2. Quit normally, restart and check the same slot again. This distinguishes an immediate display update from a durable repair. A repeated load should not deliver the completion again. Do not reset an earned achievement to retest it.

The original Circle feature remains enabled. The new optional `DoubleTake` setting defaults to 1. The 0.3.0 release preserves the tested 0.3.0-dev behavior. The affected-save live test verified both the achievement and the Mission Select result after restarting.
