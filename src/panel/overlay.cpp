#include "panel/overlay.hpp"

#include "core/common.hpp"

#include <imgui/imgui.h>
#include <imgui/imgui_impl_dx11.h>
#include <imgui/imgui_impl_win32.h>

#include <d3d11.h>

#include <cstring>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace onz {

namespace {

constexpr wchar_t kClassName[] = L"OnzOverlayWindowClass";

LRESULT CALLBACK overlay_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

struct OverlayWindow::Impl {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ID3D11Texture2D* rt = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11Texture2D* staging = nullptr;

    HDC mem_dc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ old_obj = nullptr;
    void* dib_bits = nullptr;
    bool imgui_ready = false;

    void release_surface() {
        if (rtv) {
            rtv->Release();
            rtv = nullptr;
        }
        if (rt) {
            rt->Release();
            rt = nullptr;
        }
        if (staging) {
            staging->Release();
            staging = nullptr;
        }
        if (mem_dc && old_obj) {
            SelectObject(mem_dc, old_obj);
            old_obj = nullptr;
        }
        if (dib) {
            DeleteObject(dib);
            dib = nullptr;
        }
        if (mem_dc) {
            DeleteDC(mem_dc);
            mem_dc = nullptr;
        }
        dib_bits = nullptr;
    }

    void release_device() {
        release_surface();
        if (context) {
            context->Release();
            context = nullptr;
        }
        if (device) {
            device->Release();
            device = nullptr;
        }
    }
};

OverlayWindow::OverlayWindow() = default;
OverlayWindow::~OverlayWindow() { destroy(); }

bool OverlayWindow::create(HINSTANCE hinst, bool exclude_from_capture, std::string* err) {
    destroy();
    exclude_from_capture_ = exclude_from_capture;
    impl_ = std::make_unique<Impl>();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = overlay_proc;
    wc.hInstance = hinst;
    wc.lpszClassName = kClassName;
    wc.hCursor = nullptr;
    wc.hbrBackground = nullptr;
    if (!RegisterClassExW(&wc)) {
        const DWORD e = GetLastError();
        if (e != ERROR_CLASS_ALREADY_EXISTS) {
            if (err) *err = fmt("RegisterClassExW falhou: %lu", static_cast<unsigned long>(e));
            impl_.reset();
            return false;
        }
    }

    const DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    hwnd_ = CreateWindowExW(ex, kClassName, L"ONZ / CS2 overlay", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, hinst,
                            nullptr);
    if (!hwnd_) {
        if (err) *err = fmt("CreateWindowExW falhou: %lu", static_cast<unsigned long>(GetLastError()));
        impl_.reset();
        return false;
    }
    if (exclude_from_capture_) {
        // WDA_EXCLUDEFROMCAPTURE (Win10 2004+). Falha silenciosa em Windows antigo.
        SetWindowDisplayAffinity(hwnd_, 0x00000011u);
    }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                   static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION,
                                   &impl_->device, nullptr, &impl_->context);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                               static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION,
                               &impl_->device, nullptr, &impl_->context);
    }
    if (FAILED(hr) || !impl_->device || !impl_->context) {
        if (err) *err = fmt("D3D11CreateDevice falhou (hr=0x%08lX)", static_cast<unsigned long>(hr));
        destroy();
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // nao grava imgui.ini
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    // Fonte do sistema (Segoe UI) para o menu; fallback para a fonte padrao.
    {
        ImFont* loaded = nullptr;
        if (GetFileAttributesW(L"C:\\Windows\\Fonts\\segoeui.ttf") != INVALID_FILE_ATTRIBUTES) {
            loaded = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f);
        }
        if (!loaded) io.Fonts->AddFontDefault();
    }
    if (!ImGui_ImplWin32_Init(hwnd_)) {
        if (err) *err = "ImGui_ImplWin32_Init falhou";
        destroy();
        return false;
    }
    if (!ImGui_ImplDX11_Init(impl_->device, impl_->context)) {
        if (err) *err = "ImGui_ImplDX11_Init falhou";
        destroy();
        return false;
    }
    impl_->imgui_ready = true;
    return true;
}

void OverlayWindow::destroy() {
    if (impl_) {
        if (impl_->imgui_ready) {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            impl_->imgui_ready = false;
        }
        impl_->release_device();
        impl_.reset();
    }
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    visible_ = false;
    interactive_ = false;
    width_ = 0;
    height_ = 0;
}

