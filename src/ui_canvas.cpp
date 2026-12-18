#include "ui_canvas.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <unordered_map>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#include "../vendor/stb_truetype.h"

namespace sc::ui {
namespace {

inline uint32_t pack_rgba(Color c) {
    return uint32_t(c.r) | (uint32_t(c.g) << 8) | (uint32_t(c.b) << 16) | (uint32_t(c.a) << 24);
}

inline uint32_t blend_rgba(uint32_t dst, Color s, uint8_t cov) {
    unsigned a = (unsigned(s.a) * cov + 127u) / 255u;
    if (a == 0)
        return dst;
    if (a == 255)
        return pack_rgba({s.r, s.g, s.b, 255});
    unsigned inv = 255u - a;
    unsigned da = dst >> 24;
    unsigned oa = a + (da * inv + 127u) / 255u;
    if (oa == 0)
        return 0u;
    unsigned dr = dst & 255u;
    unsigned dg = (dst >> 8) & 255u;
    unsigned db = (dst >> 16) & 255u;
    unsigned or_ = (unsigned(s.r) * a + ((dr * da * inv + 127u) / 255u) + oa / 2u) / oa;
    unsigned og_ = (unsigned(s.g) * a + ((dg * da * inv + 127u) / 255u) + oa / 2u) / oa;
    unsigned ob_ = (unsigned(s.b) * a + ((db * da * inv + 127u) / 255u) + oa / 2u) / oa;
    return (or_ & 255u) | ((og_ & 255u) << 8) | ((ob_ & 255u) << 16) | ((oa & 255u) << 24);
}

uint32_t next_utf8(std::string_view s, size_t &i) {
    unsigned b = uint8_t(s[i++]);
    if (b < 128)
        return b;
    unsigned n = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : b >= 0xc2 ? 1 : 0;
    if (!n)
        return 0xfffd;
    uint32_t cp = b & (n == 1 ? 31u : n == 2 ? 15u : 7u);
    for (unsigned k = 0; k < n; k++) {
        if (i >= s.size() || (uint8_t(s[i]) & 0xc0u) != 0x80u)
            return 0xfffd;
        cp = (cp << 6) | (uint8_t(s[i++]) & 63u);
    }
    if ((n == 1 && cp < 128) || (n == 2 && cp < 2048) || (n == 3 && cp < 65536) ||
        cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
        return 0xfffd;
    return cp;
}

float sd_rounded_box(float px, float py, float bx, float by, float bw, float bh, float r) {
    float cx = bx + bw * 0.5f;
    float cy = by + bh * 0.5f;
    float hx = bw * 0.5f - r;
    float hy = bh * 0.5f - r;
    float qx = std::fabs(px - cx) - hx;
    float qy = std::fabs(py - cy) - hy;
    float out_d = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f));
    float in_d = std::min(std::max(qx, qy), 0.0f);
    return out_d + in_d - r;
}

inline Rect intersect_rect(Rect a, Rect b) {
    int x1 = std::max(a.x, b.x);
    int y1 = std::max(a.y, b.y);
    int x2 = std::min(a.x + a.w, b.x + b.w);
    int y2 = std::min(a.y + a.h, b.y + b.h);
    if (x1 >= x2 || y1 >= y2)
        return {0, 0, 0, 0};
    return {x1, y1, x2 - x1, y2 - y1};
}

} // namespace

struct Canvas::ClipStack {
    std::vector<Rect> stack;
};

struct Canvas::FontState {
    struct Face {
        stbtt_fontinfo info{};
        const uint8_t *bytes = nullptr;
        size_t length = 0;
        int ascent = 0, descent = 0, gap = 0;
    };
    struct Glyph {
        int adv = 0, x = 0, y = 0, w = 0, h = 0;
        std::vector<uint8_t> bitmap;
    };
    std::vector<Face> faces;
    mutable std::unordered_map<uint64_t, Glyph> cache;

