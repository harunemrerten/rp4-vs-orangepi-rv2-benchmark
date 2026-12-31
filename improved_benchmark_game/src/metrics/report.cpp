#include "metrics/report.h"
#include "core/log.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>

namespace {
void add(std::string& o, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void add(std::string& o, const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    o += b;
}
// printf %-*s bayt sayar; Turkce harflerde sutun kaymasin diye harf sayarak hizalar
size_t letters(const std::string& s) { return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; })); }
std::string padR(std::string s, size_t w) { const size_t n = letters(s); return n < w ? s + std::string(w - n, ' ') : s; }
std::string padL(std::string s, size_t w) { const size_t n = letters(s); return n < w ? std::string(w - n, ' ') + s : s; }
std::string num(double v, int d) { char b[64]; snprintf(b, sizeof b, "%.*f", d, v); return b; }

std::string dateText() {
    const time_t t = time(nullptr);
    tm lt{};
    localtime_r(&t, &lt);
    if (lt.tm_year + 1900 < 2026) return "saat ayarlı değil (kartta RTC yok)";
    char b[64];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M", &lt);
    return b;
}

struct Row { const char* label; const char* unit; int digits; std::function<double(const Stats&)> get; };

void table(std::string& o, const char* title, const TestResult& r, const std::vector<Row>& rows) {
    o += "\n" + std::string(title) + "\n" + padR("", 34) + padL("GENEL", 10) + padL("Hafif", 10) + padL("Orta", 10) + padL("Ağır", 10) + "\n";
    o += std::string(74, '-') + "\n";
    for (const auto& w : rows) {
        const auto cell = [&](const Stats& s) { const double v = w.get(s); return padL(!s.frames || v < 0 ? "-" : num(v, w.digits), 10); };
        o += padR(std::string(w.label) + (*w.unit ? std::string(" (") + w.unit + ")" : ""), 34) + cell(r.total);
        for (const auto& s : r.stage) o += cell(s);
        o += "\n";
    }
}

