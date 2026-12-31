#pragma once
#include "bench/workload.h"
#include "core/config.h"
#include "core/log.h"
#include "game/game.h"
#include "metrics/player_store.h"
#include "metrics/report.h"
#include "platform/display.h"
#include "platform/input.h"
#include "ui/hud.h"
#include <memory>
#include <optional>

struct Options {
    bool bot = false;                                            // insansiz kosu: testleri sirayla oynar ve cikar
    bool playerMode = false;                                     // --mod oyuncu
    std::vector<TestKind> tests{TestKind::Cpu, TestKind::Ram, TestKind::Graphics};
    std::string shotDir;                                         // ekran goruntusu klasoru (BMP)
    int shotEvery = 0;                                           // kare
};

// Ekran akisi: Ana menu -> (Normal | Oyuncu) test secimi -> hazirlik -> test -> sonuc -> secim ...
class App {
public:
    App(const Config& cfg, const Options& opt, Display& d, Input& in, Audio& au, const Assets& a, bool onBoard);
    int run(const volatile int& stopSignal);

private:
    enum class Screen { Menu, Controls, AskResume, Hub, ConfirmLeave, Countdown, Playing, Paused, Result, PowerOff };
    // --- ekranlar (screens.cpp)
    void menuScreen(const InputFrame& in, float dt);
    void controlsScreen(const InputFrame& in, float dt);
    void askResumeScreen(const InputFrame& in, float dt);
    void hubScreen(const InputFrame& in, float dt);
    void confirmLeaveScreen(const InputFrame& in);
    void resultScreen(const InputFrame& in);
    void background(float dt);
    void busy(const std::string& text);
    void padWarning(const InputFrame& in);
    // --- test akisi (app.cpp)
    void openPlayerMode();
    void enterHub(bool playerMode, int resumePlayer = 0);
    void leaveSession();
    void startTest(TestKind k);
    void countdown(const InputFrame& in, float dt);
    void playing(const InputFrame& in, float dt);
    void paused(const InputFrame& in);
    void pause(const std::string& why);
    void finishTest(bool completed);
    void gameFrame(const InputFrame& in, float dt, int stage);
    void autopilot();
    bool allDone() const { return done_[0] && done_[1] && done_[2]; }
    int doneCount() const { return done_[0] + done_[1] + done_[2]; }
    int stageNow() const { return std::min(STAGES - 1, int(testTime_ / (cfg_.testSeconds / double(STAGES)))); }

    const Config& cfg_;
    const Options& opt_;
    Display& disp_;
    Input& input_;
    Audio& audio_;
    const Assets& a_;
    const bool onBoard_;
    Canvas canvas_{SCREEN_W, SCREEN_H};
    PlayerStore store_;
    DeviceInfo dev_;
    SysSampler sampler_;
    World worlds_[3];

    Screen screen_ = Screen::Menu;
    bool quit_ = false, playerMode_ = false, saveOk_ = true;
    int menuSel_ = 0, hubSel_ = 0, player_ = 0, nextPlayer_ = 0, unfinished_ = 0;   // player_ 0: bu oturumda henuz test baslamadi
    std::array<bool, 3> done_{};                                 // sonuna kadar oynanan bolumler
    float bgTime_ = 0;

    TestKind kind_ = TestKind::Cpu;
    std::unique_ptr<Workload> load_;
    std::optional<Game> game_;
    Recorder rec_;
    TestResult res_;
    double testTime_ = 0, count_ = 0, fps_ = 0, workMs_ = 0;
    float stageBanner_ = 0, botTime_ = 0;
    std::string pauseWhy_;
    uint32_t underrunBase_ = 0;
    int overlaps_ = 0;
    SubmitInfo cur_;
    size_t autoIdx_ = 0;
};
const char* levelName(TestKind k);                               // oyuncuya gosterilen bolum adi
