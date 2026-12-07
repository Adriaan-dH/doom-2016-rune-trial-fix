#include "../src/challenge_policy.hpp"
#include <cstdio>

using namespace doom::challenges;

History make_history(int missing = -1) {
    Catalog catalog;
    for (unsigned i = 0; i < names.size(); ++i)
        if (int(i) != missing)
            catalog.add(names[i]);
    return catalog.finish();
}

int main() {
    const auto complete = make_history();
    if (!complete.complete() || complete.count != 36 || !award_eligible(true, true, true, complete))
        return 1;
    // Every missing entry, including challenges unrelated to ARC, must prevent
    // the all-challenges achievement. A total count alone is not evidence.
    for (unsigned i = 0; i < names.size(); ++i)
        if (award_eligible(true, true, true, make_history(int(i))))
            return 2;
    Catalog duplicate;
    for (unsigned i = 0; i < names.size(); ++i)
        duplicate.add(names[0]);
    Catalog unknown;
    unknown.add("challenges/mapspecific/not_a_campaign_map_challenge_1");
    if (duplicate.finish().valid || unknown.finish().valid || !Catalog{}.finish().valid)
        return 3;
    Catalog extra;
    for (auto name : names)
        extra.add(name);
    extra.add(names[0]);
    if (extra.finish().valid || award_eligible(false, true, true, complete) ||
        award_eligible(true, false, true, complete) || award_eligible(true, true, false, complete))
        return 4;
    const auto missing_double_take = make_history(double_take_index);
    RepairEvidence earned{true, true, true, true, arc_runes, true, true, 2, 3};
    if (!needs_repair(earned, missing_double_take) || needs_repair(earned, complete))
        return 5;
    // The two associated ARC runes suffice. Unrelated runes are not required.
    for (unsigned bit : {8u, 9u}) {
        auto missing_rune = earned;
        missing_rune.owned_runes &= uint16_t(~(1u << bit));
        if (needs_repair(missing_rune, missing_double_take))
            return 6;
    }
    for (int field = 0; field < 6; ++field) {
        auto invalid = earned;
        switch (field) {
        case 0:
            invalid.campaign = false;
            break;
        case 1:
            invalid.outside_trial = false;
            break;
        case 2:
            invalid.valid_slot_and_player = false;
            break;
        case 3:
            invalid.canonical_runes = false;
            break;
        case 4:
            invalid.correct_map_and_rule = false;
            break;
        case 5:
            invalid.runtime_completed = false;
            break;
        }
        if (needs_repair(invalid, missing_double_take))
            return 7;
    }
    for (int progress : {-1, 0, 1, 3}) {
        auto incomplete = earned;
        incomplete.restored_progress = progress;
        if (needs_repair(incomplete, missing_double_take))
            return 8;
    }
    for (int count : {-1, 0, 4}) {
        auto invalid = earned;
        invalid.initial_completed = count;
        if (needs_repair(invalid, missing_double_take))
            return 9;
    }
    if (needs_repair(earned, {false, 0, 0}) || !stored_completion(379720, "ach_27", 0, 0) ||
        stored_completion(379720, "ach_18", 0, 0) || stored_completion(1, "ach_27", 0, 0) ||
        stored_completion(379720, "ach_27", 36, 36))
        return 10;
    std::puts(
        "PASS: exact 36 challenges, every missing entry, Double Take evidence guards and stored callback.");
}
