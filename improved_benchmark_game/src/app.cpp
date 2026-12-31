#include "app.h"
#include "core/clock.h"
#include "game/bot.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unistd.h>

const char* levelName(TestKind k) { static const char* n[] = {"Zindan", "Köy", "Gece Ormanı"}; return n[int(k)]; }

App::App(const Config& cfg, const Options& opt, Display& d, Input& in, Audio& au, const Assets& a, bool onBoard)
    : cfg_(cfg), opt_(opt), disp_(d), input_(in), audio_(au), a_(a), onBoard_(onBoard), store_(cfg.recordDir), dev_(readDeviceInfo()) {
    static const char* map[] = {"zindan", "koy", "gece"};
    for (size_t i = 0; i < 3; ++i) worlds_[i].load(a.dir + "/maps/" + map[i]);
    logOpen(store_.root() + "/testbench.log");
    logMsg("Cihaz: %s, %s, %d cekirdek, SIMD %s | %s", dev_.model.c_str(), dev_.arch.c_str(), dev_.cores, dev_.simd.c_str(), cfg_.loadSummary().c_str());
    if (onBoard_ && cfg_.cpuMhz > 0 && (dev_.mhzMin != dev_.mhzMax || dev_.mhzMax != cfg_.cpuMhz))
        logMsg("UYARI: CPU %d MHz'e sabitlenemedi (izin verilen aralik %.0f-%.0f MHz)", cfg_.cpuMhz, dev_.mhzMin, dev_.mhzMax);
    if (!store_.writable()) logMsg("UYARI: kayit klasorune yazilamiyor: %s", store_.root().c_str());
}

int App::run(const volatile int& stopSignal) {
    uint64_t id = 0, last = nowNs();
    audio_.music(Music::Menu);
    while (!quit_ && !stopSignal) {
        const uint64_t t0 = nowNs();
        const float dt = std::min(.25f, float(t0 - last) / 1e9f);
        last = t0;
        disp_.poll();
        const InputFrame& in = input_.poll();
        if (in.quit) break;
        if (opt_.bot) autopilot();
        cur_ = {};

        switch (screen_) {
            case Screen::Menu: menuScreen(in, dt); break;
            case Screen::Controls: controlsScreen(in, dt); break;
            case Screen::AskResume: askResumeScreen(in, dt); break;
            case Screen::Hub: hubScreen(in, dt); break;
            case Screen::ConfirmLeave: confirmLeaveScreen(in); break;
            case Screen::Countdown: countdown(in, dt); break;
            case Screen::Playing: playing(in, dt); break;
            case Screen::Paused: paused(in); break;
            case Screen::Result: resultScreen(in); break;
            case Screen::PowerOff: busy("Cihaz kapanıyor..."); break;
        }
        padWarning(in);

        cur_.id = ++id;
        const bool measured = screen_ == Screen::Playing;
        const uint64_t waited = disp_.present(canvas_, id);
        cur_.workNs = nowNs() - t0 - waited;
        const double work = nsToMs(cur_.workNs);
        workMs_ += (work - workMs_) * .1;
        if (dt > 0) fps_ += (1 / double(dt) - fps_) * .1;
        if (measured) rec_.submit(std::move(cur_));
        for (const auto& f : disp_.takeFlips()) if (measured) rec_.onFlip(f);

        if (opt_.shotEvery && id % uint64_t(opt_.shotEvery) == 0) {
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint32_t*>(canvas_.image().px.data()), SCREEN_W, SCREEN_H, 32, SCREEN_W * 4, SDL_PIXELFORMAT_XRGB8888);
            char n[64];
            snprintf(n, sizeof n, "/kare%06llu.bmp", static_cast<unsigned long long>(id));
            SDL_SaveBMP(s, (opt_.shotDir + n).c_str());
            SDL_FreeSurface(s);
        }
    }
    // Kapatma sinyali test ortasinda geldiyse (poweroff dahil) oynanan kisim kaybolmasin
    if (screen_ == Screen::Playing || screen_ == Screen::Paused) finishTest(false);
    return 0;
}

// ---------------------------------------------------------------- oturum ve test akisi
// Son oyuncu uc bolumu de bitirmediyse (cihaz kapandi ya da cikildi) once onu surdurmeyi sor.
void App::openPlayerMode() {
    unfinished_ = store_.nextNumber() - 1;
    if (unfinished_ > 0) {
        const SavedTests t = loadPlayerTests(store_, unfinished_);
        for (size_t i = 0; i < 3; ++i) done_[i] = isCompleted(t[i]);
        if (!allDone()) { screen_ = Screen::AskResume; return; }
    }
    enterHub(true);
}

void App::enterHub(bool playerMode, int resumePlayer) {
    playerMode_ = playerMode;
    player_ = resumePlayer;
    nextPlayer_ = playerMode ? store_.nextNumber() : 0;
    if (!resumePlayer) done_ = {};
    else logMsg("Oyuncu %d kaldigi yerden devam ediyor (%d/3 bolum tamam)", player_, doneCount());
    hubSel_ = 0;
    while (hubSel_ < 2 && done_[size_t(hubSel_)]) ++hubSel_;
    screen_ = Screen::Hub;
}

