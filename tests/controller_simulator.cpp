#include "controller_session.hpp"
#include "backends/win32.h"
#include "imgui_impl_dx11.h"
#include "check.hpp"

#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstring>

using namespace m1arc;
using Microsoft::WRL::ComPtr;

namespace {

constexpr struct ButtonMapping {
    int key;
    WORD button;
    const char* name;
} mappings[]{
    {'Z', XINPUT_GAMEPAD_A, "A"}, {'X', XINPUT_GAMEPAD_B, "B"},
    {'C', XINPUT_GAMEPAD_X, "X"}, {'V', XINPUT_GAMEPAD_Y, "Y"},
    {'I', XINPUT_GAMEPAD_DPAD_UP, "D-Pad up"}, {'K', XINPUT_GAMEPAD_DPAD_DOWN, "D-Pad down"},
    {'J', XINPUT_GAMEPAD_DPAD_LEFT, "D-Pad left"}, {'L', XINPUT_GAMEPAD_DPAD_RIGHT, "D-Pad right"},
    {'Q', XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"}, {'E', XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"},
    {'F', XINPUT_GAMEPAD_LEFT_THUMB, "L3"}, {'G', XINPUT_GAMEPAD_RIGHT_THUMB, "R3"},
    {'U', XINPUT_GAMEPAD_BACK, "View"}, {'O', XINPUT_GAMEPAD_START, "Menu"},
};

void ShowChord(ControllerButtons buttons)
{
    if (!buttons) { ImGui::TextUnformatted("Unassigned"); return; }
    ImGui::BeginGroup();
    bool first = true;
    const auto item = [&first](const char* label) {
        if (!first) ImGui::SameLine();
        ImGui::Text("%s%s", first ? "" : "+ ", label);
        first = false;
    };
    for (const auto& map : mappings)
        if (buttons & map.button) item(map.name);
    if (buttons & kControllerLT) item("LT");
    if (buttons & kControllerRT) item("RT");
    ImGui::EndGroup();
}

bool Confirm(ControllerSession& session, ControllerButtons& binding)
{
    return session.ConfirmBinding(false, [&](ControllerButtons value) {
        binding = value;
        return true;
    });
}

int SelfTest()
{
    ControllerSession session;
    ControllerSamples samples{};
    ControllerButtons binding = 0;
    constexpr unsigned slot = 2;
    samples[slot] = XINPUT_GAMEPAD{};
    session.StartCapture();
    const auto update = [&](std::uint64_t time, bool recording = true) {
        return session.Update(samples, binding, true, recording, false, time);
    };
    REQUIRE(update(0).available == 1u << slot);
    samples[slot]->wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
    samples[slot]->bLeftTrigger = 145;
    update(10);
    samples[slot]->bLeftTrigger = 180;
    update(20);
    samples[slot]->bLeftTrigger = 130; // Trigger remains active through hysteresis.
    samples[slot]->wButtons = 0;
    update(30);
    samples[slot]->bLeftTrigger = 95;
    update(40);
    REQUIRE(!session.ConfirmBinding(false, [](ControllerButtons) { return false; }));
    REQUIRE(Confirm(session, binding));
    REQUIRE(binding == (kControllerLT | XINPUT_GAMEPAD_DPAD_DOWN));

    update(45, false);
    samples[slot]->wButtons = XINPUT_GAMEPAD_DPAD_DOWN;
    samples[slot]->bLeftTrigger = 200;
    REQUIRE(!update(50, false).toggle);
    samples[slot] = XINPUT_GAMEPAD{};
    REQUIRE(update(60, false).toggle);

    session.StartCapture();
    update(70);
    samples[slot]->wButtons = XINPUT_GAMEPAD_LEFT_SHOULDER;
    update(80);
    samples[slot].reset();
    REQUIRE(update(90).available == 0);
    samples[slot] = XINPUT_GAMEPAD{};
    update(100);
    REQUIRE(!session.Candidate());
    session.CancelCapture();
    REQUIRE(!Confirm(session, binding));

    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {600, 400};
    io.DeltaTime = 1.f / 60.f;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigInputTrickleEventQueue = false;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    samples[slot]->wButtons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_RIGHT;
    const auto frame = update(110, false);
    REQUIRE(frame.navigation.has_value());
    ImGui_ImplWin32_UpdateGamepad(&*frame.navigation, true);
    ImGui::NewFrame();
    REQUIRE(ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false));
    REQUIRE(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false));
    ImGui::EndFrame();
    samples[slot].reset();
    const auto disconnected = update(120, false);
    REQUIRE(!disconnected.navigation);
    ImGui_ImplWin32_UpdateGamepad(nullptr, false);
    ImGui::NewFrame();
    REQUIRE(!ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown));
    ImGui::EndFrame();
    ImGui::DestroyContext();
    std::cout << "Controller session, simulated shortcut, reconnection and ImGui navigation passed.\n";
    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (ImGui::GetCurrentContext() && message >= WM_MOUSEFIRST && message <= WM_MOUSELAST)
        ImGui_ImplWin32_WndProcHandler(hwnd, message, w, l);
    return DefWindowProcW(hwnd, message, w, l);
}

