#include "gfx/font.h"
#include <fstream>
#include <stdexcept>

static uint32_t nextCp(const std::string& s, size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i++]);
    if (c < 0x80) return c;
    const int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t cp = c & (0x3Fu >> extra);
    for (int k = 0; k < extra && i < s.size(); ++k) cp = cp << 6 | (static_cast<unsigned char>(s[i++]) & 0x3Fu);
    return cp;
}

void Font::load(const std::string& base) {
    atlas_ = Image::load(base + ".png");
    std::ifstream f(base + ".txt");
    int n = 0;
    if (!(f >> line_ >> n)) throw std::runtime_error("Font bilgisi okunamadi: " + base);
    for (uint32_t cp; n-- > 0 && f >> cp;) {
        Glyph g{};
        f >> g.x >> g.y >> g.w >> g.h >> g.ox >> g.oy >> g.adv;
        glyphs_[cp] = g;
    }
}

const Font::Glyph& Font::glyph(uint32_t cp) const {
    const auto it = glyphs_.find(cp);
    return it != glyphs_.end() ? it->second : glyphs_.at('?');
}

int Font::width(const std::string& s) const {
    int w = 0;
    for (size_t i = 0; i < s.size();) w += glyph(nextCp(s, i)).adv;
    return w;
}

void Font::draw(Canvas& c, const std::string& s, int x, int y, uint32_t color, Align a, bool shadow) const {
    if (a != Left) x -= a == Center ? width(s) / 2 : width(s);
    for (size_t i = 0; i < s.size();) {
        const Glyph& g = glyph(nextCp(s, i));
        const Rect r{g.x, g.y, g.w, g.h};
        if (shadow) c.mask(atlas_, r, x + g.ox + 1 + line_ / 30, y + g.oy + 1 + line_ / 30, rgba(20, 12, 24, 190));
        c.mask(atlas_, r, x + g.ox, y + g.oy, color);
        x += g.adv;
    }
}
