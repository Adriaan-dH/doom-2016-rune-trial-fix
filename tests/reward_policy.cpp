#include "../src/reward_policy.hpp"
#include <cstdio>
#include <initializer_list>

int main() {
    // A result-screen replay must save a genuinely earned rune even when its
    // slot is still labelled as a replay. Normal success remains eligible too.
    doom::TrialResult success{3, 5, 4, true, true, true, false};
    if (!doom::should_save_reward(success))
        return 1;
    for (int mode = 1; mode <= 4; ++mode) {
        auto result = success;
        result.slot_mode = mode;
        if (!doom::should_save_reward(result))
            return 2;
    }
    for (int state : {0, 1, 2, 3, 4, 6, 7}) {
        auto result = success;
        result.state_after = state;
        if (doom::should_save_reward(result))
            return 3;
    }
    for (int state : {0, 1, 2, 5, 6}) {
        auto result = success;
        result.state_before = state;
        if (doom::should_save_reward(result))
            return 4;
    }
    for (int mode : {-1, 0, 5, 99}) {
        auto result = success;
        result.slot_mode = mode;
        if (doom::should_save_reward(result))
            return 5;
    }
    for (int missing = 0; missing < 4; ++missing) {
        auto result = success;
        if (missing == 0)
            result.current_trial_matches = false;
        if (missing == 1)
            result.has_rune_reward = false;
        if (missing == 2)
            result.is_campaign_slot = false;
        if (missing == 3)
            result.alternate_exit = true;
        if (doom::should_save_reward(result))
            return 6;
    }
    std::puts("PASS: successful replays qualify. Failures, stale trials and invalid slots do not.");
}
