#pragma once

#include <windows.h>

#include <memory>
#include <string>

namespace onz {

// Janela de overlay transparente, topmost, layered e stream-proof
// (WDA_EXCLUDEFROMCAPTURE) renderizada com Dear ImGui + Direct3D 11.
// O frame e desenhado em uma textura offscreen BGRA8, copiado para um DIB
// 32bpp e apresentado com UpdateLayeredWindow (alpha por pixel).
// Por padrao e click-through (WS_EX_TRANSPARENT|WS_EX_NOACTIVATE); com o
// menu aberto (set_interactive(true)) recebe mouse/teclado.
class OverlayWindow {
public:
    OverlayWindow();
    ~OverlayWindow();
    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    bool create(HINSTANCE hinst, bool exclude_from_capture, std::string* err = nullptr);
    void destroy();

    // Move/redimensiona a janela para a area cliente do jogo (coords de tela).
    bool set_bounds(int screen_x, int screen_y, int width, int height);
    void show(bool visible);

    // Inicia um frame ImGui (limpa o render target para transparente).
    bool begin_frame();
    // Renderiza o frame ImGui, le de volta e apresenta no overlay.
    void end_frame();

    // Liga/desliga WDA_EXCLUDEFROMCAPTURE (stream proof) em runtime.
    void set_exclude_from_capture(bool on);
    bool exclude_from_capture() const noexcept { return exclude_from_capture_; }

    // Click-through <-> janela interativa (menu aberto).
    void set_interactive(bool on);
    bool interactive() const noexcept { return interactive_; }
    void request_focus();

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    HWND hwnd() const noexcept { return hwnd_; }
    bool visible() const noexcept { return visible_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    HWND hwnd_ = nullptr;
    bool visible_ = false;
    bool exclude_from_capture_ = true;
    bool interactive_ = false;
    int width_ = 0;
    int height_ = 0;
};

}  // namespace onz
