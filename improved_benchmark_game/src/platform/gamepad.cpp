#include "platform/gamepad.h"
#include "core/clock.h"
#include "core/log.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

static bool bit(const unsigned long* a, int b) { return a[size_t(b) / (8 * sizeof(long))] >> (size_t(b) % (8 * sizeof(long))) & 1ul; }
using KeyBits = unsigned long[KEY_CNT / (8 * sizeof(long)) + 1];
using AbsBits = unsigned long[ABS_CNT / (8 * sizeof(long)) + 1];

Gamepad::~Gamepad() { if (fd_ >= 0) close(fd_); }

void Gamepad::poll() {
    const uint64_t t = nowNs();
    if (fd_ >= 0) { readAll(); return; }
    // Takilma bildirimi gelince hemen, gelmese de saniyede bir taranir
    if (uevent_.drainFor("input")) { rejected_.clear(); nextScan_ = std::min<uint64_t>(nextScan_, t + 50000000ull); }
    if (t < nextScan_) return;
    nextScan_ = t + 1000000000ull;
    scan();
}

void Gamepad::scan() {
    DIR* d = opendir("/dev/input");
    if (!d) return;
    std::vector<std::string> nodes;
    while (dirent* e = readdir(d))
        if (!strncmp(e->d_name, "event", 5)) nodes.push_back(std::string("/dev/input/") + e->d_name);
    closedir(d);
    std::sort(nodes.begin(), nodes.end());
    for (auto it = rejected_.begin(); it != rejected_.end();)
        it = std::binary_search(nodes.begin(), nodes.end(), *it) ? std::next(it) : rejected_.erase(it);
    for (const auto& n : nodes) {
        if (rejected_.count(n)) continue;
        if (tryOpen(n)) return;
        rejected_.insert(n);
    }
}

bool Gamepad::tryOpen(const std::string& path) {
    const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    KeyBits keys{};
    AbsBits abs{};
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
    const bool pad = bit(keys, BTN_GAMEPAD), joy = bit(keys, BTN_JOYSTICK);
    if (!(pad || joy) || !bit(abs, ABS_X) || !bit(abs, ABS_Y)) { close(fd); return false; }

    input_id id{};
    ioctl(fd, EVIOCGID, &id);
    char nm[128] = "?";
    ioctl(fd, EVIOCGNAME(sizeof nm), nm);
    const int clk = CLOCK_MONOTONIC;
    ioctl(fd, EVIOCSCLOCKID, &clk);
    // D modunda dugmeler sirali numaralanir; xpad (X modu) ise BTN_C'yi hic bildirmez
    sequential_ = joy || bit(keys, BTN_C) || (id.vendor == 0x046d && id.product == 0xc216);
    base_ = joy ? BTN_JOYSTICK : BTN_GAMEPAD;
    axes_ = {};
    for (int a = 0; a < 64; ++a)
        if (bit(abs, a)) {
            input_absinfo ai{};
            if (ioctl(fd, EVIOCGABS(unsigned(a)), &ai) == 0) axes_[size_t(a)] = {ai.minimum, ai.maximum};
        }
    fd_ = fd;
    name_ = nm;
    st_ = {};
    raw_ = {};
    refreshAll();
    actions_.clear();
    logMsg("Oyun kolu baglandi: %s [%04x:%04x, %s modu]", nm, id.vendor, id.product, sequential_ ? "D" : "X");
    return true;
}

void Gamepad::closePad(const char* why) {
    logMsg("Oyun kolu ayrildi: %s", why);
    close(fd_);
    fd_ = -1;
    st_ = {};                                                    // basili kalmis dugme birakma
    stickActive_ = false;
    rejected_.clear();
    nextScan_ = nowNs() + 200000000ull;
}

void Gamepad::refreshAll() {                                     // baglanma ve SYN_DROPPED sonrasi tam durum
    unsigned long keys[KEY_CNT / (8 * sizeof(long)) + 1]{};
    if (ioctl(fd_, EVIOCGKEY(sizeof keys), keys) >= 0)
        for (int c = base_; c < base_ + 16; ++c) onKey(c, bit(keys, c), 0);
    for (int a : {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y}) {
        input_absinfo ai{};
        if (axes_[size_t(a)].max != axes_[size_t(a)].min && ioctl(fd_, EVIOCGABS(unsigned(a)), &ai) == 0) onAbs(a, ai.value, 0);
    }
}

