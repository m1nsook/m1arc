#include "graphics.hpp"
#include "fonts.hpp"
#include "input.hpp"
#include "gamepad_win32.hpp"
#include "presentation_hooks.hpp"
#include "presentation_queue.hpp"
#include "diagnostic_labels.hpp"
#include "disk_logs.hpp"
#include "registry.hpp"
#include "ui.hpp"
#include "backends/dx12.h"
#include "backends/win32.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <cstdio>

namespace m1arc {
namespace {
constexpr std::uint32_t kPresent = 2468877568u;
constexpr std::uint32_t kResize = 239671909u;
constexpr std::uint32_t kShutdown = 3192982283u;
constexpr std::uint32_t kRenderContext = 1239944840u;
constexpr std::array<std::uint32_t,4> kTickHashes{
    4233370276u, 2447710505u, 3592689218u, 4069332669u
};
constexpr std::size_t kSwapchains = 0xCEBF48;
constexpr std::size_t kDeviceStride = 0xB0;
constexpr std::size_t kDirectQueue = 0x14104D0;
constexpr int kMaxDevice = 48;
std::atomic_uint pendingResizes{0};

const char* FormatName(DXGI_FORMAT format) noexcept {
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: return "RGBA8_UNORM";
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return "RGBA8_SRGB";
    case DXGI_FORMAT_B8G8R8A8_UNORM: return "BGRA8_UNORM";
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return "BGRA8_SRGB";
    case DXGI_FORMAT_R10G10B10A2_UNORM: return "RGB10A2_UNORM";
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return "RGBA16_FLOAT";
    default: return "unknown/other";
    }
}
const char* QueueTypeName(D3D12_COMMAND_LIST_TYPE type) noexcept {
    switch (type) {
    case D3D12_COMMAND_LIST_TYPE_DIRECT: return "DIRECT";
    case D3D12_COMMAND_LIST_TYPE_COMPUTE: return "COMPUTE";
    case D3D12_COMMAND_LIST_TYPE_COPY: return "COPY";
    default: return "other";
    }
}
void DescribeDisplay(IDXGISwapChain* chain,HWND window,char* buffer,std::size_t size) noexcept {
    BOOL fullscreen=FALSE;
    const bool known=chain && SUCCEEDED(chain->GetFullscreenState(&fullscreen,nullptr));
    RECT client{};
    MONITORINFO monitor{};
    monitor.cbSize=sizeof(monitor);
    bool geometry=false, fills=false, framed=false;
    if (IsWindow(window) && GetClientRect(window,&client)) {
        POINT first{client.left,client.top}, last{client.right,client.bottom};
        const auto display=MonitorFromWindow(window,MONITOR_DEFAULTTONULL);
        geometry=display && GetMonitorInfoW(display,&monitor) &&
                 ClientToScreen(window,&first) && ClientToScreen(window,&last);
        if (geometry) {
            fills=first.x==monitor.rcMonitor.left && first.y==monitor.rcMonitor.top &&
                  last.x==monitor.rcMonitor.right && last.y==monitor.rcMonitor.bottom;
            const auto style=GetWindowLongPtrW(window,GWL_STYLE);
            framed=(style&WS_CAPTION)==WS_CAPTION || (style&WS_THICKFRAME)!=0;
        }
    }
    std::snprintf(buffer,size,"[Display] Mode: %s | Monitor: %ldx%ld | Focus: %s",
        diagnostics::DisplayMode(known,fullscreen!=FALSE,geometry,fills,framed),
        geometry ? monitor.rcMonitor.right-monitor.rcMonitor.left : 0L,
        geometry ? monitor.rcMonitor.bottom-monitor.rcMonitor.top : 0L,
        IsWindow(window) && GetForegroundWindow()==window ? "foreground" : "not foreground/unknown");
}


// The same REDengine device layout and resolver hashes as the verified
// m1core/core/src/reverse/RenderContext.h + D3D12_Hooks.cpp.
// Only read from the game after checking the mapped memory region.
bool Readable(const void* address, std::size_t length) noexcept
{
    if (!address || !length) return false;
    MEMORY_BASIC_INFORMATION region{};
    if (VirtualQuery(address,&region,sizeof(region)) != sizeof(region))
        return false;
    if (region.State != MEM_COMMIT ||
        (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    const auto begin = reinterpret_cast<std::uintptr_t>(address);
    const auto limit = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
    return begin < limit && length <= limit - begin;
}
template<typename T> T Read(const void* address) noexcept
{
    T value{};
    if (Readable(address,sizeof(T))) std::memcpy(&value,address,sizeof(T));
    return value;
}
bool ValidComObject(const void* object) noexcept
{
    auto* vtable = Read<const void*>(object);
    if (!vtable || !Readable(vtable,sizeof(void*)*8)) return false;
    auto* code = Read<const void*>(vtable);
    if (!code) return false;
    MEMORY_BASIC_INFORMATION region{};
    if (VirtualQuery(code,&region,sizeof(region)) != sizeof(region) ||
        region.State != MEM_COMMIT) return false;
    const auto protection = region.Protect & 0xFFu;
    return protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ ||
           protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
}
}

std::uintptr_t ResolveGameSymbol(std::uint32_t hash) noexcept
{
    using Resolver = std::uintptr_t (*)(std::uint32_t);
    auto* module = GetModuleHandleW(L"RED4ext.dll");
    if (!module) return 0;
    auto* fn = reinterpret_cast<Resolver>(GetProcAddress(module,"RED4ext_ResolveAddress"));
    return fn ? fn(hash) : 0;
}

GameFrame DiscoverGameFrame(std::int32_t deviceIndex) noexcept
{
    GameFrame frame{};
    if (deviceIndex < 1 || deviceIndex > kMaxDevice) return frame;
    const auto address = ResolveGameSymbol(kRenderContext);
    if (!address) return frame;
    const auto context = Read<std::uintptr_t>(reinterpret_cast<const void*>(address));
    if (!context) return frame;

    auto* swapchain = Read<IDXGISwapChain4*>(
        reinterpret_cast<const void*>(context + kSwapchains +
                                     static_cast<std::size_t>(deviceIndex-1)*kDeviceStride));
    if (!ValidComObject(swapchain))
        return frame;

    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swapchain->GetDesc(&desc)) || !IsWindow(desc.OutputWindow))
        return frame;
    DWORD owner = 0;
    GetWindowThreadProcessId(desc.OutputWindow, &owner);
    if (owner != GetCurrentProcessId()) return frame;
    frame.deviceIndex = deviceIndex;
    frame.swapchain = swapchain;
    frame.window = desc.OutputWindow;
    auto* legacyQueue = Read<IUnknown*>(reinterpret_cast<const void*>(context + kDirectQueue));
    if (ValidComObject(legacyQueue)) frame.legacyQueue = legacyQueue;
    return frame;
}

