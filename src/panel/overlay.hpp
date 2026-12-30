#pragma once

#include <windows.h>
#include <objidl.h>

#include <algorithm>
#include <string>

namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

namespace onz {

// Janela de overlay transparente, topmost, click-through e sem ativar foco.
// Desenha em um DIB 32bpp PARGB via GDI+ e envia com UpdateLayeredWindow.
// WDA_EXCLUDEFROMCAPTURE por padrao (stream proof); --capture-visible desliga.
class OverlayWindow {
public:
    OverlayWindow() = default;
    ~OverlayWindow();
    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    bool create(HINSTANCE hinst, bool exclude_from_capture, std::string* err = nullptr);
    void destroy();

    // Move/redimensiona a janela para a area cliente do jogo (coords de tela).
    bool set_bounds(int screen_x, int screen_y, int width, int height);
    void show(bool visible);

    // Comeca um frame: limpa para totalmente transparente e devolve o Graphics.
    Gdiplus::Graphics& begin_frame();
    void end_frame();

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    HWND hwnd() const noexcept { return hwnd_; }
    bool visible() const noexcept { return visible_; }

private:
    bool ensure_surface(int width, int height);
    void release_surface();

    HWND hwnd_ = nullptr;
    bool visible_ = false;
    bool exclude_from_capture_ = true;
    bool gdiplus_started_ = false;
    ULONG_PTR gdiplus_token_ = 0;

    int width_ = 0;
    int height_ = 0;
    HDC mem_dc_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ old_obj_ = nullptr;
    void* bits_ = nullptr;
    Gdiplus::Bitmap* bitmap_ = nullptr;
    Gdiplus::Graphics* graphics_ = nullptr;
};

}  // namespace onz
