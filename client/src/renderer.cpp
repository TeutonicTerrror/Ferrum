// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
#include "renderer.hpp"
#include "draw.hpp"
#include "game.hpp"
#include "hud.hpp"
#include "input.hpp"
#include "log.hpp"
#include "memory.hpp"
#include "modules.hpp"
#include "ui.hpp"
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_dx12.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
namespace ferrum::renderer {
namespace {
using Microsoft::WRL::ComPtr;
struct Frame {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12Resource> buffer;
    D3D12_CPU_DESCRIPTOR_HANDLE target{};
    UINT64 fence = 0;
};
enum class Api { None, D3D11, D3D12, Failed };
constexpr UINT textureSlots = 64;

HRESULT (*originalPresent)(IDXGISwapChain*, UINT, UINT) = nullptr;
HRESULT (*originalPresent1)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*) = nullptr;
HRESULT (*originalResize)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT) = nullptr;
HRESULT (*originalResize1)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*) = nullptr;
void (*originalExecute)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*) = nullptr;

Api api = Api::None;
IDXGISwapChain* owner = nullptr;
thread_local int presentDepth = 0;
std::atomic<ID3D12CommandQueue*> directQueue = nullptr;
ComPtr<ID3D12Device> device;
ComPtr<ID3D12CommandQueue> queue;
ComPtr<ID3D12DescriptorHeap> targetHeap;
ComPtr<ID3D12DescriptorHeap> textureHeap;
ComPtr<ID3D12GraphicsCommandList> commands;
ComPtr<ID3D12Fence> fence;
HANDLE fenceEvent = nullptr;
UINT64 fenceValue = 0;
std::vector<Frame> frames;
std::vector<UINT> freeSlots;
ComPtr<ID3D11Device> legacyDevice;
ComPtr<ID3D11DeviceContext> legacyContext;
ComPtr<ID3D11RenderTargetView> legacyTarget;
ComPtr<ID3D12Resource> history;
D3D12_CPU_DESCRIPTOR_HANDLE historyWrite{};
D3D12_GPU_DESCRIPTOR_HANDLE historyRead{};
ID3D12Resource* presented = nullptr;
ComPtr<ID3D11Texture2D> legacyHistory;
ComPtr<ID3D11ShaderResourceView> legacyRead;
ComPtr<ID3D11BlendState> legacyBlend;
bool remembered = false;
float persistence = 0;
LARGE_INTEGER lastFrame{};
LARGE_INTEGER nextFrame{};