    int find_face_and_glyph(uint32_t cp, int &glyph_idx) const {
        glyph_idx = 0;
        for (size_t i = 0; i < faces.size(); ++i) {
            int g = stbtt_FindGlyphIndex(&faces[i].info, int(cp));
            if (g != 0) {
                glyph_idx = g;
                return int(i);
            }
        }
        return faces.empty() ? -1 : 0;
    }

    int codepoint_advance(uint32_t cp, float size) const {
        if (faces.empty())
            return int(std::lround(size * 0.55f));
        int glyph_idx = 0;
        int fi = find_face_and_glyph(cp, glyph_idx);
        const auto &face = faces[size_t(fi)];
        float scale = stbtt_ScaleForPixelHeight(&face.info, size);
        int adv = 0, lsb = 0;
        if (glyph_idx != 0)
            stbtt_GetGlyphHMetrics(&face.info, glyph_idx, &adv, &lsb);
        else
            stbtt_GetCodepointHMetrics(&faces[0].info, int(cp), &adv, &lsb);
        return int(std::lround(adv * scale));
    }
};

Canvas::Canvas(int w, int h, int s, uint32_t *p)
    : width_(std::max(0, w)), height_(std::max(0, h)), stride_(std::max(0, s)),
      pixels_(p), font_(nullptr), clips_(new ClipStack()) {}

Canvas::~Canvas() {
    clear_font();
    delete clips_;
    clips_ = nullptr;
}

Rect Canvas::active_clip() const {
    Rect r{0, 0, width_, height_};
    if (clips_) {
        for (const auto &c : clips_->stack)
            r = intersect_rect(r, c);
    }
    return r;
}

void Canvas::push_clip(Rect clip) {
    if (!clips_)
        clips_ = new ClipStack();
    clips_->stack.push_back(clip);
}

void Canvas::pop_clip() {
    if (clips_ && !clips_->stack.empty())
        clips_->stack.pop_back();
}

void Canvas::blend_pixel(int x, int y, Color c, uint8_t cov) {
    if (!pixels_ || !cov || !c.a)
        return;
    Rect clip = active_clip();
    if (!clip.contains(x, y))
        return;
    auto &px = pixels_[size_t(y) * stride_ + x];
    px = blend_rgba(px, c, cov);
}

void Canvas::clear(Color c) {
    if (!pixels_)
        return;
    uint32_t p = pack_rgba(c);
    for (int y = 0; y < height_; ++y)
        std::fill_n(pixels_ + size_t(y) * stride_, width_, p);
}

void Canvas::fill_rect(int x, int y, int w, int h, Color c) {
    if (!pixels_ || w <= 0 || h <= 0 || !c.a)
        return;
    Rect r = intersect_rect(active_clip(), {x, y, w, h});
    if (r.w <= 0 || r.h <= 0)
        return;
    uint32_t packed = pack_rgba(c);
    for (int yy = r.y; yy < r.y + r.h; ++yy) {
        uint32_t *row = pixels_ + size_t(yy) * stride_;
        if (c.a == 255) {
            std::fill_n(row + r.x, r.w, packed);
        } else {
            for (int xx = r.x; xx < r.x + r.w; ++xx)
                row[xx] = blend_rgba(row[xx], c, 255);
        }
    }
}

void Canvas::gradient_v(int x, int y, int w, int h, Color top, Color bottom) {
    if (!pixels_ || w <= 0 || h <= 0)
        return;
    Rect r = intersect_rect(active_clip(), {x, y, w, h});
    if (r.w <= 0 || r.h <= 0)
        return;
    float denom = float(std::max(1, h - 1));
    for (int yy = r.y; yy < r.y + r.h; ++yy) {
        float t = float(yy - y) / denom;
        Color c{
            uint8_t(std::lround(top.r + (bottom.r - top.r) * t)),
            uint8_t(std::lround(top.g + (bottom.g - top.g) * t)),
            uint8_t(std::lround(top.b + (bottom.b - top.b) * t)),
            uint8_t(std::lround(top.a + (bottom.a - top.a) * t)),
        };
        uint32_t *row = pixels_ + size_t(yy) * stride_;
        if (c.a == 255) {
            std::fill_n(row + r.x, r.w, pack_rgba(c));
        } else {
            for (int xx = r.x; xx < r.x + r.w; ++xx)
                row[xx] = blend_rgba(row[xx], c, 255);
        }
    }
}

