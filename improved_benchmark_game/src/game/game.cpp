#include "game/game.h"
#include <algorithm>
#include <cmath>

Game::Game(const Assets& a, Audio& au, const World& w, uint64_t seed) : a_(a), audio_(au), w_(w), rng_(seed), fxRng_(seed + 99) {
    occ_.assign(size_t(w.w * w.h), 0);
    p_.x = float(w.startX * TILE + TILE / 2);
    p_.y = float(w.startY * TILE + TILE / 2);
    p_.invuln = 2;
    camX_ = std::clamp(p_.x - 512, 0.f, float(w.w * TILE - 1024));
    camY_ = std::clamp(p_.y - 300, 0.f, float(w.h * TILE - 600));
}

void Game::update(float dt, const PadState& pad, const std::array<bool, size_t(Btn::Count)>& pressed) {
    const int steps = std::clamp(int(std::ceil(dt / .02f)), 1, 12);   // dusuk FPS'te de oyun ayni hizda ve carpismalar saglam
    const float h = dt / float(steps);
    static const std::array<bool, size_t(Btn::Count)> none{};
    for (int i = 0; i < steps; ++i) {
        time_ += h;
        if ((comboTimer_ -= h) <= 0) combo = 0;
        updatePlayer(h, pad, i ? none : pressed);
        updateEnemies(h);
        updateShots(h);
        updateEffects(h);
    }
    // Kamera: yumusak takip + bakilan yone hafif onden bakma
    const float tx = std::clamp(p_.x + p_.fx * 46 - 512, 0.f, float(w_.w * TILE - 1024));
    const float ty = std::clamp(p_.y + p_.fy * 34 - 300, 0.f, float(w_.h * TILE - 600));
    const float k = 1 - std::exp(-dt * 5.5f);
    camX_ += (tx - camX_) * k;
    camY_ += (ty - camY_) * k;
}

void Game::updateShots(float dt) {
    for (auto& s : shots_) {
        s.x += s.vx * dt; s.y += s.vy * dt; s.life -= dt;
        if (w_.solid(int(s.x) / TILE, int(s.y + 8) / TILE)) {
            s.life = 0;
            effects_.push_back({s.x, s.y, 0, .22f, 1});
            continue;
        }
        if (s.friendly) {
            if (fxRng_.unit() < dt * 45) sparks_.push_back({s.x, s.y, fxRng_.range(-20.f, 20.f), fxRng_.range(-40.f, 0.f), .35f, rgb(255, 150, 50), 3});
            for (auto& e : enemies_)
                if (e.hp > 0 && e.spawn <= 0 && std::hypot(e.x - s.x, e.y - s.y) < 27) {
                    damageEnemy(e, 1);
                    effects_.push_back({s.x, s.y, 0, .22f, 1});
                    s.life = 0;
                    break;
                }
        } else if (p_.dead <= 0 && std::hypot(p_.x - s.x, p_.y - s.y) < 22) {
            hurtPlayer(s.x, s.y);
            s.life = 0;
        }
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& s) { return s.life <= 0; }), shots_.end());
    for (auto& e : enemies_)
        if (e.hp <= 0) { occ(e.tx, e.ty) = 0; if (e.moving) occ(e.nx, e.ny) = 0; }
    enemies_.erase(std::remove_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.hp <= 0; }), enemies_.end());
}

