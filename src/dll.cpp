#include <windows.h>
#include <bcrypt.h>
#include <unknwn.h>
#include <MinHook.h>
#include "build.hpp"
#include "reward_policy.hpp"
#include "circle_policy.hpp"
#include "circle_build.hpp"
#include "challenge_policy.hpp"
#include "challenge_build.hpp"
#include "console_input.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr const char* version = "0.3.0";
uintptr_t image = 0;
wchar_t game_directory[MAX_PATH]{}, ini_path[MAX_PATH]{};
// Keep the unproven reward experiment opt-in. Diagnostics remain available.
bool repair_rewards = false, console_enabled = true, trace_inventory = true, circle_enabled = true,
     challenge_enabled = true;
std::atomic<int> ready{0};
using Qpc = BOOL(WINAPI*)(LARGE_INTEGER*);
Qpc real_qpc = nullptr;
void** qpc_slot = nullptr;

template <class T> T at(uintptr_t rva) {
    return reinterpret_cast<T>(image + rva);
}

void log(const char* message) noexcept {
    wchar_t path[MAX_PATH]{};
    _snwprintf(path, MAX_PATH, L"%lsdoom-rune-trial-fix.log", game_directory);
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char line[1024]{};
    int length =
        std::snprintf(line, sizeof(line), "%02u:%02u:%02u %s\r\n", t.wHour, t.wMinute, t.wSecond, message);
    if (length > 0) {
        DWORD written = 0;
        WriteFile(file, line, static_cast<DWORD>(length < int(sizeof(line)) ? length : sizeof(line) - 1),
                  &written, nullptr);
    }
    CloseHandle(file);
}

bool write_memory(void* target, const void* bytes, size_t count) noexcept {
    DWORD old = 0, ignored = 0;
    if (!VirtualProtect(target, count, PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(target, bytes, count);
    const bool restored = VirtualProtect(target, count, old, &ignored) != FALSE;
    return FlushInstructionCache(GetCurrentProcess(), target, count) && restored;
}

// Diagnostics read defensively, including during level transitions. No external
// process is opened and no serialized save file is edited by this DLL.
template <class T> T read_field(uintptr_t object, uintptr_t offset = 0) noexcept {
    T value{};
    SIZE_T count = 0;
    if (!object ||
        !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(object + offset), &value,
                           sizeof(value), &count) ||
        count != sizeof(value))
        return T{};
    return value;
}
bool read_text(uintptr_t address, char* output, size_t capacity) noexcept {
    if (!address || !capacity)
        return false;
    for (size_t i = 0; i < capacity; ++i) {
        SIZE_T count = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address + i), output + i, 1,
                               &count) ||
            count != 1)
            return false;
        if (!output[i])
            return true;
        if (static_cast<unsigned char>(output[i]) < 32)
            return false;
    }
    output[capacity - 1] = 0;
    return false;
}

std::string hash_file(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cannot read executable");
    struct FileGuard {
        HANDLE value;
        ~FileGuard() {
            CloseHandle(value);
        }
    } fg{file};
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA-256 provider failed");
    struct AlgGuard {
        BCRYPT_ALG_HANDLE value;
        ~AlgGuard() {
            BCryptCloseAlgorithmProvider(value, 0);
        }
    } ag{algorithm};
    DWORD size = 0, got = 0;
    if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size),
                          &got, 0) < 0)
        throw std::runtime_error("SHA-256 properties failed");
    std::vector<UCHAR> object(size);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptCreateHash(algorithm, &hash, object.data(), size, nullptr, 0, 0) < 0)
        throw std::runtime_error("SHA-256 creation failed");
    struct HashGuard {
        BCRYPT_HASH_HANDLE value;
        ~HashGuard() {
            BCryptDestroyHash(value);
        }
    } hg{hash};
    std::array<UCHAR, 65536> buffer{};
    for (;;) {
        if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr))
            throw std::runtime_error("Executable read failed");
        if (!got)
            break;
        if (BCryptHashData(hash, buffer.data(), got, 0) < 0)
            throw std::runtime_error("SHA-256 update failed");
    }
    std::array<UCHAR, 32> digest{};
    if (BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0)
        throw std::runtime_error("SHA-256 finish failed");
    std::ostringstream result;
    for (auto byte : digest)
        result << std::hex << std::setw(2) << std::setfill('0') << unsigned(byte);
    return result.str();
}

int rune_id(uintptr_t perk) noexcept {
    char name[192]{};
    constexpr char prefix[] = "perk/zion/player/sp/enviroment_suit/";
    if (!read_text(read_field<uintptr_t>(perk, doom::layout::decl_name), name, sizeof(name)) ||
        std::strncmp(name, prefix, sizeof(prefix) - 1))
        return -1;
    const auto stats = read_field<uintptr_t>(perk, doom::layout::perk_stats);
    const auto count = read_field<int>(perk, doom::layout::perk_stat_count);
    if (!stats || count < 1 || count > 16)
        return -1;
    for (int i = 0; i < count; ++i) {
        int stat = read_field<int>(stats, i * 4);
        if (stat >= 0x359 && stat <= 0x364)
            return stat - 0x359;
    }
    return -1;
}

uintptr_t local_player(uintptr_t game) noexcept {
    if (!game)
        return 0;
    // The campaign has one player. Read the verified entity array rather than
    // calling session or player getters while a level is being restored.
    for (unsigned slot = 0; slot < doom::layout::max_clients; ++slot) {
        auto player = read_field<uintptr_t>(game, doom::layout::client_entities + slot * sizeof(uintptr_t));
        if (read_field<uintptr_t>(player) == image + doom::player_vtable)
            return player;
    }
    return 0;
}