void waitFor(UINT64 value) {
    if (!fence || fence->GetCompletedValue() >= value) return;
    fence->SetEventOnCompletion(value, fenceEvent);
    WaitForSingleObject(fenceEvent, 2000);
}
void releaseBuffers() {
    waitFor(fenceValue);
    for (Frame& frame : frames) frame.buffer.Reset();
    frames.clear();
    legacyTarget.Reset();
    history.Reset();
    legacyHistory.Reset();
    legacyRead.Reset();
    remembered = false;
}
void allocateTexture(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
    const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    const UINT slot = freeSlots.back();
    freeSlots.pop_back();
    cpu->ptr = textureHeap->GetCPUDescriptorHandleForHeapStart().ptr + slot * step;
    gpu->ptr = textureHeap->GetGPUDescriptorHandleForHeapStart().ptr + slot * step;
}
void freeTexture(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE) {
    const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    freeSlots.push_back(static_cast<UINT>((cpu.ptr - textureHeap->GetCPUDescriptorHandleForHeapStart().ptr) / step));
}
DXGI_FORMAT viewFormat(DXGI_FORMAT format) {
    if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) return DXGI_FORMAT_R8G8B8A8_UNORM;
    if (format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) return DXGI_FORMAT_B8G8R8A8_UNORM;
    return format;
}
bool collectHistory(IDXGISwapChain* chain) {
    if (api == Api::D3D12) {
        ComPtr<ID3D12Resource> buffer;
        D3D12_HEAP_PROPERTIES heap{};
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        if (history) return true;
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
        D3D12_RESOURCE_DESC details = buffer->GetDesc();
        details.Format = viewFormat(details.Format);
        details.Flags = D3D12_RESOURCE_FLAG_NONE;
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &details, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&history)))) return false;
        view.Format = details.Format;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 1, 2, D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1);
        view.Texture2D.MipLevels = 1;
        if (!historyWrite.ptr) allocateTexture(nullptr, &historyWrite, &historyRead);
        device->CreateShaderResourceView(history.Get(), &view, historyWrite);
        return true;
    }
    ComPtr<ID3D11Texture2D> buffer;
    D3D11_TEXTURE2D_DESC details{};
    D3D11_BLEND_DESC mix{};
    if (legacyRead) return true;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
    buffer->GetDesc(&details);
    details.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    details.MiscFlags = 0;
    details.Usage = D3D11_USAGE_DEFAULT;
    details.CPUAccessFlags = 0;
    mix.RenderTarget[0] = {TRUE, D3D11_BLEND_BLEND_FACTOR, D3D11_BLEND_INV_BLEND_FACTOR, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    if (!legacyBlend && FAILED(legacyDevice->CreateBlendState(&mix, &legacyBlend))) return false;
    return SUCCEEDED(legacyDevice->CreateTexture2D(&details, nullptr, &legacyHistory)) && SUCCEEDED(legacyDevice->CreateShaderResourceView(legacyHistory.Get(), nullptr, &legacyRead));
}
void mixLegacy(const ImDrawList*, const ImDrawCmd*) {
    const float factor[4] = {persistence, persistence, persistence, persistence};
    if (api == Api::D3D11) legacyContext->OMSetBlendState(legacyBlend.Get(), factor, 0xFFFFFFFF);
}
void remember(const ImDrawList*, const ImDrawCmd*) {
    if (api == Api::D3D11) {
        ComPtr<ID3D11Resource> source;
        legacyTarget->GetResource(&source);
        legacyContext->CopyResource(legacyHistory.Get(), source.Get());
        return;
    }
    D3D12_RESOURCE_BARRIER barriers[2]{};
    barriers[0].Transition = {presented, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE};
    barriers[1].Transition = {history.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST};
    commands->ResourceBarrier(2, barriers);
    commands->CopyResource(history.Get(), presented);
    for (D3D12_RESOURCE_BARRIER& barrier : barriers) std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    commands->ResourceBarrier(2, barriers);
}
void blurMotion(IDXGISwapChain* chain, float elapsed) {
    const Module& blur = module(Id::MotionBlur);
    if (!blur.enabled || !game::playing() || ui::open() || !collectHistory(chain)) {
        remembered = false;
        return;
    }
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    persistence = std::pow(blur.number("strength") / 100, std::min(elapsed, 0.1f) * 60);
    if (remembered) {
        const ImTextureID texture = api == Api::D3D12 ? static_cast<ImTextureID>(historyRead.ptr) : reinterpret_cast<ImTextureID>(legacyRead.Get());
        list->AddCallback(mixLegacy, nullptr);
        list->AddImage(ImTextureRef(texture), {0, 0}, ImGui::GetIO().DisplaySize, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, static_cast<int>(persistence * 255)));
    }
    list->AddCallback(remember, nullptr);
    list->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
    remembered = true;
}
bool startModern(IDXGISwapChain* chain, const DXGI_SWAP_CHAIN_DESC& details) {
    D3D12_DESCRIPTOR_HEAP_DESC targets{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 16, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    D3D12_DESCRIPTOR_HEAP_DESC textures{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, textureSlots, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    ComPtr<ID3D12CommandAllocator> allocator;
    ImGui_ImplDX12_InitInfo setup;
    queue = directQueue.load();
    if (!queue || FAILED(chain->GetDevice(IID_PPV_ARGS(&device)))) return false;
    if (FAILED(device->CreateDescriptorHeap(&targets, IID_PPV_ARGS(&targetHeap)))) return false;
    if (FAILED(device->CreateDescriptorHeap(&textures, IID_PPV_ARGS(&textureHeap)))) return false;
    if (FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) return false;
    if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)))) return false;
    if (FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&commands)))) return false;
    commands->Close();
    fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    for (UINT slot = textureSlots; slot > 0; --slot) freeSlots.push_back(slot - 1);
    setup.Device = device.Get();
    setup.CommandQueue = queue.Get();
    setup.NumFramesInFlight = 4;
    setup.RTVFormat = viewFormat(details.BufferDesc.Format);
    setup.SrvDescriptorHeap = textureHeap.Get();
    setup.SrvDescriptorAllocFn = allocateTexture;
    setup.SrvDescriptorFreeFn = freeTexture;
    return ImGui_ImplDX12_Init(&setup);
}
bool startLegacy(IDXGISwapChain* chain) {
    if (FAILED(chain->GetDevice(IID_PPV_ARGS(&legacyDevice)))) return false;
    legacyDevice->GetImmediateContext(&legacyContext);
    return ImGui_ImplDX11_Init(legacyDevice.Get(), legacyContext.Get());
}
bool start(IDXGISwapChain* chain) {
    DXGI_SWAP_CHAIN_DESC details{};
    ComPtr<ID3D12Device> modern;
    if (api != Api::None) return api != Api::Failed && chain == owner;
    if (FAILED(chain->GetDesc(&details))) return false;
    const bool isModern = SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(&modern)));
    if (isModern && !directQueue) return false;
    ImGui::CreateContext();
    draw::prepare();
    const bool ready = isModern ? startModern(chain, details) : startLegacy(chain);
    api = !ready ? Api::Failed : isModern ? Api::D3D12 : Api::D3D11;
    owner = chain;
    if (ready) input::attach(details.OutputWindow);
    log::info("Overlay {} using {}", ready ? "ready" : "failed", isModern ? "Direct3D 12" : "Direct3D 11");
    return ready;
}
bool collectBuffers(IDXGISwapChain* chain, const DXGI_SWAP_CHAIN_DESC& details) {
    D3D12_RENDER_TARGET_VIEW_DESC view{};
    if (!frames.empty()) return true;
    view.Format = viewFormat(details.BufferDesc.Format);
    view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    std::vector<Frame> fresh(std::min<UINT>(details.BufferCount, 16));
    for (UINT index = 0; index < fresh.size(); ++index) {
        fresh[index].target.ptr = targetHeap->GetCPUDescriptorHandleForHeapStart().ptr + index * step;
        if (FAILED(chain->GetBuffer(index, IID_PPV_ARGS(&fresh[index].buffer)))) return false;
        if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&fresh[index].allocator)))) return false;
        device->CreateRenderTargetView(fresh[index].buffer.Get(), &view, fresh[index].target);
    }
    frames = std::move(fresh);
    return true;
}
void drawModern(IDXGISwapChain* chain, const DXGI_SWAP_CHAIN_DESC& details) {
    ComPtr<IDXGISwapChain3> current;
    if (FAILED(chain->QueryInterface(IID_PPV_ARGS(&current))) || !collectBuffers(chain, details)) return;
    Frame& frame = frames[current->GetCurrentBackBufferIndex() % frames.size()];
    D3D12_RESOURCE_BARRIER barrier{};
    waitFor(frame.fence);
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {frame.buffer.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET};
    frame.allocator->Reset();
    commands->Reset(frame.allocator.Get(), nullptr);
    commands->ResourceBarrier(1, &barrier);
    commands->OMSetRenderTargets(1, &frame.target, FALSE, nullptr);
    presented = frame.buffer.Get();
    ID3D12DescriptorHeap* heaps[] = {textureHeap.Get()};
    commands->SetDescriptorHeaps(1, heaps);
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commands.Get());
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    commands->ResourceBarrier(1, &barrier);
    commands->Close();
    ID3D12CommandList* lists[] = {commands.Get()};
    originalExecute(queue.Get(), 1, lists);
    frame.fence = ++fenceValue;
    queue->Signal(fence.Get(), fenceValue);
}
void drawLegacy(IDXGISwapChain* chain) {
    ComPtr<ID3D11Texture2D> buffer;
    ComPtr<ID3D11RenderTargetView> previous;
    ComPtr<ID3D11DepthStencilView> depth;
    if (!legacyTarget) {
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return;
        if (FAILED(legacyDevice->CreateRenderTargetView(buffer.Get(), nullptr, &legacyTarget))) return;
    }
    legacyContext->OMGetRenderTargets(1, &previous, &depth);
    legacyContext->OMSetRenderTargets(1, legacyTarget.GetAddressOf(), nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    legacyContext->OMSetRenderTargets(1, previous.GetAddressOf(), depth.Get());
}
void overlay(IDXGISwapChain* chain) {
    DXGI_SWAP_CHAIN_DESC details{};
    LARGE_INTEGER now{};
    LARGE_INTEGER frequency{};
    if (!start(chain) || FAILED(chain->GetDesc(&details))) return;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const float elapsed = lastFrame.QuadPart ? static_cast<float>(now.QuadPart - lastFrame.QuadPart) / static_cast<float>(frequency.QuadPart) : 0.016f;
    lastFrame = now;
    hud::sample(elapsed);
    game::frame(elapsed, hud::framesPerSecond());
    if (api == Api::D3D12) ImGui_ImplDX12_NewFrame();
    else ImGui_ImplDX11_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {static_cast<float>(details.BufferDesc.Width), static_cast<float>(details.BufferDesc.Height)};
    io.DeltaTime = std::max(elapsed, 0.0001f);
    input::feed();
    ImGui::NewFrame();
    blurMotion(chain, elapsed);
    ui::render();
    ImGui::Render();
    if (api == Api::D3D12) drawModern(chain, details);
    else drawLegacy(chain);
}
void pace() {
    const Module& pacing = module(Id::FramePacing);
    LARGE_INTEGER now{};
    LARGE_INTEGER frequency{};
    if (!pacing.enabled) return;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    const LONGLONG interval = static_cast<LONGLONG>(static_cast<float>(frequency.QuadPart) / pacing.number("limit"));
    if (now.QuadPart > nextFrame.QuadPart + interval || nextFrame.QuadPart > now.QuadPart + interval * 2) nextFrame = now;
    while (now.QuadPart < nextFrame.QuadPart) {
        const LONGLONG microseconds = (nextFrame.QuadPart - now.QuadPart) * 1000000 / frequency.QuadPart;
        if (microseconds > 1500) Sleep(static_cast<DWORD>((microseconds - 1000) / 1000));
        else YieldProcessor();
        QueryPerformanceCounter(&now);
    }
    nextFrame.QuadPart += interval;
}
HRESULT hookPresent(IDXGISwapChain* chain, UINT interval, UINT flags) {
    if (presentDepth || (flags & DXGI_PRESENT_TEST)) return originalPresent(chain, interval, flags);
    ++presentDepth;
    overlay(chain);
    const HRESULT result = originalPresent(chain, interval, flags);
    --presentDepth;
    pace();
    return result;
}
HRESULT hookPresent1(IDXGISwapChain1* chain, UINT interval, UINT flags, const DXGI_PRESENT_PARAMETERS* parameters) {
    if (presentDepth || (flags & DXGI_PRESENT_TEST)) return originalPresent1(chain, interval, flags, parameters);
    ++presentDepth;
    overlay(chain);
    const HRESULT result = originalPresent1(chain, interval, flags, parameters);
    --presentDepth;
    pace();
    return result;
}
HRESULT hookResize(IDXGISwapChain* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags) {
    if (chain == owner) releaseBuffers();
    return originalResize(chain, count, width, height, format, flags);
}
HRESULT hookResize1(IDXGISwapChain3* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags, const UINT* masks, IUnknown* const* queues) {
    if (chain == owner) releaseBuffers();
    return originalResize1(chain, count, width, height, format, flags, masks, queues);
}
void hookExecute(ID3D12CommandQueue* source, UINT count, ID3D12CommandList* const* lists) {
    if (!directQueue && source->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) directQueue = source;
    originalExecute(source, count, lists);
}
void* method(void* object, std::size_t index) {
    return (*static_cast<void***>(object))[index];
}
}
bool install() {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> probe;
    ComPtr<ID3D11Device> legacyProbe;
    ComPtr<ID3D12CommandQueue> probeQueue;
    ComPtr<IDXGISwapChain1> chain;
    const D3D12_COMMAND_QUEUE_DESC queueDetails{};
    DXGI_SWAP_CHAIN_DESC1 details{};
    const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    details.Width = 64;
    details.Height = 64;
    details.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    details.SampleDesc.Count = 1;
    details.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    details.BufferCount = 2;
    details.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    bool ready = window && SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    const HMODULE modern = LoadLibraryW(L"d3d12.dll");
    const auto createDevice = modern ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(modern, "D3D12CreateDevice")) : nullptr;
    if (ready && createDevice && SUCCEEDED(createDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&probe)))) {
        ready = SUCCEEDED(probe->CreateCommandQueue(&queueDetails, IID_PPV_ARGS(&probeQueue)));
        ready = ready && SUCCEEDED(factory->CreateSwapChainForHwnd(probeQueue.Get(), window, &details, nullptr, nullptr, &chain));
        ready = ready && memory::hook(method(probeQueue.Get(), 10), reinterpret_cast<void*>(hookExecute), reinterpret_cast<void**>(&originalExecute));
    } else if (ready) {
        ready = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &legacyProbe, nullptr, nullptr));
        ready = ready && SUCCEEDED(factory->CreateSwapChainForHwnd(legacyProbe.Get(), window, &details, nullptr, nullptr, &chain));
    }
    if (ready) {
        ready = memory::hook(method(chain.Get(), 13), reinterpret_cast<void*>(hookResize), reinterpret_cast<void**>(&originalResize));
        ready = memory::hook(method(chain.Get(), 39), reinterpret_cast<void*>(hookResize1), reinterpret_cast<void**>(&originalResize1)) && ready;
        ready = memory::hook(method(chain.Get(), 22), reinterpret_cast<void*>(hookPresent1), reinterpret_cast<void**>(&originalPresent1)) && ready;
        ready = memory::hook(method(chain.Get(), 8), reinterpret_cast<void*>(hookPresent), reinterpret_cast<void**>(&originalPresent)) && ready;
    }
    chain.Reset();
    if (window) DestroyWindow(window);
    log::info("Display hooks {}", ready ? "attached" : "failed");
    return ready;
}
}
