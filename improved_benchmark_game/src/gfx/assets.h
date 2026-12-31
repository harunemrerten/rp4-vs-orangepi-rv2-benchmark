#pragma once
#include "gfx/canvas.h"
#include "gfx/font.h"
#include <array>
#include <string>

constexpr int TILE = 48;                                         // 16 px pikselart x3

// sprites.png icindeki sira (tools/assetleri_uret.py: sprites())
enum SpriteId { SprPlayer, SprChaser, SprAmbusher, SprFlanker, SprShy, SprShooter, SprPotion, SprGemA, SprGemB, SprGemC, SprBat, SprCount };
// fx.png icindeki sira (pixel_fx())
enum FxId { FxFire = 0, FxBoom = 4, FxIce = 10, FxGoo = 14, FxHeart = 16, FxHeartEmpty = 17, FxIcon = 18, FxCount = 22 };

struct SpriteSet { Image normal, flipped, hurt, hurtFlipped, frozen, frozenFlipped; };

struct Assets {
    std::string dir;
    std::array<SpriteSet, SprCount> sprites;
    std::array<Image, FxCount> fx;
    Image shadow, iceNova;
    Image panel, panelDark, button, buttonGrey, buttonRed, border, banner;
    Font small, medium, large;
    void load(const std::string& assetDir);
};
