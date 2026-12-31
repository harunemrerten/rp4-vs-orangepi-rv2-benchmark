#include "core/log.h"
#include "core/clock.h"
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

static FILE* gFile = nullptr;
static bool gOpened = false;
static std::mutex gMx;
static std::string gEarly;                                      // dosya acilmadan once yazilanlar (ekran, ses aygiti)

void logOpen(const std::string& path) {
    std::lock_guard<std::mutex> l(gMx);
    if (gFile) fclose(gFile);
    gFile = fopen(path.c_str(), "a");
    if (gFile && !gEarly.empty()) { fputs(gEarly.c_str(), gFile); fflush(gFile); }
    gEarly.clear();
    gEarly.shrink_to_fit();
    gOpened = true;
}

void logMsg(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> l(gMx);
    const double t = nowNs() / 1e9;
    char line[1100];
    snprintf(line, sizeof line, "[%9.3f] %s\n", t, msg);
    fputs(line, stderr);
    if (gFile) { fputs(line, gFile); fflush(gFile); }
    else if (!gOpened) gEarly += line;
}