void App::leaveSession() {
    if (player_) logMsg("Oyuncu %d oturumu bitti (%d/3 bolum tamam)", player_, doneCount());
    screen_ = Screen::Menu;
    audio_.music(Music::Menu);
}

void App::startTest(TestKind k) {
    kind_ = k;
    busy("Hazırlanıyor...");
    if (playerMode_ && !player_) {                               // numara, ilk test gercekten baslarken harcanir
        player_ = store_.claimNext();
        logMsg("Oyuncu %d basladi", player_);
    }
    if (playerMode_) logMsg("Oyuncu %d %s basliyor", player_, testKey(k));
    load_.reset();
    load_ = makeWorkload(k, cfg_);
    game_.emplace(a_, audio_, worlds_[int(k)], 490u + uint64_t(k));
    game_->setEnemyTarget(cfg_.enemies[0]);
    res_ = {};
    res_.player = player_;
    res_.kind = k;
    testTime_ = 0; count_ = 4; overlaps_ = 0;
    audio_.music(k == TestKind::Cpu ? Music::Dungeon : k == TestKind::Ram ? Music::Village : Music::Night);
    screen_ = Screen::Countdown;
}

// Oyunun bir karesi: kurallar + test yuku + cizim. Geri sayimda da ayni yol calisir ki
// onbellekler, frekans ve is parcaciklari olcum basladiginda isinmis olsun.
void App::gameFrame(const InputFrame& in, float dt, int stage) {
    std::array<bool, size_t(Btn::Count)> pressed{};
    PadState pad;
    if (screen_ == Screen::Playing) {
        pad = in.s;
        for (size_t i = 0; i < pressed.size(); ++i) pressed[i] = in.pressed(Btn(i));
        if (opt_.bot) {
            static bool fire = false;
            pad = botPad(*game_, botTime_ += dt);
            for (Btn b : {Btn::X, Btn::Y, Btn::B}) pressed[size_t(b)] = pad.held(b);
            if (pad.held(Btn::A) && !fire) cur_.inputs.push_back(nowNs());
            fire = pad.held(Btn::A);
        } else cur_.inputs = in.actionTimes;
    }
    game_->update(dt, pad, pressed);
    if (opt_.bot) overlaps_ += game_->overlapViolations();

    const uint64_t t0 = nowNs();
    load_->step(stage);
    const uint64_t t1 = nowNs();
    game_->drawScene(canvas_);
    const uint64_t t2 = nowNs();
    load_->draw(canvas_, stage, float(game_->camX()), float(game_->camY()), kind_ == TestKind::Graphics ? game_->screenLights() : std::vector<Light>());
    const uint64_t t3 = nowNs();

    HudInfo h;
    h.title = playerMode_ ? "Oyuncu " + std::to_string(player_) + "  •  " + levelName(kind_) : std::string(testTitle(kind_)) + "  •  " + stageName(stage);
    h.elapsed = testTime_; h.total = cfg_.testSeconds; h.stage = stage;
    h.showPerf = !playerMode_; h.fps = fps_; h.workMs = workMs_;
    if (h.showPerf) h.sys = sampler_.latest();
    drawHud(canvas_, a_, *game_, h);
    cur_.loadNs = t1 - t0 + (t3 - t2);
    cur_.drawNs = t2 - t1 + (nowNs() - t3);
    cur_.stage = stage;
    cur_.enemies = int(game_->enemies().size());
}

void App::countdown(const InputFrame& in, float dt) {
    if (in.pressed(Btn::Back) && !playerMode_) { load_.reset(); game_.reset(); screen_ = Screen::Hub; audio_.music(Music::Menu); return; }
    const int before = int(std::ceil(count_));
    count_ -= std::min(dt, .1f);
    gameFrame(in, dt, 0);
    const int n = int(std::ceil(count_));
    if (n != before && n > 0 && n <= 3) audio_.play(Sfx::Tick);
    canvas_.fill(0, 0, SCREEN_W, SCREEN_H, rgba(24, 14, 28, 110));
    a_.large.draw(canvas_, count_ > 3 ? levelName(kind_) : std::to_string(std::max(1, n)), 512, 170, rgb(255, 243, 214), Font::Center);
    static const std::pair<const char*, const char*> keys[] = {{"A", "Ateş topu"}, {"X", "Buz halkası"}, {"B", "Işınlan"}, {"Y", "Alev çemberi"}};
    drawPanel(canvas_, a_, 162, 246, 700, 156);
    a_.medium.draw(canvas_, "Canavarlardan kaç, onları yen, mücevherleri topla!", 512, 268, rgb(74, 46, 38), Font::Center, false);
    for (int i = 0; i < 4; ++i) {
        const int x = i % 2 ? 560 : 262, y = 318 + i / 2 * 38;
        drawButtonBadge(canvas_, a_, x, y, keys[i].first);
        a_.medium.draw(canvas_, keys[i].second, x + 24, y - 14, rgb(74, 46, 38), Font::Left, false);
    }
    if (count_ > 0) return;

    // Olcum burada baslar
    load_->resetStats();
    rec_.begin(cfg_.testSeconds, disp_.refreshHz());
    disp_.takeFlips();
    sampler_.clear();
    sampler_.setTestTime(0);
    sampler_.setRecording(true);
    underrunBase_ = audio_.underruns();
    stageBanner_ = 2;
    audio_.play(Sfx::Stage);
    screen_ = Screen::Playing;
}

