#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Yazilim rasterizer. Pikseller premultiplied ARGB8888 (DRM_FORMAT_XRGB8888 ile ayni dizilim).
// Iki kartta da tamamen ayni C++ kodu calisir; GPU suruculerinin olgunluk farki sonuca karismaz.
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    Image() = default;
    Image(int w_, int h_) : w(w_), h(h_), px(size_t(w_) * size_t(h_)) {}
    uint32_t* row(int y) { return px.data() + size_t(y) * size_t(w); }
    const uint32_t* row(int y) const { return px.data() + size_t(y) * size_t(w); }

    static Image load(const std::string& path);   // bulunamazsa istisna atar
    Image crop(int x, int y, int cw, int ch) const;
    Image scaled(int k) const;                    // tam sayi kat, en yakin komsu
    Image resized(int nw, int nh) const;          // en yakin komsu
    Image flippedX() const;
    Image tinted(uint32_t rgb, int amount) const; // amount 0..256: renge dogru karistir
};

struct Rect { int x, y, w, h; };

constexpr uint32_t rgb(int r, int g, int b) { return 0xFF000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b); }
constexpr uint32_t rgba(int r, int g, int b, int a) {
    return uint32_t(a) << 24 | uint32_t(r * a / 255) << 16 | uint32_t(g * a / 255) << 8 | uint32_t(b * a / 255);
}

class Canvas {
public:
    Canvas(int w, int h) : img_(w, h) {}
    int w() const { return img_.w; }
    int h() const { return img_.h; }
    const Image& image() const { return img_; }
    uint32_t* row(int y) { return img_.row(y); }

    void clear(uint32_t c);
    void fill(int x, int y, int w, int h, uint32_t premul);
    void frame(int x, int y, int w, int h, int t, uint32_t premul);
    void copy(const Image& s, Rect src, int x, int y);             // opak
    void blend(const Image& s, Rect src, int x, int y);            // alfa karisim
    void blend(const Image& s, int x, int y) { blend(s, {0, 0, s.w, s.h}, x, y); }
    void blendAlpha(const Image& s, int x, int y, int alpha);      // 0..255 genel saydamlik
    void add(const Image& s, int x, int y);                        // toplamali (isik) karisim
    void mask(const Image& s, Rect src, int x, int y, uint32_t premul);   // s'nin alfasini renkle boya
    void nineSlice(const Image& s, int border, int x, int y, int w, int h);

    // Grafik testinin is olcusu
    uint64_t pixels = 0, sprites = 0;

private:
    bool clip(Rect& src, int& x, int& y) const;
    Image img_;
};
