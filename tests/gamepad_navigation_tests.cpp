#include <Windows.h>
#include <Xinput.h>
#include <imgui.h>

#include "backends/win32.h"
#include "check.hpp"

int main()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {640, 480};
    io.DeltaTime = 1.f / 60.f;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigInputTrickleEventQueue = false;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    const auto frame = [](const XINPUT_GAMEPAD* pad, bool available) {
        ImGui_ImplWin32_UpdateGamepad(pad, available);
        ImGui::NewFrame();
    };

    XINPUT_GAMEPAD pad{};
    pad.wButtons = XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_A;
    pad.sThumbLX = 28000;
    pad.bRightTrigger = 230;
    frame(&pad, true);
    REQUIRE(io.BackendFlags & ImGuiBackendFlags_HasGamepad);
    REQUIRE(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, false));
    REQUIRE(ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false));
    REQUIRE(ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight));
    REQUIRE(ImGui::IsKeyDown(ImGuiKey_GamepadR2));
    ImGui::EndFrame();

    frame(&pad, true);
    REQUIRE(!ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false));
    REQUIRE(ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown));
    ImGui::EndFrame();

    // Recording suppresses navigation while keeping the device available.
    frame(nullptr, true);
    REQUIRE(io.BackendFlags & ImGuiBackendFlags_HasGamepad);
    REQUIRE(ImGui::IsKeyReleased(ImGuiKey_GamepadFaceDown));
    REQUIRE(!ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight));
    REQUIRE(!ImGui::IsKeyDown(ImGuiKey_GamepadR2));
    ImGui::EndFrame();

    frame(nullptr, false);
    REQUIRE(!(io.BackendFlags & ImGuiBackendFlags_HasGamepad));
    REQUIRE(!ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown));
    ImGui::EndFrame();
    ImGui::DestroyContext();
}