bool Down(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

struct KeyboardPad {
    XINPUT_GAMEPAD Read(float delta)
    {
        XINPUT_GAMEPAD sample{};
        for (const auto& map : mappings)
            if (Down(map.key)) sample.wButtons |= map.button;
        const auto trigger = [delta](int key, float& value) {
            value = std::clamp(value + (Down(key) ? 1.f : -1.f) * 500.f * delta, 0.f, 255.f);
            return static_cast<BYTE>(value);
        };
        sample.bLeftTrigger = trigger('1', leftTrigger);
        sample.bRightTrigger = trigger('3', rightTrigger);
        sample.sThumbLX = Down('A') ? -32767 : Down('D') ? 32767 : 0;
        sample.sThumbLY = Down('S') ? -32767 : Down('W') ? 32767 : 0;
        return sample;
    }
    float leftTrigger = 0.f;
    float rightTrigger = 0.f;
};

int Interactive()
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpszClassName = L"M1ArcControllerSimulator";
    cls.lpfnWndProc = &WindowProc;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    REQUIRE(RegisterClassW(&cls));
    HWND hwnd = CreateWindowW(cls.lpszClassName, L"M1 Arc Controller Simulator",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
        840, 675, nullptr, nullptr, instance, nullptr);
    REQUIRE(hwnd);

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    const auto initialize = [&](D3D_DRIVER_TYPE driver) {
        return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
            &desc, &chain, &device, nullptr, &context);
    };
    if (FAILED(initialize(D3D_DRIVER_TYPE_HARDWARE))) REQUIRE(SUCCEEDED(initialize(D3D_DRIVER_TYPE_WARP)));
    ComPtr<ID3D11Texture2D> backbuffer;
    REQUIRE(SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&backbuffer))));
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(backbuffer.Get(), nullptr, &target)));
    ShowWindow(hwnd, SW_SHOWDEFAULT);

    ImGui::CreateContext();
    REQUIRE(ImGui_ImplWin32_Init(hwnd));
    ImGui::GetIO().IniFilename = nullptr;
    REQUIRE(ImGui_ImplDX11_Init(device.Get(), context.Get()));
    ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().Colors[ImGuiCol_NavHighlight] = {1.f, .75f, .22f, 1.f};

    ControllerSession session;
    ControllerButtons binding = 0;
    KeyboardPad keyboard;
    bool connected = true, open = true, wasConnectedKey = false, recording = false;
    int activations = 0;
    float value = .5f;
    MSG message{};
    auto last = std::chrono::steady_clock::now();
    for (;;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) break;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (message.message == WM_QUIT) break;
        const auto now = std::chrono::steady_clock::now();
        const auto delta = std::clamp(std::chrono::duration<float>(now - last).count(), 0.f, .1f);
        last = now;
        const bool focused = GetForegroundWindow() == hwnd;
        const bool connectionKey = focused && Down(VK_F2);
        if (connectionKey && !wasConnectedKey) connected = !connected;
        wasConnectedKey = connectionKey;
        if (!focused) { session.Reset(); keyboard = {}; recording = false; }

        ControllerSamples samples{};
        if (focused && connected) samples[0] = keyboard.Read(delta);
        const auto frame = session.Update(samples, binding, open, recording, false, GetTickCount64());
        if (frame.recover) { open = true; recording = false; session.CancelCapture(); }
        else if (frame.toggle) open = !open;

        ImGui_ImplDX11_NewFrame();
        RECT rect{};
        GetClientRect(hwnd, &rect);
        ImGui_ImplWin32_NewFrame({rect.right, rect.bottom});
        ImGui_ImplWin32_UpdateGamepad(frame.navigation ? &*frame.navigation : nullptr,
                                     frame.available && open);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("M1 Arc Controller Simulator", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted("Keyboard to controller");
        ImGui::TextWrapped("Z / X / C / V: A / B / X / Y    I / J / K / L: D-Pad    W / A / S / D: left stick");
        ImGui::TextWrapped("Q / E: LB / RB    1 / 3: LT / RT (hold to increase)    F / G: L3 / R3");
        ImGui::TextWrapped("U / O: View / Menu (hold both to recover)    F2: connect or disconnect");
        ImGui::Separator();
        ImGui::Text("Controller %s   |   LT %u / 255   RT %u / 255", connected ? "connected" : "disconnected",
            samples[0] ? static_cast<unsigned>(samples[0]->bLeftTrigger) : 0u,
            samples[0] ? static_cast<unsigned>(samples[0]->bRightTrigger) : 0u);
        if (samples[0]) ShowChord(samples[0]->wButtons);
        if (open) {
            ImGui::SeparatorText("Shortcut");
            ImGui::TextUnformatted("Current"); ImGui::SameLine(); ShowChord(binding);
            if (session.IsCapturing())
                ImGui::TextUnformatted("Release the activation button, then hold a chord and release it. Hold B for one second to cancel.");
            else if (session.Candidate()) {
                ImGui::TextUnformatted("Preview"); ImGui::SameLine(); ShowChord(session.Candidate());
            }
            if (ImGui::Button("Capture")) { session.StartCapture(); recording = true; }
            ImGui::SameLine();
            ImGui::BeginDisabled(!ValidControllerShortcut(session.Candidate()));
            if (ImGui::Button("Confirm") && Confirm(session, binding)) recording = false;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { session.CancelCapture(); recording = false; }
            if (recording && !session.IsCapturing() && !session.Candidate()) recording = false;
            ImGui::SeparatorText("Navigation");
            if (ImGui::Button("Activate")) ++activations;
            ImGui::SameLine();
            ImGui::Text("Activations: %d", activations);
            ImGui::SliderFloat("Adjust", &value, 0.f, 1.f);
            if (binding && !recording && ImGui::Button("Close simulated panel")) open = false;
        } else {
            ImGui::TextUnformatted("Panel closed. Use your shortcut or hold U and O to recover.");
            if (ImGui::Button("Open simulated panel")) open = true;
        }
        ImGui::End();
        ImGui::Render();

        const float background[]{.08f, .09f, .08f, 1.f};
        auto* renderTarget = target.Get();
        context->OMSetRenderTargets(1, &renderTarget, nullptr);
        context->ClearRenderTargetView(renderTarget, background);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const auto present = chain->Present(1, 0);
        if (FAILED(present)) break;
        if (present == DXGI_STATUS_OCCLUDED) Sleep(16);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (IsWindow(hwnd)) DestroyWindow(hwnd);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--self-test") == 0) return SelfTest();
    return Interactive();
}
