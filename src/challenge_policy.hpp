#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace doom::challenges {
inline constexpr int achievement_id = 27;
inline constexpr char backend_name[] = "ach_27";
inline constexpr unsigned double_take_index = 19;
inline constexpr uint64_t all_completed = (uint64_t{1} << 36) - 1;
// Circle catalog bits 8 and 9 are Blood Fueled and Intimacy Is Best.
inline constexpr uint16_t arc_runes = (1u << 8) | (1u << 9);

// The UAC has no mission challenges. The other twelve campaign maps each
// contribute three distinct entries to the native saved completion list.
// clang-format off
inline constexpr std::array<const char*, 36> names{
    // Resource Operations
    "challenges/mapspecific/resops_challenge_1",
    "challenges/mapspecific/resops_challenge_2",
    "challenges/mapspecific/resops_challenge_3",

    // Foundry
    "challenges/mapspecific/foundry_challenge_1",
    "challenges/mapspecific/foundry_challenge_2",
    "challenges/mapspecific/foundry_challenge_3",

    // Argent Facility
    "challenges/mapspecific/surface_challenge_1",
    "challenges/mapspecific/surface_challenge_2",
    "challenges/mapspecific/surface_challenge_3",

    // Argent Energy Tower
    "challenges/mapspecific/argent_challenge_1",
    "challenges/mapspecific/argent_challenge_2",
    "challenges/mapspecific/argent_challenge_3",

    // Kadingir Sanctum
    "challenges/mapspecific/bloodkeep_a_challenge_1",
    "challenges/mapspecific/bloodkeep_a_challenge_2",
    "challenges/mapspecific/bloodkeep_a_challenge_3",

    // Argent Facility (Destroyed)
    "challenges/mapspecific/surface_return_challenge_1",
    "challenges/mapspecific/surface_return_challenge_2",
    "challenges/mapspecific/surface_return_challenge_3",

    // Advanced Research Complex
    "challenges/mapspecific/bfg_division_challenge_1",
    "challenges/mapspecific/bfg_division_challenge_2",
    "challenges/mapspecific/bfg_division_challenge_3",

    // Lazarus Labs
    "challenges/mapspecific/lazarus_challenge_1",
    "challenges/mapspecific/lazarus_challenge_2",
    "challenges/mapspecific/lazarus_challenge_3",

    // Titan's Realm
    "challenges/mapspecific/bloodkeep_b_challenge_1",
    "challenges/mapspecific/bloodkeep_b_challenge_2",
    "challenges/mapspecific/bloodkeep_b_challenge_3",

    // The Necropolis
    "challenges/mapspecific/bloodkeep_c_challenge_1",
    "challenges/mapspecific/bloodkeep_c_challenge_2",
    "challenges/mapspecific/bloodkeep_c_challenge_3",

    // VEGA Central Processing
    "challenges/mapspecific/polar_core_challenge_1",
    "challenges/mapspecific/polar_core_challenge_2",
    "challenges/mapspecific/polar_core_challenge_3",

    // Argent D'Nur
    "challenges/mapspecific/titan_challenge_1",
    "challenges/mapspecific/titan_challenge_2",
    "challenges/mapspecific/titan_challenge_3",
};
// clang-format on

struct History {
    bool valid = false;
    uint64_t completed = 0;
    unsigned count = 0;
    bool has(unsigned index) const noexcept {
        return index < names.size() && (completed & (uint64_t{1} << index));
    }
    bool complete() const noexcept {
        return valid && completed == all_completed;
    }
};

// Duplicate and unknown names invalidate the catalog, even if the raw count
// happens to be 36. A valid partial history remains useful for repair checks.
class Catalog {
    History history{true, 0, 0};

  public:
    void add(const char* name) noexcept {
        ++history.count;
        if (name) {
            for (unsigned i = 0; i < names.size(); ++i) {
                if (std::strcmp(name, names[i]))
                    continue;
                const auto bit = uint64_t{1} << i;
                if (history.completed & bit)
                    history.valid = false;
                history.completed |= bit;
                return;
            }
        }
        history.valid = false;
    }
    History finish() const noexcept {
        auto result = history;
        result.valid &= result.count <= names.size();
        return result;
    }
};

struct RepairEvidence {
    bool campaign = false;
    bool outside_trial = false;
    bool valid_slot_and_player = false;
    bool canonical_runes = false;
    uint16_t owned_runes = 0;
    bool correct_map_and_rule = false;
    bool runtime_completed = false;
    int restored_progress = 0;
    int initial_completed = 0;
};

inline bool needs_repair(const RepairEvidence& evidence, History history) noexcept {
    return evidence.campaign && evidence.outside_trial && evidence.valid_slot_and_player &&
           evidence.canonical_runes && (evidence.owned_runes & arc_runes) == arc_runes &&
           evidence.correct_map_and_rule && evidence.runtime_completed && evidence.restored_progress == 2 &&
           evidence.initial_completed >= 1 && evidence.initial_completed <= 3 && history.valid &&
           !history.has(double_take_index);
}

inline bool award_eligible(bool campaign, bool outside_trial, bool valid_slot_and_user,
                           History history) noexcept {
    return campaign && outside_trial && valid_slot_and_user && history.complete();
}

inline bool stored_completion(uint64_t game, const char* name, uint32_t current, uint32_t maximum) noexcept {
    return game == 379720 && name && !std::strcmp(name, backend_name) && current == 0 && maximum == 0;
}
}
