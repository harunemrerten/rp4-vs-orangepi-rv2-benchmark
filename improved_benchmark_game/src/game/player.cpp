#include "game/game.h"
#include <algorithm>
#include <cmath>

static constexpr float SPEED = 215, PERSONAL = 42;               // px/sn; karakter merkezleri arasi en kucuk mesafe

bool Game::playerFits(float x, float y, float ox, float oy) const {
    if (w_.boxBlocked(x - 13, y - 2, x + 13, y + 20)) return false;
    for (const auto& e : enemies_) {                             // dusmanin icinden gecilmez; uzaklasmak serbest
        const float d = std::hypot(e.x - x, e.y - y);
        if (d < PERSONAL && d < std::hypot(e.x - ox, e.y - oy)) return false;
    }
    return true;
}

void Game::updatePlayer(float dt, const PadState& pad, const std::array<bool, size_t(Btn::Count)>& pressed) {
    for (float& c : p_.cd) c = std::max(0.f, c - dt);
    p_.invuln = std::max(0.f, p_.invuln - dt);
    p_.hurt = std::max(0.f, p_.hurt - dt);
    if (p_.dead > 0) {
        p_.dead -= dt;
        if (p_.dead <= 0) {
            p_.hp = Player::MAX_HP;
            p_.invuln = 3;
            for (auto& e : enemies_)                             // nefes payi: yakindakileri dondur
                if (std::hypot(e.x - p_.x, e.y - p_.y) < 260) e.frozen = 2.5f;
            effects_.push_back({p_.x, p_.y, 0, .5f, 2});
            audio_.play(Sfx::Ice, .8f);
        }
        return;
    }

    float mx = pad.lx, my = pad.ly;
    if (pad.held(Btn::Left)) mx = -1;
    if (pad.held(Btn::Right)) mx = 1;
    if (pad.held(Btn::Up)) my = -1;
    if (pad.held(Btn::Down)) my = 1;
    const float m = std::hypot(mx, my);
    p_.moving = m > .05f;
    if (p_.moving) {
        if (m > 1) { mx /= m; my /= m; }
        p_.fx = mx / std::min(m, 1.f); p_.fy = my / std::min(m, 1.f);
        const float n = std::hypot(p_.fx, p_.fy);
        p_.fx /= n; p_.fy /= n;
        if (std::fabs(mx) > .15f) p_.flip = mx < 0;
        p_.anim += dt * 11;
        const float ox = p_.x, oy = p_.y;
        if (playerFits(ox + mx * SPEED * dt, oy, ox, oy)) p_.x += mx * SPEED * dt;
        if (playerFits(p_.x, oy + my * SPEED * dt, p_.x, oy)) p_.y += my * SPEED * dt;
    } else p_.anim = 0;

    float ax = p_.fx, ay = p_.fy;                                // sag cubuk varsa nisan odur
    if (std::hypot(pad.rx, pad.ry) > .3f) { const float n = std::hypot(pad.rx, pad.ry); ax = pad.rx / n; ay = pad.ry / n; if (std::fabs(ax) > .2f) p_.flip = ax < 0; }

    if ((pad.held(Btn::A) || pad.held(Btn::RB)) && p_.cd[0] <= 0) castFire(ax, ay);
    if (pressed[size_t(Btn::X)] && p_.cd[1] <= 0) castIce();
    if (pressed[size_t(Btn::B)] && p_.cd[2] <= 0) castBlink();
    if (pressed[size_t(Btn::Y)] && p_.cd[3] <= 0) castRing();
}

void Game::castFire(float dx, float dy) {
    float best = .90f, bd = 420;                                 // ~25 derecelik nisan yardimi
    float ox = dx, oy = dy;
    for (const auto& e : enemies_) {
        const float ex = e.x - p_.x, ey = e.y - p_.y, d = std::hypot(ex, ey);
        if (d < 1 || d > 420) continue;
        const float dot = (ex * dx + ey * dy) / d;
        if (dot > best && d < bd) { bd = d; ox = ex / d; oy = ey / d; }
    }
    shots_.push_back({p_.x + ox * 20, p_.y + oy * 20, ox * 440, oy * 440, 1.1f, true});
    p_.cd[0] = Player::CD[0];
    audio_.play(Sfx::Fire, .7f);
}

void Game::castIce() {
    p_.cd[1] = Player::CD[1];
    effects_.push_back({p_.x, p_.y, 0, .45f, 2});
    audio_.play(Sfx::Ice);
    for (auto& e : enemies_)
        if (std::hypot(e.x - p_.x, e.y - p_.y) < 175) { e.frozen = 3; e.windup = 0; }
}

void Game::castBlink() {
    for (int k = 4; k >= 1; --k) {                               // en uzak uygun kareye; dusmanlarin ustunden atlar
        const float nx = p_.x + p_.fx * float(TILE * k), ny = p_.y + p_.fy * float(TILE * k);
        bool ok = !w_.boxBlocked(nx - 13, ny - 2, nx + 13, ny + 20);
        for (const auto& e : enemies_) ok = ok && std::hypot(e.x - nx, e.y - ny) >= PERSONAL + 4 && std::hypot(float(e.nx * TILE + TILE / 2) - nx, float(e.ny * TILE + TILE / 2) - ny) >= PERSONAL + 4;
        if (!ok) continue;
        for (int i = 0; i < 4; ++i) effects_.push_back({p_.x + (nx - p_.x) * float(i) / 4, p_.y + (ny - p_.y) * float(i) / 4, -float(i) * .03f, .3f, 3});
        p_.x = nx; p_.y = ny;
        p_.invuln = std::max(p_.invuln, .35f);
        p_.cd[2] = Player::CD[2];
        audio_.play(Sfx::Blink);
        return;
    }
}

void Game::castRing() {
    p_.cd[3] = Player::CD[3];
    shake_ = .25f;
    audio_.play(Sfx::Ring);
    for (int i = 0; i < 14; ++i) {
        const float a = float(i) * 6.2832f / 14;
        shots_.push_back({p_.x + std::cos(a) * 18, p_.y + std::sin(a) * 18, std::cos(a) * 330, std::sin(a) * 330, .8f, true});
    }
}

void Game::hurtPlayer(float fx, float fy) {
    if (p_.invuln > 0 || p_.dead > 0) return;
    --p_.hp;
    p_.invuln = 1.1f; p_.hurt = .25f; shake_ = .3f; combo = 0;
    burst((p_.x + fx) / 2, (p_.y + fy) / 2, 10, rgb(255, 90, 90), 150);
    if (p_.hp > 0) { audio_.play(Sfx::Hurt); return; }
    p_.dead = 1.8f;
    ++deaths;
    burst(p_.x, p_.y, 30, rgb(190, 120, 240), 220);
    audio_.play(Sfx::Death);
}