void App::pause(const std::string& why) {
    ++res_.pauses;
    pauseWhy_ = why;
    rec_.breakTiming();
    sampler_.setRecording(false);
    audio_.duck(true);
    screen_ = Screen::Paused;
}

void App::playing(const InputFrame& in, float dt) {
    if (!disp_.connected()) { ++res_.displayLosses; pause("Ekran kablosu çıktı"); }
    else if (in.padLost) { ++res_.padLosses; pause("Oyun kolu çıktı, lütfen tak"); }
    else if (in.pressed(Btn::Start) || in.pressed(Btn::Back)) pause("");
    if (screen_ == Screen::Paused) { paused(InputFrame{}); return; }

    const int before = stageNow();
    testTime_ += dt;
    if (testTime_ >= cfg_.testSeconds) { finishTest(true); return; }
    const int stage = stageNow();
    if (stage != before) {
        audio_.play(Sfx::Stage);
        stageBanner_ = 2;
        if (playerMode_) logMsg("  %d. dalga (%.0f C)", stage + 1, sampler_.latest().tempC);   // kart sifirlanirsa nerede oldugu bilinsin
    }
    game_->setEnemyTarget(cfg_.enemies[size_t(stage)]);
    sampler_.setTestTime(testTime_);
    gameFrame(in, dt, stage);
    if ((stageBanner_ -= dt) > 0) a_.large.draw(canvas_, std::to_string(stage + 1) + ". Dalga", 512, 90, rgb(255, 226, 130), Font::Center);
}

void App::paused(const InputFrame& in) {
    game_->drawScene(canvas_);
    std::vector<std::string> lines;
    if (!pauseWhy_.empty()) lines.push_back(pauseWhy_);
    lines.push_back("Kalan süre: " + std::to_string(int(std::ceil(cfg_.testSeconds - testTime_))) + " sn");
    drawDialog(canvas_, a_, "Duraklatıldı", lines, {{"A", "Devam et"}, {"BACK", playerMode_ ? "Testi bitir ve kaydet" : "Testten çık"}});
    if (!disp_.connected()) return;                              // ekran yokken yanlislikla devam etmesin
    if (in.pressed(Btn::A) || in.pressed(Btn::Start)) {
        rec_.breakTiming();
        disp_.takeFlips();
        sampler_.setRecording(true);
        audio_.duck(false);
        screen_ = Screen::Playing;
    } else if (in.pressed(Btn::Back)) finishTest(false);
}

void App::finishTest(bool completed) {
    sampler_.setRecording(false);
    audio_.duck(false);
    busy(playerMode_ ? "Kaydediliyor..." : "Bitti!");
    res_.completed = completed;
    res_.score = game_->score; res_.kills = game_->kills; res_.deaths = game_->deaths;
    res_.audioUnderruns = audio_.underruns() - underrunBase_;
    res_.display = disp_.describe(); res_.backend = disp_.backend();
    res_.pad = input_.padName().empty() ? (opt_.bot ? "otomatik oyuncu (bot)" : "klavye") : input_.padName();
    res_.audio = audio_.device();
    res_.loadMetrics = load_->metrics(); res_.loadNote = load_->note();
    const auto sys = sampler_.samples();
    res_.total = rec_.stats(-1, sys);
    for (int s = 0; s < STAGES; ++s) res_.stage[size_t(s)] = rec_.stats(s, sys);
    if (opt_.bot) logMsg("Bot: skor %d, yenilen %d, olum %d, ust uste gelme %d, FPS %.1f, is %.2f ms", res_.score, res_.kills, res_.deaths, overlaps_, res_.total.fps, res_.total.work);

    saveOk_ = true;
    if (playerMode_) {
        saveOk_ = saveTest(store_, cfg_, dev_, res_, rec_, sys);
        savePlayerSummary(store_, dev_, player_);
        done_[size_t(kind_)] = completed;                        // yarida birakilan bolum yeniden oynanabilir
        logMsg("Oyuncu %d %s kaydedildi (%s)%s", player_, testKey(kind_), completed ? "tamamlandi" : "yarida", saveOk_ ? "" : " - HATA VAR");
    }
    load_.reset();                                               // RAM testinin tamponlarini hemen birak
    game_.reset();
    audio_.play(Sfx::Finish);
    audio_.music(Music::Menu);
    screen_ = Screen::Result;
}

void App::autopilot() {
    if (screen_ == Screen::Menu) enterHub(opt_.playerMode);
    else if (screen_ == Screen::Hub || screen_ == Screen::Result) {
        if (autoIdx_ < opt_.tests.size()) startTest(opt_.tests[autoIdx_++]);
        else quit_ = true;
    }
}