struct CampaignContext {
    uintptr_t player = 0, slot_record = 0, user = 0, profile = 0;
    char slot[24]{};
    int mode = 0;
    bool alternate_exit = false;
};
CampaignContext campaign_context(uintptr_t game) noexcept {
    CampaignContext result;
    auto address = read_field<uintptr_t>(image + doom::opengl.save_context, doom::layout::save_slot_name);
    if (!read_text(address, result.slot, sizeof(result.slot)) || std::strlen(result.slot) != 9 ||
        std::strncmp(result.slot, "AUTOSAVE", 8) || result.slot[8] < '0' || result.slot[8] > '2')
        return result;
    result.player = local_player(game);
    if (!result.player)
        return result;
    // Use only an already-created profile. A native profile getter may lazily
    // initialize session objects and is unsafe during early inventory loading.
    auto session = read_field<uintptr_t>(image + doom::opengl.session);
    auto users = read_field<uintptr_t>(session, doom::layout::session_users);
    if (read_field<int>(users, doom::layout::local_user_count) != 1)
        return result;
    auto user = read_field<uintptr_t>(users, doom::layout::local_user_array);
    auto profile = read_field<uintptr_t>(user, doom::layout::cached_profile);
    if (!profile)
        return result;
    result.user = user;
    result.profile = profile;
    const int index = result.slot[8] - '0';
    const int count = read_field<int>(profile, doom::layout::profile_slot_count);
    if (count <= index || count > doom::layout::campaign_slots)
        return result;
    auto records = read_field<uintptr_t>(profile, doom::layout::profile_slots);
    if (!records)
        return result;
    // Read the same slot selected by the native helper, without invoking that
    // helper's lazy initialization or changing another slot's record.
    result.slot_record = records + index * doom::layout::slot_stride;
    result.mode = read_field<int>(result.slot_record, doom::layout::slot_mode);
    result.alternate_exit = read_field<uint8_t>(result.slot_record, doom::layout::slot_alternate_exit) != 0;
    return result;
}

uint16_t owned_runes(uintptr_t player) noexcept {
    if (!player)
        return 0;
    auto manager = player + doom::perk_manager;
    auto list = read_field<uintptr_t>(manager, doom::layout::acquired_perks);
    const int count = read_field<int>(manager, doom::layout::acquired_perk_count);
    if (!list || count < 0 || count > 1024)
        return 0;
    uint16_t mask = 0;
    for (int i = 0; i < count; ++i) {
        int rune = rune_id(read_field<uintptr_t>(list, i * 8));
        if (rune >= 0)
            mask |= static_cast<uint16_t>(1u << rune);
    }
    return mask;
}

// Achievement requests run on the engine's platform-update path. Load and
// console hooks only publish a request, so they never award from a loading task.
std::atomic<uint64_t> circle_generation{0};
std::atomic<uintptr_t> circle_queued_game{0};
std::atomic<bool> circle_stored{false}, circle_pump_seen{false};
std::atomic<unsigned> circle_request_count{0};
std::atomic_flag circle_busy = ATOMIC_FLAG_INIT;
doom::circle::RetryWindow circle_window;
uint64_t circle_seen_generation = 0;
using AchievementPump = void (*)(uintptr_t);
using AchievementStored = void (*)(uintptr_t, uintptr_t);
AchievementPump original_achievement_pump = nullptr;
AchievementStored original_achievement_stored = nullptr;

// Steamworks uses the default Windows x64 layout for this callback. Assert
// every inspected offset so a compiler layout change cannot fake confirmation.
struct StoredAchievementEvent {
    uint64_t game_id;
    bool group;
    char name[128];
    uint8_t padding[3];
    uint32_t current_progress, maximum_progress;
};
static_assert(offsetof(StoredAchievementEvent, name) == 9);
static_assert(offsetof(StoredAchievementEvent, current_progress) == 140);
static_assert(offsetof(StoredAchievementEvent, maximum_progress) == 144);
static_assert(sizeof(StoredAchievementEvent) == 152);

// Match the definition catalog against the acquired-perk pointer list, the
// same identity comparison used by the native ownership check. Trial menus
// and trial completion checkmarks alone do not establish campaign ownership.
doom::circle::Inventory canonical_runes(uintptr_t player) noexcept {
    if (!player || read_field<uintptr_t>(player) != image + doom::player_vtable)
        return {};
    const auto definition = read_field<uintptr_t>(player, doom::circle::build::player_definition);
    if (read_field<int>(definition, doom::circle::build::rune_catalog_count) != 12)
        return {};
    const auto catalog = read_field<uintptr_t>(definition, doom::circle::build::rune_catalog);
    const auto manager = player + doom::perk_manager;
    const int acquired_count = read_field<int>(manager, doom::layout::acquired_perk_count);
    const auto acquired = read_field<uintptr_t>(manager, doom::layout::acquired_perks);
    if (!catalog || acquired_count < 0 || acquired_count > 1024 || (acquired_count && !acquired))
        return {};
    doom::circle::Catalog result;
    for (int index = 0; index < 12; ++index) {
        const auto perk = read_field<uintptr_t>(catalog, index * sizeof(uintptr_t));
        char name[192]{};
        if (!read_text(read_field<uintptr_t>(perk, doom::layout::decl_name), name, sizeof(name)))
            return {};
        bool owned = false;
        for (int i = 0; i < acquired_count; ++i)
            if (read_field<uintptr_t>(acquired, i * sizeof(uintptr_t)) == perk) {
                owned = true;
                break;
            }
        // Match both the native earned-stat ID and its exact canonical name.
        // Trial-menu checkmarks or runes owned on another slot do not qualify.
        result.add(rune_id(perk), name, owned);
    }
    return result.finish();
}

