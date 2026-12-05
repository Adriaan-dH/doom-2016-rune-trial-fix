#pragma once
#include <cstdint>

namespace doom {
// Exact executable hashes and RVAs keep unknown game updates from receiving
// hooks built for a different layout. The first test build supports OpenGL.
struct Build {
    const wchar_t* executable;
    const char* sha256;
    uintptr_t game, end_challenge, save_reward, load_inventory;
    uintptr_t session, save_context;
    uintptr_t startup, command_ctor, print, console_event;
};
// clang-format off
inline constexpr Build opengl{
    L"DOOMx64.exe",
    "1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e",
    0x4414d50, // game
    0xb95560, // end_challenge
    0x3b32e0, // save_reward
    0x39ea40, // load_inventory
    0x46a9e98, // session
    0x46b0fd0, // save_context
    0x14bdd0, // startup
    0x2780e0, // command_ctor
    0x283090, // print
    0x16843f0 // console_event
};
// clang-format on
inline constexpr uintptr_t player_vtable = 0x22bafc8;
inline constexpr uintptr_t trial_runtime = 0x300ac8;
inline constexpr uintptr_t trial_definition = 0x20;
inline constexpr uintptr_t trial_reward = 0x170;
inline constexpr uintptr_t perk_manager = 0x45b80;

// Field offsets belong to game objects, not to the executable image. Keeping
// them named makes the reads easier to audit against a particular build.
namespace layout {
inline constexpr uintptr_t decl_name = 0x08;
inline constexpr uintptr_t perk_stats = 0x118;
inline constexpr uintptr_t perk_stat_count = 0x120;
inline constexpr uintptr_t client_entities = 0x453f8;
inline constexpr unsigned max_clients = 12;
inline constexpr uintptr_t save_slot_name = 0xf8;
inline constexpr uintptr_t session_users = 0x348c0;
inline constexpr uintptr_t local_user_count = 0x60;
inline constexpr uintptr_t local_user_array = 0x58;
inline constexpr uintptr_t cached_profile = 0x40;
inline constexpr uintptr_t profile_slots = 0xb410;
inline constexpr uintptr_t profile_slot_count = 0xb418;
inline constexpr int campaign_slots = 3;
inline constexpr uintptr_t slot_stride = 0x108;
inline constexpr uintptr_t slot_mode = 0x08;
inline constexpr uintptr_t slot_alternate_exit = 0x05;
inline constexpr uintptr_t acquired_perks = 0x28;
inline constexpr uintptr_t acquired_perk_count = 0x30;
inline constexpr uintptr_t trial_state = 0x08;
}

}
