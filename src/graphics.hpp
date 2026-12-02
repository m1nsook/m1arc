#pragma once

#include <RED4ext/Api/v1/PluginHandle.hpp>
#include <RED4ext/Api/v1/Sdk.hpp>
#include <RED4ext/GameStates.hpp>
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <imgui.h>
#include <atomic>
#include <array>
#include <cstdint>
#include <mutex>
#include <vector>
#include "graphics_retry.hpp"

namespace m1arc {
std::mutex& PresentationMutex() noexcept;
class PresentationResize {
public:
    PresentationResize() noexcept;
    ~PresentationResize();
    PresentationResize(const PresentationResize&) = delete;
    PresentationResize& operator=(const PresentationResize&) = delete;
    static bool Pending() noexcept;
};
std::uintptr_t ResolveGameSymbol(std::uint32_t hash) noexcept;

struct GameFrame {
    IDXGISwapChain4* swapchain = nullptr;
    std::int32_t deviceIndex = 0;
    HWND window = nullptr;
    IUnknown* legacyQueue = nullptr;
};
GameFrame DiscoverGameFrame(std::int32_t deviceIndex) noexcept;

// M1 Arc uses the two-thread ImGui staging design of the WORKING
// m1core/core/src/d3d12/D3D12_Functions.cpp implementation:
// Win32/NewFrame/ImGui::Render on the game tick, DX12 submission on Present.
class Renderer final {
public:
    static Renderer& Get() noexcept;
    bool Present(const GameFrame& frame) noexcept;
    void PrepareFrame() noexcept;
    bool Reset(bool shutdown = false) noexcept;
    void ResetForChain(IDXGISwapChain* chain) noexcept;
    void FrameMissing(std::int32_t index) noexcept;
private:
    Renderer() = default;
    bool Initialize(const GameFrame& frame) noexcept;
    void ReleaseDrawData(ImDrawData& draw) noexcept;
    struct Backbuffer {
        Microsoft::WRL::ComPtr<ID3D12Resource> texture;
        Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
        Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commands;
        D3D12_CPU_DESCRIPTOR_HANDLE target{};
        UINT64 submission = 0;
    };
    std::recursive_mutex mutex_;
    Microsoft::WRL::ComPtr<IDXGISwapChain4> swapchain_;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
    Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
    UINT64 lastSubmission_ = 0;
    std::array<UINT64, DXGI_MAX_SWAP_CHAIN_BUFFERS> imguiSubmissions_{};
    UINT imguiFrame_ = 0;
    HRESULT submissionSignal_ = S_OK;
    std::uint64_t drainRetryAt_ = 0;
    Microsoft::WRL::ComPtr<ID3D12Device> device_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptors_;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> targets_;
    std::vector<Backbuffer> buffers_;
    std::array<ImDrawData,3> staging_{};
    ImGuiStyle style_{};
    SIZE size_{};
    std::int32_t activeIndex_ = 0;
    HWND window_ = nullptr;
    GraphicsRetry retry_;
    bool initialized_ = false;
    bool win32Ready_ = false;
    bool dx12Ready_ = false;
    bool ownContext_ = false;
};

// All hooks are RED4ext plugin hooks and always call through to their
// original game function. Do not install CET hooks, patch CET memory, or
// create an independent scripting runtime.
class RenderBridge final {
public:
    static RenderBridge& Get() noexcept;
    bool Install(RED4ext::v1::PluginHandle, const RED4ext::v1::Sdk*) noexcept;
    void Uninstall() noexcept;
    void LogInfo(const char* message) const noexcept;
    void LogWarn(const char* message) const noexcept;
private:
    using PresentFn = void* (*)(std::int32_t*,std::uint8_t,UINT);
    using ResizeFn = void* (*)(std::uint32_t,std::uint32_t,std::uint32_t,
                               std::uint8_t,std::int32_t*);
    using ShutdownFn = void* (*)(std::uint64_t,std::uint64_t,
                                 std::uint64_t,std::uint64_t);
    using StateTickFn = bool (*)(RED4ext::IGameState*,RED4ext::CGameApplication*);
    static void* OnPresent(std::int32_t*,std::uint8_t,UINT);
    static void* OnResize(std::uint32_t,std::uint32_t,std::uint32_t,
                          std::uint8_t,std::int32_t*);
    static void* OnShutdown(std::uint64_t,std::uint64_t,
                            std::uint64_t,std::uint64_t);
    static bool OnStateTick(RED4ext::IGameState*, RED4ext::CGameApplication*);
    RED4ext::v1::PluginHandle handle_{};
    const RED4ext::v1::Sdk* sdk_ = nullptr;
    void* presentAddress_ = nullptr;
    void* resizeAddress_ = nullptr;
    void* shutdownAddress_ = nullptr;
    std::array<void*,4> tickAddresses_{};
    std::array<StateTickFn,4> originalTicks_{};
    PresentFn originalPresent_ = nullptr;
    ResizeFn originalResize_ = nullptr;
    ShutdownFn originalShutdown_ = nullptr;
    std::atomic_bool active_{false};
    std::atomic_bool frameFound_{false};
    std::atomic_bool frameMissing_{false};
    std::atomic_bool inputAttachFailed_{false};
};

} // namespace m1arc
