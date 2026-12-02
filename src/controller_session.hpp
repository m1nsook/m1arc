#pragma once

#include "controller_shortcut.hpp"
#include <Windows.h>
#include <Xinput.h>
#include <array>
#include <optional>

namespace m1arc {

using ControllerSamples = std::array<std::optional<XINPUT_GAMEPAD>, kControllerSlots>;

class ControllerSession {
public:
    struct Frame {
        bool toggle = false;
        bool recover = false;
        unsigned available = 0;
        std::optional<XINPUT_GAMEPAD> navigation;
    };

    Frame Update(ControllerSamples samples, ControllerButtons binding, bool open,
                 bool recording, bool modRecording, std::uint64_t now) noexcept;
    void Reset() noexcept { *this = {}; }
    void StartCapture() noexcept { capture_.Start(); }
    void CancelCapture() noexcept { capture_.Reset(); }
    bool IsCapturing() const noexcept { return capture_.Active(); }
    ControllerButtons Candidate() const noexcept { return capture_.Candidate(); }
    template<class Save>
    bool ConfirmBinding(bool clear, Save save) noexcept
    {
        const auto binding = clear ? 0u : Candidate();
        if ((!clear && !ValidControllerShortcut(binding)) || !save(binding)) return false;
        for (auto& slot : slots_) slot.press.Reset();
        capture_.Reset();
        return true;
    }

private:
    struct Slot {
        ControllerPress press;
        ControllerButtons buttons = 0;
        WORD deferredFace = 0;
    };
    std::array<Slot, kControllerSlots> slots_{};
    ControllerCapture capture_;
    unsigned navigationSlot_ = kControllerSlots;
};

} // namespace m1arc