void Gamepad::readAll() {
    input_event ev[32];
    for (;;) {
        const ssize_t n = read(fd_, ev, sizeof ev);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno != EAGAIN) closePad(strerror(errno));      // kablo cekilince ENODEV gelir
            return;
        }
        if (n == 0) return;
        for (size_t i = 0; i < size_t(n) / sizeof(input_event); ++i) {
            const uint64_t ts = uint64_t(ev[i].input_event_sec) * 1000000000ull + uint64_t(ev[i].input_event_usec) * 1000ull;
            if (ev[i].type == EV_KEY && ev[i].value != 2) onKey(ev[i].code, ev[i].value, ts);
            else if (ev[i].type == EV_ABS) onAbs(ev[i].code, ev[i].value, ts);
            else if (ev[i].type == EV_SYN && ev[i].code == SYN_DROPPED) refreshAll();
        }
    }
}

void Gamepad::onKey(int code, bool on, uint64_t ts) {
    Btn b = Btn::Count;
    if (sequential_) {
        static const Btn order[] = {Btn::X, Btn::A, Btn::B, Btn::Y, Btn::LB, Btn::RB, Btn::LT, Btn::RT, Btn::Back, Btn::Start};
        const int i = code - base_;
        if (i >= 0 && i < 10) b = order[i];
    } else switch (code) {
        case BTN_A: b = Btn::A; break;
        case BTN_B: b = Btn::B; break;
        case BTN_X: b = Btn::X; break;
        case BTN_Y: b = Btn::Y; break;
        case BTN_TL: b = Btn::LB; break;
        case BTN_TR: b = Btn::RB; break;
        case BTN_SELECT: b = Btn::Back; break;
        case BTN_START: b = Btn::Start; break;
        default: break;
    }
    if (b == Btn::Count) return;
    if (on && !st_.held(b) && ts) actions_.push_back(ts);
    st_.down[size_t(b)] = on;
}

void Gamepad::onAbs(int code, int value, uint64_t ts) {
    if (code < 0 || code >= 64) return;
    const Axis a = axes_[size_t(code)];
    auto dir = [&](Btn neg, Btn pos) {
        const bool n = value < 0, p = value > 0;
        if (((n && !st_.held(neg)) || (p && !st_.held(pos))) && ts) actions_.push_back(ts);
        st_.down[size_t(neg)] = n;
        st_.down[size_t(pos)] = p;
    };
    if (code == ABS_HAT0X) return dir(Btn::Left, Btn::Right);
    if (code == ABS_HAT0Y) return dir(Btn::Up, Btn::Down);
    if (a.max <= a.min) return;
    const float v = (float(value) - float(a.min)) / float(a.max - a.min) * 2.f - 1.f;
    int slot = -1;
    if (code == ABS_X) slot = 0;
    else if (code == ABS_Y) slot = 1;
    else if (code == (sequential_ ? ABS_Z : ABS_RX)) slot = 2;
    else if (code == (sequential_ ? ABS_RZ : ABS_RY)) slot = 3;
    else if (!sequential_ && (code == ABS_Z || code == ABS_RZ)) {
        st_.down[size_t(code == ABS_Z ? Btn::LT : Btn::RT)] = v > -0.2f;
        return;
    }
    if (slot < 0) return;
    raw_[size_t(slot)] = v;
    auto stick = [](float x, float y, float& ox, float& oy) {    // dairesel olu bolge
        const float m = std::sqrt(x * x + y * y), dead = 0.22f;
        const float k = m < dead ? 0.f : std::min(1.f, (m - dead) / (0.95f - dead)) / m;
        ox = x * k; oy = y * k;
    };
    stick(raw_[0], raw_[1], st_.lx, st_.ly);
    stick(raw_[2], raw_[3], st_.rx, st_.ry);
    if (slot < 2) {                                              // cubuk durgunken itilme ani = bir oyuncu eylemi
        const float m = std::hypot(st_.lx, st_.ly);
        if (!stickActive_ && m > 0.35f) { stickActive_ = true; if (ts) actions_.push_back(ts); }
        else if (stickActive_ && m < 0.15f) stickActive_ = false;
    }
}
