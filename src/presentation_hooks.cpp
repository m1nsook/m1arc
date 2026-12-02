#include "presentation_hooks.hpp"
#include "presentation_queue.hpp"
#include "graphics.hpp"

#include <mutex>

namespace m1arc {
namespace {
using LegacyCreate = HRESULT (STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*,
    DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using HwndCreate = HRESULT (STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND,
    const DXGI_SWAP_CHAIN_DESC1*, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*,
    IDXGIOutput*, IDXGISwapChain1**);
using ResizeQueues = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT,
    DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);

LegacyCreate originalLegacy = nullptr;
HwndCreate originalHwnd = nullptr;
struct ResizeHook {
    void* target = nullptr;
    ResizeQueues original = nullptr;
};
ResizeHook resizeHooks[4];
void* legacyTarget = nullptr;
void* hwndTarget = nullptr;
std::mutex installMutex;
const RED4ext::v1::Sdk* sdk = nullptr;
RED4ext::v1::PluginHandle handle{};
constexpr GUID kUnsupportedQueueTag{
    0x912cd12a, 0x7d37, 0x41b0, {0x90, 0x89, 0x1d, 0xa2, 0x45, 0x25, 0x3e, 0x04}
};

void* Method(void* object, std::size_t slot) noexcept
{
    return (*static_cast<void***>(object))[slot];
}

template<std::size_t Slot>
HRESULT STDMETHODCALLTYPE OnResizeQueues(IDXGISwapChain3* chain, UINT count,
    UINT width, UINT height, DXGI_FORMAT format, UINT flags, const UINT* masks,
    IUnknown* const* queues)
{
    PresentationResize resizing;
    {
        std::lock_guard presentation(PresentationMutex());
        Renderer::Get().ResetForChain(chain);
    }
    const auto hr = resizeHooks[Slot].original(chain, count, width, height, format, flags, masks, queues);
    if (FAILED(hr) || !queues) return hr;

    DXGI_SWAP_CHAIN_DESC desc{};
    Microsoft::WRL::ComPtr<IUnknown> identity;
    bool supported = SUCCEEDED(chain->GetDesc(&desc)) && desc.BufferCount &&
        queues[0] && SUCCEEDED(queues[0]->QueryInterface(IID_PPV_ARGS(&identity)));
    for (UINT i = 0; supported && i < desc.BufferCount; ++i) {
        Microsoft::WRL::ComPtr<IUnknown> other;
        supported = (!masks || masks[i] <= 1) && queues[i] &&
            SUCCEEDED(queues[i]->QueryInterface(IID_PPV_ARGS(&other))) &&
            other.Get() == identity.Get();
    }
    if (supported) supported = SUCCEEDED(RememberPresentationQueue(*chain, queues[0]));
    // An explicit rejection marker prevents falling back to the creation queue.
    chain->SetPrivateData(kUnsupportedQueueTag, supported ? 0u : sizeof(bool),
                          supported ? nullptr : &supported);
    return hr;
}

void Capture(IDXGISwapChain* chain, IUnknown* queue) noexcept
{
    if (!chain || FAILED(RememberPresentationQueue(*chain, queue))) return;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> extended;
    if (FAILED(chain->QueryInterface(IID_PPV_ARGS(&extended)))) return;
    // IDXGISwapChain3::ResizeBuffers1, using the SDK-defined COM ABI.
    auto* target = Method(extended.Get(), 39);
    std::lock_guard lock(installMutex);
    if (!sdk) return;
    const ResizeQueues callbacks[] = {
        &OnResizeQueues<0>, &OnResizeQueues<1>, &OnResizeQueues<2>, &OnResizeQueues<3>
    };
    for (auto& hook : resizeHooks)
        if (hook.target == target) return;
    for (std::size_t i = 0; i < std::size(resizeHooks); ++i) {
        auto& hook = resizeHooks[i];
        if (hook.target) continue;
        if (sdk->hooking->Attach(handle, target, reinterpret_cast<void*>(callbacks[i]),
                                reinterpret_cast<void**>(&hook.original)))
            hook.target = target;
        break;
    }
}

HRESULT STDMETHODCALLTYPE OnLegacyCreate(IDXGIFactory* factory, IUnknown* queue,
    DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** chain)
{
    const auto hr = originalLegacy(factory, queue, desc, chain);
    if (SUCCEEDED(hr) && chain) Capture(*chain, queue);
    return hr;
}

HRESULT STDMETHODCALLTYPE OnHwndCreate(IDXGIFactory2* factory, IUnknown* queue, HWND hwnd,
    const DXGI_SWAP_CHAIN_DESC1* desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
    IDXGIOutput* output, IDXGISwapChain1** chain)
{
    const auto hr = originalHwnd(factory, queue, hwnd, desc, fullscreen, output, chain);
    if (SUCCEEDED(hr) && chain) Capture(*chain, queue);
    return hr;
}
} // namespace

bool PresentationQueueUnsupported(IDXGISwapChain& chain) noexcept
{
    bool marker = false;
    UINT size = sizeof(marker);
    return SUCCEEDED(chain.GetPrivateData(kUnsupportedQueueTag, &size, &marker));
}

bool InstallPresentationHooks(RED4ext::v1::PluginHandle plugin,
                              const RED4ext::v1::Sdk& api) noexcept
{
    Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    std::lock_guard lock(installMutex);
    sdk = &api;
    handle = plugin;
    // IDXGIFactory::CreateSwapChain and IDXGIFactory2::CreateSwapChainForHwnd.
    auto* legacy = Method(factory.Get(), 10);
    auto* hwnd = Method(factory.Get(), 15);
    if (api.hooking->Attach(plugin, legacy, reinterpret_cast<void*>(&OnLegacyCreate),
                            reinterpret_cast<void**>(&originalLegacy)))
        legacyTarget = legacy;
    if (api.hooking->Attach(plugin, hwnd, reinterpret_cast<void*>(&OnHwndCreate),
                            reinterpret_cast<void**>(&originalHwnd)))
        hwndTarget = hwnd;
    return legacyTarget && hwndTarget;
}

void UninstallPresentationHooks(RED4ext::v1::PluginHandle plugin,
                                const RED4ext::v1::Sdk& api) noexcept
{
    std::lock_guard lock(installMutex);
    sdk = nullptr;
    if (legacyTarget) api.hooking->Detach(plugin, legacyTarget);
    if (hwndTarget) api.hooking->Detach(plugin, hwndTarget);
    legacyTarget = hwndTarget = nullptr;
    for (auto& hook : resizeHooks) {
        if (hook.target) api.hooking->Detach(plugin, hook.target);
        hook.target = nullptr;
    }
}
} // namespace m1arc
