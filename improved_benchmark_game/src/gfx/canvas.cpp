#include "gfx/canvas.h"
#include <SDL_image.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

// ---------------------------------------------------------------- piksel islemleri
static inline uint32_t scale(uint32_t c, uint32_t a) {             // c * a / 255
    uint32_t rb = (c & 0xFF00FFu) * a;
    rb = ((rb + 0x800080u + ((rb >> 8) & 0xFF00FFu)) >> 8) & 0xFF00FFu;
    uint32_t ag = ((c >> 8) & 0xFF00FFu) * a;
    ag = (ag + 0x800080u + ((ag >> 8) & 0xFF00FFu)) & 0xFF00FF00u;
    return rb | ag;
}
static inline uint32_t over(uint32_t s, uint32_t d) { return s + scale(d, 255u - (s >> 24)); }
static inline uint32_t addSat(uint32_t a, uint32_t b) {            // 4 kanal doyumlu toplama (SWAR)
    uint32_t s = (a & 0x7F7F7F7Fu) + (b & 0x7F7F7F7Fu);
    const uint32_t ov = ((a & b) | ((a | b) & s)) & 0x80808080u;
    s ^= (a ^ b) & 0x80808080u;
    return s | ((ov << 1) - (ov >> 7));
}

// ---------------------------------------------------------------- Image
Image Image::load(const std::string& path) {
    SDL_Surface* raw = IMG_Load(path.c_str());
    if (!raw) throw std::runtime_error("Gorsel acilamadi: " + path + " (" + IMG_GetError() + ")");
    SDL_Surface* s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(raw);
    if (!s) throw std::runtime_error("Gorsel donusturulemedi: " + path);
    Image im(s->w, s->h);
    for (int y = 0; y < s->h; ++y) {
        const auto* src = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(s->pixels) + y * s->pitch);
        for (int x = 0; x < s->w; ++x) {
            const uint32_t a = src[x] >> 24;
            im.row(y)[x] = (scale(src[x], a) & 0xFFFFFFu) | a << 24;
        }
    }
    SDL_FreeSurface(s);
    return im;
}

Image Image::crop(int x, int y, int cw, int ch) const {
    Image o(cw, ch);
    for (int j = 0; j < ch; ++j) std::copy_n(row(y + j) + x, cw, o.row(j));
    return o;
}

Image Image::resized(int nw, int nh) const {
    Image o(nw, nh);
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x) o.row(y)[x] = row(y * h / nh)[x * w / nw];
    return o;
}
Image Image::scaled(int k) const { return resized(w * k, h * k); }

Image Image::flippedX() const {
    Image o = *this;
    for (int y = 0; y < h; ++y) std::reverse(o.row(y), o.row(y) + w);
    return o;
}

Image Image::tinted(uint32_t c, int amount) const {
    Image o = *this;
    for (auto& p : o.px) {
        const uint32_t a = p >> 24;
        const uint32_t full = (scale(c, a) & 0xFFFFFFu) | a << 24;
        uint32_t r = 0;
        for (int sh = 0; sh < 32; sh += 8)
            r |= (((p >> sh & 255u) * uint32_t(256 - amount) + (full >> sh & 255u) * uint32_t(amount)) >> 8) << sh;
        p = r;
    }
    return o;
}

// ---------------------------------------------------------------- Canvas
bool Canvas::clip(Rect& s, int& x, int& y) const {
    if (x < 0) { s.x -= x; s.w += x; x = 0; }
    if (y < 0) { s.y -= y; s.h += y; y = 0; }
    s.w = std::min(s.w, w() - x);
    s.h = std::min(s.h, h() - y);
    return s.w > 0 && s.h > 0;
}

void Canvas::clear(uint32_t c) { std::fill(img_.px.begin(), img_.px.end(), c); }

void Canvas::fill(int x, int y, int fw, int fh, uint32_t c) {
    Rect r{0, 0, fw, fh};
    if (!clip(r, x, y)) return;
    const uint32_t ia = 255u - (c >> 24);
    for (int j = 0; j < r.h; ++j) {
        uint32_t* d = row(y + j) + x;
        if (ia == 0) std::fill_n(d, r.w, c);
        else for (int i = 0; i < r.w; ++i) d[i] = c + scale(d[i], ia);
    }
}

