#pragma once

#include <Windows.h>
#include <Xinput.h>
#include <array>
#include <cstdint>

namespace m1arc {

class GamepadPoller {
public:
    using GetState = DWORD (WINAPI*)(DWORD, XINPUT_STATE*);
    ~GamepadPoller();
    bool Read(unsigned slot, std::uint64_t now, XINPUT_GAMEPAD& pad) noexcept;
private:
    HMODULE library_ = nullptr;
    GetState getState_ = nullptr;
    std::array<std::uint64_t, XUSER_MAX_COUNT> nextProbe_{};
    bool searched_ = false;
};

// Only the game's own XInput import is intercepted. M1 Arc, Steam and
// other modules can continue to read the controller through their own APIs.
bool InstallGamepadIsolation() noexcept;
void UninstallGamepadIsolation() noexcept;

} // namespace m1arc