std::string testReport(const Config& cfg, const DeviceInfo& d, const TestResult& r, double targetMs) {
    std::string o;
    const std::string line(74, '=');
    o += line + "\n  OYUNCU " + std::to_string(r.player) + "  -  " + testTitle(r.kind) + (r.completed ? "" : "   (YARIDA BIRAKILDI)") + "\n" + line + "\n";
    const auto& t = r.total;
    add(o, "Tarih        : %s\n", dateText().c_str());
    add(o, "Cihaz        : %s\n", d.model.c_str());
    add(o, "İşlemci      : %s, %d çekirdek, SIMD: %s, governor: %s\n", d.arch.c_str(), d.cores, d.simd.c_str(), d.governor.c_str());
    if (d.mhzMax <= 0) add(o, "Frekans      : bilinmiyor\n");
    else if (d.mhzMin == d.mhzMax) add(o, "Frekans      : %.0f MHz'e sabit\n", d.mhzMax);
    else add(o, "Frekans      : SABİT DEĞİL, %.0f-%.0f MHz arası değişebilir\n", d.mhzMin, d.mhzMax);
    add(o, "Bellek       : %.0f MB   Çekirdek (kernel): %s\n", d.ramMb, d.kernel.c_str());
    add(o, "Ekran        : %s  [%s]\n", r.display.c_str(), r.backend.c_str());
    add(o, "Kol / Ses    : %s / %s\n", r.pad.c_str(), r.audio.c_str());
    add(o, "İş yükü      : %s\n", cfg.loadSummary().c_str());
    add(o, "Yük kimliği  : %08x  (iki kartta aynı değilse sonuçlar karşılaştırılamaz)\n", cfg.loadHash());

    o += "\nBİR BAKIŞTA\n" + std::string(74, '-') + "\n";
    add(o, "  Ortalama %.1f FPS  |  en kötü %%1: %.1f FPS  |  zamanında kare: %%%.1f\n", t.fps, t.fps1Low, t.onTimePct);
    add(o, "  Kare süresi %.2f ± %.2f ms  |  girdi gecikmesi %s ms\n", t.mean, t.sd, t.inputs ? num(t.latMean, 1).c_str() : "-");
    add(o, "  CPU %%%.0f  |  RAM %.0f MB  |  sıcaklık %s °C\n", t.cpuTotal, t.ramUsed, t.tempMax > 0 ? num(t.tempMax, 1).c_str() : "-");

    table(o, "AKICILIK", r, {
        {"Ortalama FPS", "", 1, [](const Stats& s) { return s.fps; }},
        {"En kötü %1 kare FPS", "", 1, [](const Stats& s) { return s.fps1Low; }},
        {"En düşük anlık FPS", "", 1, [](const Stats& s) { return s.fpsMin; }},
        {"Zamanında gelen kare", "%", 1, [](const Stats& s) { return s.onTimePct; }},
        {"Takılma sayısı", "", 0, [](const Stats& s) { return double(s.stutters); }}});
    table(o, "KARE ZAMANLAMASI", r, {
        {"Ortalama kare süresi", "ms", 2, [](const Stats& s) { return s.mean; }},
        {"Varyans", "ms²", 2, [](const Stats& s) { return s.var; }},
        {"Standart sapma", "ms", 2, [](const Stats& s) { return s.sd; }},
        {"Ardışık kare farkı (jitter)", "ms", 2, [](const Stats& s) { return s.jitter; }},
        {"Ortanca", "ms", 2, [](const Stats& s) { return s.p50; }},
        {"%95'lik dilim", "ms", 2, [](const Stats& s) { return s.p95; }},
        {"%99'luk dilim", "ms", 2, [](const Stats& s) { return s.p99; }},
        {"En uzun kare", "ms", 2, [](const Stats& s) { return s.max; }}});
    table(o, "KARE BAŞINA HARCANAN İŞ SÜRESİ (ekran beklemesi hariç)", r, {
        {"Toplam iş", "ms", 2, [](const Stats& s) { return s.work; }},
        {"Toplam iş, %95'lik dilim", "ms", 2, [](const Stats& s) { return s.workP95; }},
        {"  Test yükü", "ms", 2, [](const Stats& s) { return s.load; }},
        {"  Oyun sahnesi çizimi", "ms", 2, [](const Stats& s) { return s.draw; }}});

    o += "\n" + std::string(testTitle(r.kind)) + " - DONANIM HIZI\n" + std::string(74, '-') + "\n";
    for (const auto& m : r.loadMetrics) {
        o += padR(m.label + " (" + m.unit + ")", 34) + padL(num(m.total, m.digits), 10);
        for (double v : m.stage) o += padL(v > 0 ? num(v, m.digits) : "-", 10);
        o += "\n";
    }
    o += "  Not: " + r.loadNote + "\n";

    table(o, "GİRDİ GECİKMESİ (tuşa basma -> sonucun ekrana çıkması)", r, {
        {"Ölçülen girdi sayısı", "", 0, [](const Stats& s) { return double(s.inputs); }},
        {"Ortalama", "ms", 1, [](const Stats& s) { return s.inputs ? s.latMean : -1; }},
        {"%95'lik dilim", "ms", 1, [](const Stats& s) { return s.inputs ? s.latP95 : -1; }},
        {"En yüksek", "ms", 1, [](const Stats& s) { return s.inputs ? s.latMax : -1; }}});
    table(o, "SİSTEM KULLANIMI", r, {
        {"CPU, tüm çekirdekler ortalaması", "%", 1, [](const Stats& s) { return s.cpuTotal; }},
        {"CPU, en yüksek", "%", 1, [](const Stats& s) { return s.cpuTotalMax; }},
        {"Oyunun CPU'su, 1 çekirdek=100", "%", 0, [](const Stats& s) { return s.cpuGame; }},
        {"RAM, sistem", "MB", 0, [](const Stats& s) { return s.ramUsed; }},
        {"RAM, yalnız oyun", "MB", 0, [](const Stats& s) { return s.ramGame; }},
        {"Sıcaklık, ortalama", "°C", 1, [](const Stats& s) { return s.tempMean; }},
        {"Sıcaklık, en yüksek", "°C", 1, [](const Stats& s) { return s.tempMax; }},
        {"CPU frekansı, ortalama", "MHz", 0, [](const Stats& s) { return s.freqMean; }},
        {"CPU frekansı, en düşük", "MHz", 0, [](const Stats& s) { return s.freqMin; }}});

    o += "\nTEST BİLGİSİ\n" + std::string(74, '-') + "\n";
    add(o, "Ölçülen süre / kare sayısı  : %.1f sn / %d kare (hedef kare süresi %.2f ms)\n", t.seconds, t.frames, targetMs);
    add(o, "Skor / yenilen / ölüm       : %d / %d / %d\n", r.score, r.kills, r.deaths);
    add(o, "Duraklatma                  : %d  (HDMI kopması: %d, kol kopması: %d) - bu süreler ölçüme katılmaz\n", r.pauses, r.displayLosses, r.padLosses);
    add(o, "Ses tamponu boşalması       : %u\n", r.audioUnderruns);
    return o;
}

