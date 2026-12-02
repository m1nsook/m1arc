#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

namespace m1arc {
bool PresentationQueueUnsupported(IDXGISwapChain& chain) noexcept;

// DXGI takes the presentation queue as pDevice for D3D12 swap chains.
// Private data ties the retained queue to the exact chain and its lifetime.
inline constexpr GUID kPresentationQueueTag{
    0x531cd113, 0x4510, 0x4bec, {0xa8, 0x68, 0xe9, 0xae, 0xdb, 0x75, 0x11, 0x0c}
};

inline HRESULT RememberPresentationQueue(IDXGIObject& chain, IUnknown* source) noexcept
{
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
    if (!source || FAILED(source->QueryInterface(IID_PPV_ARGS(&queue))))
        return E_NOINTERFACE;
    return chain.SetPrivateDataInterface(kPresentationQueueTag, queue.Get());
}

inline HRESULT FindPresentationQueue(IDXGISwapChain& chain,
    Microsoft::WRL::ComPtr<ID3D12CommandQueue>& queue, const char*& method) noexcept
{
    Microsoft::WRL::ComPtr<IUnknown> association;
    UINT size = sizeof(IUnknown*);
    HRESULT result = chain.GetPrivateData(kPresentationQueueTag, &size, association.GetAddressOf());
    if (SUCCEEDED(result) && association) {
        method = "dxgi.factory/resize";
        return association.As(&queue);
    }
    method = "dxgi.GetDevice(queue)";
    return chain.GetDevice(IID_PPV_ARGS(&queue));
}

struct QueueDetails {
    Microsoft::WRL::ComPtr<IUnknown> swapDevice;
    Microsoft::WRL::ComPtr<IUnknown> queueDevice;
    D3D12_COMMAND_QUEUE_DESC desc{};
    LUID adapter{};
    LUID queueAdapter{};
};

inline HRESULT ValidatePresentationQueue(ID3D12Device& device, ID3D12CommandQueue& queue,
    QueueDetails& details, const char*& stage) noexcept
{
    details.adapter = device.GetAdapterLuid();
    details.desc = queue.GetDesc();
    stage = "swapchain.deviceIdentity";
    auto result = device.QueryInterface(IID_PPV_ARGS(&details.swapDevice));
    if (FAILED(result)) return result;
    Microsoft::WRL::ComPtr<ID3D12Device> queueDevice;
    stage = "queue.GetDevice";
    result = queue.GetDevice(IID_PPV_ARGS(&queueDevice));
    if (FAILED(result)) return result;
    details.queueAdapter = queueDevice->GetAdapterLuid();
    stage = "queue.deviceIdentity";
    result = queueDevice.As(&details.queueDevice);
    if (FAILED(result)) return result;
    if (details.swapDevice.Get() != details.queueDevice.Get()) {
        stage = "queue.deviceMismatch";
        return E_INVALIDARG;
    }
    if (details.desc.Type != D3D12_COMMAND_LIST_TYPE_DIRECT) {
        stage = "queue.notDirect";
        return E_INVALIDARG;
    }
    // The existing ImGui backend allocates its resources on node 0.
    if (details.desc.NodeMask > 1) {
        stage = "queue.unsupportedNode";
        return DXGI_ERROR_UNSUPPORTED;
    }
    stage = nullptr;
    return S_OK;
}

} // namespace m1arc