bool campaign_mode() noexcept {
    const auto shell = read_field<uintptr_t>(image + doom::circle::build::shell_global);
    const auto table = read_field<uintptr_t>(shell);
    if (!shell ||
        read_field<uintptr_t>(table, doom::circle::build::game_mode_slot) !=
            image + doom::circle::build::native_game_mode ||
        read_field<uintptr_t>(table, doom::circle::build::arcade_check_slot) !=
            image + doom::circle::build::native_arcade_check)
        return false;
    if (read_field<int>(shell, doom::circle::build::shell_arcade_mode))
        return false;
    const auto value = at<uintptr_t (*)(uintptr_t)>(doom::circle::build::native_game_mode)(shell);
    char mode[32]{};
    return read_text(value, mode, sizeof(mode)) && std::strcmp(mode, "campaign") == 0;
}

uintptr_t native_achievement_system() noexcept {
    const auto session = read_field<uintptr_t>(image + doom::opengl.session);
    const auto system = read_field<uintptr_t>(session, doom::circle::build::session_achievements);
    return read_field<uintptr_t>(system) == image + doom::circle::build::achievement_vtable ? system : 0;
}

bool steam_achievement_state(bool& unlocked, const char* backend = doom::circle::backend_name) noexcept {
    // Read only this achievement through the same Steam accessor and query
    // slot used by the game's own implementation. Awarding is left to DOOM.
    const auto getter = read_field<uintptr_t>(image + doom::circle::build::steam_user_stats_import);
    if (!getter)
        return false;
    const auto stats = reinterpret_cast<uintptr_t (*)()>(getter)();
    const auto table = read_field<uintptr_t>(stats);
    const auto query = read_field<uintptr_t>(table, doom::circle::build::steam_get_achievement_slot);
    if (!stats || !query)
        return false;
    unlocked = false;
    return reinterpret_cast<bool (*)(uintptr_t, const char*, bool*)>(query)(stats, backend, &unlocked);
}

void queue_circle_check(uintptr_t game) noexcept {
    if (!circle_enabled || !game)
        return;
    // Publish the game pointer before the generation counter. The platform
    // thread acquires that counter before starting a fresh retry window.
    circle_queued_game.store(game, std::memory_order_relaxed);
    circle_generation.fetch_add(1, std::memory_order_release);
}

// Revalidate the live campaign on every attempt. A level transition or a
// changed slot must never reuse an earlier inventory eligibility decision.
void process_circle_check(uintptr_t system) {
    if (!circle_enabled || circle_busy.test_and_set(std::memory_order_acquire))
        return;
    struct Unlock {
        ~Unlock() {
            circle_busy.clear(std::memory_order_release);
        }
    } unlock;
    const uint64_t now = GetTickCount64();
    const uint64_t generation = circle_generation.load(std::memory_order_acquire);
    if (generation != circle_seen_generation) {
        circle_seen_generation = generation;
        circle_window.begin(now);
        circle_request_count.store(0);
        log("Circle achievement check queued after native inventory load or manual request.");
    }
    if (!circle_window.active)
        return;
    if (circle_stored.load()) {
        circle_window.active = false;
        return;
    }
    if (circle_window.expired(now)) {
        log(circle_window.accepted
                ? "Circle award accepted locally. Steam storage confirmation was not observed."
                : "Circle check timed out or exhausted its bounded requests. Use runeFixRecheck to retry.");
        circle_window.active = false;
        return;
    }
    if (!circle_window.due(now))
        return;
    circle_window.defer(now);
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    if (!game || game != circle_queued_game.load() || system != native_achievement_system())
        return;
    const auto current = campaign_context(game);
    if (!current.player || !current.user || !current.profile || !current.slot_record)
        return;
    const auto inventory = canonical_runes(current.player);
    if (!inventory.valid)
        return;
    const bool outside_trial = read_field<int>(game, doom::trial_runtime + doom::layout::trial_state) == 0;
    const bool valid_slot = current.mode == int(doom::SlotMode::none) && !current.alternate_exit;
    const bool campaign = campaign_mode();
    if (!doom::circle::eligible(campaign, outside_trial, valid_slot, inventory)) {
        char line[192]{};
        std::snprintf(
            line, sizeof(line),
            "Circle check skipped | slot=%s owned=%u/12 | requires normal campaign and all canonical runes.",
            current.slot, doom::circle::count(inventory.owned));
        log(line);
        circle_window.active = false;
        return;
    }
    bool unlocked = false;
    if (!steam_achievement_state(unlocked))
        return; // Steam has not supplied achievement data yet.
    if (unlocked && circle_window.requests == 0) {
        log("The Circle Is Complete is already unlocked in Steam's current achievement data.");
        circle_window.active = false;
        return;
    }
    if (!circle_window.may_request(now))
        return;
    // The target is a fixed native enum, never a user-supplied ID. This calls
    // DOOM's original achievement routine after proving the actual ownership.
    at<void (*)(uintptr_t, uintptr_t, int)>(doom::circle::build::native_unlock)(system, current.user,
                                                                                doom::circle::achievement_id);
    bool after = false;
    const bool accepted = steam_achievement_state(after) && after;
    circle_window.submitted(now, accepted);
    circle_request_count.store(circle_window.requests);
    log(accepted
            ? "Circle achievement request accepted by the game's native award path. Awaiting Steam stored callback."
            : "Circle native request was not accepted yet. A bounded retry remains available.");
    // Flush through the game's normal pending-stats method. This preserves its
    // own profile bookkeeping and the existing Steam callback registration.
    original_achievement_pump(system);
}