void Canvas::frame(int x, int y, int fw, int fh, int t, uint32_t c) {
    fill(x, y, fw, t, c); fill(x, y + fh - t, fw, t, c);
    fill(x, y + t, t, fh - 2 * t, c); fill(x + fw - t, y + t, t, fh - 2 * t, c);
}

void Canvas::copy(const Image& s, Rect r, int x, int y) {
    if (!clip(r, x, y)) return;
    for (int j = 0; j < r.h; ++j) memcpy(row(y + j) + x, s.row(r.y + j) + r.x, size_t(r.w) * 4);
    pixels += uint64_t(r.w) * uint64_t(r.h); ++sprites;
}

void Canvas::blend(const Image& s, Rect r, int x, int y) {
    if (!clip(r, x, y)) return;
    for (int j = 0; j < r.h; ++j) {
        const uint32_t* a = s.row(r.y + j) + r.x;
        uint32_t* d = row(y + j) + x;
        for (int i = 0; i < r.w; ++i) d[i] = over(a[i], d[i]);
    }
    pixels += uint64_t(r.w) * uint64_t(r.h); ++sprites;
}

void Canvas::blendAlpha(const Image& s, int x, int y, int alpha) {
    if (alpha <= 0) return;
    Rect r{0, 0, s.w, s.h};
    if (!clip(r, x, y)) return;
    const uint32_t al = uint32_t(std::min(alpha, 255));
    for (int j = 0; j < r.h; ++j) {
        const uint32_t* a = s.row(r.y + j) + r.x;
        uint32_t* d = row(y + j) + x;
        for (int i = 0; i < r.w; ++i) d[i] = over(scale(a[i], al), d[i]);
    }
    pixels += uint64_t(r.w) * uint64_t(r.h); ++sprites;
}

void Canvas::add(const Image& s, int x, int y) {
    Rect r{0, 0, s.w, s.h};
    if (!clip(r, x, y)) return;
    for (int j = 0; j < r.h; ++j) {
        const uint32_t* a = s.row(r.y + j) + r.x;
        uint32_t* d = row(y + j) + x;
        for (int i = 0; i < r.w; ++i) d[i] = addSat(a[i], d[i]);
    }
    pixels += uint64_t(r.w) * uint64_t(r.h); ++sprites;
}

void Canvas::mask(const Image& s, Rect r, int x, int y, uint32_t c) {
    if (!clip(r, x, y)) return;
    for (int j = 0; j < r.h; ++j) {
        const uint32_t* a = s.row(r.y + j) + r.x;
        uint32_t* d = row(y + j) + x;
        for (int i = 0; i < r.w; ++i)
            if (a[i]) d[i] = over(scale(c, a[i] >> 24), d[i]);
    }
}

void Canvas::nineSlice(const Image& s, int b, int x, int y, int w, int h) {
    auto part = [&](int sx, int sy, int sw, int sh, int dx, int dy, int dw, int dh) {
        for (int oy = 0; oy < dh; oy += sh)
            for (int ox = 0; ox < dw; ox += sw)
                blend(s, {sx, sy, std::min(sw, dw - ox), std::min(sh, dh - oy)}, dx + ox, dy + oy);
    };
    const int mw = s.w - 2 * b, mh = s.h - 2 * b, iw = w - 2 * b, ih = h - 2 * b;
    part(0, 0, b, b, x, y, b, b);                 part(b, 0, mw, b, x + b, y, iw, b);                 part(s.w - b, 0, b, b, x + w - b, y, b, b);
    part(0, b, b, mh, x, y + b, b, ih);           part(b, b, mw, mh, x + b, y + b, iw, ih);           part(s.w - b, b, b, mh, x + w - b, y + b, b, ih);
    part(0, s.h - b, b, b, x, y + h - b, b, b);   part(b, s.h - b, mw, b, x + b, y + h - b, iw, b);   part(s.w - b, s.h - b, b, b, x + w - b, y + h - b, b, b);
}
