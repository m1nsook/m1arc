#include "controller_shortcut.hpp"
#include "menu_shortcut.hpp"
#include "check.hpp"

using namespace m1arc;
int main()
{
    constexpr ControllerButtons up = 0x0001, down = 0x0002, leftShoulder = 0x0100;
    constexpr auto binding = leftShoulder | up;
    REQUIRE(ValidControllerShortcut(binding));
    REQUIRE(!ValidControllerShortcut(kControllerRecovery));
    REQUIRE(!ValidControllerShortcut(kControllerConfirm));
    REQUIRE(!ValidControllerShortcut(0x0400));
    REQUIRE(ControllerOwned(3, 1u << 3, true));
    REQUIRE(!ControllerOwned(0, 1u << 3, true));
    REQUIRE(!ControllerOwned(4, ~0u, true));
    REQUIRE(!ControllerOwned(3, 0, true)); // disconnect
    REQUIRE(!ControllerOwned(3, 1u << 3, false)); // closed, unfocused or renderer down
    REQUIRE(!ControllerTrigger(false, 159));
    REQUIRE(ControllerTrigger(false, 160));
    REQUIRE(ControllerTrigger(true, 159));
    REQUIRE(ControllerTrigger(true, 113));
    REQUIRE(!ControllerTrigger(true, 112));

    ControllerPress pad;
    // Ignore a held chord on initial connection, focus regain, or rebinding.
    REQUIRE(!pad.Sample(binding, binding, false, 1).toggle);
    REQUIRE(!pad.Sample(0, binding, false, 2).toggle);
    for (const auto first : {leftShoulder, up}) {
        for (const auto last : {leftShoulder, up}) {
            REQUIRE(!pad.Sample(first, binding, false, 3).toggle);
            REQUIRE(pad.Sample(binding, binding, false, 4).suppressNavigation);
            REQUIRE(!pad.Sample(binding, binding, false, 5).toggle);
            REQUIRE(!pad.Sample(last, binding, false, 6).toggle);
            REQUIRE(pad.Sample(0, binding, false, 7).toggle);
            REQUIRE(!pad.Sample(0, binding, false, 8).toggle);
        }
    }
    pad.Sample(binding, binding, true, 9);
    REQUIRE(!pad.Sample(0, binding, true, 10).toggle);
    pad.Sample(binding, binding, false, 11);
    pad.Sample(binding | down, binding, false, 12);
    REQUIRE(!pad.Sample(0, binding, false, 13).toggle);
    pad.Sample(binding, binding, false, 14);
    pad.Reset(); // Disconnect/focus loss must not synthesize a shortcut edge.
    REQUIRE(!pad.Sample(0, binding, false, 15).toggle);
    REQUIRE(!pad.Sample(kControllerRecovery, 0, true, 100).recover);
    REQUIRE(!pad.Sample(kControllerRecovery, 0, true, 2099).recover);
    REQUIRE(pad.Sample(kControllerRecovery, 0, true, 2100).recover);
    REQUIRE(!pad.Sample(kControllerRecovery, 0, true, 4000).recover);
    REQUIRE(!pad.Sample(0, 0, false, 4001).toggle);
    REQUIRE(!pad.Sample(kControllerRecovery, 0, false, 4002).recover);
    REQUIRE(pad.Sample(kControllerRecovery, 0, false, 6002).recover);

    ControllerPress secondSlot;
    pad.Sample(0, binding, false, 6100);
    secondSlot.Sample(0, binding, false, 6100);
    pad.Sample(up, binding, false, 6101);
    secondSlot.Sample(leftShoulder, binding, false, 6101);
    REQUIRE(!pad.Sample(0, binding, false, 6102).toggle);
    REQUIRE(!secondSlot.Sample(0, binding, false, 6102).toggle);

    ControllerCapture capture;
    capture.Start();
    capture.Sample(3, kControllerConfirm, 0); // Capture button is still held.
    capture.Sample(3, 0, 1);
    REQUIRE(capture.Active() && !capture.Candidate());
    capture.Sample(3, leftShoulder, 2);
    capture.Sample(0, 0, 3);
    capture.Sample(0, down, 4);
    capture.Sample(3, binding, 5);
    capture.Sample(3, up, 6);
    capture.Sample(3, 0, 7);
    REQUIRE(!capture.Active() && capture.Candidate() == binding);
    capture.Reset();
    REQUIRE(!capture.Active() && !capture.Candidate());

    capture.Start();
    capture.Sample(2, 0, 0);
    capture.Sample(2, kControllerLT | down, 1);
    capture.Disconnect(2);
    capture.Sample(2, kControllerLT | down, 2);
    capture.Sample(2, 0, 3);
    REQUIRE(capture.Active() && !capture.Candidate());
    capture.Sample(2, kControllerCancel, 4);
    capture.Sample(2, kControllerCancel, 1004);
    REQUIRE(!capture.Active() && !capture.Candidate());

    MenuPress keyboard;
    const auto key = PackMenuShortcut(0x73, kMenuCtrl);
    keyboard.Down(key, 0x73, kMenuCtrl);
    secondSlot.Sample(binding, binding, false, 6103);
    REQUIRE(secondSlot.Sample(0, binding, false, 6104).toggle);
    REQUIRE(keyboard.Up(0x73));
}
