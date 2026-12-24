/* Where the methods the editor hooks are. Every swap chain and queue of the process shares one implementation, so any
 * one of them shows the addresses. The overlay host has already made a throwaway one when it runs, and its tables are
 * used: making another while the game presents can crash the graphics driver. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include "probe.h"

namespace probe
{
bool Readable(const void* at, size_t size)
{
    MEMORY_BASIC_INFORMATION memory;
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return VirtualQuery(at, &memory, sizeof memory) && memory.State == MEM_COMMIT && (memory.Protect & readable) && !(memory.Protect & PAGE_GUARD) &&
        (const char*)at + size <= (const char*)memory.BaseAddress + memory.RegionSize;
}

/* A hidden window for a throwaway swap chain, gone with it. */
struct ProbeWindow
{
    HWND window;
    const wchar_t* name;
    explicit ProbeWindow(const wchar_t* className) : name(className)
    {
        WNDCLASSEXW type = {sizeof type, 0, DefWindowProcW, 0, 0, GetModuleHandleW(NULL), NULL, NULL, NULL, NULL, name, NULL};
        RegisterClassExW(&type);
        window = CreateWindowExW(0, name, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, type.hInstance, NULL);
    }
    ~ProbeWindow()
    {
        if (window) DestroyWindow(window);
        UnregisterClassW(name, GetModuleHandleW(NULL));
    }
};

/* A 64x64 swap chain on `window` for a D3D12 queue or a D3D11 device; NULL when there is none. */
static IDXGISwapChain1* MakeSwapChain(IUnknown* device, HWND window)
{
    IDXGIFactory2* factory = NULL;
    IDXGISwapChain1* swapChain = NULL;
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = desc.Height = 64;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    if (window == NULL || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return NULL;
    if (FAILED(factory->CreateSwapChainForHwnd(device, window, &desc, NULL, NULL, &swapChain))) swapChain = NULL;
    factory->Release();
    return swapChain;
}

/* Where a swap chain keeps the queue it presents on: the first place in it holding the queue's address (0x140 on
 * Windows 11 25H2); 0 not found. */
static size_t QueueOffset(IDXGISwapChain1* swapChain, ID3D12CommandQueue* queue)
{
    IDXGISwapChain3* chain3 = NULL; /* the object Present is called on */
    size_t found = 0;
    if (FAILED(swapChain->QueryInterface(IID_PPV_ARGS(&chain3)))) return 0;
    for (size_t at = sizeof(void*); at < 0x2000 && found == 0 && Readable((const char*)chain3 + at, sizeof(void*)); at += sizeof(void*))
        if (*(void* const*)((const char*)chain3 + at) == (void*)queue) found = at;
    chain3->Release();
    return found;
}

static void Probe12(HfOverlayMethods* out)
{
    ProbeWindow hidden(L"HellForgeEditorProbe");
    ID3D12Device* device = NULL;
    ID3D12CommandQueue* queue = NULL;
    D3D12_COMMAND_QUEUE_DESC desc = {D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0};
    if (FAILED(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) return;
    if (SUCCEEDED(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue))))
    {
        if (IDXGISwapChain1* swapChain = MakeSwapChain(queue, hidden.window))
        {
            out->chain12 = *(void***)swapChain;
            out->queue12 = *(void***)queue;
            out->queue_offset = QueueOffset(swapChain, queue);
            swapChain->Release();
        }
        queue->Release();
    }
    device->Release();
}

/* The same for a Direct3D 11 swap chain (a game started with --use-d3d11). */
static void Probe11(HfOverlayMethods* out)
{
    ProbeWindow hidden(L"HellForgeEditorProbe11");
    ID3D11Device* device = NULL;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &device, NULL, NULL))) return;
    if (IDXGISwapChain1* swapChain = MakeSwapChain(device, hidden.window))
    {
        out->chain11 = *(void***)swapChain;
        swapChain->Release();
    }
    device->Release();
}

/* The loader starts the host before it calls the editor's Start, so a running host has its tables by then. */
static bool FromHost(HfOverlayMethods* out)
{
    HMODULE host = GetModuleHandleW(L"hellforge_overlay.dll");
    HfOverlayMethodsFn methods = host != NULL ? (HfOverlayMethodsFn)(void*)GetProcAddress(host, "hf_overlay_methods") : NULL;
    return methods != NULL && methods(out) == 0 && out->chain12 != NULL && out->queue12 != NULL;
}

bool SwapChainMethods(HfOverlayMethods* out, bool* fromHost)
{
    *out = {};
    out->size = sizeof *out;
    *fromHost = FromHost(out);
    if (*fromHost) return true;
    *out = {};
    out->size = sizeof *out;
    Probe12(out);
    if (out->chain12 == NULL) return false;
    Probe11(out);
    return true;
}
} // namespace probe