void Canvas::outline_rect(int x, int y, int w, int h, Color c, int t) {
    if (w <= 0 || h <= 0 || t <= 0)
        return;
    t = std::min(t, std::min(w, h));
    fill_rect(x, y, w, t, c);
    fill_rect(x, y + h - t, w, t, c);
    fill_rect(x, y + t, t, h - 2 * t, c);
    fill_rect(x + w - t, y + t, t, h - 2 * t, c);
}

void Canvas::rounded_rect(int x, int y, int w, int h, int radius, Color c,
                          bool filled, int t) {
    if (!pixels_ || w <= 0 || h <= 0 || !c.a)
        return;
    int r = std::clamp(radius, 0, std::min(w, h) / 2);
    if (r == 0) {
        if (filled)
            fill_rect(x, y, w, h, c);
        else
            outline_rect(x, y, w, h, c, t);
        return;
    }
    Rect clip = intersect_rect(active_clip(), {x - 1, y - 1, w + 2, h + 2});
    if (clip.w <= 0 || clip.h <= 0)
        return;

    if (filled) {
        // Fast scanline interior fill + SDF anti-aliased corner/edge pixels.
        int inner_x1 = std::max(clip.x, x + r);
        int inner_x2 = std::min(clip.x + clip.w, x + w - r);
        int inner_y1 = std::max(clip.y, y + r);
        int inner_y2 = std::min(clip.y + clip.h, y + h - r);
        uint32_t packed = pack_rgba(c);
        for (int yy = clip.y; yy < clip.y + clip.h; ++yy) {
            uint32_t *row = pixels_ + size_t(yy) * stride_;
            if (yy >= inner_y1 && yy < inner_y2 && c.a == 255 && clip.x >= x &&
                clip.x + clip.w <= x + w) {
                std::fill_n(row + clip.x, clip.w, packed);
                continue;
            }
            for (int xx = clip.x; xx < clip.x + clip.w; ++xx) {
                if (xx >= inner_x1 && xx < inner_x2 && yy >= y && yy < y + h) {
                    row[xx] = (c.a == 255) ? packed : blend_rgba(row[xx], c, 255);
                    continue;
                }
                float d = sd_rounded_box(xx + 0.5f, yy + 0.5f, float(x), float(y),
                                         float(w), float(h), float(r));
                float cov = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (cov > 0.002f) {
                    uint8_t ca = uint8_t(std::lround(cov * 255.0f));
                    row[xx] = (ca == 255 && c.a == 255) ? packed : blend_rgba(row[xx], c, ca);
                }
            }
        }
    } else {
        float thick = float(std::max(1, t));
        float inner_r = std::max(0.0f, float(r) - thick);
        for (int yy = clip.y; yy < clip.y + clip.h; ++yy) {
            uint32_t *row = pixels_ + size_t(yy) * stride_;
            for (int xx = clip.x; xx < clip.x + clip.w; ++xx) {
                if (xx >= x + r && xx < x + w - r && yy >= y + t + 1 && yy < y + h - t - 1)
                    continue;
                float d_outer = sd_rounded_box(xx + 0.5f, yy + 0.5f, float(x), float(y),
                                               float(w), float(h), float(r));
                float d_inner = sd_rounded_box(xx + 0.5f, yy + 0.5f, float(x) + thick,
                                               float(y) + thick, float(w) - 2.0f * thick,
                                               float(h) - 2.0f * thick, inner_r);
                float cov = std::clamp(0.5f - std::max(d_outer, -d_inner), 0.0f, 1.0f);
                if (cov > 0.002f) {
                    uint8_t ca = uint8_t(std::lround(cov * 255.0f));
                    row[xx] = blend_rgba(row[xx], c, ca);
                }
            }
        }
    }
}