std::mutex& PresentationMutex() noexcept
{
    static std::mutex mutex;
    return mutex;
}

PresentationResize::PresentationResize() noexcept { ++pendingResizes; }
PresentationResize::~PresentationResize() { --pendingResizes; }
bool PresentationResize::Pending() noexcept { return pendingResizes.load() != 0; }

Renderer& Renderer::Get() noexcept
{
    static Renderer instance;
    return instance;
}

void Renderer::ReleaseDrawData(ImDrawData& draw) noexcept
{
    for (int i = 0; i < draw.CmdListsCount; ++i)
        IM_DELETE(draw.CmdLists[i]);
    draw.Clear();
}

void Renderer::ResetForChain(IDXGISwapChain* chain) noexcept
{
    std::lock_guard lock(mutex_);
    Microsoft::WRL::ComPtr<IUnknown> target, active;
    if (swapchain_ && chain &&
        SUCCEEDED(chain->QueryInterface(IID_PPV_ARGS(&target))) &&
        SUCCEEDED(swapchain_.As(&active)) && target.Get() == active.Get())
        Reset();
}

void Renderer::FrameMissing(std::int32_t index) noexcept
{
    std::lock_guard lock(mutex_);
    if (initialized_ && index == activeIndex_) Reset();
}

bool Renderer::Reset(bool shutdown) noexcept
{
    std::lock_guard lock(mutex_);
    InputRouter::Get().SetRendererReady(false);
    if (fence_ && lastSubmission_ && device_->GetDeviceRemovedReason() == S_OK) {
        const auto now = GetTickCount64();
        if (drainRetryAt_ && now < drainRetryAt_ && !shutdown) return false;
        if (FAILED(submissionSignal_))
            submissionSignal_ = queue_->Signal(fence_.Get(), lastSubmission_);
        if (SUCCEEDED(submissionSignal_) && fence_->GetCompletedValue() < lastSubmission_) {
            // A game queue can wait on work that the host submits after this
            // callback. Bound the wait and retain every live GPU resource.
            const auto deadline = GetTickCount64() + 200;
            while (fence_->GetCompletedValue() < lastSubmission_ && GetTickCount64() < deadline)
                Sleep(1);
        }
        if (fence_->GetCompletedValue() < lastSubmission_ && device_->GetDeviceRemovedReason() == S_OK) {
            if (!drainRetryAt_)
                RenderBridge::Get().LogWarn("[Graphics] ARC_GRAPHICS_DRAIN_DEFERRED overlay resources still in use");
            drainRetryAt_ = GetTickCount64() + 100;
            return false;
        }
    }
    drainRetryAt_ = 0;
    fence_.Reset();
    lastSubmission_ = 0;
    imguiSubmissions_.fill(0);
    imguiFrame_ = 0;
    submissionSignal_ = S_OK;
    for (auto& draw : staging_) ReleaseDrawData(draw);
    if (dx12Ready_) {
        ImGui_ImplDX12_Shutdown();
        dx12Ready_ = false;
    }
    if (win32Ready_) {
        ImGui_ImplWin32_Shutdown();
        win32Ready_ = false;
    }
    buffers_.clear();
    targets_.Reset();
    descriptors_.Reset();
    swapchain_.Reset();
    queue_.Reset();
    device_.Reset();
    size_ = {};
    window_ = nullptr;
    activeIndex_ = 0;
    initialized_ = false;
    retry_.Reset();
    if (shutdown && ownContext_) {
        fonts::Clear();
        ImGui::DestroyContext();
        ownContext_ = false;
    }
    return true;
}

