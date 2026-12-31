// Dusmanlar Pac-Man'deki gibi kareden kareye yurur. Bir kareye adim atmadan once o kareyi AYIRIR;
// ayrilmis kareye baska kimse giremez -> hicbir zaman ust uste gelmezler.
//
//   Chaser   (tepegoz) : dogrudan oyuncuya gelir
//   Ambusher (orumcek) : oyuncunun 4 kare ONUNE gider, yolunu keser
//   Flanker  (fare)    : tepegozun simetrigine gecip iki yandan sikistirir
//   Shy      (hayalet) : uzaktan kovalar, yaklasinca kosesine kacar
//   Shooter  (balcik)  : gorus hatti bulup uzaktan ates eder, yaklasilirsa geri cekilir
// Kovalayan turler 20 sn'de bir 4 sn dagilip koselerine doner (Pac-Man'deki "scatter").
#include "game/game.h"
#include <algorithm>
#include <cmath>

struct MindInfo { int hp; float speed; int score; };             // hiz: kare/sn
static constexpr MindInfo INFO[] = {{3, 2.7f, 100}, {2, 2.9f, 120}, {2, 3.0f, 120}, {1, 3.4f, 80}, {2, 2.0f, 150}};
static constexpr float SAFE = 45;                                // oyuncuya bundan fazla sokulacak adim atilmaz
static float center(int t) { return float(t * TILE + TILE / 2); }

void Game::spawnEnemy() {
    w_.distances(p_.tileX(), p_.tileY(), dist_);
    for (int tries = 0; tries < 40; ++tries) {
        const int x = rng_.range(1, w_.w - 2), y = rng_.range(1, w_.h - 2), d = dist_[size_t(y * w_.w + x)];
        if (w_.solid(x, y) || occ(x, y) || d < 9 || d > 26) continue;
        Enemy e;
        e.id = nextId_++;
        e.mind = Mind((e.id - 1) % int(Mind::Count));
        e.hp = INFO[int(e.mind)].hp;
        e.tx = e.nx = x; e.ty = e.ny = y;
        e.x = center(x); e.y = center(y);
        e.cooldown = rng_.range(.5f, 1.5f);
        occ(x, y) = e.id;
        enemies_.push_back(e);
        effects_.push_back({e.x, e.y, 0, .5f, 4});
        return;
    }
}

bool Game::pathClear(const Enemy& e, int x, int y) const {       // yol boyunca oyuncuya degecek mi?
    const float ax = e.x, ay = e.y, bx = center(x), by = center(y);
    const float vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    const float t = l2 > 0 ? std::clamp(((p_.x - ax) * vx + (p_.y - ay) * vy) / l2, 0.f, 1.f) : 0;
    const float d = std::hypot(ax + vx * t - p_.x, ay + vy * t - p_.y);
    return d >= SAFE || std::hypot(bx - p_.x, by - p_.y) > std::hypot(ax - p_.x, ay - p_.y);
}

bool Game::stepTo(Enemy& e, int x, int y) {
    if (w_.solid(x, y) || occ(x, y) || !pathClear(e, x, y)) return false;
    occ(x, y) = e.id;                                            // hedef kareyi ayir; eskisi varinca birakilir
    e.nx = x; e.ny = y; e.t = 0; e.moving = true;
    if (x != e.tx) e.flip = x < e.tx;
    return true;
}

void Game::think(Enemy& e) {
    const int px = p_.tileX(), py = p_.tileY(), here = e.ty * w_.w + e.tx;
    const int homeX = e.id & 1 ? 3 : w_.w - 4, homeY = e.id & 2 ? 3 : w_.h - 4;
    if (playerDistTile_ != py * w_.w + px) { playerDistTile_ = py * w_.w + px; w_.distances(px, py, playerDist_); }
    const int toPlayer = playerDist_[size_t(here)];
    const bool scatter = std::fmod(time_ + float(e.id % 5), 24.f) > 20.f;

    int gx = px, gy = py;
    bool flee = false;
    switch (e.mind) {
        case Mind::Ambusher: gx = px + int(std::lround(p_.fx * 4)); gy = py + int(std::lround(p_.fy * 4)); if (toPlayer <= 4) { gx = px; gy = py; } break;
        case Mind::Flanker: {
            const Enemy* c = nullptr;                            // en yakin tepegoz
            for (const auto& o : enemies_) if (o.mind == Mind::Chaser && (!c || std::hypot(o.x - e.x, o.y - e.y) < std::hypot(c->x - e.x, c->y - e.y))) c = &o;
            if (c && toPlayer > 3) { gx = 2 * px - c->tx; gy = 2 * py - c->ty; }
            break;
        }
        case Mind::Shy: if (toPlayer < 6 && e.cooldown > 0) { gx = homeX; gy = homeY; } break;   // saldirdiktan sonra kacar
        case Mind::Shooter: {
            const bool see = toPlayer < 12 && w_.lineOfSight(e.tx, e.ty, px, py);
            if (see && toPlayer >= 3 && toPlayer <= 7) { e.wait = .25f; e.flip = p_.x < e.x; return; }
            flee = toPlayer < 3;
            break;
        }
        default: break;
    }
    if (scatter && !flee && e.mind != Mind::Shooter && toPlayer > 3) { gx = homeX; gy = homeY; }

    const std::vector<int>* field = &playerDist_;
    if (gx != px || gy != py) { w_.nearestFree(gx, gy); w_.distances(gx, gy, dist_); field = &dist_; }

    struct Opt { int x, y, cost; };
    Opt o[4] = {{e.tx + 1, e.ty, 0}, {e.tx - 1, e.ty, 0}, {e.tx, e.ty + 1, 0}, {e.tx, e.ty - 1, 0}};
    for (auto& k : o) {
        const int d = w_.solid(k.x, k.y) ? World::BIG : (*field)[size_t(k.y * w_.w + k.x)];
        k.cost = d >= World::BIG ? World::BIG : flee ? -d : d;
    }
    const int first = rng_.range(0, 3);                          // esit yollarda hep ayni yone gitmesin
    std::rotate(std::begin(o), std::begin(o) + first, std::end(o));
    std::stable_sort(std::begin(o), std::end(o), [](const Opt& a, const Opt& b) { return a.cost < b.cost; });
    const int cur = flee ? -(*field)[size_t(here)] : (*field)[size_t(here)];
    for (const auto& k : o) {
        if (k.cost >= World::BIG) break;
        // Hedefe yaklastirmayan adimi yalnizca onu tikaliysa ve arada bir dener (kalabaligin etrafindan dolanma)
        if (k.cost > cur && (toPlayer <= 2 || rng_.unit() > .35f)) break;
        if (stepTo(e, k.x, k.y)) return;
    }
    e.wait = rng_.range(.08f, .2f);
}

