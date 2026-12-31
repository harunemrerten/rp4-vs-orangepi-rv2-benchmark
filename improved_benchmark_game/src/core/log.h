#pragma once
#include <string>
// Hem stderr'e hem kayit klasorundeki testbench.log dosyasina yazar.
void logOpen(const std::string& path);
void logMsg(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