bool Renderer::Initialize(const GameFrame& frame) noexcept
{
    std::lock_guard lock(mutex_);
    if (initialized_) return true;
    const auto now = GetTickCount64();
    if (!retry_.CanAttempt(now)) return false;
    DXGI_SWAP_CHAIN_DESC desc{};
    DXGI_FORMAT rtvFormat = DXGI_FORMAT_UNKNOWN;
    QueueDetails queueDetails;
    const char* method = "unavailable";
    const auto report = [&](bool success, const char* stage, HRESULT hr) {
        DXGI_ADAPTER_DESC adapterDesc{};
        Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        if (device_ && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->EnumAdapterByLuid(queueDetails.adapter, IID_PPV_ARGS(&adapter))))
            adapter->GetDesc(&adapterDesc);
        char adapterName[384]{};
        WideCharToMultiByte(CP_UTF8,0,adapterDesc.Description,-1,adapterName,
                            sizeof(adapterName),nullptr,nullptr);
        char status[384]{}, gpu[640]{}, display[256]{}, chain[320]{}, queue[512]{};
        std::snprintf(status,sizeof(status),"[Graphics] %s | Stage: %s | Attempt: %llu | HRESULT: 0x%08lX | Device removed: 0x%08lX%s",
            success ? "ARC_GRAPHICS_READY" : "ARC_GRAPHICS_INIT_FAILED",stage,
            static_cast<unsigned long long>(retry_.Attempts()),static_cast<unsigned long>(hr),
            static_cast<unsigned long>(device_ ? device_->GetDeviceRemovedReason() : S_OK),
            success ? "" : " | Retrying");
        std::snprintf(gpu,sizeof(gpu),"[Graphics] GPU: %s | Dedicated VRAM: %llu MiB | Adapter LUID: %08lX:%08lX | Render index: %d",
            adapterName[0] ? adapterName : "unknown",
            static_cast<unsigned long long>(adapterDesc.DedicatedVideoMemory/(1024ull*1024ull)),
            static_cast<unsigned long>(queueDetails.adapter.HighPart),static_cast<unsigned long>(queueDetails.adapter.LowPart),frame.deviceIndex);
        DescribeDisplay(frame.swapchain,frame.window,display,sizeof(display));
        std::snprintf(chain,sizeof(chain),"[Graphics] Swap chain: %ux%u | Buffers: %u | Format: %s (%u) | RTV: %s (%u)",
            desc.BufferDesc.Width,desc.BufferDesc.Height,desc.BufferCount,FormatName(desc.BufferDesc.Format),
            static_cast<unsigned>(desc.BufferDesc.Format),FormatName(rtvFormat),static_cast<unsigned>(rtvFormat));
        std::snprintf(queue,sizeof(queue),"[Graphics] Queue: %s | Type: %s (%d) | Node mask: 0x%X | Device match: %s | Queue LUID: %08lX:%08lX",
            method,queueDetails.queueDevice ? QueueTypeName(queueDetails.desc.Type) : "unknown",
            queueDetails.queueDevice ? static_cast<int>(queueDetails.desc.Type) : -1,queueDetails.desc.NodeMask,
            diagnostics::IdentityMatch(queueDetails.swapDevice.Get()!=nullptr,queueDetails.queueDevice.Get()!=nullptr,
                                       queueDetails.swapDevice.Get()==queueDetails.queueDevice.Get()),
            static_cast<unsigned long>(queueDetails.queueAdapter.HighPart),static_cast<unsigned long>(queueDetails.queueAdapter.LowPart));
        const auto log=[&](const char* line) {
            if (success) RenderBridge::Get().LogInfo(line);
            else RenderBridge::Get().LogWarn(line);
        };
        log(status); log(gpu); log(display); log(chain); log(queue);
        try { Settings().SetGraphicsDiagnostics({status,gpu,display,chain,queue}); }
        catch (...) { /* Never fail rendering because of diagnostics. */ }
    };
    retry_.BeginAttempt();
    const char* stage = "frame";
    HRESULT hr = E_INVALIDARG;
    const auto check = [&](const char* operation, HRESULT result) {
        stage = operation;
        hr = result;
        return SUCCEEDED(result);
    };
    if (!frame.swapchain || !IsWindow(frame.window))
        goto fail;
    if (!check("swapchain.GetDesc", frame.swapchain->GetDesc(&desc)))
        goto fail;
    if (desc.BufferCount == 0 || desc.BufferCount > DXGI_MAX_SWAP_CHAIN_BUFFERS) {
        check("swapchain.BufferCount", E_INVALIDARG);
        goto fail;
    }
    swapchain_ = frame.swapchain;
    window_ = frame.window;

    if (!check("swapchain.GetDevice", swapchain_->GetDevice(IID_PPV_ARGS(&device_))))
        goto fail;
    queueDetails.adapter = device_->GetAdapterLuid();
    if (!check("swapchain.deviceIdentity", device_.As(&queueDetails.swapDevice)))
        goto fail;
    {
        const char* operation = nullptr;
        const auto result = SelectPresentationQueue(*swapchain_.Get(), *device_.Get(), frame.legacyQueue,
                                                    queue_, queueDetails, method, operation);
        if (!check(operation, result)) goto fail;
    }
    if (!check("device.CreateFence", device_->CreateFence(0, D3D12_FENCE_FLAG_NONE,
                                                         IID_PPV_ARGS(&fence_))))
        goto fail;
    size_ = {static_cast<LONG>(desc.BufferDesc.Width),
             static_cast<LONG>(desc.BufferDesc.Height)};
    if (!size_.cx || !size_.cy) {
        check("swapchain.dimensions", E_INVALIDARG);
        goto fail;
    }
    {
        D3D12_DESCRIPTOR_HEAP_DESC srv{};
        srv.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srv.NumDescriptors = 8;
        srv.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (!check("device.CreateDescriptorHeap.SRV", device_->CreateDescriptorHeap(&srv,IID_PPV_ARGS(&descriptors_))))
            goto fail;
        D3D12_DESCRIPTOR_HEAP_DESC rtv{};
        rtv.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtv.NumDescriptors = desc.BufferCount;
        rtv.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        if (!check("device.CreateDescriptorHeap.RTV", device_->CreateDescriptorHeap(&rtv,IID_PPV_ARGS(&targets_))))
            goto fail;
    }
    buffers_.resize(desc.BufferCount);
    {
        const auto stride = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        auto handle = targets_->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < desc.BufferCount; ++i) {
            auto& b = buffers_[i];
            if (!check("swapchain.GetBuffer", swapchain_->GetBuffer(i,IID_PPV_ARGS(&b.texture))))
                goto fail;
            const auto format = b.texture->GetDesc().Format;
            // Match the default RTV actually created for the game backbuffer.
            // A hardcoded RGBA8 PSO is incompatible with other swapchain formats.
            if (format == DXGI_FORMAT_UNKNOWN || (i != 0 && format != rtvFormat)) {
                check("swapchain.backbufferFormat", E_INVALIDARG);
                goto fail;
            }
            rtvFormat = format;
            if (!check("device.CreateCommandAllocator", device_->CreateCommandAllocator(
                    D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&b.allocator))))
                goto fail;
            b.target = handle;
            device_->CreateRenderTargetView(b.texture.Get(),nullptr,handle);
            handle.ptr += stride;
            if (!check("device.CreateCommandList", device_->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,
                b.allocator.Get(),nullptr,IID_PPV_ARGS(&b.commands))) ||
                !check("commandList.Close", b.commands->Close()))
                goto fail;
        }
    }
    if (!ImGui::GetCurrentContext()) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ownContext_ = true;
        ImGui::StyleColorsDark(&style_);
        fonts::Load();
    }
    ImGui::GetStyle() = style_;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;

    if (!ImGui_ImplWin32_Init(window_)) {
        check("ImGui.Win32.Init", E_FAIL);
        goto fail;
    }
    win32Ready_ = true;
    if (!ImGui_ImplDX12_Init(device_.Get(),static_cast<int>(desc.BufferCount),
        rtvFormat,descriptors_.Get(),
        descriptors_->GetCPUDescriptorHandleForHeapStart(),
        descriptors_->GetGPUDescriptorHandleForHeapStart())) {
        check("ImGui.DX12.Init", E_FAIL);
        goto fail;
    }
    dx12Ready_ = true;
    if (!ImGui_ImplDX12_CreateDeviceObjects(queue_.Get())) {
        const auto error = ImGui_ImplDX12_GetLastInitError();
        check(error.stage ? error.stage : "ImGui.DX12.CreateDeviceObjects", error.code);
        goto fail;
    }
    activeIndex_ = frame.deviceIndex;
    initialized_ = true;
    report(true, retry_.Attempts() > 1 ? "recovered" : "initialized", S_OK);
    retry_.Reset();
    return true;