void Canvas::shadow_rounded(int x, int y, int w, int h, int radius, uint8_t alpha) {
    if (!alpha)
        return;
    rounded_rect(x + 2, y + 4, w, h, radius, {0, 0, 0, alpha}, true);
}

void Canvas::circle(int cx, int cy, int r, Color c, bool filled, int t) {
    if (!pixels_ || r < 0 || !c.a)
        return;
    Rect clip = intersect_rect(active_clip(), {cx - r - 1, cy - r - 1, r * 2 + 3, r * 2 + 3});
    if (clip.w <= 0 || clip.h <= 0)
        return;
    float rf = float(r);
    float inner_rf = std::max(0.0f, rf - float(std::max(1, t)));
    uint32_t packed = pack_rgba(c);
    for (int yy = clip.y; yy < clip.y + clip.h; ++yy) {
        uint32_t *row = pixels_ + size_t(yy) * stride_;
        float dy = (yy + 0.5f) - (cy + 0.5f);
        for (int xx = clip.x; xx < clip.x + clip.w; ++xx) {
            float dx = (xx + 0.5f) - (cx + 0.5f);
            float dist = std::hypot(dx, dy);
            float cov = filled ? std::clamp(rf + 0.5f - dist, 0.0f, 1.0f)
                               : std::clamp(std::min(rf + 0.5f - dist, dist - inner_rf + 0.5f),
                                            0.0f, 1.0f);
            if (cov > 0.002f) {
                uint8_t ca = uint8_t(std::lround(cov * 255.0f));
                row[xx] = (ca == 255 && c.a == 255) ? packed : blend_rgba(row[xx], c, ca);
            }
        }
    }
}

void Canvas::line(int x0, int y0, int x1, int y1, Color c, int t) {
    if (!pixels_ || !c.a)
        return;
    if (y0 == y1 && t == 1) {
        fill_rect(std::min(x0, x1), y0, std::abs(x1 - x0) + 1, 1, c);
        return;
    }
    if (x0 == x1 && t == 1) {
        fill_rect(x0, std::min(y0, y1), 1, std::abs(y1 - y0) + 1, c);
        return;
    }
    double dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy);
    float half = std::max(1, t) * 0.5f;
    if (len < 1e-4) {
        circle(x0, y0, int(std::ceil(half)), c);
        return;
    }
    int pad = int(std::ceil(half)) + 1;
    Rect clip = intersect_rect(
        active_clip(),
        {std::min(x0, x1) - pad, std::min(y0, y1) - pad,
         std::abs(x1 - x0) + pad * 2, std::abs(y1 - y0) + pad * 2});
    for (int y = clip.y; y < clip.y + clip.h; ++y) {
        uint32_t *row = pixels_ + size_t(y) * stride_;
        for (int x = clip.x; x < clip.x + clip.w; ++x) {
            double u = std::clamp(((x - x0) * dx + (y - y0) * dy) / (len * len), 0.0, 1.0);
            float dist = float(std::hypot(x - (x0 + u * dx), y - (y0 + u * dy)));
            float cov = std::clamp(half + 0.5f - dist, 0.0f, 1.0f);
            if (cov > 0.002f)
                row[x] = blend_rgba(row[x], c, uint8_t(std::lround(cov * 255.0f)));
        }
    }
}

bool Canvas::set_font(const uint8_t *b, size_t n) {
    clear_font();
    return add_font(b, n);
}

