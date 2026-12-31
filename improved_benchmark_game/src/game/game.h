#pragma once
#include "bench/workload.h"
#include "game/entities.h"
#include "game/world.h"
#include "platform/audio.h"
#include "platform/input.h"

// Oyun kurallari ve sahne cizimi. Kayit, menu, ekran surucusu hakkinda hicbir sey bilmez.
class Game {
public:
    Game(const Assets& a, Audio& audio, const World& w, uint64_t seed);

    void update(float dt, const PadState& pad, const std::array<bool, size_t(Btn::Count)>& pressed);
    void setEnemyTarget(int n) { wantEnemies_ = n; }
    void drawScene(Canvas& c);                                   // dunya + karakterler (HUD haric)
    std::vector<Light> screenLights() const;                     // grafik testindeki isiklandirma icin

    const Player& player() const { return p_; }
    const std::vector<Enemy>& enemies() const { return enemies_; }
    const std::vector<Pickup>& pickups() const { return pickups_; }
    const World& world() const { return w_; }
    int camX() const { return int(camX_); }
    int camY() const { return int(camY_); }
    int score = 0, kills = 0, deaths = 0, combo = 0;
    int overlapViolations() const;                               // otomatik test: ust uste gelen karakter sayisi

private:
    // --- oyuncu (player.cpp)
    void updatePlayer(float dt, const PadState& pad, const std::array<bool, size_t(Btn::Count)>& pressed);
    bool playerFits(float x, float y, float oldX, float oldY) const;
    void castFire(float dx, float dy);
    void castIce();
    void castBlink();
    void castRing();
    void hurtPlayer(float fromX, float fromY);
    // --- dusmanlar (enemy_ai.cpp)
    void spawnEnemy();
    void updateEnemies(float dt);
    void think(Enemy& e);
    bool stepTo(Enemy& e, int x, int y);
    bool pathClear(const Enemy& e, int x, int y) const;
    void damageEnemy(Enemy& e, int dmg);
    int& occ(int x, int y) { return occ_[size_t(y * w_.w + x)]; }
    int occAt(int x, int y) const { return occ_[size_t(y * w_.w + x)]; }
    // --- mermi, efekt, kamera (game.cpp)
    void updateShots(float dt);
    void updateEffects(float dt);
    void burst(float x, float y, int n, uint32_t color, float speed);
    float pan(float x) const { return (x - camX_ - 512) / 700; }

    const Assets& a_;
    Audio& audio_;
    const World& w_;
    Rng rng_, fxRng_;                                            // gorsel sus, oynanisin rastgeleligini kaydirmasin
    Player p_;
    std::vector<Enemy> enemies_;
    std::vector<Shot> shots_;
    std::vector<Pickup> pickups_;
    std::vector<Effect> effects_;
    std::vector<Spark> sparks_;
    std::vector<FloatText> texts_;
    std::vector<int> occ_, dist_, playerDist_;
    int playerDistTile_ = -1;
    int nextId_ = 1, wantEnemies_ = 0;
    float spawnTimer_ = 0, time_ = 0, comboTimer_ = 0, shake_ = 0, camX_ = 0, camY_ = 0;
};