using Col = std::pair<const char*, std::string>;
void statCols(std::vector<Col>& c, const Stats& s) {
    const auto opt = [](double v, int d) { return v < 0 ? std::string() : num(v, d); };
    const auto lat = [&](double v) { return s.inputs ? num(v, 2) : std::string(); };
    const std::vector<Col> v{
        {"sure_sn", num(s.seconds, 2)}, {"kare_sayisi", std::to_string(s.frames)},
        {"fps_ort", num(s.fps, 2)}, {"fps_en_kotu_yuzde1", num(s.fps1Low, 2)}, {"fps_min", num(s.fpsMin, 2)},
        {"zamaninda_kare_yuzde", num(s.onTimePct, 2)}, {"takilma_sayisi", std::to_string(s.stutters)},
        {"kare_ms_ort", num(s.mean, 3)}, {"kare_ms_varyans", num(s.var, 3)}, {"kare_ms_std", num(s.sd, 3)}, {"kare_ms_jitter", num(s.jitter, 3)},
        {"kare_ms_p50", num(s.p50, 3)}, {"kare_ms_p95", num(s.p95, 3)}, {"kare_ms_p99", num(s.p99, 3)}, {"kare_ms_max", num(s.max, 3)},
        {"is_ms_ort", num(s.work, 3)}, {"is_ms_p95", num(s.workP95, 3)}, {"yuk_ms_ort", num(s.load, 3)}, {"cizim_ms_ort", num(s.draw, 3)},
        {"girdi_sayisi", std::to_string(s.inputs)}, {"girdi_gecikme_ms_ort", lat(s.latMean)}, {"girdi_gecikme_ms_p95", lat(s.latP95)}, {"girdi_gecikme_ms_max", lat(s.latMax)},
        {"cpu_yuzde_ort", num(s.cpuTotal, 1)}, {"cpu_yuzde_max", num(s.cpuTotalMax, 1)}, {"oyun_cpu_yuzde", num(s.cpuGame, 1)},
        {"ram_mb_ort", num(s.ramUsed, 1)}, {"ram_mb_max", num(s.ramUsedMax, 1)}, {"oyun_ram_mb", num(s.ramGame, 1)},
        {"sicaklik_ort", opt(s.tempMean, 1)}, {"sicaklik_max", opt(s.tempMax, 1)}, {"cpu_mhz_ort", opt(s.freqMean, 0)}, {"cpu_mhz_min", opt(s.freqMin, 0)}};
    c.insert(c.end(), v.begin(), v.end());
}
std::string csvText(std::string s) {
    for (char& c : s) if (c == ',' || c == '"' || c == '\n') c = ' ';
    return s;
}