void Game::updateEnemies(float dt) {
    spawnTimer_ -= dt;
    if (int(enemies_.size()) < wantEnemies_ && spawnTimer_ <= 0) { spawnTimer_ = .35f; spawnEnemy(); }

    for (auto& e : enemies_) {
        e.hurt = std::max(0.f, e.hurt - dt);
        e.cooldown = std::max(0.f, e.cooldown - dt);
        e.lunge = std::max(0.f, e.lunge - dt);
        if (e.spawn > 0) { e.spawn -= dt; continue; }
        if (e.frozen > 0) { e.frozen -= dt; continue; }
        const float d = std::hypot(p_.x - e.x, p_.y - e.y);
        const bool alive = p_.dead <= 0;

        if (e.windup > 0) {                                      // saldiri oncesi "!" uyarisi: oyuncu kacabilsin
            e.windup -= dt;
            if (e.windup > 0) continue;
            if (e.mind == Mind::Shooter) {
                const float n = std::max(d, 1.f);
                shots_.push_back({e.x, e.y, (p_.x - e.x) / n * 210, (p_.y - e.y) / n * 210, 2.4f, false});
                audio_.play(Sfx::Goo, .8f, pan(e.x));
                e.cooldown = 1.7f;
            } else {
                e.lunge = .22f;
                e.cooldown = 1.2f;
                if (d < 80 && alive) hurtPlayer(e.x, e.y);
            }
            continue;
        }
        if (e.moving) {
            e.anim += dt * 9;
            e.t += dt * INFO[int(e.mind)].speed;
            if (e.t >= 1) {
                occ(e.tx, e.ty) = 0;
                e.tx = e.nx; e.ty = e.ny; e.t = 0; e.moving = false;
            }
            e.x = center(e.tx) + float((e.nx - e.tx) * TILE) * e.t;
            e.y = center(e.ty) + float((e.ny - e.ty) * TILE) * e.t;
            if (e.moving) continue;
        }
        if (alive && e.cooldown <= 0) {
            const bool melee = e.mind != Mind::Shooter && d < 74;
            const bool shoot = e.mind == Mind::Shooter && d < 360 && w_.lineOfSight(e.tx, e.ty, p_.tileX(), p_.tileY());
            if (melee || shoot) { e.windup = shoot ? .45f : .34f; e.flip = p_.x < e.x; continue; }
        }
        if ((e.wait -= dt) > 0) continue;
        think(e);
    }
}

void Game::damageEnemy(Enemy& e, int dmg) {
    if (e.hp <= 0) return;
    e.hp -= dmg;
    e.hurt = .14f;
    if (e.hp > 0) { audio_.play(Sfx::Hit, .7f, pan(e.x)); return; }
    ++kills; ++combo;
    comboTimer_ = 3;
    const int pts = INFO[int(e.mind)].score * std::min(combo, 5);
    score += pts;
    texts_.push_back({e.x, e.y - 20, 0, "+" + std::to_string(pts), combo > 2 ? rgb(255, 170, 60) : rgb(255, 240, 180)});
    effects_.push_back({e.x, e.y, 0, .38f, 0});
    burst(e.x, e.y, 12, rgb(255, 180, 80), 170);
    audio_.play(Sfx::Explode, .8f, pan(e.x));
    const float r = rng_.unit();
    pickups_.push_back({e.x, e.y, r < .10f ? SprPotion : r < .45f ? SprGemA : r < .8f ? SprGemB : SprGemC, 12, rng_.unit() * 6});
}
