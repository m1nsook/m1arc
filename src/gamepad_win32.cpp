#include "gamepad_win32.hpp"
#include "input.hpp"

#include <cstring>
#include <atomic>
#include <mutex>

namespace m1arc {
namespace {
std::atomic<GamepadPoller::GetState> originalGamePoll{nullptr};
std::atomic_bool gameImportInstalled{false};
std::mutex isolationMutex;
void** gameImport = nullptr;

DWORD WINAPI PollForGame(DWORD slot, XINPUT_STATE* state)
{
    const auto result = originalGamePoll.load()(slot, state);
    if (result == ERROR_SUCCESS && state && InputRouter::Get().OwnsGamepad(slot)) {
        state->Gamepad = {};
        // Force consumers caching the physical packet to observe the neutral state.
        state->dwPacketNumber ^= 0x80000000u;
    }
    return result;
}

void** FindGamePollImport() noexcept
{
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!base) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    const auto directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) return nullptr;
    const auto* entry = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
    for (; entry->Name; ++entry) {
        const auto* dll = reinterpret_cast<const char*>(base + entry->Name);
        if (_strnicmp(dll, "xinput", 6) != 0 || !entry->OriginalFirstThunk) continue;
        const auto* name = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + entry->OriginalFirstThunk);
        auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(base + entry->FirstThunk);
        for (; name->u1.AddressOfData; ++name, ++slot) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) continue;
            const auto* symbol = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(symbol->Name), "XInputGetState") == 0)
                return reinterpret_cast<void**>(&slot->u1.Function);
        }
    }
    return nullptr;
}

bool ReplaceImport(void** slot, void* expected, void* replacement) noexcept
{
    DWORD oldProtection{};
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &oldProtection)) return false;
    const auto actual = InterlockedCompareExchangePointer(slot, replacement, expected);
    DWORD ignored{};
    VirtualProtect(slot, sizeof(*slot), oldProtection, &ignored);
    return actual == expected;
}
} // namespace

GamepadPoller::~GamepadPoller()
{
    if (library_) FreeLibrary(library_);
}

bool GamepadPoller::Read(unsigned slot, std::uint64_t now, XINPUT_GAMEPAD& pad) noexcept
{
    const auto original = gameImportInstalled.load() ? originalGamePoll.load() : nullptr;
    if (!original && !searched_) {
        searched_ = true;
        constexpr const wchar_t* libraries[]{L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (auto* name : libraries) {
            auto* library = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!library) continue;
            getState_ = reinterpret_cast<GetState>(GetProcAddress(library, "XInputGetState"));
            if (getState_) { library_ = library; break; }
            FreeLibrary(library);
        }
    }
    const auto getState = original ? original : getState_;
    if (!getState || now < nextProbe_[slot]) return false;
    XINPUT_STATE state{};
    if (getState(slot, &state) == ERROR_SUCCESS) {
        pad = state.Gamepad;
        nextProbe_[slot] = 0;
        return true;
    }
    nextProbe_[slot] = now + 1000;
    return false;
}

bool InstallGamepadIsolation() noexcept
{
    std::lock_guard lock(isolationMutex);
    if (gameImport) return *gameImport == reinterpret_cast<void*>(&PollForGame);
    auto** slot = FindGamePollImport();
    if (!slot || !*slot) return false;
    auto* original = *slot;
    if (original == reinterpret_cast<void*>(&PollForGame)) return false;
    // A later overlay can keep a pointer to our callback after installing
    // its own hook. Keep this opt-in callback callable until process exit.
    HMODULE callbackModule = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&PollForGame), &callbackModule))
        return false;
    originalGamePoll.store(reinterpret_cast<GamepadPoller::GetState>(original));
    if (!ReplaceImport(slot, original, reinterpret_cast<void*>(&PollForGame))) return false;
    gameImport = slot;
    gameImportInstalled.store(true);
    return true;
}

void UninstallGamepadIsolation() noexcept
{
    std::lock_guard lock(isolationMutex);
    if (gameImport && ReplaceImport(gameImport, reinterpret_cast<void*>(&PollForGame),
                                    reinterpret_cast<void*>(originalGamePoll.load()))) {
        gameImport = nullptr;
        gameImportInstalled.store(false);
    }
    // A later hook can retain our thunk. Leave its chain intact and rely on
    // InputRouter's enable gate to return untouched gameplay input.
}
} // namespace m1arc