bool Canvas::add_font(const uint8_t *b, size_t n) {
    if (!b || n < 12 || n > size_t(std::numeric_limits<int>::max()))
        return false;
    FontState::Face face;
    face.bytes = b;
    face.length = n;
    int offset = stbtt_GetFontOffsetForIndex(b, 0);
    if (offset < 0)
        return false;
    if (!stbtt_InitFont(&face.info, b, offset))
        return false;
    stbtt_GetFontVMetrics(&face.info, &face.ascent, &face.descent, &face.gap);
    if (!font_)
        font_ = new FontState();
    font_->faces.push_back(face);
    font_->cache.clear();
    return true;
}

void Canvas::clear_font() {
    delete font_;
    font_ = nullptr;
}

int Canvas::measure_text(std::string_view s, float size) const {
    if (size <= 0)
        return 0;
    if (!font_ || font_->faces.empty())
        return int(std::lround(s.size() * size * 0.55f));
    int width = 0;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = next_utf8(s, i);
        width += font_->codepoint_advance(cp, size);
    }
    return width;
}

void Canvas::text(int x, int y, std::string_view s, float size, Color c, int maxw, bool ellipsis) {
    if (size <= 0 || !pixels_ || !c.a || s.empty())
        return;
    if (!font_ || font_->faces.empty()) {
        int scale_px = std::max(1, int(std::lround(size / 8.0f)));
        int pen = x;
        int adv = 6 * scale_px;
        for (size_t i = 0; i < s.size();) {
            uint32_t cp = next_utf8(s, i);
            if (maxw >= 0 && pen - x + adv > maxw)
                break;
            if (cp > 32 && cp < 127) {
                fill_rect(pen, y + scale_px, 4 * scale_px, 6 * scale_px,
                          {c.r, c.g, c.b, uint8_t(c.a / 3)});
                outline_rect(pen, y + scale_px, 4 * scale_px, 6 * scale_px, c, 1);
            }
            pen += adv;
        }
        return;
    }
    const auto &primary = font_->faces[0];
    float primary_scale = stbtt_ScaleForPixelHeight(&primary.info, size);
    int baseline = y + int(std::lround(primary.ascent * primary_scale));

    std::vector<uint32_t> cps;
    cps.reserve(s.size());
    for (size_t i = 0; i < s.size();)
        cps.push_back(next_utf8(s, i));

    if (maxw >= 0) {
        int total = 0;
        for (auto cp : cps)
            total += font_->codepoint_advance(cp, size);
        if (total > maxw) {
            int reserve = ellipsis ? font_->codepoint_advance(0x2026u, size) : 0;
            int used = 0;
            size_t n = 0;
            while (n < cps.size() && used + font_->codepoint_advance(cps[n], size) + reserve <= maxw) {
                used += font_->codepoint_advance(cps[n], size);
                ++n;
            }
            cps.resize(n);
            if (ellipsis && reserve <= maxw)
                cps.push_back(0x2026u);
        }
    }

    Rect clip = active_clip();
    int pen = x;
    int sz = std::clamp(int(std::lround(size * 16.0f)), 1, 65535);
    for (auto cp : cps) {
        int glyph_idx = 0;
        int fi = font_->find_face_and_glyph(cp, glyph_idx);
        uint64_t key = (uint64_t(fi & 15) << 52) | (uint64_t(sz) << 32) | cp;
        auto it = font_->cache.find(key);
        if (it == font_->cache.end()) {
            const auto &face = font_->faces[size_t(fi)];
            float scale = stbtt_ScaleForPixelHeight(&face.info, size);
            FontState::Glyph g;
            int adv = 0, lsb = 0;
            int target_glyph = glyph_idx ? glyph_idx : 0;
            stbtt_GetGlyphHMetrics(&face.info, target_glyph, &adv, &lsb);
            g.adv = int(std::lround(adv * scale));
            unsigned char *bm = stbtt_GetGlyphBitmap(&face.info, scale, scale, target_glyph,
                                                     &g.w, &g.h, &g.x, &g.y);
            if (bm && g.w > 0 && g.h > 0) {
                g.bitmap.assign(bm, bm + size_t(g.w) * g.h);
                STBTT_free(bm, nullptr);
            } else if (bm) {
                STBTT_free(bm, nullptr);
            }
            if (font_->cache.size() >= 4096)
                font_->cache.clear();
            it = font_->cache.emplace(key, std::move(g)).first;
        }
        const auto &g = it->second;
        for (int gy = 0; gy < g.h; ++gy) {
            int py = baseline + g.y + gy;
            if (py < clip.y || py >= clip.y + clip.h)
                continue;
            uint32_t *row = pixels_ + size_t(py) * stride_;
            for (int gx = 0; gx < g.w; ++gx) {
                int px = pen + g.x + gx;
                if (px >= clip.x && px < clip.x + clip.w) {
                    uint8_t a = g.bitmap[size_t(gy) * g.w + gx];
                    if (a)
                        row[px] = blend_rgba(row[px], c, a);
                }
            }
        }
        pen += g.adv;
    }
}