const char* const kLoadKeys[] = {"cpu_is_hizi", "cpu_is_basina_us", "ram_kopyalama_mb_sn", "ram_triad_mb_sn", "ram_gecikme_ns",
                                 "grafik_mpiksel_sn", "grafik_sprite_kare", "grafik_efekt_ms"};

std::string summaryRow(const Config& cfg, const DeviceInfo& d, const TestResult& r, int stage, std::string& header) {
    const Stats& s = stage < 0 ? r.total : r.stage[size_t(stage)];
    char hash[16];
    snprintf(hash, sizeof hash, "%08x", cfg.loadHash());
    std::vector<Col> c{{"oyuncu", std::to_string(r.player)}, {"test", testKey(r.kind)}, {"asama", stage < 0 ? "genel" : stage == 0 ? "hafif" : stage == 1 ? "orta" : "agir"},
                       {"cihaz", csvText(d.model)}, {"mimari", d.arch}, {"tamamlandi", r.completed ? "1" : "0"}};
    statCols(c, s);
    for (const char* k : kLoadKeys) {
        std::string v;
        for (const auto& m : r.loadMetrics)
            if (m.key == k) { const double x = stage < 0 ? m.total : m.stage[size_t(stage)]; if (x > 0) v = num(x, 2); }
        c.push_back({k, v});
    }
    const std::vector<Col> tail{{"skor", std::to_string(r.score)}, {"yenilen", std::to_string(r.kills)}, {"olum", std::to_string(r.deaths)},
                                {"duraklatma", std::to_string(r.pauses)}, {"hdmi_kopma", std::to_string(r.displayLosses)}, {"kol_kopma", std::to_string(r.padLosses)},
                                {"ses_bosalma", std::to_string(r.audioUnderruns)}, {"yuk_kimligi", hash}, {"cekirdek", std::to_string(d.cores)}, {"mhz_ust_sinir", num(d.mhzMax, 0)}};
    c.insert(c.end(), tail.begin(), tail.end());
    header.clear();
    std::string row;
    for (const auto& [k, v] : c) { header += (header.empty() ? "" : ",") + std::string(k); row += (&k == &c.front().first ? "" : ",") + v; }
    header += "\n";
    return row + "\n";
}

const char* const kReadme =
"BU KLASÖRDE NE VAR?\n"
"===================\n"
"tum_sonuclar.csv              Bütün oyuncular + testler tek tabloda (karşılaştırma için bunu kullan).\n"
"                              Her test 4 satır: genel, hafif, orta, agir.\n"
"oyuncuN/oyuncuN_ozet.txt      Oyuncunun üç testi yan yana.\n"
"oyuncuN/oyuncuN_cputest.txt   Tek testin okunabilir raporu (ramtest ve graphictest de aynı).\n"
"   ..._yarim1...              Yarıda bırakılıp sonra yeniden oynanan testin eski kaydı.\n"
"   ..._saniyelik.csv          Saniye saniye: FPS, kare süresi, CPU, RAM, sıcaklık.\n"
"   ..._kareler.csv            Ham veri: her kare bir satır.\n"
"\n"
"TERİMLER\n"
"--------\n"
"FPS                   Saniyede ekrana çıkan kare. Kare süresi = 1000 / FPS (ms).\n"
"En kötü %1 FPS        En yavaş %1'lik karelerin ortalaması. Hissedilen takılmayı ortalama FPS'ten iyi gösterir.\n"
"Varyans / std / jitter Kare zamanlamasının tutarlılığı. Küçük = daha akıcı.\n"
"Zamanında kare        Hedef sürenin (60 Hz'de 16.67 ms) en çok 1.5 katında gelen karelerin yüzdesi.\n"
"Takılma               Hedef sürenin 2.5 katından uzun süren kare.\n"
"İş süresi             Karenin hesap + çizim süresi, ekran beklemesi hariç. İki kart da 60 FPS'e ulaşsa bile\n"
"                      hangisinin daha rahat olduğunu gösterir.\n"
"Girdi gecikmesi       Kolun olayının çekirdeğe ulaşmasından, sonucu içeren karenin ekrana çıkmasına kadar geçen süre.\n"
"                      Kolun kendi USB gecikmesi ve panelin piksel tepkisi dahil değildir (iki kartta da aynı donanım).\n"
"Yük kimliği           İş yükü ayarlarının özeti. İki kartta farklıysa sonuçlar karşılaştırılamaz.\n";
}  // namespace