// Mission challenge history is separate from the restored, per-map HUD state.
// Read the native inventory's exact completion names rather than trusting a
// displayed 2/2 value, a raw count, or completion on another campaign slot.
template <class T> bool read_value(uintptr_t address, T& value) noexcept {
    SIZE_T got = 0;
    return address &&
           ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), &value,
                             sizeof(value), &got) &&
           got == sizeof(value);
}

doom::challenges::History challenge_history(uintptr_t game) noexcept {
    using namespace doom::challenges::build;
    int count = 0;
    uintptr_t list = 0;
    if (!game || !read_value(game + completed_count, count) || !read_value(game + completed_list, list) ||
        count < 0 || count > 36 || (count && !list))
        return {};
    doom::challenges::Catalog catalog;
    for (int i = 0; i < count; ++i) {
        char name[128]{};
        if (!read_text(read_field<uintptr_t>(list, i * string_stride + string_data), name, sizeof(name)))
            return {};
        catalog.add(name);
    }
    return catalog.finish();
}

std::atomic<uint64_t> challenge_generation{0};
std::atomic<uintptr_t> challenge_queued_game{0};
std::atomic<bool> challenge_stored{false};
std::atomic<unsigned> challenge_request_count{0};
doom::circle::RetryWindow challenge_window;
std::atomic_flag challenge_busy = ATOMIC_FLAG_INIT;
uint64_t challenge_seen_generation = 0;
using MapChallengeUpdate = void (*)(uintptr_t);
MapChallengeUpdate original_challenge_update = nullptr;
uintptr_t challenge_armed_entity = 0;
uint64_t challenge_armed_generation = 0;
bool challenge_record_pending = false;

void queue_challenges_check(uintptr_t game) noexcept {
    if (!challenge_enabled || !game)
        return;
    challenge_queued_game.store(game, std::memory_order_relaxed);
    challenge_generation.fetch_add(1, std::memory_order_release);
}

// Only the native game update thread reads or changes these transient fields.
// Serialized save data is left to DOOM's normal challenge and save routines.
template <class T> bool write_field(uintptr_t address, T value) noexcept {
    SIZE_T written = 0;
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), &value, sizeof(value),
                              &written) &&
           written == sizeof(value);
}

bool rearm_double_take(uintptr_t entity, uintptr_t game) {
    using namespace doom::challenges;
    using namespace doom::challenges::build;
    if (!challenge_enabled || !game || read_field<uintptr_t>(entity) != image + entity_vtable ||
        read_field<uintptr_t>(game, current_entity) != entity || read_field<int>(entity, rule_count) != 3)
        return false;
    const auto rules_address = read_field<uintptr_t>(entity, rules);
    if (!rules_address)
        return false;
    // All three declarations must identify Advanced Research Complex. This
    // excludes another map with similar statistics or a stale entity pointer.
    for (unsigned i = 0; i < 3; ++i) {
        const auto declaration = read_field<uintptr_t>(rules_address, i * rule_stride);
        char name[128]{};
        if (!read_text(read_field<uintptr_t>(declaration, doom::layout::decl_name), name, sizeof(name)) ||
            std::strcmp(name, names[doom::challenges::double_take_index - 1 + i]))
            return false;
    }
    const auto generation = challenge_generation.load();
    if (challenge_armed_entity == entity && challenge_armed_generation == generation)
        return false;
    const auto current = campaign_context(game);
    const auto inventory = canonical_runes(current.player);
    const auto history = challenge_history(game);
    const auto rule = rules_address + rule_stride;
    const auto declaration = read_field<uintptr_t>(rule);
    const auto conditions = read_field<uintptr_t>(declaration, declaration_conditions);
    const auto progress = read_field<uintptr_t>(rule, rule_progress);
    const bool known_condition = progress && conditions && read_field<int>(rule, rule_progress_count) == 1 &&
                                 read_field<int>(declaration, declaration_condition_count) == 1 &&
                                 read_field<int>(conditions) == rune_found_stat &&
                                 read_field<int>(conditions, 4) == 0 && read_field<int>(conditions, 8) == 2;
    const int initial = read_field<int>(entity, initial_completed);
    RepairEvidence evidence{campaign_mode(),
                            read_field<int>(game, doom::trial_runtime + doom::layout::trial_state) == 0,
                            current.player && current.user && current.profile && current.slot_record &&
                                current.mode == int(doom::SlotMode::none) && !current.alternate_exit &&
                                read_field<uintptr_t>(entity, current_player) == current.player,
                            inventory.valid,
                            inventory.owned,
                            known_condition,
                            read_field<uint8_t>(rule, rule_completed) == 1,
                            read_field<int>(progress),
                            initial};
    if (!needs_repair(evidence, history))
        return false;
    challenge_armed_entity = entity;
    challenge_armed_generation = generation;
    // Initialization can mark a restored 2/2 as complete without delivering
    // the completion event. Re-arm only that event and its progress-change
    // notification. The next original update recomputes the real value from
    // native stats, updates Mission Select data and records the earned name.
    // Undo partial writes if any field cannot be changed.
    if (!write_field<int>(progress, 1))
        return false;
    if (!write_field<int>(entity + initial_completed, initial - 1)) {
        write_field<int>(progress, evidence.restored_progress);
        return false;
    }
    if (!write_field<uint8_t>(rule + rule_completed, 0)) {
        write_field<int>(entity + initial_completed, initial);
        write_field<int>(progress, evidence.restored_progress);
        return false;
    }
    challenge_record_pending = true;
    log("Double Take | verified both ARC runes and native 2/2, but completion history is missing. Re-armed native completion.");
    return true;
}