fail:
    InputRouter::Get().SetRendererReady(false);
    if (retry_.Failure(now, stage, static_cast<std::uint32_t>(hr)))
        report(false, stage, hr);
    fence_.Reset();
    if (dx12Ready_) { ImGui_ImplDX12_Shutdown(); dx12Ready_ = false; }
    if (win32Ready_) { ImGui_ImplWin32_Shutdown(); win32Ready_ = false; }
    buffers_.clear();
    targets_.Reset();
    descriptors_.Reset();
    swapchain_.Reset();
    queue_.Reset();
    device_.Reset();
    window_ = nullptr;
    size_ = {};
    return false;
}

void Renderer::PrepareFrame() noexcept
{
    std::lock_guard lock(mutex_);
    if (!initialized_ || drainRetryAt_) return;
    ImGui_ImplWin32_NewFrame(size_);
    InputRouter::Get().FlushWin32Input();
    InputRouter::Get().UpdateGamepads();
    ImGui::NewFrame();

    DrawArcUI();

    ImGui::Render();
    auto& latest = staging_[2];
    ReleaseDrawData(latest);
    latest = *ImGui::GetDrawData();

    // The proven m1core draw staging avoids calling ImGui::NewFrame()
    // from Present; clone command lists for the separate render thread.
    ImVector<ImDrawList*> cloned;
    cloned.resize(latest.CmdListsCount);
    for (int i = 0; i < latest.CmdListsCount; ++i)
        cloned[i] = latest.CmdLists[i]->CloneOutput();
    latest.CmdLists = std::move(cloned);
    std::swap(staging_[1],staging_[2]);
}

