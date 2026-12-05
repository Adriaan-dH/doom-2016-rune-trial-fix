#include <windows.h>
#include <bcrypt.h>
#include <unknwn.h>
#include <MinHook.h>
#include "build.hpp"
#include "reward_policy.hpp"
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
constexpr const char* version = "0.1.0-dev";
uintptr_t image = 0;
wchar_t game_directory[MAX_PATH]{}, ini_path[MAX_PATH]{};
// Keep the unproven reward experiment opt-in. Diagnostics remain available.
bool repair_rewards = false, console_enabled = true, trace_inventory = true;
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
    uintptr_t player = 0, slot_record = 0;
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

void describe(const char* event, uintptr_t game, bool to_console = false) noexcept {
    const auto current = campaign_context(game);
    const int state = game ? read_field<int>(game, doom::trial_runtime + doom::layout::trial_state) : -1;
    const auto runes = owned_runes(current.player);
    char line[512]{};
    std::snprintf(line, sizeof(line),
                  "%s | slot=%s mode=%d state=%d ownedRunes=0x%03x BloodFueled=%s rewards=%s", event,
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
}

bool load_inventory(uintptr_t game, uintptr_t file) {
    const bool loaded = original_load(game, file);
    if (trace_inventory)
        describe(loaded ? "Native inventory load OK" : "Native inventory load failed", game);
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
CommandDefinition status_definition{};
std::atomic<bool> status_registered{false};
using Startup = void (*)();
Startup original_startup = nullptr;
void status(const void*) {
    describe("DOOM Rune Trial Fix 0.1.0-dev", read_field<uintptr_t>(image + doom::opengl.game), true);
}
void startup() {
    // Match the visibility and execution flags used by the exposed console commands.
    if (!status_registered.exchange(true))
        at<void* (*)(void*, const char*, void (*)(const void*), const char*, void*, uint32_t)>(
            doom::opengl.command_ctor)(&status_definition, "runeFixStatus", status,
                                       "Show the active slot and native rune ownership.", nullptr, 6);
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
            "Unsupported executable. This test build requires the verified OpenGL version.");
    repair_rewards = GetPrivateProfileIntW(L"Features", L"RuneRewards", 0, ini_path) != 0;
    console_enabled = GetPrivateProfileIntW(L"Features", L"Console", 1, ini_path) != 0;
    trace_inventory = GetPrivateProfileIntW(L"Debug", L"TraceInventory", 1, ini_path) != 0;
    verify_site(doom::opengl.end_challenge, "\x48\x8b\xc4\x56\x57\x41\x54\x41\x56\x41\x57", 11);
    verify_site(doom::opengl.save_reward, "\x48\x8b\xc4\x57\x41\x56\x41\x57", 8);
    verify_site(doom::opengl.load_inventory, "\x40\x55\x53\x56\x57\x41\x56\x48\x8b\xec\x48\x83\xec\x30", 14);
    verify_site(doom::opengl.startup, "\x48\x83\xec\x38", 4);
    verify_site(doom::opengl.console_event, "\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x20\x32\xc0", 12);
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
    if (console_enabled) {
        hook(doom::opengl.startup, reinterpret_cast<void*>(startup),
             reinterpret_cast<void**>(&original_startup));
        hook(doom::opengl.console_event, reinterpret_cast<void*>(console_event),
             reinterpret_cast<void**>(&original_event));
    }
    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK)
        throw std::runtime_error("Could not enable native hooks");
    log("Initialized DOOM Rune Trial Fix 0.1.0-dev for OpenGL.");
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
    log("Loading DOOM Rune Trial Fix 0.1.0-dev.");
    if (!install_bootstrap()) {
        log("Startup timing import unavailable. Mod disabled.");
        ready.store(-1);
    }
    return TRUE;
}
