#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace doom::circle {
inline constexpr uint16_t all_runes = 0x0fff;
inline constexpr int achievement_id = 18;
inline constexpr uint64_t app_id = 379720;
inline constexpr char backend_name[] = "ach_18";

// Order follows the twelve native STAT_RUNE_*_EARNED IDs, 0x359 through 0x364.
inline constexpr std::array<const char*, 12> rune_names{
    "perk/zion/player/sp/enviroment_suit/increase_drop_radius",
    "perk/zion/player/sp/enviroment_suit/modify_enemy_stagger_duration",
    "perk/zion/player/sp/enviroment_suit/modify_ammo_drops",
    "perk/zion/player/sp/enviroment_suit/activate_equipment_effectiveness",
    "perk/zion/player/sp/enviroment_suit/glory_kill_dash",
    "perk/zion/player/sp/enviroment_suit/glory_kill_speed",
    "perk/zion/player/sp/enviroment_suit/double_jump_air_control",
    "perk/zion/player/sp/enviroment_suit/glory_kills_award_armor",
    "perk/zion/player/sp/enviroment_suit/speed_boost_on_glory_kill",
    "perk/zion/player/sp/enviroment_suit/modify_enemy_stagger_toughness",
    "perk/zion/player/sp/enviroment_suit/infinite_ammo_on_health_value",
    "perk/zion/player/sp/enviroment_suit/activate_focus_on_death_blow"};

struct Inventory {
    bool valid = false;
    uint16_t owned = 0;
};

// Require the complete native catalog, not just twelve arbitrary owned perks.
// A duplicate, unexpected name or mismatched stat ID invalidates the check.
class Catalog {
    bool consistent = true;
    unsigned entries = 0;
    uint16_t seen = 0, owned = 0;

  public:
    void add(int rune, const char* native_name, bool acquired) noexcept {
        ++entries;
        if (rune < 0 || rune >= int(rune_names.size()) || !native_name ||
            std::strcmp(native_name, rune_names[size_t(rune)])) {
            consistent = false;
            return;
        }
        const auto bit = static_cast<uint16_t>(1u << rune);
        if (seen & bit)
            consistent = false;
        seen |= bit;
        if (acquired)
            owned |= bit;
    }
    Inventory finish() const noexcept {
        return {consistent && entries == rune_names.size() && seen == all_runes, owned};
    }
};

inline bool eligible(bool campaign, bool outside_trial, bool valid_slot_and_user,
                     Inventory inventory) noexcept {
    return campaign && outside_trial && valid_slot_and_user && inventory.valid &&
           inventory.owned == all_runes;
}

inline unsigned count(uint16_t mask) noexcept {
    unsigned n = 0;
    for (; mask; mask >>= 1)
        n += mask & 1u;
    return n;
}

// Poll on the game's platform-update thread. Bounded attempts avoid repeatedly
// submitting the same achievement while Steam is unavailable or offline.
struct RetryWindow {
    bool active = false, accepted = false;
    unsigned requests = 0;
    uint64_t next_poll = 0, next_request = 0, deadline = 0;

    void begin(uint64_t now) noexcept {
        active = true;
        accepted = false;
        requests = 0;
        next_poll = next_request = now + 1000;
        deadline = now + 90000;
    }
    bool expired(uint64_t now) const noexcept {
        return active && (now >= deadline || (requests >= 3 && now >= next_request));
    }
    bool due(uint64_t now) const noexcept {
        return active && now >= next_poll;
    }
    bool may_request(uint64_t now) const noexcept {
        return requests < 3 && now >= next_request;
    }
    void defer(uint64_t now) noexcept {
        next_poll = now + 1000;
    }
    void submitted(uint64_t now, bool locally_accepted) noexcept {
        ++requests;
        accepted |= locally_accepted;
        next_request = now + 10000;
        defer(now);
    }
};

// Steam reports a full unlock with both progress fields zero. A progress
// notification for this or any other achievement must not count as confirmation.
inline bool stored_completion(uint64_t game, const char* name, uint32_t current, uint32_t maximum) noexcept {
    return game == app_id && name && std::strcmp(name, backend_name) == 0 && current == 0 && maximum == 0;
}
}
