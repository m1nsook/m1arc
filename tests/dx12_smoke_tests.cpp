// Standalone software-rendered DX12 test. No Cyberpunk, launcher or GPU needed.
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <imgui.h>
#include "backends/dx12.h"
#include "presentation_queue.hpp"
#include <cstring>
#include "check.hpp"
#include <iostream>

using Microsoft::WRL::ComPtr;
int main() {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<ID3D12Device> device;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
        FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        std::cout << "WARP unavailable on this Windows host; skipping DX12 smoke test\n";
        return 77;
    }
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    REQUIRE(SUCCEEDED(device->CreateCommandQueue(&queueDesc,IID_PPV_ARGS(&queue))));
    m1arc::QueueDetails details;
    const char* stage = nullptr;
    REQUIRE(SUCCEEDED(m1arc::ValidatePresentationQueue(*device.Get(), *queue.Get(), details, stage)));
    REQUIRE(details.swapDevice.Get() == details.queueDevice.Get());
    ComPtr<ID3D12Device1> extended;
    if (SUCCEEDED(device.As(&extended))) {
        ComPtr<IUnknown> identity;
        REQUIRE(SUCCEEDED(extended.As(&identity)));
        REQUIRE(identity.Get() == details.swapDevice.Get());
    }

    auto copyDesc = queueDesc;
    copyDesc.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    ComPtr<ID3D12CommandQueue> copy;
    REQUIRE(SUCCEEDED(device->CreateCommandQueue(&copyDesc, IID_PPV_ARGS(&copy))));
    REQUIRE(FAILED(m1arc::ValidatePresentationQueue(*device.Get(), *copy.Get(), details, stage)));
    REQUIRE(std::strcmp(stage, "queue.notDirect") == 0);

    bool mismatched = false;
    for (UINT i = 0; ; ++i) {
        ComPtr<IDXGIAdapter1> otherAdapter;
        if (factory->EnumAdapters1(i, &otherAdapter) != S_OK) break;
        ComPtr<ID3D12Device> otherDevice;
        if (FAILED(D3D12CreateDevice(otherAdapter.Get(), D3D_FEATURE_LEVEL_11_0,
                                     IID_PPV_ARGS(&otherDevice)))) continue;
        ComPtr<IUnknown> identity;
        REQUIRE(SUCCEEDED(otherDevice.As(&identity)));
        if (identity.Get() == details.swapDevice.Get()) continue;
        ComPtr<ID3D12CommandQueue> wrongQueue;
        REQUIRE(SUCCEEDED(otherDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&wrongQueue))));
        REQUIRE(FAILED(m1arc::ValidatePresentationQueue(*device.Get(), *wrongQueue.Get(), details, stage)));
        REQUIRE(std::strcmp(stage, "queue.deviceMismatch") == 0);
        mismatched = true;
        break;
    }
    if (!mismatched) std::cout << "No distinct D3D12 device available for the mismatch case\n";

    // Two direct queues on the same device are not interchangeable. Store
    // the creation queue with each chain and check the association after resize/recreation.
    HWND window = CreateWindowExW(0, L"STATIC", L"M1 Arc DX12 smoke", WS_OVERLAPPEDWINDOW,
                                  0, 0, 320, 240, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(window);
    ComPtr<ID3D12CommandQueue> secondQueue;
    REQUIRE(SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&secondQueue))));
    DXGI_SWAP_CHAIN_DESC1 chainDesc{};
    chainDesc.Width = 320;
    chainDesc.Height = 240;
    chainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    chainDesc.SampleDesc.Count = 1;
    chainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    chainDesc.BufferCount = 2;
    chainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    for (auto* creationQueue : {queue.Get(), secondQueue.Get()}) {
        ComPtr<IDXGISwapChain1> chain;
        REQUIRE(SUCCEEDED(factory->CreateSwapChainForHwnd(creationQueue, window, &chainDesc,
                                                          nullptr, nullptr, &chain)));
        REQUIRE(FAILED(m1arc::RememberPresentationQueue(*chain.Get(), device.Get())));
        REQUIRE(SUCCEEDED(m1arc::RememberPresentationQueue(*chain.Get(), creationQueue)));
        REQUIRE(SUCCEEDED(chain->ResizeBuffers(0, 360, 240, DXGI_FORMAT_UNKNOWN, 0)));
        ComPtr<ID3D12CommandQueue> recovered;
        const char* method = nullptr;
        REQUIRE(SUCCEEDED(m1arc::FindPresentationQueue(*chain.Get(), recovered, method)));
        REQUIRE(std::strcmp(method, "dxgi.factory/resize") == 0);
        ComPtr<IUnknown> expected, found;
        REQUIRE(SUCCEEDED(creationQueue->QueryInterface(IID_PPV_ARGS(&expected))));
        REQUIRE(SUCCEEDED(recovered.As(&found)));
        REQUIRE(found.Get() == expected.Get());
    }
    DestroyWindow(window);
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 1;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ComPtr<ID3D12DescriptorHeap> heap;
    REQUIRE(SUCCEEDED(device->CreateDescriptorHeap(&heapDesc,IID_PPV_ARGS(&heap))));
    for (const auto format : { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM }) {
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().Fonts->AddFontDefault();
        REQUIRE(ImGui_ImplDX12_Init(device.Get(),2,format,heap.Get(),
            heap->GetCPUDescriptorHandleForHeapStart(),heap->GetGPUDescriptorHandleForHeapStart()));
        REQUIRE(!ImGui_ImplDX12_CreateDeviceObjects(nullptr));
        const auto rejected = ImGui_ImplDX12_GetLastInitError();
        REQUIRE(rejected.stage != nullptr);
        REQUIRE(FAILED(rejected.code));
        const bool created = ImGui_ImplDX12_CreateDeviceObjects(queue.Get());
        if (!created) {
            const auto error = ImGui_ImplDX12_GetLastInitError();
            std::cerr << "format=" << format << " stage=" << (error.stage ? error.stage : "unknown")
                      << " HRESULT=" << std::hex << static_cast<unsigned long>(error.code) << '\n';
        }
        REQUIRE(created);
        REQUIRE(ImGui_ImplDX12_GetLastInitError().stage == nullptr);
        ImGui_ImplDX12_Shutdown();
        ImGui::DestroyContext();
    }
    std::cout << "DX12 WARP initialization passed for RGBA8 and RGB10A2\n";
}