void map_challenge_update(uintptr_t entity) {
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    rearm_double_take(entity, game);
    // The original routine owns rewards, progress reporting, history insertion
    // and challenge statistics. Do not substitute fabricated completed entries.
    original_challenge_update(entity);
    if (challenge_record_pending && entity == challenge_armed_entity &&
        read_field<uintptr_t>(game, doom::challenges::build::current_entity) == entity) {
        const auto history = challenge_history(game);
        if (history.valid && history.has(doom::challenges::double_take_index)) {
            challenge_record_pending = false;
            log("Double Take | native completion recorded in campaign history. Disk persistence still requires verification.");
            queue_challenges_check(game);
        }
    }
}

void process_challenges_check(uintptr_t system) {
    if (!challenge_enabled || challenge_busy.test_and_set(std::memory_order_acquire))
        return;
    struct Unlock {
        ~Unlock() {
            challenge_busy.clear(std::memory_order_release);
        }
    } unlock;
    const uint64_t now = GetTickCount64();
    const auto generation = challenge_generation.load(std::memory_order_acquire);
    if (generation != challenge_seen_generation) {
        challenge_seen_generation = generation;
        challenge_window.begin(now);
        challenge_request_count.store(0);
    }
    if (!challenge_window.active)
        return;
    if (challenge_stored.load()) {
        challenge_window.active = false;
        return;
    }
    if (challenge_window.expired(now)) {
        log("Mission challenge achievement check finished without a Steam storage confirmation.");
        challenge_window.active = false;
        return;
    }
    if (!challenge_window.due(now))
        return;
    challenge_window.defer(now);
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    if (!game || game != challenge_queued_game.load() || system != native_achievement_system())
        return;
    const auto current = campaign_context(game);
    const auto history = challenge_history(game);
    if (!current.player || !current.user || !current.profile || !current.slot_record || !history.valid)
        return;
    if (!doom::challenges::award_eligible(
            campaign_mode(), read_field<int>(game, doom::trial_runtime + doom::layout::trial_state) == 0,
            current.mode == int(doom::SlotMode::none) && !current.alternate_exit, history)) {
        char line[160]{};
        std::snprintf(line, sizeof(line),
                      "Mission challenges | saved completions=%u/36. No achievement request.", history.count);
        log(line);
        challenge_window.active = false;
        return;
    }
    bool unlocked = false;
    if (!steam_achievement_state(unlocked, doom::challenges::backend_name))
        return;
    if (unlocked && !challenge_window.requests) {
        log("What Else Ya Got? is already unlocked in Steam's current achievement data.");
        challenge_window.active = false;
        return;
    }
    if (!challenge_window.may_request(now))
        return;
    // The native routine receives a fixed ID only after checking all 36 exact
    // completion names on this slot. No other achievements can be requested.
    at<void (*)(uintptr_t, uintptr_t, int)>(doom::circle::build::native_unlock)(
        system, current.user, doom::challenges::achievement_id);
    bool after = false;
    challenge_window.submitted(now, steam_achievement_state(after, doom::challenges::backend_name) && after);
    challenge_request_count.store(challenge_window.requests);
    log("Mission challenges | all 36 verified. Requested What Else Ya Got? through the native award path.");
    original_achievement_pump(system);
}

void describe_challenges(bool to_console) {
    const auto history = challenge_history(read_field<uintptr_t>(image + doom::opengl.game));
    char line[192]{};
    std::snprintf(
        line, sizeof(line),
        "Mission challenges | history=%s count=%u/36 DoubleTake=%s requests=%u stored=%s automatic=%s",
        history.valid ? "valid" : "unavailable", history.count,
        history.has(doom::challenges::double_take_index) ? "recorded" : "missing",
        challenge_request_count.load(), challenge_stored.load() ? "confirmed" : "not observed",
        challenge_enabled ? "on" : "off");
    log(line);
    if (to_console)
        at<void (*)(const char*, ...)>(doom::opengl.print)("%s\n", line);
}

void achievement_pump(uintptr_t system) {
    original_achievement_pump(system);
    if (!circle_pump_seen.exchange(true))
        log("Native achievement update hook is active.");
    process_circle_check(system);
    process_challenges_check(system);
}

void achievement_stored(uintptr_t system, uintptr_t event) {
    original_achievement_stored(system, event);
    StoredAchievementEvent value{};
    SIZE_T bytes = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(event), &value, sizeof(value),
                           &bytes) ||
        bytes != sizeof(value) || !std::memchr(value.name, 0, sizeof(value.name)))
        return;
    if (doom::circle::stored_completion(value.game_id, value.name, value.current_progress,
                                        value.maximum_progress)) {
        circle_stored.store(true);
        log("Steam confirmed The Circle Is Complete was fully unlocked and stored.");
    }
    if (doom::challenges::stored_completion(value.game_id, value.name, value.current_progress,
                                            value.maximum_progress)) {
        challenge_stored.store(true);
        log("Steam confirmed What Else Ya Got? was fully unlocked and stored.");
    }
}

void describe_circle(bool to_console) {
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    const auto current = campaign_context(game);
    const auto inventory = canonical_runes(current.player);
    bool unlocked = false;
    const bool ready = steam_achievement_state(unlocked);
    char line[256]{};
    std::snprintf(line, sizeof(line),
                  "Circle | canonicalCatalog=%s owned=%u/12 Steam=%s requests=%u stored=%s automatic=%s",
                  inventory.valid ? "valid" : "unavailable", doom::circle::count(inventory.owned),
                  !ready     ? "unavailable"
                  : unlocked ? "unlocked"
                             : "locked",
                  circle_request_count.load(), circle_stored.load() ? "confirmed" : "not observed",
                  circle_enabled ? "on" : "off");
    log(line);
    if (to_console)
        at<void (*)(const char*, ...)>(doom::opengl.print)("%s\n", line);
}

