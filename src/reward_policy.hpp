#pragma once

namespace doom {
// These are two different native enums. A trial result describes gameplay,
// while a slot mode decides how the result screen returns to the campaign.
enum class TrialState : int {
    running = 3,
    ending = 4,
    succeeded = 5
};
enum class SlotMode : int {
    none = 0,
    requested = 1,
    active = 2,
    reward_pending = 3,
    replay = 4
};

struct TrialResult {
    int state_before;
    int state_after;
    int slot_mode;
    bool current_trial_matches;
    bool has_rune_reward;
    bool is_campaign_slot;
    bool alternate_exit;
};

inline bool should_save_reward(const TrialResult& result) noexcept {
    // EndChallenge is the native success callback. Failed trials use a separate
    // function. Both its input and completed state must still agree with us.
    const bool was_running =
        result.state_before == int(TrialState::running) || result.state_before == int(TrialState::ending);
    const bool known_mode =
        result.slot_mode >= int(SlotMode::requested) && result.slot_mode <= int(SlotMode::replay);
    return was_running && result.state_after == int(TrialState::succeeded) && known_mode &&
           result.current_trial_matches && result.has_rune_reward && result.is_campaign_slot &&
           !result.alternate_exit;
}
}
