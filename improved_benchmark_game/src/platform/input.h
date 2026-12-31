#pragma once
#include "platform/gamepad.h"
#include <vector>

// Gamepad (her yerde) + klavye (yalnizca PC penceresinde) -> tek tip girdi.
struct InputFrame {
    PadState s, prev;
    std::vector<uint64_t> actionTimes;
    bool quit = false, padConnected = false, padLost = false;
    bool held(Btn b) const { return s.held(b); }
    bool pressed(Btn b) const { return s.held(b) && !prev.held(b); }
    int menuX = 0, menuY = 0;                                    // yon tusu/cubuk ile menu adimi
};

class Input {
public:
    explicit Input(bool keyboard) : keyboard_(keyboard) {}
    const InputFrame& poll();
    bool keyboard() const { return keyboard_; }
    const std::string& padName() const { return pad_.name(); }
private:
    Gamepad pad_;
    bool keyboard_, wasConnected_ = false;
    InputFrame f_;
    int lastX_ = 0, lastY_ = 0;
    uint64_t repeatAt_ = 0;
};