bool OverlayWindow::set_bounds(int screen_x, int screen_y, int width, int height) {
    if (!hwnd_ || !impl_ || !impl_->device || width <= 0 || height <= 0) return false;
    if (width != width_ || height != height_ || !impl_->rtv) {
        impl_->release_surface();
        width_ = width;
        height_ = height;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(impl_->device->CreateTexture2D(&desc, nullptr, &impl_->rt))) {
            impl_->release_surface();
            return false;
        }
        if (FAILED(impl_->device->CreateRenderTargetView(impl_->rt, nullptr, &impl_->rtv))) {
            impl_->release_surface();
            return false;
        }
        D3D11_TEXTURE2D_DESC sdesc = desc;
        sdesc.Usage = D3D11_USAGE_STAGING;
        sdesc.BindFlags = 0;
        sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(impl_->device->CreateTexture2D(&sdesc, nullptr, &impl_->staging))) {
            impl_->release_surface();
            return false;
        }

        HDC screen = GetDC(nullptr);
        impl_->mem_dc = CreateCompatibleDC(screen);
        ReleaseDC(nullptr, screen);
        if (!impl_->mem_dc) {
            impl_->release_surface();
            return false;
        }
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;  // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        impl_->dib = CreateDIBSection(impl_->mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!impl_->dib || !bits) {
            impl_->release_surface();
            return false;
        }
        impl_->dib_bits = bits;
        impl_->old_obj = SelectObject(impl_->mem_dc, impl_->dib);
    }

    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    if (rc.left != screen_x || rc.top != screen_y || rc.right - rc.left != width || rc.bottom - rc.top != height) {
        SetWindowPos(hwnd_, HWND_TOPMOST, screen_x, screen_y, width, height, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    return true;
}

void OverlayWindow::show(bool visible) {
    if (!hwnd_) return;
    if (!visible) {
        if (!visible_ && !IsWindowVisible(hwnd_)) return;
        visible_ = false;
        ShowWindow(hwnd_, SW_HIDE);
        return;
    }
    if (!visible_) {
        ShowWindow(hwnd_, interactive_ ? SW_SHOW : SW_SHOWNOACTIVATE);
        visible_ = true;
    }
    // O CS2 tambem e topmost e, ao recuperar o foco depois do menu, sobe acima
    // do overlay. Reafirmar HWND_TOPMOST a cada frame visivel mantem o overlay
    // por cima sem roubar foco.
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void OverlayWindow::set_exclude_from_capture(bool on) {
    exclude_from_capture_ = on;
    if (hwnd_) SetWindowDisplayAffinity(hwnd_, on ? 0x00000011u : 0u);
}

void OverlayWindow::set_interactive(bool on) {
    if (!hwnd_ || interactive_ == on) return;
    interactive_ = on;
    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (on) {
        ex &= ~(static_cast<LONG_PTR>(WS_EX_TRANSPARENT) | static_cast<LONG_PTR>(WS_EX_NOACTIVATE));
    } else {
        ex |= static_cast<LONG_PTR>(WS_EX_TRANSPARENT) | static_cast<LONG_PTR>(WS_EX_NOACTIVATE);
    }
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOACTIVATE);
}

void OverlayWindow::request_focus() {
    if (!hwnd_) return;
    ShowWindow(hwnd_, SW_SHOW);
    BringWindowToTop(hwnd_);
    // CS2 fica em primeiro plano; SetForegroundWindow sozinho costuma ser bloqueado
    // pelo foreground lock do Windows. Anexar a fila de input da thread em foco
    // permite ativar o overlay interativo de forma confiavel ao abrir o menu.
    const HWND fg = GetForegroundWindow();
    const DWORD my_tid = GetCurrentThreadId();
    const DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    bool attached = false;
    if (fg_tid != 0 && fg_tid != my_tid) attached = AttachThreadInput(my_tid, fg_tid, TRUE) != FALSE;
    SetForegroundWindow(hwnd_);
    BringWindowToTop(hwnd_);
    SetActiveWindow(hwnd_);
    SetFocus(hwnd_);
    if (attached) AttachThreadInput(my_tid, fg_tid, FALSE);
}

bool OverlayWindow::begin_frame() {
    if (!hwnd_ || !impl_ || !impl_->imgui_ready || !impl_->rtv || width_ <= 0 || height_ <= 0) return false;

    // Bombeia mensagens da janela (mouse/teclado chegam no WndProc do ImGui).
    MSG msg;
    while (PeekMessageW(&msg, hwnd_, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    ID3D11RenderTargetView* rtv = impl_->rtv;
    impl_->context->OMSetRenderTargets(1, &rtv, nullptr);
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    impl_->context->ClearRenderTargetView(impl_->rtv, clear);
    D3D11_VIEWPORT vp{};
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = static_cast<float>(width_);
    vp.Height = static_cast<float>(height_);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    impl_->context->RSSetViewports(1, &vp);

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}

void OverlayWindow::end_frame() {
    if (!impl_ || !impl_->imgui_ready || !impl_->rtv || !impl_->staging || !impl_->dib_bits || !impl_->mem_dc) return;

    ImGui::Render();
    ID3D11RenderTargetView* rtv = impl_->rtv;
    impl_->context->OMSetRenderTargets(1, &rtv, nullptr);
    const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    impl_->context->ClearRenderTargetView(impl_->rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    impl_->context->CopyResource(impl_->staging, impl_->rt);
    D3D11_MAPPED_SUBRESOURCE map{};
    if (SUCCEEDED(impl_->context->Map(impl_->staging, 0, D3D11_MAP_READ, 0, &map))) {
        const size_t row_bytes = static_cast<size_t>(width_) * 4;
        const BYTE* src = static_cast<const BYTE*>(map.pData);
        BYTE* dst = static_cast<BYTE*>(impl_->dib_bits);
        if (map.RowPitch == row_bytes) {
            std::memcpy(dst, src, row_bytes * static_cast<size_t>(height_));
        } else {
            for (int y = 0; y < height_; ++y) {
                std::memcpy(dst + static_cast<size_t>(y) * row_bytes, src + static_cast<size_t>(y) * map.RowPitch,
                            row_bytes);
            }
        }
        impl_->context->Unmap(impl_->staging, 0);
    }

    if (!visible_ || !hwnd_) return;
    POINT src_pt{0, 0};
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    POINT dst_pt{rc.left, rc.top};
    SIZE size{width_, height_};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd_, nullptr, &dst_pt, &size, impl_->mem_dc, &src_pt, 0, &blend, ULW_ALPHA);
}

}  // namespace onz
