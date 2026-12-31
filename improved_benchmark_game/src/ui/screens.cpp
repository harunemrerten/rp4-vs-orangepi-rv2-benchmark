#include "app.h"
#include "core/clock.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unistd.h>

static constexpr uint32_t CREAM = rgb(255, 243, 214), INK = rgb(74, 46, 38);

void App::background(float dt) {                                 // menunun arkasinda gezinen kamera ile koy
    bgTime_ += dt;
    const World& w = worlds_[1];
    const int cx = int((std::sin(bgTime_ * .045f) * .5f + .5f) * float(w.w * TILE - SCREEN_W));
    const int cy = int((std::cos(bgTime_ * .06f) * .5f + .5f) * float(w.h * TILE - SCREEN_H));
    w.drawBase(canvas_, cx, cy);
    w.drawOver(canvas_, cx, cy);
    canvas_.fill(0, 0, SCREEN_W, SCREEN_H, rgba(60, 28, 50, 105));
    // Altta sirayla yuruyen kahraman ve pesindekiler
    for (int i = 0; i < 6; ++i) {
        const int x = int(std::fmod(bgTime_ * 70 - float(i) * 74 - (i ? 60.f : 0.f) + 3000, float(SCREEN_W + 500))) - 100;
        const int hop = int(std::fabs(std::sin(bgTime_ * 8 + float(i))) * 7);
        canvas_.blend(a_.shadow, x + 6, 578);
        canvas_.blend(a_.sprites[size_t(i)].normal, x, 538 - hop);
    }
}

void App::busy(const std::string& text) {
    canvas_.clear(rgb(52, 30, 44));
    a_.large.draw(canvas_, text, 512, 275, CREAM, Font::Center);
    disp_.present(canvas_, 0);
    disp_.present(canvas_, 0);                                   // cift tampon: yazi gercekten ekrana ciksin
}

void App::padWarning(const InputFrame& in) {
    if (in.padConnected || input_.keyboard() || opt_.bot || screen_ == Screen::Paused) return;
    canvas_.fill(262, 8, 500, 44, rgba(120, 30, 40, 230));
    a_.medium.draw(canvas_, "Oyun kolu bağlı değil", 512, 16, rgb(255, 255, 255), Font::Center);
}

void App::menuScreen(const InputFrame& in, float dt) {
    static const char* items[] = {"Oyuncu Testi", "Normal Test", "Kontroller", nullptr};
    const char* last = onBoard_ ? "Cihazı Kapat" : "Çıkış";
    background(dt);
    canvas_.blend(a_.banner, 256, 34);
    a_.large.draw(canvas_, "TESTBENCH", 512, 64, CREAM, Font::Center);
    if (in.menuY) { menuSel_ = (menuSel_ + in.menuY + 4) % 4; audio_.play(Sfx::Select); }
    for (int i = 0; i < 4; ++i) {
        const int y = 186 + i * 78;
        const bool sel = i == menuSel_;
        canvas_.nineSlice(sel ? a_.buttonRed : a_.button, 16, 352 - (sel ? 10 : 0), y, 320 + (sel ? 20 : 0), 62);
        a_.medium.draw(canvas_, items[i] ? items[i] : last, 512, y + 16, sel ? CREAM : INK, Font::Center, sel);
    }
    static const char* hint[] = {"Üç bölüm oynanır ve sonuçlar kaydedilir", "Çalışıyor mu diye bak, kayıt yapılmaz", "Tuşların ne işe yaradığını gör", ""};
    a_.small.draw(canvas_, hint[menuSel_], 512, 500, CREAM, Font::Center);
    if (!in.pressed(Btn::A) && !in.pressed(Btn::Start)) return;
    audio_.play(Sfx::Confirm);
    if (menuSel_ == 0) openPlayerMode();
    else if (menuSel_ == 1) enterHub(false);
    else if (menuSel_ == 2) screen_ = Screen::Controls;
    else if (!onBoard_) quit_ = true;
    else {
        logMsg("Menuden kapatildi");
        busy("Cihaz kapanıyor...");
        sync();
        if (system(cfg_.poweroffCmd.c_str()) != 0) logMsg("Kapatma komutu calismadi: %s", cfg_.poweroffCmd.c_str());
        screen_ = Screen::PowerOff;
    }
}

