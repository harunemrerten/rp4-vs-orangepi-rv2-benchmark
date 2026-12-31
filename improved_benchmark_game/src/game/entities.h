#pragma once
#include "core/rng.h"
#include "gfx/assets.h"
#include <vector>

// Pac-Man'deki hayaletler gibi her tur farkli dusunur (bkz. enemy_ai.cpp)
enum class Mind { Chaser, Ambusher, Flanker, Shy, Shooter, Count };

struct Enemy {
    int id = 0;
    Mind mind = Mind::Chaser;
    int hp = 1;
    int tx = 0, ty = 0, nx = 0, ny = 0;                          // bulundugu ve gitmekte oldugu kare
    float t = 0;                                                 // kareler arasi ilerleme 0..1
    bool moving = false;
    float x = 0, y = 0;                                          // dunya pikseli (merkez)
    float frozen = 0, hurt = 0, windup = 0, lunge = 0, cooldown = 0, spawn = 0.5f, wait = 0, anim = 0;
    bool flip = false;
    SpriteId sprite() const { return SpriteId(SprChaser + int(mind)); }
};

struct Player {
    float x = 0, y = 0;
    float fx = 0, fy = 1;                                        // baktigi yon (birim vektor)
    bool moving = false, flip = false;
    int hp = MAX_HP;
    float invuln = 0, hurt = 0, dead = 0, anim = 0;
    float cd[4]{};                                               // ates, buz, isinlanma, cember
    static constexpr int MAX_HP = 5;
    static constexpr float CD[4] = {0.30f, 6.f, 2.5f, 9.f};
    int tileX() const { return int(x) / TILE; }
    int tileY() const { return int(y) / TILE; }
};

struct Shot { float x, y, vx, vy, life; bool friendly; };
struct Pickup { float x, y; SpriteId kind; float life, phase; };
struct Effect { float x, y, t, dur; int kind; };                 // 0 patlama, 1 kucuk patlama, 2 buz halkasi, 3 isinlanma izi, 4 belirme
struct Spark { float x, y, vx, vy, life; uint32_t color; int size; };
struct FloatText { float x, y, t; std::string text; uint32_t color; };
