#include "gfx/assets.h"
#include <cmath>

void Assets::load(const std::string& d) {
    dir = d;
    const Image sheet = Image::load(d + "/sprites.png"), f = Image::load(d + "/fx.png");
    for (int i = 0; i < SprCount; ++i) {
        SpriteSet& s = sprites[size_t(i)];
        s.normal = sheet.crop(i * 16, 0, 16, 16).scaled(i >= SprPotion && i <= SprGemC ? 2 : 3);
        s.flipped = s.normal.flippedX();
        s.hurt = s.normal.tinted(rgb(255, 255, 255), 190);
        s.hurtFlipped = s.hurt.flippedX();
        s.frozen = s.normal.tinted(rgb(110, 200, 255), 140);
        s.frozenFlipped = s.frozen.flippedX();
    }
    for (int i = 0; i < FxCount; ++i)
        fx[size_t(i)] = f.crop(i * 16, 0, 16, 16).scaled(i >= FxBoom && i < FxIce ? 5 : i == FxHeart || i == FxHeartEmpty ? 2 : i >= FxIcon ? 3 : i >= FxGoo ? 2 : 3);

    shadow = Image(36, 14);
    for (int y = 0; y < 14; ++y)
        for (int x = 0; x < 36; ++x) {
            const float dx = (float(x) - 17.5f) / 18, dy = (float(y) - 6.5f) / 7;
            shadow.row(y)[x] = dx * dx + dy * dy < 1 ? rgba(20, 10, 30, 80) : 0;
        }
    iceNova = Image(320, 320);
    for (int y = 0; y < 320; ++y)
        for (int x = 0; x < 320; ++x) {
            const float r = std::hypot(float(x / 3 * 3) - 159, float(y / 3 * 3) - 159) / 160;
            if (r < 1) iceNova.row(y)[x] = rgba(150, 225, 255, int(r > .9f ? 200 : 20 + 110 * r * r));
        }
    auto ui = [&](const char* n) { return Image::load(d + "/ui/" + n + ".png"); };
    panel = ui("panel_brown"); panelDark = ui("panel_brown_dark"); button = ui("button_brown");
    buttonGrey = ui("button_grey"); buttonRed = ui("button_red"); border = ui("panel_border_brown"); banner = ui("banner_hanging");
    small.load(d + "/ui/font16"); medium.load(d + "/ui/font22"); large.load(d + "/ui/font40");
}
