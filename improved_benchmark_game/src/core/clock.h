#pragma once
// Tum olcumler CLOCK_MONOTONIC uzerinden: DRM flip zamani ve evdev olay zamani da ayni saati kullanir.
#include <cstdint>
#include <ctime>

inline uint64_t nowNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return uint64_t(t.tv_sec) * 1000000000ull + uint64_t(t.tv_nsec);
}
inline double nsToMs(uint64_t ns) { return double(ns) / 1e6; }
inline void sleepNs(uint64_t ns) {
    timespec t{time_t(ns / 1000000000ull), long(ns % 1000000000ull)};
    nanosleep(&t, nullptr);
}
