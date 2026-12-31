#include "bench/workload.h"

const char* testKey(TestKind k) { static const char* n[] = {"cputest", "ramtest", "graphictest"}; return n[int(k)]; }
const char* testTitle(TestKind k) { static const char* n[] = {"CPU TESTİ", "RAM TESTİ", "GRAFİK TESTİ"}; return n[int(k)]; }
const char* stageName(int s) { static const char* n[] = {"Hafif", "Orta", "Ağır"}; return n[s]; }

std::unique_ptr<Workload> makeWorkload(TestKind k, const Config& cfg) {
    return k == TestKind::Cpu ? makeCpuLoad(cfg) : k == TestKind::Ram ? makeRamLoad(cfg) : makeGraphicsLoad(cfg);
}
