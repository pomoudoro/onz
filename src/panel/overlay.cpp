#include "panel/overlay.hpp"

#include "core/common.hpp"

namespace onz {

namespace {

constexpr wchar_t kClassName[] = L"OnzOverlayWindowClass";

LRESULT CALLBACK overlay_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

OverlayWindow::~OverlayWindow() { destroy(); }

bool OverlayWindow::create(HINSTANCE hinst, bool exclude_from_capture, std::string* err) {
    exclude_from_capture_ = exclude_from_capture;

    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&gdiplus_token_, &input, nullptr) != Gdiplus::Ok) {
        if (err) *err = "GdiplusStartup falhou";
        return false;
    }
    gdiplus_started_ = true;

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
            return false;
        }
    }

    const DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    hwnd_ = CreateWindowExW(ex, kClassName, L"ONZ / CS2 overlay", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, hinst,
                            nullptr);
    if (!hwnd_) {
        if (err) *err = fmt("CreateWindowExW falhou: %lu", static_cast<unsigned long>(GetLastError()));
        return false;
    }

    if (exclude_from_capture_) {
        // WDA_EXCLUDEFROMCAPTURE (Win10 2004+). Falha silenciosa em Windows antigo.
        SetWindowDisplayAffinity(hwnd_, 0x00000011u);
    }
    return true;
}

void OverlayWindow::release_surface() {
    if (graphics_) {
        delete graphics_;
        graphics_ = nullptr;
    }
    if (bitmap_) {
        delete bitmap_;
        bitmap_ = nullptr;
    }
    if (mem_dc_) {
        if (old_obj_) SelectObject(mem_dc_, old_obj_);
        old_obj_ = nullptr;
    }
    if (dib_) {
        DeleteObject(dib_);
        dib_ = nullptr;
    }
    if (mem_dc_) {
        DeleteDC(mem_dc_);
        mem_dc_ = nullptr;
    }
    bits_ = nullptr;
    width_ = 0;
    height_ = 0;
}

void OverlayWindow::destroy() {
    release_surface();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (gdiplus_started_) {
        Gdiplus::GdiplusShutdown(gdiplus_token_);
        gdiplus_started_ = false;
    }
}

bool OverlayWindow::ensure_surface(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (width == width_ && height == height_ && graphics_ != nullptr) return true;

    release_surface();
    width_ = width;
    height_ = height;

    HDC screen = GetDC(nullptr);
    mem_dc_ = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);
    if (!mem_dc_) return false;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    dib_ = CreateDIBSection(mem_dc_, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib_ || !bits) {
        release_surface();
        return false;
    }
    bits_ = bits;
    old_obj_ = SelectObject(mem_dc_, dib_);

    bitmap_ = new Gdiplus::Bitmap(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits_));
    if (bitmap_->GetLastStatus() != Gdiplus::Ok) {
        release_surface();
        return false;
    }
    graphics_ = new Gdiplus::Graphics(bitmap_);
    if (graphics_->GetLastStatus() != Gdiplus::Ok) {
        release_surface();
        return false;
    }
    graphics_->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics_->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics_->SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    graphics_->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    return true;
}

bool OverlayWindow::set_bounds(int screen_x, int screen_y, int width, int height) {
    if (!hwnd_) return false;
    if (!ensure_surface(width, height)) return false;
    // So reposiciona se mudou (evita trabalho extra).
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
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        // O CS2 tambem e topmost: ao voltar para o primeiro plano ele sobe acima do
        // overlay e passa a esconder o HUD. Reafirmar HWND_TOPMOST na transicao
        // para visivel mantem o overlay por cima sem roubar foco.
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    visible_ = true;
}

Gdiplus::Graphics& OverlayWindow::begin_frame() {
    graphics_->Clear(Gdiplus::Color(0, 0, 0, 0));
    return *graphics_;
}

void OverlayWindow::end_frame() {
    if (!hwnd_ || !visible_ || !mem_dc_) return;
    graphics_->Flush(Gdiplus::FlushIntentionSync);
    POINT src{0, 0};
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    POINT dst{rc.left, rc.top};
    SIZE size{width_, height_};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd_, nullptr, &dst, &size, mem_dc_, &src, 0, &blend, ULW_ALPHA);
}

}  // namespace onz