bool Renderer::Present(const GameFrame& frame) noexcept
{
    std::lock_guard lock(mutex_);
    if (!frame.swapchain || !IsWindow(frame.window)) return false;
    if (initialized_ && (drainRetryAt_ || swapchain_.Get() != frame.swapchain ||
                         window_ != frame.window) && !Reset())
        return false;
    if (initialized_ && (FAILED(device_->GetDeviceRemovedReason()) || FAILED(submissionSignal_))) {
        Reset();
        return false;
    }
    if (!initialized_ && !Initialize(frame)) return false;
    ImGui_ImplDX12_NewFrame(queue_.Get());
    if (staging_[1].Valid) {
        std::swap(staging_[0],staging_[1]);
        staging_[1].Valid = false;
    }
    auto& draw = staging_[0];
    if (!draw.Valid) return true;
    // A closed control panel intentionally produces a valid empty frame.
    // Requiring draw calls here creates a circular dependency: the shortcut
    // needs rendererReady, but the closed menu cannot produce draw commands.
    // Both backends are initialized and NewFrame has succeeded at this point.
    if (draw.CmdListsCount == 0) {
        InputRouter::Get().SetRendererReady(true);
        return true;
    }
    const auto index = swapchain_->GetCurrentBackBufferIndex();
    if (index >= buffers_.size()) return false;
    auto& b = buffers_[index];
    auto& imguiSubmission = imguiSubmissions_[imguiFrame_ % buffers_.size()];
    if (fence_->GetCompletedValue() < std::max(b.submission, imguiSubmission)) return false;
    if (FAILED(b.allocator->Reset()) ||
        FAILED(b.commands->Reset(b.allocator.Get(),nullptr))) return false;

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = b.texture.Get();
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.commands->ResourceBarrier(1,&barrier);
    ID3D12DescriptorHeap* heaps[] = {descriptors_.Get()};
    b.commands->SetDescriptorHeaps(1,heaps);
    b.commands->OMSetRenderTargets(1,&b.target,FALSE,nullptr);
    // The backend rotates its own upload buffers independently of DXGI's
    // backbuffer index. Both resources need to be retired before reuse.
    ImGui_ImplDX12_RenderDrawData(&draw,b.commands.Get());
    ++imguiFrame_;
    std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
    b.commands->ResourceBarrier(1,&barrier);
    if (FAILED(b.commands->Close())) return false;
    ID3D12CommandList* cmds[]{b.commands.Get()};
    queue_->ExecuteCommandLists(1,cmds);
    submissionSignal_ = queue_->Signal(fence_.Get(), ++lastSubmission_);
    b.submission = imguiSubmission = lastSubmission_;
    InputRouter::Get().SetRendererReady(SUCCEEDED(submissionSignal_));
    return SUCCEEDED(submissionSignal_);
}