void describe(const char* event, uintptr_t game, bool to_console = false) noexcept {
    const auto current = campaign_context(game);
    const int state = game ? read_field<int>(game, doom::trial_runtime + doom::layout::trial_state) : -1;
    const auto runes = owned_runes(current.player);
    char line[512]{};
    std::snprintf(line, sizeof(line),
                  "%s | slot=%s mode=%d state=%d ownedRunes=0x%03x BloodFueled=%s rewardExperiment=%s", event,
                  current.slot[0] ? current.slot : "none", current.mode, state, unsigned(runes),
                  !current.player     ? "unavailable"
                  : runes & (1u << 8) ? "owned"
                                      : "missing",
                  repair_rewards ? "on" : "off");
    log(line);
    if (to_console)
        at<void (*)(const char*, ...)>(doom::opengl.print)("%s\n", line);
}

using EndChallenge = void (*)(uintptr_t, uintptr_t);
using SaveReward = void (*)(uintptr_t);
using LoadInventory = bool (*)(uintptr_t, uintptr_t);
EndChallenge original_end = nullptr;
SaveReward original_save = nullptr;
LoadInventory original_load = nullptr;

void end_challenge(uintptr_t runtime, uintptr_t trial) {
    const int before = read_field<int>(runtime, doom::layout::trial_state);
    // Let the engine decide whether the trial actually succeeded and update
    // its normal stats, timers, UI and callbacks before considering a repair.
    original_end(runtime, trial);
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    const auto current = campaign_context(game);
    const auto reward = read_field<uintptr_t>(trial, doom::trial_reward);
    const doom::TrialResult result{before,
                                   read_field<int>(runtime, doom::layout::trial_state),
                                   current.mode,
                                   game && runtime == game + doom::trial_runtime && trial &&
                                       read_field<uintptr_t>(runtime, doom::trial_definition) == trial,
                                   rune_id(reward) >= 0,
                                   current.slot_record != 0,
                                   current.alternate_exit};
    char name[192]{};
    read_text(read_field<uintptr_t>(reward, doom::layout::decl_name), name, sizeof(name));
    char line[512]{};
    std::snprintf(
        line, sizeof(line),
        "Native trial success callback | reward=%s | before=%d after=%d slot=%s mode=%d eligible=%d", name,
        before, result.state_after, current.slot, current.mode, doom::should_save_reward(result));
    log(line);
    if (repair_rewards && doom::should_save_reward(result) &&
        current.mode != int(doom::SlotMode::reward_pending)) {
        // Preserve this optional experiment for a future reproducer. Both
        // observed trials already used reward_pending, so this branch did not
        // run. The original result screen still owns the actual award and save.
        const int pending = int(doom::SlotMode::reward_pending);
        SIZE_T written = 0;
        if (WriteProcessMemory(GetCurrentProcess(),
                               reinterpret_cast<void*>(current.slot_record + doom::layout::slot_mode),
                               &pending, sizeof(pending), &written) &&
            written == sizeof(pending))
            log("Marked successful trial for the native campaign reward save.");
        else
            log("Could not update trial return mode. No reward save was forced.");
    }
    describe("After successful trial", game);
}

void save_reward(uintptr_t game) {
    describe("Native reward save entered", game);
    original_save(game);
    // The native save is asynchronous. Returning from this call confirms that
    // the function ran, not that the save is safely on disk yet.
    describe("Native reward save returned (disk completion not verified)", game);
    queue_circle_check(game);
    queue_challenges_check(game);
}

bool load_inventory(uintptr_t game, uintptr_t file) {
    const bool loaded = original_load(game, file);
    if (trace_inventory)
        describe(loaded ? "Native inventory load OK" : "Native inventory load failed", game);
    if (loaded) {
        queue_circle_check(game);
        queue_challenges_check(game);
    }
    return loaded;
}

// Persistent registration storage is required because the native command
// constructor links this object into the engine's startup list.
struct CommandDefinition {
    void* next;
    const char* name;
    void (*callback)(const void*);
    const char* description;
    void* completion;
    uint32_t flags, padding;
};
static_assert(sizeof(CommandDefinition) == 48);
static_assert(offsetof(CommandDefinition, callback) == 0x10);
static_assert(offsetof(CommandDefinition, flags) == 0x28);
std::array<CommandDefinition, 2> command_definitions{};
std::atomic<bool> commands_registered{false};
using Startup = void (*)();
Startup original_startup = nullptr;
void status(const void*) {
    describe("DOOM Rune Trial Fix 0.3.0", read_field<uintptr_t>(image + doom::opengl.game), true);
    describe_circle(true);
    describe_challenges(true);
}
void recheck(const void*) {
    if (!circle_enabled && !challenge_enabled) {
        at<void (*)(const char*, ...)>(doom::opengl.print)(
            "Achievement fixes are disabled in the settings file.\n");
        return;
    }
    const auto game = read_field<uintptr_t>(image + doom::opengl.game);
    queue_circle_check(game);
    queue_challenges_check(game);
    at<void (*)(const char*, ...)>(doom::opengl.print)(
        "Recheck queued. Awards require all twelve canonical runes or all 36 recorded mission challenges.\n");
}
void startup() {
    if (!commands_registered.exchange(true)) {
        const char* names[]{"runeFixStatus", "runeFixRecheck"};
        const char* help[]{"Show rune ownership, recorded mission challenges and achievement status.",
                           "Recheck the two supported achievements after validating their earned progress."};
        void (*callbacks[])(const void*){status, recheck};
        for (size_t i = 0; i < command_definitions.size(); ++i)
            at<void* (*)(void*, const char*, void (*)(const void*), const char*, void*, uint32_t)>(
                doom::opengl.command_ctor)(&command_definitions[i], names[i], callbacks[i], help[i], nullptr,
                                           6);
        log("Added runeFixStatus and runeFixRecheck with console registration flags 6.");
    }
    original_startup();
}