void Game::updateEffects(float dt) {
    for (auto& k : pickups_) {
        k.life -= dt; k.phase += dt * 4;
        const float dx = p_.x - k.x, dy = p_.y - k.y, d = std::hypot(dx, dy);
        if (p_.dead > 0) continue;
        if (d < 110 && d > 1) { k.x += dx / d * 260 * dt; k.y += dy / d * 260 * dt; }
        if (d < 26) {
            k.life = 0;
            if (k.kind == SprPotion) { p_.hp = std::min(p_.hp + 1, Player::MAX_HP); audio_.play(Sfx::Potion); texts_.push_back({p_.x, p_.y - 30, 0, "+1 can", rgb(255, 120, 130)}); }
            else { score += 25; audio_.play(Sfx::Gem, .6f); }
        }
    }
    for (auto& e : effects_) e.t += dt;
    for (auto& t : texts_) { t.t += dt; t.y -= 36 * dt; }
    for (auto& s : sparks_) { s.x += s.vx * dt; s.y += s.vy * dt; s.vx *= 1 - 3 * dt; s.vy *= 1 - 3 * dt; s.life -= dt; }
    shake_ = std::max(0.f, shake_ - dt);
    auto drop = [](auto& v, auto dead) { v.erase(std::remove_if(v.begin(), v.end(), dead), v.end()); };
    drop(pickups_, [](const Pickup& k) { return k.life <= 0; });
    drop(effects_, [](const Effect& e) { return e.t >= e.dur; });
    drop(texts_, [](const FloatText& t) { return t.t > .9f; });
    drop(sparks_, [](const Spark& s) { return s.life <= 0; });
}

void Game::burst(float x, float y, int n, uint32_t color, float speed) {
    for (int i = 0; i < n; ++i) {
        const float a = fxRng_.range(0.f, 6.283f), v = fxRng_.range(.3f, 1.f) * speed;
        sparks_.push_back({x, y, std::cos(a) * v, std::sin(a) * v, fxRng_.range(.25f, .6f), color, fxRng_.range(3, 6)});
    }
}

int Game::overlapViolations() const {
    int n = 0;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const auto& e = enemies_[i];
        for (size_t j = i + 1; j < enemies_.size(); ++j)
            if (std::hypot(e.x - enemies_[j].x, e.y - enemies_[j].y) < 30) ++n;
        if (p_.dead <= 0 && std::hypot(e.x - p_.x, e.y - p_.y) < 38) ++n;
    }
    return n;
}

std::vector<Light> Game::screenLights() const {
    std::vector<Light> v;
    auto put = [&](float x, float y, float r, int k) {
        x -= camX_; y -= camY_;
        if (x > -r && y > -r && x < 1024 + r && y < 600 + r) v.push_back({x, y, r, k});
    };
    for (const auto& l : w_.lights) put(l.x, l.y, l.radius, l.kind);
    put(p_.x, p_.y, 230, 0);
    for (const auto& s : shots_) put(s.x, s.y, s.friendly ? 120 : 70, s.friendly ? 0 : 1);
    return v;
}

