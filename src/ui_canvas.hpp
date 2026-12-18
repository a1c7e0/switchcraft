#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sc::ui {

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 255;
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return w > 0 && h > 0 && px >= x && py >= y && px < x + w && py < y + h;
    }
};

// Pixels are packed 0xAABBGGRR (R,G,B,A bytes on little-endian targets).
class Canvas {
  public:
    Canvas(int width, int height, int stride_pixels, uint32_t *pixels);
    ~Canvas();
    Canvas(const Canvas &) = delete;
    Canvas &operator=(const Canvas &) = delete;

    int width() const { return width_; }
    int height() const { return height_; }

    void push_clip(Rect clip);
    void pop_clip();

    void clear(Color color);
    void fill_rect(int x, int y, int w, int h, Color color);
    void fill_rect(Rect r, Color color) { fill_rect(r.x, r.y, r.w, r.h, color); }
    void gradient_v(int x, int y, int w, int h, Color top, Color bottom);
    void outline_rect(int x, int y, int w, int h, Color color, int thickness = 1);
    void rounded_rect(int x, int y, int w, int h, int radius, Color color,
                      bool filled = true, int thickness = 1);
    void rounded_rect(Rect r, int radius, Color color, bool filled = true, int thickness = 1) {
        rounded_rect(r.x, r.y, r.w, r.h, radius, color, filled, thickness);
    }
    void shadow_rounded(int x, int y, int w, int h, int radius, uint8_t alpha = 42);
    void line(int x0, int y0, int x1, int y1, Color color, int thickness = 1);
    void circle(int cx, int cy, int radius, Color color, bool filled = true, int thickness = 1);

    // Font bytes remain caller-owned and must outlive use by this canvas.
    // Supports TTF and TTC containers cleanly; add_font() registers CJK fallback faces.
    bool set_font(const uint8_t *ttf_bytes, size_t length);
    bool add_font(const uint8_t *ttf_bytes, size_t length);
    void clear_font();

    int measure_text(std::string_view utf8, float size) const;
    void text(int x, int y, std::string_view utf8, float size, Color color,
              int max_width = -1, bool ellipsis = false);
    void text_centered(Rect box, std::string_view utf8, float size, Color color,
                       bool ellipsis = true);
    void text_right(int x_right, int y, std::string_view utf8, float size, Color color,
                    int max_width = -1, bool ellipsis = true);
    int text_wrapped(int x, int y, int max_width, int line_height, int max_lines,
                     std::string_view utf8, float size, Color color);

  private:
    Rect active_clip() const;
    void blend_pixel(int x, int y, Color color, uint8_t coverage = 255);

    int width_, height_, stride_;
    uint32_t *pixels_;
    struct FontState;
    FontState *font_;
    struct ClipStack;
    ClipStack *clips_;
};

} // namespace sc::ui
