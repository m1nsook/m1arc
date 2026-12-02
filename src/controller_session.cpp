#include "controller_session.hpp"

#include <cstdlib>

namespace m1arc {
ControllerSession::Frame ControllerSession::Update(ControllerSamples samples, ControllerButtons binding,
    bool open, bool recording, bool modRecording, std::uint64_t now) noexcept
{
    const bool capturing = capture_.Active();
    Frame frame;
    unsigned active = kControllerSlots;
    std::array<bool, kControllerSlots> suppressed{};
    for (unsigned i = 0; i < samples.size(); ++i) {
        auto& slot = slots_[i];
        if (!samples[i]) {
            slot = {};
            capture_.Disconnect(i);
            continue;
        }
        auto& pad = *samples[i];
        frame.available |= 1u << i;
        ControllerButtons buttons = pad.wButtons & kControllerDigital;
        if (ControllerTrigger((slot.buttons & kControllerLT) != 0, pad.bLeftTrigger)) buttons |= kControllerLT;
        if (ControllerTrigger((slot.buttons & kControllerRT) != 0, pad.bRightTrigger)) buttons |= kControllerRT;
        const auto press = slot.press.Sample(buttons, binding,
            recording || modRecording, now);
        capture_.Sample(i, buttons, now);
        if (capturing && !capture_.Active())
            for (auto& padSlot : slots_) padSlot.press.Reset();
        frame.toggle |= press.toggle;
        frame.recover |= press.recover;
        suppressed[i] = press.suppressNavigation;
        // A/B can be a chord prefix or an ordinary UI press. Deliver an
        // ordinary press on release, after we know no shortcut consumed it.
        const WORD chordFaces = static_cast<WORD>(binding &
                                                  (kControllerConfirm | kControllerCancel));
        const WORD heldFaces = pad.wButtons & chordFaces;
        const bool waitForChord = open && !recording && buttons &&
                                  !(buttons & ~binding) && heldFaces;
        if (press.suppressNavigation || !open || recording) slot.deferredFace = 0;
        else if (waitForChord) slot.deferredFace |= heldFaces;
        if (waitForChord) pad.wButtons &= ~heldFaces;
        else if (!buttons && slot.deferredFace) {
            pad.wButtons |= slot.deferredFace;
            slot.deferredFace = 0;
        }
        const bool moved = std::abs(static_cast<int>(pad.sThumbLX)) > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE ||
                           std::abs(static_cast<int>(pad.sThumbLY)) > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE;
        if ((buttons != slot.buttons || moved) && (active == kControllerSlots || i == navigationSlot_))
            active = i;
        slot.buttons = buttons;
    }
    if (active != kControllerSlots) navigationSlot_ = active;
    if (!(frame.available & (1u << navigationSlot_))) {
        navigationSlot_ = kControllerSlots;
        for (unsigned i = 0; i < samples.size(); ++i)
            if (frame.available & (1u << i)) { navigationSlot_ = i; break; }
    }

    if (open && !capturing && !frame.recover && !frame.toggle &&
        navigationSlot_ < kControllerSlots && !suppressed[navigationSlot_])
        frame.navigation = samples[navigationSlot_];
    return frame;
}

void ControllerSession::BindingSaved() noexcept
{
    for (auto& slot : slots_) slot.press.Reset();
    capture_.Reset();
}

} // namespace m1arc
