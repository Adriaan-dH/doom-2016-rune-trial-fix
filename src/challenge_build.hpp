#pragma once
#include <cstdint>

namespace doom::challenges::build {
// These fields belong to the same exact OpenGL build as doom::opengl.
inline constexpr uintptr_t achievement_enum_record = 0x3583400;
inline constexpr uintptr_t native_update = 0xe62a40;
inline constexpr uintptr_t entity_vtable = 0x22cfb08;
inline constexpr uintptr_t current_entity = 0x29a0e8;
inline constexpr uintptr_t completed_list = 0x51f500;
inline constexpr uintptr_t completed_count = 0x51f508;
inline constexpr uintptr_t string_stride = 0x30;
inline constexpr uintptr_t string_data = 0x10;
inline constexpr uintptr_t rules = 0xc90;
inline constexpr uintptr_t rule_count = 0xc98;
inline constexpr uintptr_t current_player = 0xcb0;
inline constexpr uintptr_t initial_completed = 0xce0;
inline constexpr uintptr_t rule_stride = 0x50;
inline constexpr uintptr_t rule_progress = 0x30;
inline constexpr uintptr_t rule_progress_count = 0x38;
inline constexpr uintptr_t rule_completed = 0x49;
inline constexpr uintptr_t declaration_conditions = 0xf0;
inline constexpr uintptr_t declaration_condition_count = 0xf8;
inline constexpr int rune_found_stat = 0x3ba;
}