void Canvas::text_centered(Rect box, std::string_view utf8, float size, Color color,
                           bool ellipsis) {
    if (box.w <= 0 || box.h <= 0 || utf8.empty())
        return;
    int tw = measure_text(utf8, size);
    int tx = tw <= box.w ? box.x + (box.w - tw) / 2 : box.x + 4;
    int maxw = tw <= box.w ? -1 : box.w - 8;
    int ty = box.y + int(std::lround((box.h - size * 1.15f) * 0.5f));
    text(tx, ty, utf8, size, color, maxw, ellipsis);
}

void Canvas::text_right(int x_right, int y, std::string_view utf8, float size, Color color,
                        int max_width, bool ellipsis) {
    if (utf8.empty())
        return;
    int tw = measure_text(utf8, size);
    int use_w = (max_width >= 0 && tw > max_width) ? max_width : tw;
    text(x_right - use_w, y, utf8, size, color, max_width, ellipsis);
}

int Canvas::text_wrapped(int x, int y, int max_width, int line_height, int max_lines,
                         std::string_view utf8, float size, Color color) {
    if (max_width <= 0 || max_lines <= 0 || utf8.empty())
        return 0;
    std::vector<std::string_view> lines;
    size_t pos = 0;
    while (pos < utf8.size() && int(lines.size()) < max_lines) {
        size_t line_start = pos;
        size_t last_break = std::string_view::npos;
        size_t last_good_end = pos;
        int acc_w = 0;
        while (pos < utf8.size()) {
            if (utf8[pos] == '\n') {
                last_good_end = pos;
                ++pos;
                break;
            }
            size_t prev = pos;
            uint32_t cp = next_utf8(utf8, pos);
            int w = font_ && !font_->faces.empty() ? font_->codepoint_advance(cp, size)
                                                   : int(std::lround(size * 0.55f));
            if (acc_w + w > max_width && prev > line_start) {
                if (last_break != std::string_view::npos && last_break > line_start) {
                    last_good_end = last_break;
                    pos = last_break + (utf8[last_break] == ' ' ? 1 : 0);
                } else {
                    last_good_end = prev;
                    pos = prev;
                }
                break;
            }
            acc_w += w;
            last_good_end = pos;
            if (cp == ' ' || cp >= 0x2e80)
                last_break = pos;
        }
        lines.push_back(utf8.substr(line_start, last_good_end - line_start));
        while (pos < utf8.size() && utf8[pos] == ' ')
            ++pos;
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        bool is_last = (int(i) + 1 == max_lines && pos < utf8.size());
        text(x, y + int(i) * line_height, lines[i], size, color, max_width, is_last);
    }
    return int(lines.size());
}

} // namespace sc::ui
