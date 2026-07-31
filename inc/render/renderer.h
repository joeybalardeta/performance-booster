#pragma once
#include <windows.h>
#include <d3d11.h>

/* Standard windowed Direct3D 11 device + swap chain that hosts the Dear ImGui
 * DX11 backend and renders one opaque frame per call. */
class Renderer {
public:
    HRESULT init(HWND hwnd);
    void    destroy();
    void    resize(UINT w, UINT h);
    bool    beginFrame();   /* returns false when there is no render target */
    void    endFrame();

private:
    HRESULT createRenderTarget();
    void    releaseRenderTarget();
    void    loadFonts();
    void    applyStyle();

    ID3D11Device*           m_device    = nullptr;
    ID3D11DeviceContext*    m_context   = nullptr;
    IDXGISwapChain*         m_swapChain = nullptr;
    ID3D11RenderTargetView* m_rtv       = nullptr;
};