bool saveTest(const PlayerStore& st, const Config& cfg, const DeviceInfo& dev, const TestResult& r, const Recorder& rec, const std::vector<SysSample>& sys) {
    const std::string base = st.dir(r.player) + "/oyuncu" + std::to_string(r.player) + "_" + testKey(r.kind);
    std::error_code ec;
    if (std::filesystem::exists(base + ".txt", ec)) {            // yarida birakilip yeniden oynanan bolum: eskisini ezme
        int n = 1;
        while (std::filesystem::exists(base + "_yarim" + std::to_string(n) + ".txt", ec)) ++n;
        for (const char* e : {".txt", "_saniyelik.csv", "_kareler.csv"}) std::filesystem::rename(base + e, base + "_yarim" + std::to_string(n) + e, ec);
    }
    bool ok = writeFileSafely(base + ".txt", testReport(cfg, dev, r, rec.targetMs()));

    // saniyelik ozet
    std::string o = "saniye,asama,fps,kare_ms_ort,kare_ms_max,is_ms_ort,cpu_yuzde,oyun_cpu_yuzde,ram_mb,oyun_ram_mb,sicaklik,cpu_mhz,dusman\n";
    const auto& f = rec.frames();
    size_t si = 0;
    for (size_t i = 0; i < f.size();) {
        const int sec = int(f[i].t);
        double sum = 0, mx = 0, wk = 0;
        size_t j = i;
        for (; j < f.size() && int(f[j].t) == sec; ++j) { sum += f[j].frameMs; mx = std::max(mx, f[j].frameMs); wk += f[j].workMs; }
        while (si + 1 < sys.size() && sys[si + 1].t <= sec + 1) ++si;
        const double n = double(j - i);
        const SysSample s = sys.empty() ? SysSample{} : sys[si];
        add(o, "%d,%s,%.1f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,", sec, f[i].stage == 0 ? "hafif" : f[i].stage == 1 ? "orta" : "agir",
            n * 1000 / sum, sum / n, mx, wk / n, s.cpuTotal, s.cpuGame, s.ramUsedMb, s.ramGameMb);
        o += (s.tempC > 0 ? num(s.tempC, 1) : "") + "," + (s.freqMhz > 0 ? num(s.freqMhz, 0) : "") + "," + std::to_string(f[i].enemies) + "\n";
        i = j;
    }
    ok &= writeFileSafely(base + "_saniyelik.csv", o);

    if (cfg.frameCsv && st.freeMb() > 8) {                       // kart dolmaya yakinsa ham veriden vazgec, raporlar sigsin
        o = "zaman_sn,asama,kare_ms,is_ms,yuk_ms,cizim_ms,girdi_gecikme_ms\n";
        o.reserve(f.size() * 48);
        for (const auto& x : f) {
            add(o, "%.3f,%d,%.2f,%.2f,%.2f,%.2f,", x.t, x.stage + 1, x.frameMs, x.workMs, x.loadMs, x.drawMs);
            if (x.latencyMs >= 0) add(o, "%.2f", x.latencyMs);
            o += "\n";
        }
        ok &= writeFileSafely(base + "_kareler.csv", o);
    } else if (cfg.frameCsv) logMsg("Disk dolmak uzere: kare kare CSV yazilmadi");

    std::string header, rows;
    for (int s = -1; s < STAGES; ++s) if (s < 0 || r.stage[size_t(s)].frames) rows += summaryRow(cfg, dev, r, s, header);
    const std::string all = st.root() + "/tum_sonuclar.csv";
    ok &= appendFileSafely(all, (std::filesystem::exists(all, ec) ? "" : header) + rows);
    if (!std::filesystem::exists(st.root() + "/OKU_BENI.txt", ec)) writeFileSafely(st.root() + "/OKU_BENI.txt", kReadme);
    return ok;
}

