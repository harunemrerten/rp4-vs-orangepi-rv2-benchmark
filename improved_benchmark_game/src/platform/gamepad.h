#pragma once
#include "platform/uevent.h"
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

enum class Btn { A, B, X, Y, LB, RB, LT, RT, Back, Start, Up, Down, Left, Right, Count };

struct PadState {
    float lx = 0, ly = 0, rx = 0, ry = 0;                        // -1..1, olu bolge uygulanmis
    std::array<bool, size_t(Btn::Count)> down{};
    bool held(Btn b) const { return down[size_t(b)]; }
};

// Logitech F310'u (X ve D modu) dogrudan evdev'den okur. SDL yerine bunun kullanilma nedeni:
// cekirdegin olay zaman damgasi alinir, boylece girdi gecikmesi gercekten olculebilir.
class Gamepad {
public:
    ~Gamepad();
    void poll();                                                 // her karede bir kez
    bool connected() const { return fd_ >= 0; }
    const std::string& name() const { return name_; }
    const PadState& state() const { return st_; }
    std::vector<uint64_t> takeActionTimes() { return std::move(actions_); }   // basma/yon degisimi zamanlari (ns)

private:
    void scan();
    bool tryOpen(const std::string& path);
    void closePad(const char* why);
    void readAll();
    void onKey(int code, bool on, uint64_t ts);
    void onAbs(int code, int value, uint64_t ts);
    void refreshAll();
    struct Axis { int min = 0, max = 0; };
    int fd_ = -1;
    bool sequential_ = false;                                    // D (DirectInput) modu dugme dizilimi
    int base_ = 0;
    std::string name_;
    std::set<std::string> rejected_;                             // kol olmadigi bilinen aygitlar: tekrar tekrar acmak ~50 ms takilma yapar
    std::array<Axis, 64> axes_{};
    std::array<float, 4> raw_{};
    bool stickActive_ = false;
    PadState st_;
    std::vector<uint64_t> actions_;
    uint64_t nextScan_ = 0;
    UeventSocket uevent_;
};
