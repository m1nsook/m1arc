#pragma once

#include <bit>
#include <cstdint>

namespace m1arc {

// The lower bits follow XInput's digital button mask. Triggers occupy
// separate bits and are deliberately independent of keyboard virtual keys.
using ControllerButtons = std::uint32_t;
constexpr ControllerButtons kControllerDigital = 0xF3FF;
constexpr ControllerButtons kControllerLT = 1u << 16;
constexpr ControllerButtons kControllerRT = 1u << 17;
constexpr ControllerButtons kControllerAllowed = kControllerDigital | kControllerLT | kControllerRT;
constexpr ControllerButtons kControllerConfirm = 0x1000; // A
constexpr ControllerButtons kControllerCancel = 0x2000; // B
constexpr ControllerButtons kControllerRecovery = 0x0010 | 0x0020; // Menu + View
constexpr std::uint64_t kControllerRecoveryMs = 2000;
constexpr unsigned kControllerSlots = 4;

constexpr bool ControllerOwned(unsigned slot, unsigned connected, bool panelAcceptsInput) noexcept
{
    return panelAcceptsInput && slot < kControllerSlots && (connected & (1u << slot)) != 0;
}

constexpr bool ValidControllerShortcut(ControllerButtons buttons) noexcept
{
    return buttons && buttons != kControllerConfirm && buttons != kControllerCancel &&
           !(buttons & ~kControllerAllowed) &&
           (buttons & kControllerRecovery) != kControllerRecovery;
}

constexpr bool ControllerTrigger(bool active, unsigned value) noexcept
{
    return active ? value > 112 : value >= 160;
}

class ControllerPress {
public:
    void Reset() noexcept { *this = {}; }

    struct Result { bool toggle; bool recover; bool suppressNavigation; };

    Result Sample(ControllerButtons buttons, ControllerButtons binding,
                  bool recording, std::uint64_t now) noexcept
    {
        if (!buttons) {
            const bool toggle = pending_ && !recording;
            Reset();
            armed_ = true;
            return {toggle, false, false};
        }
        if (!armed_) return {false, false, true};

        const bool recoveryHeld = buttons == kControllerRecovery;
        if (recoveryHeld && !recoveryHeld_) recoverySince_ = now;
        recoveryHeld_ = recoveryHeld;
        const bool recover = recoveryHeld && !recovered_ &&
                             now - recoverySince_ >= kControllerRecoveryMs;
        recovered_ |= recover;

        if (recording || recovered_ || (buttons & ~binding)) pending_ = false;
        else if (binding && buttons == binding && previous_ != binding) pending_ = true;
        previous_ = buttons;
        return {false, recover, pending_ || recoveryHeld || recovered_};
    }

private:
    ControllerButtons previous_ = 0;
    std::uint64_t recoverySince_ = 0;
    bool armed_ = false;
    bool pending_ = false;
    bool recoveryHeld_ = false;
    bool recovered_ = false;
};

class ControllerCapture {
public:
    void Start() noexcept { *this = {}; active_ = true; }
    void Reset() noexcept { *this = {}; }
    bool Active() const noexcept { return active_; }
    ControllerButtons Candidate() const noexcept { return candidate_; }

    void Sample(unsigned slot, ControllerButtons buttons, std::uint64_t now) noexcept
    {
        if (!active_) return;
        const unsigned bit = 1u << slot;
        if (!buttons) ready_ |= bit;
        if (!(ready_ & bit)) return;
        if (source_ == kNoSlot && buttons) source_ = slot;
        if (source_ != slot) return;
        if (buttons == kControllerCancel && peak_ == kControllerCancel && now - started_ >= 1000) {
            Reset();
            return;
        }
        if ((buttons & kControllerRecovery) == kControllerRecovery) {
            ready_ &= ~bit;
            source_ = kNoSlot;
            peak_ = 0;
            return;
        }
        if (std::popcount(buttons) > std::popcount(peak_)) {
            peak_ = buttons;
            started_ = now;
        }
        if (!buttons && peak_) {
            candidate_ = peak_;
            active_ = false;
        }
    }

    void Disconnect(unsigned slot) noexcept
    {
        ready_ &= ~(1u << slot);
        if (source_ == slot) { source_ = kNoSlot; peak_ = 0; }
    }

private:
    static constexpr unsigned kNoSlot = kControllerSlots;
    unsigned ready_ = 0, source_ = kNoSlot;
    ControllerButtons peak_ = 0, candidate_ = 0;
    std::uint64_t started_ = 0;
    bool active_ = false;
};

} // namespace m1arc
