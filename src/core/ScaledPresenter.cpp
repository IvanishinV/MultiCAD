#include "pch.h"
#include "ScaledPresenter.h"
#include "Log.h"

#include <d3d11.h>
#include <mutex>

#include "ScaledPresentVS.h"
#include "ScaledPresentPS.h"

namespace
{
    // cbuffer Placement in ScaledPresentPS.hlsl.
    struct Placement
    {
        float originX, originY;
        float gamePerScreenX, gamePerScreenY;
        int32_t lastX, lastY;
        int32_t smooth;
        int32_t unused;
    };
    static_assert(sizeof(Placement) % 16 == 0, "constant buffers are made of 16-byte rows");

    template <typename T>
    void release(T*& object)
    {
        if (object)
        {
            object->Release();
            object = nullptr;
        }
    }

    // Presents come from the game's thread, menu video playback and a timer.
    std::mutex g_mutex;

    HWND g_hwnd = nullptr;
    ID3D11Device* g_device = nullptr;
    ID3D11DeviceContext* g_context = nullptr;
    IDXGISwapChain* g_swapChain = nullptr;
    ID3D11RenderTargetView* g_target = nullptr;
    UINT g_targetWidth = 0;
    UINT g_targetHeight = 0;
    ID3D11VertexShader* g_vertexShader = nullptr;
    ID3D11PixelShader* g_pixelShader = nullptr;
    ID3D11Buffer* g_placement = nullptr;
    ID3D11Texture2D* g_texture = nullptr;
    ID3D11ShaderResourceView* g_textureView = nullptr;
    S32 g_textureWidth = 0;
    S32 g_textureHeight = 0;

    bool g_unavailable = false;   // until Release
    HWND g_presentedInto = nullptr;   // kept by Release

    void releaseAll()
    {
        if (g_context)
            g_context->ClearState();

        release(g_textureView);
        release(g_texture);
        release(g_placement);
        release(g_pixelShader);
        release(g_vertexShader);
        release(g_target);
        release(g_swapChain);

        // Destroys the swap chain now: a window can't have two in the flip model.
        if (g_context)
            g_context->Flush();

        release(g_context);
        release(g_device);

        g_hwnd = nullptr;
        g_targetWidth = g_targetHeight = 0;
        g_textureWidth = g_textureHeight = 0;
    }

    bool createDevice(const HWND hwnd, const UINT width, const UINT height)
    {
        DXGI_SWAP_CHAIN_DESC desc;
        ZeroMemory(&desc, sizeof(desc));
        desc.BufferDesc.Width = width;
        desc.BufferDesc.Height = height;
        desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 1;
        desc.OutputWindow = hwnd;
        desc.Windowed = TRUE;
        // Windows 11 can turn this into the flip model, which hides every later DirectDraw
        // blit into the window: see HasPresentedInto.
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        static const D3D_FEATURE_LEVEL levels[] =
        {
            D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0
        };

        if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                                 levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
                                                 &desc, &g_swapChain, &g_device, nullptr, &g_context)))
            return false;

        // The renderer owns the window: no Alt+Enter, no message watching.
        IDXGIFactory* factory = nullptr;
        if (SUCCEEDED(g_swapChain->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(&factory))))
        {
            factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
            release(factory);
        }

        if (FAILED(g_device->CreateVertexShader(g_scaledPresentVS, sizeof(g_scaledPresentVS), nullptr, &g_vertexShader))
            || FAILED(g_device->CreatePixelShader(g_scaledPresentPS, sizeof(g_scaledPresentPS), nullptr, &g_pixelShader)))
            return false;

        D3D11_BUFFER_DESC placement;
        ZeroMemory(&placement, sizeof(placement));
        placement.ByteWidth = sizeof(Placement);
        placement.Usage = D3D11_USAGE_DEFAULT;
        placement.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(g_device->CreateBuffer(&placement, nullptr, &g_placement)))
            return false;

        g_hwnd = hwnd;
        return true;
    }

    bool updateTarget(const UINT width, const UINT height)
    {
        if (g_target && width == g_targetWidth && height == g_targetHeight)
            return true;

        g_context->OMSetRenderTargets(0, nullptr, nullptr);
        release(g_target);

        if (FAILED(g_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
            return false;

        ID3D11Texture2D* buffer = nullptr;
        if (FAILED(g_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&buffer))))
            return false;

        const HRESULT result = g_device->CreateRenderTargetView(buffer, nullptr, &g_target);
        release(buffer);
        if (FAILED(result))
            return false;

        g_targetWidth = width;
        g_targetHeight = height;
        return true;
    }

    bool updateTexture(const S32 width, const S32 height)
    {
        if (g_texture && width == g_textureWidth && height == g_textureHeight)
            return true;

        release(g_textureView);
        release(g_texture);

        D3D11_TEXTURE2D_DESC desc;
        ZeroMemory(&desc, sizeof(desc));
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R16_UINT;   // raw RGB565, expanded by the shader
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        if (FAILED(g_device->CreateTexture2D(&desc, nullptr, &g_texture))
            || FAILED(g_device->CreateShaderResourceView(g_texture, nullptr, &g_textureView)))
            return false;

        g_textureWidth = width;
        g_textureHeight = height;
        return true;
    }
}

