#include "graphics.hpp"
#include "input.hpp"
#include "mod_manifest.hpp"
#include "presentation_queue.hpp"
#include "check.hpp"

#include <cstring>
#include <iostream>

using Microsoft::WRL::ComPtr;
using namespace m1arc;

// The standalone host has no Cyberpunk installation or manifest directory.
// Everything from queue selection through renderer initialization is linked from the DLL's library.
ModLoadReport m1arc::RefreshInstalledManifests() { return {}; }

namespace {

ComPtr<ID3D12CommandQueue> MakeQueue(ID3D12Device& device, D3D12_COMMAND_LIST_TYPE type)
{
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = type;
    ComPtr<ID3D12CommandQueue> queue;
    REQUIRE(SUCCEEDED(device.CreateCommandQueue(&desc, IID_PPV_ARGS(&queue))));
    return queue;
}

HWND MakeWindow()
{
    const HWND window = CreateWindowExW(0, L"STATIC", L"M1 Arc DX12 integration", WS_OVERLAPPEDWINDOW,
        0, 0, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(window);
    return window;
}

ComPtr<IDXGISwapChain4> MakeChain(IDXGIFactory4& factory, ID3D12CommandQueue& queue, HWND window)
{
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = 320;
    desc.Height = 240;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> base;
    REQUIRE(SUCCEEDED(factory.CreateSwapChainForHwnd(&queue, window, &desc, nullptr, nullptr, &base)));
    ComPtr<IDXGISwapChain4> chain;
    REQUIRE(SUCCEEDED(base.As(&chain)));
    return chain;
}

void CheckSelection(IDXGISwapChain& chain, ID3D12Device& device, ID3D12CommandQueue* legacy,
                    ID3D12CommandQueue* expected, const char* expectedMethod)
{
    ComPtr<ID3D12CommandQueue> selected;
    QueueDetails details;
    const char* method = nullptr;
    const char* stage = nullptr;
    REQUIRE(SUCCEEDED(SelectPresentationQueue(chain, device, legacy, selected, details, method, stage)));
    REQUIRE(selected.Get() == expected);
    REQUIRE(std::strcmp(method, expectedMethod) == 0);
}

} // namespace

int main()
{
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<ID3D12Device> device;
    REQUIRE(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    REQUIRE(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))));
    REQUIRE(SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    auto first = MakeQueue(*device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    auto second = MakeQueue(*device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
    auto copy = MakeQueue(*device.Get(), D3D12_COMMAND_LIST_TYPE_COPY);

    const HWND one = MakeWindow();
    const HWND two = MakeWindow();
    auto chainOne = MakeChain(*factory.Get(), *first.Get(), one);
    auto chainTwo = MakeChain(*factory.Get(), *second.Get(), two);
    auto& renderer = Renderer::Get();

    // A working legacy path needs no factory observation. A recorded matching
    // queue keeps using that same path. A conflicting same-device queue is rejected.
    CheckSelection(*chainOne.Get(), *device.Get(), first.Get(), first.Get(), "redengine.directQueue");
    REQUIRE(renderer.Present({chainOne.Get(), 1, one, first.Get()}));
    renderer.PrepareFrame();
    REQUIRE(renderer.Present({chainOne.Get(), 1, one, first.Get()}));
    REQUIRE(SUCCEEDED(chainOne->Present(0, 0)));
    REQUIRE(SUCCEEDED(RememberPresentationQueue(*chainOne.Get(), first.Get())));
    CheckSelection(*chainOne.Get(), *device.Get(), first.Get(), first.Get(), "redengine.directQueue");
    REQUIRE(SUCCEEDED(RememberPresentationQueue(*chainTwo.Get(), second.Get())));
    CheckSelection(*chainTwo.Get(), *device.Get(), first.Get(), second.Get(), "dxgi.factory/resize");
    CheckSelection(*chainTwo.Get(), *device.Get(), copy.Get(), second.Get(), "dxgi.factory/resize");

    bool distinctDevice = false;
    for (UINT index = 0; ; ++index) {
        ComPtr<IDXGIAdapter1> otherAdapter;
        if (factory->EnumAdapters1(index, &otherAdapter) != S_OK) break;
        ComPtr<ID3D12Device> other;
        if (FAILED(D3D12CreateDevice(otherAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&other)))) continue;
        const auto luid = other->GetAdapterLuid();
        const auto warp = device->GetAdapterLuid();
        if (luid.HighPart == warp.HighPart && luid.LowPart == warp.LowPart) continue;
        const auto mismatch = MakeQueue(*other.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
        CheckSelection(*chainTwo.Get(), *device.Get(), mismatch.Get(), second.Get(), "dxgi.factory/resize");
        distinctDevice = true;
        break;
    }
    std::cout << (distinctDevice ? "Distinct D3D12-device mismatch exercised\n" :
                                   "Distinct D3D12 device unavailable on this host\n");

    REQUIRE(renderer.Present({chainTwo.Get(), 2, two, first.Get()}));
    REQUIRE(SUCCEEDED(chainOne->ResizeBuffers(0, 384, 256, DXGI_FORMAT_UNKNOWN, 0)));
    renderer.ResetForChain(chainTwo.Get());
    UINT masks[]{1, 1};
    IUnknown* queues[]{second.Get(), second.Get()};
    REQUIRE(SUCCEEDED(chainTwo->ResizeBuffers1(2, 384, 256, DXGI_FORMAT_UNKNOWN, 0, masks, queues)));
    REQUIRE(RecordResizedQueues(*chainTwo.Get(), masks, queues));
    REQUIRE(renderer.Present({chainTwo.Get(), 2, two, first.Get()}));
    renderer.ResetForChain(chainTwo.Get());

    IUnknown* split[]{first.Get(), second.Get()};
    REQUIRE(!RecordResizedQueues(*chainTwo.Get(), masks, split));
    REQUIRE(!renderer.Present({chainTwo.Get(), 2, two, second.Get()}));
    REQUIRE(SUCCEEDED(chainTwo->Present(0, 0))); // Host still presents without an overlay.
    REQUIRE(RecordResizedQueues(*chainTwo.Get(), masks, queues));
    REQUIRE(!renderer.Present({chainTwo.Get(), 2, two, first.Get()})); // Retry throttled.
    Sleep(1100);
    REQUIRE(renderer.Present({chainTwo.Get(), 2, two, first.Get()}));
    renderer.PrepareFrame();
    REQUIRE(renderer.Present({chainTwo.Get(), 2, two, first.Get()}));
    InputRouter::Get().ArmFirstRun();
    REQUIRE(InputRouter::Get().IsOpen());
    renderer.PrepareFrame();

    // Stall the actual presentation queue until a host-side signal is issued.
    // The overlay must defer teardown without releasing in-use resources or
    // blocking the host from submitting that signal.
    ComPtr<ID3D12Fence> hostFence;
    REQUIRE(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&hostFence))));
    REQUIRE(SUCCEEDED(second->Wait(hostFence.Get(), 1)));
    REQUIRE(renderer.Present({chainTwo.Get(), 2, two, first.Get()}));
    const bool resetWhileStalled = renderer.Reset();
    REQUIRE(SUCCEEDED(hostFence->Signal(1)));
    REQUIRE(!resetWhileStalled);
    REQUIRE(renderer.Reset(true));
    REQUIRE(SUCCEEDED(chainTwo->ResizeBuffers(0, 400, 256, DXGI_FORMAT_UNKNOWN, 0)));
    chainTwo.Reset();
    chainOne.Reset();
    DestroyWindow(two);
    DestroyWindow(one);
    std::cout << "Production DX12 queue selection, teardown, resize and recovery passed.\n";
}