using ProcessEvent = bool (*)(void*, const doom::InputEvent*, bool);
ProcessEvent original_event = nullptr;
doom::ConsoleInput console_input;
bool console_event(void* self, const doom::InputEvent* event, bool force) {
    if (!event)
        return original_event(self, event, force);
    auto table = *static_cast<uintptr_t**>(self);
    const bool active = reinterpret_cast<bool (*)(void*)>(table[7])(self);
    const bool modified = (GetKeyState(VK_CONTROL) | GetKeyState(VK_MENU) | GetKeyState(VK_SHIFT)) & 0x8000;
    auto route = console_input.route(*event, active, modified);
    if (route == doom::InputRoute::consume)
        return true;
    if (route == doom::InputRoute::console_key) {
        auto mapped = *event;
        mapped.key = 0x29;
        return original_event(self, &mapped, force);
    }
    return original_event(self, event, force);
}

void verify_site(uintptr_t rva, const char* bytes, size_t length) {
    if (std::memcmp(at<void*>(rva), bytes, length))
        throw std::runtime_error("Runtime hook bytes differ from the supported build");
}
void initialize() {
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (hash_file(executable) != doom::opengl.sha256)
        throw std::runtime_error(
            "Unsupported executable. This release requires the verified OpenGL version.");
    challenge_enabled = GetPrivateProfileIntW(L"Features", L"DoubleTake", 1, ini_path) != 0;
    circle_enabled = GetPrivateProfileIntW(L"Features", L"CircleAchievement", 1, ini_path) != 0;
    repair_rewards = GetPrivateProfileIntW(L"Features", L"RuneRewards", 0, ini_path) != 0;
    console_enabled = GetPrivateProfileIntW(L"Features", L"Console", 1, ini_path) != 0;
    trace_inventory = GetPrivateProfileIntW(L"Debug", L"TraceInventory", 1, ini_path) != 0;
    verify_site(doom::opengl.end_challenge, "\x48\x8b\xc4\x56\x57\x41\x54\x41\x56\x41\x57", 11);
    verify_site(doom::opengl.save_reward, "\x48\x8b\xc4\x57\x41\x56\x41\x57", 8);
    verify_site(doom::opengl.load_inventory, "\x40\x55\x53\x56\x57\x41\x56\x48\x8b\xec\x48\x83\xec\x30", 14);
    verify_site(doom::opengl.startup, "\x48\x83\xec\x38", 4);
    verify_site(doom::opengl.console_event, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x32\xc0", 12);
    verify_site(doom::circle::build::native_unlock, "\x40\x53\x56\x57\x48\x81\xec\x20\x01\x00\x00", 11);
    verify_site(doom::circle::build::native_store_pump, "\x48\x83\xec\x28\x80\x79\x51\x00", 8);
    verify_site(doom::circle::build::native_stored_callback, "\x4c\x8d\x4a\x09\x33\xc9", 6);
    verify_site(doom::circle::build::native_game_mode, "\x48\x83\xec\x28\x48\x83\xc1\x20", 8);
    verify_site(doom::circle::build::native_arcade_check, "\x83\xb9\x6c\x27\x01\x00\x00", 7);
    verify_site(doom::challenges::build::native_update, "\x48\x8b\xc4\x56\x57\x41\x54\x41\x56\x41\x57", 11);
    char enum_name[64]{}, format[16]{};
    const auto enum_pointer = read_field<uintptr_t>(image + doom::circle::build::achievement_enum_record);
    if (!read_text(enum_pointer, enum_name, sizeof(enum_name)) ||
        std::strcmp(enum_name, "GAME_ACHIEVEMENT_18") ||
        read_field<uint64_t>(image + doom::circle::build::achievement_enum_record, 8) !=
            doom::circle::achievement_id ||
        !read_text(image + doom::circle::build::steam_name_format, format, sizeof(format)) ||
        std::strcmp(format, "ach_%i"))
        throw std::runtime_error("Circle achievement identity does not match the verified native enum");
    char challenge_enum[64]{};
    const auto challenge_record = image + doom::challenges::build::achievement_enum_record;
    if (!read_text(read_field<uintptr_t>(challenge_record), challenge_enum, sizeof(challenge_enum)) ||
        std::strcmp(challenge_enum, "GAME_ACHIEVEMENT_27") ||
        read_field<uint64_t>(challenge_record, 8) != doom::challenges::achievement_id)
        throw std::runtime_error(
            "Mission challenge achievement identity differs from the verified native enum");
    if (MH_Initialize() != MH_OK)
        throw std::runtime_error("Hook initialization failed");
    auto hook = [](uintptr_t rva, void* replacement, void** original) {
        if (MH_CreateHook(at<void*>(rva), replacement, original) != MH_OK)
            throw std::runtime_error("Could not prepare a native hook");
    };
    hook(doom::opengl.end_challenge, reinterpret_cast<void*>(end_challenge),
         reinterpret_cast<void**>(&original_end));
    hook(doom::opengl.save_reward, reinterpret_cast<void*>(save_reward),
         reinterpret_cast<void**>(&original_save));
    hook(doom::opengl.load_inventory, reinterpret_cast<void*>(load_inventory),
         reinterpret_cast<void**>(&original_load));
    hook(doom::circle::build::native_store_pump, reinterpret_cast<void*>(achievement_pump),
         reinterpret_cast<void**>(&original_achievement_pump));
    hook(doom::circle::build::native_stored_callback, reinterpret_cast<void*>(achievement_stored),
         reinterpret_cast<void**>(&original_achievement_stored));
    hook(doom::challenges::build::native_update, reinterpret_cast<void*>(map_challenge_update),
         reinterpret_cast<void**>(&original_challenge_update));
    if (console_enabled) {
        hook(doom::opengl.startup, reinterpret_cast<void*>(startup),
             reinterpret_cast<void**>(&original_startup));
        hook(doom::opengl.console_event, reinterpret_cast<void*>(console_event),
             reinterpret_cast<void**>(&original_event));
    }
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK)
        throw std::runtime_error("Could not enable native hooks");
    log("Initialized DOOM Rune Trial Fix 0.3.0 for OpenGL.");
}

