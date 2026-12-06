#pragma once
#include <cstdint>

namespace doom::circle::build {
// RVAs for the same SHA-256-verified OpenGL executable as doom::opengl.
inline constexpr uintptr_t native_unlock = 0x1ad09a0;
inline constexpr uintptr_t native_store_pump = 0x1ad0dd0;
inline constexpr uintptr_t native_stored_callback = 0x1ad0db0;
inline constexpr uintptr_t achievement_vtable = 0x29274d0;
inline constexpr uintptr_t steam_user_stats_import = 0x1fdeae8;
inline constexpr uintptr_t achievement_enum_record = 0x3583370;
inline constexpr uintptr_t achievement_enum_name = 0x2800a08;
inline constexpr uintptr_t steam_name_format = 0x2927634;
inline constexpr uintptr_t shell_global = 0x3633430;
inline constexpr uintptr_t native_game_mode = 0x156bd40;
inline constexpr uintptr_t native_arcade_check = 0x156e0c0;

// Object fields and vtable slots, not image RVAs.
inline constexpr uintptr_t session_achievements = 0x348c8;
inline constexpr uintptr_t shell_arcade_mode = 0x1276c;
inline constexpr uintptr_t game_mode_slot = 0x388;
inline constexpr uintptr_t arcade_check_slot = 0x488;
inline constexpr uintptr_t player_definition = 0x3db50;
inline constexpr uintptr_t rune_catalog = 0x6e8;
inline constexpr uintptr_t rune_catalog_count = 0x6f0;
inline constexpr uintptr_t steam_get_achievement_slot = 0x30;
}