namespace ScaledPresenter
{
    bool Present(const HWND hwnd, const void* const pixels, const S32 pitch, const S32 width, const S32 height,
                 const RECT& picture, const Filter filter)
    {
        std::lock_guard lock(g_mutex);

        if (g_unavailable)
            return false;

        RECT client;
        ZeroMemory(&client, sizeof(RECT));
        GetClientRect(hwnd, &client);

        // Minimised: nothing to show either way.
        if (client.right <= 0 || client.bottom <= 0 || IsRectEmpty(&picture) || width <= 0 || height <= 0)
            return true;

        if (hwnd != g_hwnd)
            releaseAll();

        const UINT clientWidth = static_cast<UINT>(client.right);
        const UINT clientHeight = static_cast<UINT>(client.bottom);

        if ((!g_device && !createDevice(hwnd, clientWidth, clientHeight))
            || !updateTarget(clientWidth, clientHeight)
            || !updateTexture(width, height))
        {
            releaseAll();
            g_unavailable = true;
            Log::Write("display: Direct3D 11 is not available, DirectDraw shows the picture");
            return false;
        }

        g_context->UpdateSubresource(g_texture, 0, nullptr, pixels, static_cast<UINT>(pitch), 0);

        const float pictureWidth = static_cast<float>(picture.right - picture.left);
        const float pictureHeight = static_cast<float>(picture.bottom - picture.top);

        Placement placement;
        ZeroMemory(&placement, sizeof(placement));
        placement.originX = static_cast<float>(picture.left);
        placement.originY = static_cast<float>(picture.top);
        placement.gamePerScreenX = static_cast<float>(width) / pictureWidth;
        placement.gamePerScreenY = static_cast<float>(height) / pictureHeight;
        placement.lastX = width - 1;
        placement.lastY = height - 1;
        placement.smooth = filter == Filter::Smooth ? 1 : 0;
        g_context->UpdateSubresource(g_placement, 0, nullptr, &placement, 0, 0);

        static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        g_context->ClearRenderTargetView(g_target, kBlack);

        D3D11_VIEWPORT viewport;
        ZeroMemory(&viewport, sizeof(viewport));
        viewport.TopLeftX = placement.originX;
        viewport.TopLeftY = placement.originY;
        viewport.Width = pictureWidth;
        viewport.Height = pictureHeight;
        viewport.MaxDepth = 1.0f;

        g_context->OMSetRenderTargets(1, &g_target, nullptr);
        g_context->RSSetViewports(1, &viewport);
        g_context->IASetInputLayout(nullptr);
        g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        g_context->VSSetShader(g_vertexShader, nullptr, 0);
        g_context->PSSetShader(g_pixelShader, nullptr, 0);
        g_context->PSSetShaderResources(0, 1, &g_textureView);
        g_context->PSSetConstantBuffers(0, 1, &g_placement);
        g_context->Draw(3, 0);

        // A lost device (driver reset, removed GPU).
        if (FAILED(g_swapChain->Present(0, 0)))
        {
            releaseAll();
            g_unavailable = true;
            Log::Write("display: Direct3D 11 stopped working, DirectDraw shows the picture");
            return false;
        }

        g_presentedInto = hwnd;
        return true;
    }

    void Release()
    {
        std::lock_guard lock(g_mutex);

        releaseAll();
        g_unavailable = false;
    }

    bool HasPresentedInto(const HWND hwnd)
    {
        std::lock_guard lock(g_mutex);

        return hwnd == g_presentedInto;
    }
}
