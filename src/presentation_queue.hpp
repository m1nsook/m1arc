#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

namespace m1arc {

// DXGI takes the presentation queue as pDevice for D3D12 swap chains.
// Private data ties the retained queue to the exact chain and its lifetime.
inline constexpr GUID kPresentationQueueTag{
    0x531cd113, 0x4510, 0x4bec, {0xa8, 0x68, 0xe9, 0xae, 0xdb, 0x75, 0x11, 0x0c}
};

inline constexpr GUID kUnsupportedQueueTag{
    0x912cd12a, 0x7d37, 0x41b0, {0x90, 0x89, 0x1d, 0xa2, 0x45, 0x25, 0x3e, 0x04}
};

inline bool PresentationQueueUnsupported(IDXGISwapChain& chain) noexcept
{
    bool marker = false;
    UINT size = sizeof(marker);
    return SUCCEEDED(chain.GetPrivateData(kUnsupportedQueueTag, &size, &marker));
}

inline HRESULT RememberPresentationQueue(IDXGIObject& chain, IUnknown* source) noexcept
{
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
    if (!source || FAILED(source->QueryInterface(IID_PPV_ARGS(&queue))))
        return E_NOINTERFACE;
    return chain.SetPrivateDataInterface(kPresentationQueueTag, queue.Get());
}

inline HRESULT ReadRecordedQueue(IDXGISwapChain& chain,
    Microsoft::WRL::ComPtr<ID3D12CommandQueue>& queue) noexcept
{
    Microsoft::WRL::ComPtr<IUnknown> association;
    UINT size = sizeof(IUnknown*);
    const HRESULT result = chain.GetPrivateData(kPresentationQueueTag, &size, association.GetAddressOf());
    if (FAILED(result)) return result;
    return association ? association.As(&queue) : E_NOINTERFACE;
}

inline HRESULT FindPresentationQueue(IDXGISwapChain& chain,
    Microsoft::WRL::ComPtr<ID3D12CommandQueue>& queue, const char*& method) noexcept
{
    if (SUCCEEDED(ReadRecordedQueue(chain, queue))) {
        method = "dxgi.factory/resize";
        return S_OK;
    }
    method = "dxgi.GetDevice(queue)";
    return chain.GetDevice(IID_PPV_ARGS(&queue));
}

// Call only after a successful ResizeBuffers1 with an explicit queue array.
inline bool RecordResizedQueues(IDXGISwapChain& chain, const UINT* masks,
                               IUnknown* const* queues) noexcept
{
    DXGI_SWAP_CHAIN_DESC desc{};
    Microsoft::WRL::ComPtr<IUnknown> identity;
    bool supported = queues && SUCCEEDED(chain.GetDesc(&desc)) && desc.BufferCount &&
        queues[0] && SUCCEEDED(queues[0]->QueryInterface(IID_PPV_ARGS(&identity)));
    for (UINT i = 0; supported && i < desc.BufferCount; ++i) {
        Microsoft::WRL::ComPtr<IUnknown> other;
        supported = (!masks || masks[i] <= 1) && queues[i] &&
            SUCCEEDED(queues[i]->QueryInterface(IID_PPV_ARGS(&other))) &&
            other.Get() == identity.Get();
    }
    if (supported) supported = SUCCEEDED(RememberPresentationQueue(chain, queues[0]));
    if (!supported) chain.SetPrivateDataInterface(kPresentationQueueTag, nullptr);
    const bool blocked = true;
    chain.SetPrivateData(kUnsupportedQueueTag, supported ? 0u : sizeof(blocked),
                         supported ? nullptr : &blocked);
    return supported;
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

// The legacy queue comes specifically from the engine's designated direct-queue
// field. It remains the compatibility path unless DXGI has evidence for a different queue.
inline HRESULT SelectPresentationQueue(IDXGISwapChain& chain, ID3D12Device& device,
    IUnknown* legacySource, Microsoft::WRL::ComPtr<ID3D12CommandQueue>& queue,
    QueueDetails& details, const char*& method, const char*& stage) noexcept
{
    if (PresentationQueueUnsupported(chain)) {
        method = "dxgi.ResizeBuffers1";
        stage = "queue.unsupportedPerBufferQueues";
        return DXGI_ERROR_UNSUPPORTED;
    }

    Microsoft::WRL::ComPtr<ID3D12CommandQueue> recorded;
    const bool hasRecorded = SUCCEEDED(ReadRecordedQueue(chain, recorded)) && recorded;
    HRESULT legacyResult = E_NOINTERFACE;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> legacy;
    if (legacySource) {
        stage = "queue.invalidLegacy";
        legacyResult = legacySource->QueryInterface(IID_PPV_ARGS(&legacy));
    }
    if (SUCCEEDED(legacyResult) && legacy) {
        legacyResult = ValidatePresentationQueue(device, *legacy.Get(), details, stage);
        if (SUCCEEDED(legacyResult)) {
            Microsoft::WRL::ComPtr<IUnknown> legacyIdentity, recordedIdentity;
            if (!hasRecorded ||
                (SUCCEEDED(legacy->QueryInterface(IID_PPV_ARGS(&legacyIdentity))) &&
                 SUCCEEDED(recorded.As(&recordedIdentity)) &&
                 legacyIdentity.Get() == recordedIdentity.Get())) {
                method = "redengine.directQueue";
                queue = legacy;
                return S_OK;
            }
        }
    }

    if (hasRecorded) {
        method = "dxgi.factory/resize";
        const auto result = ValidatePresentationQueue(device, *recorded.Get(), details, stage);
        if (SUCCEEDED(result)) queue = recorded;
        return result;
    }

    Microsoft::WRL::ComPtr<ID3D12CommandQueue> reported;
    method = "dxgi.GetDevice(queue)";
    const auto result = chain.GetDevice(IID_PPV_ARGS(&reported));
    if (SUCCEEDED(result) && reported) {
        const auto validated = ValidatePresentationQueue(device, *reported.Get(), details, stage);
        if (SUCCEEDED(validated)) queue = reported;
        return validated;
    }
    if (legacySource) {
        method = "redengine.directQueue";
        return legacyResult;
    }
    stage = "queue.notAssociated";
    return FAILED(result) ? result : E_NOINTERFACE;
}

} // namespace m1arc
