// Standalone software-rendered DX12 test. No Cyberpunk, launcher or GPU needed.
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <imgui.h>
#include "backends/dx12.h"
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