SavedTests loadPlayerTests(const PlayerStore& st, int player) {
    SavedTests out;
    std::ifstream f(st.root() + "/tum_sonuclar.csv");
    const auto split = [](const std::string& l) {
        std::vector<std::string> v{""};
        for (char c : l) if (c == ',') v.emplace_back(); else if (c != '\r') v.back() += c;
        return v;
    };
    std::string line;
    if (!std::getline(f, line)) return out;
    const auto head = split(line);
    while (std::getline(f, line)) {
        const auto v = split(line);
        if (v.size() != head.size()) continue;                   // guc kesilirken yarim kalmis satir
        std::map<std::string, std::string> m;
        for (size_t i = 0; i < v.size(); ++i) m[head[i]] = v[i];
        if (m["oyuncu"] != std::to_string(player) || m["asama"] != "genel") continue;
        for (int k = 0; k < 3; ++k) if (m["test"] == testKey(TestKind(k))) { out[size_t(k)] = std::move(m); break; }
    }
    return out;
}

void savePlayerSummary(const PlayerStore& st, const DeviceInfo& d, int player) {
    const SavedTests all = loadPlayerTests(st, player);          // onceki acilista oynananlar da tabloda olsun
    std::vector<int> have;
    for (int k = 0; k < 3; ++k) if (!all[size_t(k)].empty()) have.push_back(k);
    std::string o = "OYUNCU " + std::to_string(player) + " ÖZETİ  -  " + d.model + " (" + d.arch + ")\nTarih: " + dateText() + "\n\n" + padR("", 34);
    for (int k : have) o += padL(testTitle(TestKind(k)), 15);
    o += "\n" + std::string(34 + 15 * have.size(), '-') + "\n";
    static const struct { const char* label; const char* key; int digits; } rows[] = {
        {"Ortalama FPS", "fps_ort", 1}, {"En kötü %1 kare FPS", "fps_en_kotu_yuzde1", 1}, {"Kare süresi (ms)", "kare_ms_ort", 2},
        {"Kare süresi varyansı (ms²)", "kare_ms_varyans", 2}, {"Zamanında gelen kare (%)", "zamaninda_kare_yuzde", 1},
        {"Kare başına iş süresi (ms)", "is_ms_ort", 2}, {"Girdi gecikmesi (ms)", "girdi_gecikme_ms_ort", 1},
        {"CPU kullanımı (%)", "cpu_yuzde_ort", 1}, {"RAM kullanımı (MB)", "ram_mb_ort", 0},
        {"En yüksek sıcaklık (°C)", "sicaklik_max", 1}, {"Skor", "skor", 0}};
    for (const auto& w : rows) {
        o += padR(w.label, 34);
        for (int k : have) { const auto& v = all[size_t(k)].at(w.key); o += padL(v.empty() ? "-" : num(atof(v.c_str()), w.digits), 15); }
        o += "\n";
    }
    o += padR("Durum", 34);
    for (int k : have) o += padL(isCompleted(all[size_t(k)]) ? "tamamlandı" : "yarıda", 15);
    writeFileSafely(st.dir(player) + "/oyuncu" + std::to_string(player) + "_ozet.txt", o + "\n");
}
