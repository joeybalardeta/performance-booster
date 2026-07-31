#include "render/renderer.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

/* Creates the device, swap chain and ImGui backend for the given window. */
HRESULT Renderer::init(HWND hwnd)
{
    DXGI_SWAP_CHAIN_DESC sd               = {};
    sd.BufferCount                        = 2;
    sd.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator   = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow                       = hwnd;
    sd.SampleDesc.Count                   = 1;
    sd.Windowed                           = TRUE;
    sd.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL wanted[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL       obtained;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        wanted, 2, D3D11_SDK_VERSION,
        &sd, &m_swapChain, &m_device, &obtained, &m_context);
    if (FAILED(hr)) return hr;

    hr = createRenderTarget();
    if (FAILED(hr)) return hr;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; /* don't persist an imgui.ini yet */
    loadFonts();
    applyStyle();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(m_device, m_context);
    return S_OK;
}

/* Builds the render target view over the swap chain's back buffer. */
HRESULT Renderer::createRenderTarget()
{
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (FAILED(hr)) return hr;
    hr = m_device->CreateRenderTargetView(back, nullptr, &m_rtv);
    back->Release();
    return hr;
}

void Renderer::releaseRenderTarget()
{
    if (m_rtv) { m_rtv->Release(); m_rtv = nullptr; }
}

/* Tears down ImGui and all Direct3D resources in reverse order of creation. */
void Renderer::destroy()
{
    if (ImGui::GetCurrentContext()) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    releaseRenderTarget();
    if (m_swapChain) { m_swapChain->Release(); m_swapChain = nullptr; }
    if (m_context)   { m_context->Release();   m_context   = nullptr; }
    if (m_device)    { m_device->Release();    m_device    = nullptr; }
}

/* Recreates the back buffer after the window changes size. */
void Renderer::resize(UINT w, UINT h)
{
    if (!m_swapChain || w == 0 || h == 0) return;
    releaseRenderTarget();
    m_swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
    createRenderTarget();
}

/* Starts a new ImGui frame. */
bool Renderer::beginFrame()
{
    if (!m_rtv) return false;
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}

/* Clears the back buffer (to the themed window colour), draws the ImGui frame
 * and presents. Present is unsynced: the main loop paces the frame rate, and
 * DWM composites the windowed swap chain so there is no tearing. */
void Renderer::endFrame()
{
    const ImVec4& bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    const float clear[4] = { bg.x, bg.y, bg.z, 1.f };
    ImGui::Render();
    m_context->OMSetRenderTargets(1, &m_rtv, nullptr);
    m_context->ClearRenderTargetView(m_rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    m_swapChain->Present(0, 0);
}

/* Loads the UI fonts: a crisp, modern system font for the body (font index 0),
 * and a large bold cut for the dashboard gauge percentages (font index 1). */
void Renderer::loadFonts()
{
    ImGuiIO& io = ImGui::GetIO();

    ImFontConfig cfg;
    cfg.OversampleH = 3;
    cfg.OversampleV = 3;

    /* Body font. Prefer Segoe UI Variable (Windows 11's modern UI face), then
     * plain Segoe UI, then the built-in font. */
    const char* body[] = {
        "C:\\Windows\\Fonts\\SegUIVar.ttf",
        "C:\\Windows\\Fonts\\segoeui.ttf",
    };
    bool loaded = false;
    for (const char* f : body) {
        if (GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES) {
            io.Fonts->AddFontFromFileTTF(f, 20.0f, &cfg);
            loaded = true;
            break;
        }
    }
    if (!loaded) {
        ImFontConfig def;
        def.SizePixels = 18.0f;
        io.Fonts->AddFontDefault(&def);
    }

    /* Large bold face for gauge percentages (font index 1). */
    const char* bold[] = {
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\seguisb.ttf",
    };
    for (const char* f : bold) {
        if (GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES) {
            io.Fonts->AddFontFromFileTTF(f, 34.0f, &cfg);
            break;
        }
    }
}

/* Sets the geometry of the UI (rounding, padding, sizes). Colours are supplied
 * separately by the active theme (see Ui / theme.h), so nothing here hard-codes
 * a colour. */
void Renderer::applyStyle()
{
    ImGuiStyle& s      = ImGui::GetStyle();
    s.WindowRounding   = 0.f;
    s.ChildRounding    = 10.f;
    s.FrameRounding    = 6.f;
    s.GrabRounding     = 6.f;
    s.PopupRounding    = 8.f;
    s.ScrollbarRounding= 8.f;
    s.WindowPadding    = ImVec2(18, 18);
    s.FramePadding     = ImVec2(11, 7);
    s.ItemSpacing      = ImVec2(12, 12);
    s.CellPadding      = ImVec2(9, 7);
    s.WindowBorderSize = 0.f;
    s.ChildBorderSize  = 1.f;
    s.SelectableTextAlign = ImVec2(0.f, 0.5f);
}