BOOL WINAPI bootstrap_qpc(LARGE_INTEGER* counter) {
    // Defer hashing and MinHook setup until the first normal timing call,
    // outside DllMain's loader lock. Restore the timing import immediately.
    const auto original = real_qpc;
    if (qpc_slot) {
        void* pointer = reinterpret_cast<void*>(original);
        write_memory(qpc_slot, &pointer, sizeof(pointer));
    }
    int expected = 0;
    if (ready.compare_exchange_strong(expected, 1)) {
        try {
            initialize();
            ready.store(2);
        } catch (const std::exception& e) {
            log(e.what());
            MH_DisableHook(MH_ALL_HOOKS);
            MH_Uninitialize();
            ready.store(-1);
        } catch (...) {
            log("Unexpected initialization failure. Mod disabled.");
            MH_DisableHook(MH_ALL_HOOKS);
            MH_Uninitialize();
            ready.store(-1);
        }
    }
    return original(counter);
}
bool install_bootstrap() {
    // Replace only this executable's named import. Other modules continue to
    // call the real QueryPerformanceCounter without passing through our hook.
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    auto import_rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!import_rva)
        return false;
    auto descriptor = at<IMAGE_IMPORT_DESCRIPTOR*>(import_rva);
    for (; descriptor->Name; ++descriptor) {
        if (_stricmp(at<const char*>(descriptor->Name), "KERNEL32.dll"))
            continue;
        if (!descriptor->OriginalFirstThunk)
            return false;
        auto names = at<IMAGE_THUNK_DATA64*>(descriptor->OriginalFirstThunk);
        auto addresses = at<IMAGE_THUNK_DATA64*>(descriptor->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addresses) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))
                continue;
            auto symbol = at<IMAGE_IMPORT_BY_NAME*>(static_cast<uintptr_t>(names->u1.AddressOfData));
            if (std::strcmp(reinterpret_cast<const char*>(symbol->Name), "QueryPerformanceCounter"))
                continue;
            qpc_slot = reinterpret_cast<void**>(&addresses->u1.Function);
            real_qpc = reinterpret_cast<Qpc>(*qpc_slot);
            void* hook = reinterpret_cast<void*>(bootstrap_qpc);
            return write_memory(qpc_slot, &hook, sizeof(hook));
        }
    }
    return false;
}

INIT_ONCE system_once = INIT_ONCE_STATIC_INIT;
using CreateInput = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
CreateInput system_create = nullptr;
BOOL CALLBACK load_system_input(PINIT_ONCE, void*, void**) {
    // Use the absolute system path to avoid loading our proxy again, or relying
    // on a second mod DLL. INIT_ONCE resolves the real export only once.
    wchar_t path[MAX_PATH]{};
    UINT length = GetSystemDirectoryW(path, MAX_PATH);
    if (!length || length + 13 >= MAX_PATH)
        return FALSE;
    std::wcscat(path, L"\\dinput8.dll");
    auto module = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
        return FALSE;
    auto symbol = GetProcAddress(module, "DirectInput8Create");
    static_assert(sizeof(symbol) == sizeof(system_create));
    std::memcpy(&system_create, &symbol, sizeof(symbol));
    return system_create != nullptr;
}
}
extern "C" __declspec(dllexport) const char* DoomRuneTrialFixVersion() {
    return version;
}
extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version_number,
                                                                   REFIID iid, LPVOID* output,
                                                                   LPUNKNOWN outer) {
    if (!InitOnceExecuteOnce(&system_once, load_system_input, nullptr, nullptr) || !system_create)
        return E_FAIL;
    return system_create(instance, version_number, iid, output, outer);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    image = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    auto filename = std::wcsrchr(executable, L'\\');
    filename = filename ? filename + 1 : executable;
    if (_wcsicmp(filename, L"DOOMx64.exe") && _wcsicmp(filename, L"DOOMx64vk.exe"))
        return TRUE;
    GetModuleFileNameW(instance, game_directory, MAX_PATH);
    auto slash = std::wcsrchr(game_directory, L'\\');
    if (!slash)
        return TRUE;
    slash[1] = 0;
    _snwprintf(ini_path, MAX_PATH, L"%lsdoom-rune-trial-fix.ini", game_directory);
    log("Loading DOOM Rune Trial Fix 0.3.0.");
    if (!install_bootstrap()) {
        log("Startup timing import unavailable. Mod disabled.");
        ready.store(-1);
    }
    return TRUE;
}