void App::controlsScreen(const InputFrame& in, float dt) {
    background(dt);
    drawPanel(canvas_, a_, 162, 60, 700, 460);
    a_.large.draw(canvas_, "Kontroller", 512, 80, INK, Font::Center, false);
    static const std::pair<const char*, const char*> rows[] = {
        {"A", "Ateş topu (basılı tutabilirsin)"}, {"X", "Buz halkası: yakındakileri dondurur"}, {"B", "Işınlan: baktığın yöne atla"},
        {"Y", "Alev çemberi: her yöne ateş"}, {"START", "Duraklat"}, {"BACK", "Geri / testi bitir"}};
    a_.medium.draw(canvas_, "Sol çubuk veya yön tuşları: yürü     Sağ çubuk: nişan al", 512, 146, INK, Font::Center, false);
    for (int i = 0; i < 6; ++i) {
        const int y = 206 + i * 44;
        drawButtonBadge(canvas_, a_, 250, y, rows[i].first);
        a_.medium.draw(canvas_, rows[i].second, 310, y - 14, INK, Font::Left, false);
    }
    a_.small.draw(canvas_, "Geri dönmek için B", 512, 478, INK, Font::Center, false);
    if (in.pressed(Btn::B) || in.pressed(Btn::Back) || in.pressed(Btn::A)) { audio_.play(Sfx::Confirm); screen_ = Screen::Menu; }
}

void App::askResumeScreen(const InputFrame& in, float dt) {
    background(dt);
    const std::string who = "Oyuncu " + std::to_string(unfinished_);
    drawDialog(canvas_, a_, who + " yarım kaldı", {std::to_string(doneCount()) + "/3 bölüm tamamlandı.", "Kalan bölümlerden devam edilsin mi?"},
               {{"A", "Devam et"}, {"Y", "Yeni oyuncu"}, {"B", "Geri"}});
    if (in.pressed(Btn::A)) { audio_.play(Sfx::Confirm); enterHub(true, unfinished_); }
    else if (in.pressed(Btn::Y)) { audio_.play(Sfx::Confirm); enterHub(true); }
    else if (in.pressed(Btn::B) || in.pressed(Btn::Back)) { audio_.play(Sfx::Confirm); screen_ = Screen::Menu; }
}