// ---------------------------------------------------------------- sahne cizimi
void Game::drawScene(Canvas& c) {
    int cx = camX(), cy = camY();
    if (shake_ > 0) {
        cx = std::clamp(cx + int(std::sin(time_ * 90) * shake_ * 18), 0, w_.w * TILE - 1024);
        cy = std::clamp(cy + int(std::cos(time_ * 75) * shake_ * 14), 0, w_.h * TILE - 600);
    }
    w_.drawBase(c, cx, cy);

    for (const auto& k : pickups_) {
        if (k.life < 3 && int(k.life * 8) % 2) continue;
        const Image& im = a_.sprites[k.kind].normal;
        c.blend(a_.shadow, {8, 3, 20, 8}, int(k.x) - 10 - cx, int(k.y) + 10 - cy);
        c.blend(im, int(k.x) - im.w / 2 - cx, int(k.y + std::sin(k.phase) * 4) - im.h / 2 - cy);
    }

    struct Item { float y; const Enemy* e; };                    // arkadaki once cizilir
    static thread_local std::vector<Item> order;
    order.clear();
    for (const auto& e : enemies_) order.push_back({e.y, &e});
    order.push_back({p_.y, nullptr});
    std::sort(order.begin(), order.end(), [](const Item& a, const Item& b) { return a.y < b.y; });
    for (const auto& it : order) {
        if (!it.e) {
            if (p_.dead > 0 || (p_.invuln > 0 && p_.hurt <= 0 && int(time_ * 14) % 2)) continue;
            const auto& s = a_.sprites[SprPlayer];
            const int hop = int(std::fabs(std::sin(p_.anim)) * 5), x = int(p_.x) - 24 - cx, y = int(p_.y) - 26 - cy;
            c.blend(a_.shadow, x + 6, y + 40);
            c.blend(p_.hurt > 0 ? (p_.flip ? s.hurtFlipped : s.hurt) : p_.flip ? s.flipped : s.normal, x, y - hop);
            continue;
        }
        const Enemy& e = *it.e;
        const auto& s = a_.sprites[e.sprite()];
        float ox = 0, oy = 0;
        if (e.lunge > 0) {                                       // hamle: oyuncuya dogru kisa atilma
            const float k = std::sin(e.lunge / .22f * 3.1416f) * 13, d = std::max(1.f, std::hypot(p_.x - e.x, p_.y - e.y));
            ox = (p_.x - e.x) / d * k; oy = (p_.y - e.y) / d * k;
        }
        if (e.windup > 0) ox += std::sin(time_ * 70) * 2;
        const bool floats = e.mind == Mind::Shy;
        const int hop = int(floats ? 5 + std::sin(time_ * 4 + float(e.id)) * 4 : std::fabs(std::sin(e.anim)) * 5);
        const int x = int(e.x + ox) - 24 - cx, y = int(e.y + oy) - 26 - cy;
        if (x < -60 || y < -60 || x > c.w() || y > c.h()) continue;
        c.blend(a_.shadow, x + 6, y + 40);
        const Image& im = e.hurt > 0 ? (e.flip ? s.hurtFlipped : s.hurt) : e.frozen > 0 ? (e.flip ? s.frozenFlipped : s.frozen) : e.flip ? s.flipped : s.normal;
        if (e.spawn > 0) c.blendAlpha(im, x, y - hop, int((1 - e.spawn * 2) * 255));
        else c.blend(im, x, y - hop);
        if (e.windup > 0) a_.medium.draw(c, "!", x + 24, y - 24, rgb(255, 80, 70), Font::Center);
    }

    const int f = int(time_ * 16);
    for (const auto& s : shots_) {
        const Image& im = a_.fx[size_t(s.friendly ? FxFire + f % 4 : FxGoo + f % 2)];
        c.blend(im, int(s.x) - im.w / 2 - cx, int(s.y) - im.h / 2 - cy);
    }
    w_.drawOver(c, cx, cy);

    for (const auto& e : effects_) {
        if (e.t < 0) continue;
        const float k = e.t / e.dur;
        const int x = int(e.x) - cx, y = int(e.y) - cy;
        if (e.kind == 0) { const Image& im = a_.fx[size_t(FxBoom + std::min(5, int(k * 6)))]; c.blend(im, x - im.w / 2, y - im.h / 2); }
        else if (e.kind == 1) { const Image& im = a_.fx[size_t(FxBoom + std::min(5, int(k * 4)))]; c.blendAlpha(im, x - im.w / 2, y - im.h / 2, int(200 * (1 - k))); }
        else if (e.kind == 2) c.blendAlpha(a_.iceNova, x - 160, y - 160, int(255 * (1 - k)));
        else if (e.kind == 3) c.blendAlpha(p_.flip ? a_.sprites[SprPlayer].flipped : a_.sprites[SprPlayer].normal, x - 24, y - 26, int(150 * (1 - k)));
        else { const Image& im = a_.fx[size_t(FxIce + std::min(3, int(k * 4)))]; c.blend(im, x - 24, y - 24); }
    }
    for (const auto& s : sparks_) c.fill(int(s.x) - cx, int(s.y) - cy, s.size, s.size, s.color);
    for (const auto& t : texts_) a_.small.draw(c, t.text, int(t.x) - cx, int(t.y) - cy, t.color, Font::Center);
}