RenderBridge& RenderBridge::Get() noexcept
{
    static RenderBridge bridge;
    return bridge;
}
void RenderBridge::LogInfo(const char* text) const noexcept
{
    if (text) LocalLogs().Framework("INFO",text);
    if (sdk_ && sdk_->logger && sdk_->logger->Info)
        sdk_->logger->Info(handle_,text);
}
void RenderBridge::LogWarn(const char* text) const noexcept
{
    if (text) LocalLogs().Framework("WARNING",text);
    if (sdk_ && sdk_->logger && sdk_->logger->Warn)
        sdk_->logger->Warn(handle_,text);
}

bool RenderBridge::Install(RED4ext::v1::PluginHandle handle,
                           const RED4ext::v1::Sdk* sdk) noexcept
{
    if (presentAddress_) return true;
    if (!sdk || !sdk->hooking || !sdk->hooking->Attach || !sdk->hooking->Detach)
        return false;
    handle_ = handle;
    sdk_ = sdk;
    presentAddress_ = reinterpret_cast<void*>(ResolveGameSymbol(kPresent));
    resizeAddress_ = reinterpret_cast<void*>(ResolveGameSymbol(kResize));
    shutdownAddress_ = reinterpret_cast<void*>(ResolveGameSymbol(kShutdown));
    for (std::size_t i = 0; i < kTickHashes.size(); ++i)
        tickAddresses_[i] = reinterpret_cast<void*>(ResolveGameSymbol(kTickHashes[i]));

    if (!presentAddress_ || !resizeAddress_ || !shutdownAddress_ ||
        std::any_of(tickAddresses_.begin(),tickAddresses_.end(),
            [](auto* address){ return !address; })) {
        LogWarn("[Graphics] Required RED4ext game symbols missing; overlay disabled safely");
        Uninstall();
        return false;
    }
    if (!sdk_->hooking->Attach(handle_,presentAddress_,
        reinterpret_cast<void*>(&OnPresent),
        reinterpret_cast<void**>(&originalPresent_)) ||
        !sdk_->hooking->Attach(handle_,resizeAddress_,
        reinterpret_cast<void*>(&OnResize),
        reinterpret_cast<void**>(&originalResize_)) ||
        !sdk_->hooking->Attach(handle_,shutdownAddress_,
        reinterpret_cast<void*>(&OnShutdown),
        reinterpret_cast<void**>(&originalShutdown_))) {
        Uninstall();
        return false;
    }
    for (std::size_t i = 0; i < tickAddresses_.size(); ++i)
        if (!sdk_->hooking->Attach(handle_,tickAddresses_[i],
            reinterpret_cast<void*>(&OnStateTick),
            reinterpret_cast<void**>(&originalTicks_[i]))) {
            Uninstall();
            return false;
        }
    if (!InstallPresentationHooks(handle_, *sdk_))
        LogWarn("[Graphics] DXGI factory hooks partially unavailable; using only provable queue associations");
    active_.store(true);
    LogInfo("[Graphics] Render and game-thread hooks attached");
    return true;
}
void RenderBridge::Uninstall() noexcept
{
    active_.store(false);
    {
        std::lock_guard presentation(PresentationMutex());
        Renderer::Get().Reset(true);
    }
    InputRouter::Get().Detach();
    UninstallGamepadIsolation();
    if (sdk_ && sdk_->hooking && sdk_->hooking->Detach) {
        UninstallPresentationHooks(handle_, *sdk_);
        for (std::size_t i=0;i<tickAddresses_.size();++i)
            if (tickAddresses_[i] && originalTicks_[i])
                sdk_->hooking->Detach(handle_,tickAddresses_[i]);
        if (shutdownAddress_ && originalShutdown_)
            sdk_->hooking->Detach(handle_,shutdownAddress_);
        if (resizeAddress_ && originalResize_)
            sdk_->hooking->Detach(handle_,resizeAddress_);
        if (presentAddress_ && originalPresent_)
            sdk_->hooking->Detach(handle_,presentAddress_);
    }
    originalTicks_.fill(nullptr);
    tickAddresses_.fill(nullptr);
    originalPresent_=nullptr;
    originalResize_=nullptr;
    originalShutdown_=nullptr;
    presentAddress_=resizeAddress_=shutdownAddress_=nullptr;
    sdk_=nullptr;
    frameFound_.store(false);
    frameMissing_.store(false);
    inputAttachFailed_.store(false);
}
void* RenderBridge::OnPresent(std::int32_t* index,std::uint8_t sync,UINT interval)
{
    auto& bridge=Get();
    if (index && bridge.active_.load() && !PresentationResize::Pending()) {
        std::lock_guard presentation(PresentationMutex());
        const auto frame=!bridge.active_.load() || PresentationResize::Pending() ?
            GameFrame{} : DiscoverGameFrame(*index);
        if (frame.window && (frame.window == InputRouter::Get().Window() ||
                             frame.window == GetForegroundWindow())) {
            if (!InputRouter::Get().Attach(frame.window)) {
                const auto error = GetLastError();
                if (!bridge.inputAttachFailed_.exchange(true)) {
                    char message[160]{};
                    std::snprintf(message, sizeof(message),
                        "[Input] ARC_INPUT_ATTACH_FAILED Win32 error=%lu; retrying",
                        static_cast<unsigned long>(error));
                    bridge.LogWarn(message);
                }
                InputRouter::Get().SetRendererReady(false);
            } else {
                if (bridge.inputAttachFailed_.exchange(false))
                    bridge.LogInfo("[Input] Window attachment recovered");
                if (!bridge.frameFound_.exchange(true))
                    bridge.LogInfo("[Graphics] Game DX12 frame discovered");
                Renderer::Get().Present(frame);
            }
        } else if (bridge.active_.load() && !frame.swapchain && !PresentationResize::Pending()) {
            Renderer::Get().FrameMissing(*index);
            if (!bridge.frameMissing_.exchange(true))
                bridge.LogWarn("[Graphics] Game renderer not ready; ImGui deferred");
        }
    }
    return bridge.originalPresent_ ?
           bridge.originalPresent_(index,sync,interval) : nullptr;
}
void* RenderBridge::OnResize(std::uint32_t a,std::uint32_t b,
                             std::uint32_t c,std::uint8_t d,std::int32_t* e)
{
    auto& bridge=Get();
    // Just as in verified m1core: invalidate graphics but keep visible UI
    // intent and shortcut across Alt+Tab/fullscreen changes.
    PresentationResize resizing;
    {
        std::lock_guard presentation(PresentationMutex());
        const auto index = Read<std::int32_t>(e);
        if (index >= 1 && index <= kMaxDevice) Renderer::Get().FrameMissing(index);
        else Renderer::Get().Reset();
    }
    return bridge.originalResize_ ? bridge.originalResize_(a,b,c,d,e) : nullptr;
}
void* RenderBridge::OnShutdown(std::uint64_t a,std::uint64_t b,
                               std::uint64_t c,std::uint64_t d)
{
    auto& bridge=Get();
    PresentationResize shuttingDown;
    {
        std::lock_guard presentation(PresentationMutex());
        Renderer::Get().Reset(true);
    }
    return bridge.originalShutdown_ ?
           bridge.originalShutdown_(a,b,c,d) : nullptr;
}
bool RenderBridge::OnStateTick(RED4ext::IGameState* state,
                               RED4ext::CGameApplication* game)
{
    auto& bridge=Get();
    // This is where the working m1core prepared ImGui, NOT in Present.
    if (bridge.active_.load()) Renderer::Get().PrepareFrame();
    const auto index = state ? static_cast<std::size_t>(state->GetType()) : 4u;
    if (index < bridge.originalTicks_.size() && bridge.originalTicks_[index])
        return bridge.originalTicks_[index](state,game);
    // An unexpected engine state must not prevent the original tick.
    bridge.LogWarn("[Lifecycle] Unexpected game state in tick hook");
    return true;
}

} // namespace m1arc