void App::hubScreen(const InputFrame& in, float dt) {
    background(dt);
    const int number = player_ ? player_ : nextPlayer_;
    const bool finished = playerMode_ && allDone();
    a_.large.draw(canvas_, playerMode_ ? "Oyuncu " + std::to_string(number) : "Normal Test", 512, 34, CREAM, Font::Center);
    a_.medium.draw(canvas_, finished ? "Üç bölüm de tamam, teşekkürler!" : playerMode_ ? "Bir bölüm seç" : "Kayıt yapılmaz", 512, 88, CREAM, Font::Center);
    if (in.menuX && !finished) {
        for (int i = 0; i < 3; ++i) { hubSel_ = (hubSel_ + in.menuX + 3) % 3; if (!done_[size_t(hubSel_)]) break; }
        audio_.play(Sfx::Select);
    }
    for (int i = 0; i < 3; ++i) {
        const bool sel = i == hubSel_ && !finished, done = done_[size_t(i)];
        const int x = 62 + i * 310, y = sel ? 140 : 152;
        if (sel) canvas_.fill(x - 6, y - 6, 292, 336, rgb(255, 214, 110));
        drawPanel(canvas_, a_, x, y, 280, 324, done);
        const Image& m = worlds_[i].minimap();
        const int mx = x + 140 - m.w / 2, my = y + 28 + (156 - m.h) / 2;
        canvas_.fill(mx - 4, my - 4, m.w + 8, m.h + 8, INK);
        canvas_.copy(m, {0, 0, m.w, m.h}, mx, my);
        if (done) canvas_.fill(mx, my, m.w, m.h, rgba(40, 24, 34, 130));
        a_.medium.draw(canvas_, playerMode_ ? std::to_string(i + 1) + ". " + levelName(TestKind(i)) : testTitle(TestKind(i)), x + 140, y + 206, done ? CREAM : INK, Font::Center, done);
        static const char* desc[] = {"işlemci yükü", "bellek yükü", "çizim yükü"};
        if (!playerMode_) a_.small.draw(canvas_, desc[i], x + 140, y + 240, INK, Font::Center, false);
        if (done) a_.medium.draw(canvas_, "✓ Kaydedildi", x + 140, y + 250, rgb(170, 240, 140), Font::Center);
        else if (sel) { drawButtonBadge(canvas_, a_, x + 104, y + 284, "A"); a_.medium.draw(canvas_, "Oyna", x + 124, y + 270, INK, Font::Left, false); }
    }
    drawButtonBadge(canvas_, a_, 430, 506, finished ? "A" : "B");
    a_.medium.draw(canvas_, finished ? "Bitir" : "Geri", 452, 492, CREAM);

    if (finished) { if (in.pressed(Btn::A) || in.pressed(Btn::B) || in.pressed(Btn::Back)) { audio_.play(Sfx::Confirm); leaveSession(); } return; }
    if (in.pressed(Btn::A)) { audio_.play(Sfx::Confirm); startTest(TestKind(hubSel_)); }
    else if (in.pressed(Btn::B) || in.pressed(Btn::Back)) {
        if (player_) screen_ = Screen::ConfirmLeave; else leaveSession();
    }
}

void App::confirmLeaveScreen(const InputFrame& in) {
    background(0);
    drawDialog(canvas_, a_, "Menüye dönülsün mü?",
               {std::to_string(doneCount()) + "/3 bölüm tamamlandı.", "Oyuncu " + std::to_string(player_) + " sonra kaldığı yerden devam edebilir."},
               {{"A", "Menüye dön"}, {"B", "Burada kal"}});
    if (in.pressed(Btn::A)) { audio_.play(Sfx::Confirm); leaveSession(); }
    else if (in.pressed(Btn::B) || in.pressed(Btn::Back)) screen_ = Screen::Hub;
}

void App::resultScreen(const InputFrame& in) {
    background(1.f / 60);
    std::vector<std::string> l{"Skor: " + std::to_string(res_.score) + "     Yenilen: " + std::to_string(res_.kills)};
    char b[160];
    if (playerMode_) l.push_back(saveOk_ ? "Oyuncu " + std::to_string(player_) + " için kaydedildi ✓" : "KAYIT HATASI! Kart dolu ya da yazılamıyor.");
    else if (res_.total.frames) {
        const Stats& s = res_.total;
        snprintf(b, sizeof b, "FPS: ortalama %.1f, en kötü %%1 %.1f", s.fps, s.fps1Low); l.push_back(b);
        snprintf(b, sizeof b, "Aşamalar: %.1f / %.1f / %.1f FPS", res_.stage[0].fps, res_.stage[1].fps, res_.stage[2].fps); l.push_back(b);
        snprintf(b, sizeof b, "İş süresi %.1f ms, girdi gecikmesi %.0f ms", s.work, s.latMean); l.push_back(b);
        l.push_back("Bu test kaydedilmedi.");
    }
    drawDialog(canvas_, a_, res_.completed ? "Bölüm bitti!" : "Yarıda bırakıldı", l, {{"A", "Devam"}});
    if (!in.pressed(Btn::A) && !in.pressed(Btn::B) && !in.pressed(Btn::Back)) return;
    audio_.play(Sfx::Confirm);
    if (playerMode_) for (int i = 0; i < 3; ++i) { if (!done_[size_t(hubSel_)]) break; hubSel_ = (hubSel_ + 1) % 3; }
    screen_ = Screen::Hub;
}
