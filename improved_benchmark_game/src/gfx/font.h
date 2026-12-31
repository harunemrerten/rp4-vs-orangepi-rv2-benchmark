#pragma once
#include "gfx/canvas.h"
#include <map>
#include <string>

// Onceden atlasa pisirilmis font (tools/assetleri_uret.py) -> cihazda SDL2_ttf gerekmez.
class Font {
public:
    enum Align { Left, Center, Right };
    void load(const std::string& base);           // base + ".png" / ".txt"
    int lineHeight() const { return line_; }
    int width(const std::string& utf8) const;
    void draw(Canvas& c, const std::string& utf8, int x, int y, uint32_t color, Align a = Left, bool shadow = true) const;

private:
    struct Glyph { int x, y, w, h, ox, oy, adv; };
    const Glyph& glyph(uint32_t cp) const;
    Image atlas_;
    std::map<uint32_t, Glyph> glyphs_;
    int line_ = 0;
};
