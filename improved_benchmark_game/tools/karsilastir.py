#!/usr/bin/env python3
"""Iki kartin kayitlarini yan yana koyar. Yalniz standart Python 3 gerekir.

  tools/karsilastir.py RV2=yol/kayitlar RPi4=yol/kayitlar
  tools/karsilastir.py RV2=... RPi4=... --csv fark.csv     (tablo programi icin)
  tools/karsilastir.py RV2=... RPi4=... --yarim            (yarida birakilan testleri de kat)

Her sayi, oyuncularin ortalamasi ± oyuncular arasi standart sapmadir.
"""
import argparse, csv, statistics, sys
from pathlib import Path

ASAMALAR = ["genel", "hafif", "orta", "agir"]
# (sutun, ad, birim, iyi yon: +1 buyuk iyi, -1 kucuk iyi, 0 bilgi)
ORTAK = [
    ("fps_ort", "Ortalama FPS", "", 1),
    ("fps_en_kotu_yuzde1", "En kötü %1 FPS", "", 1),
    ("zamaninda_kare_yuzde", "Zamanında gelen kare", "%", 1),
    ("takilma_sayisi", "Takılma sayısı", "", -1),
    ("kare_ms_ort", "Kare süresi", "ms", -1),
    ("kare_ms_varyans", "Kare süresi varyansı", "ms²", -1),
    ("kare_ms_jitter", "Ardışık kare farkı (jitter)", "ms", -1),
    ("kare_ms_p99", "Kare süresi %99", "ms", -1),
    ("is_ms_ort", "Kare başına iş", "ms", -1),
    ("girdi_gecikme_ms_ort", "Girdi gecikmesi", "ms", -1),
    ("girdi_gecikme_ms_p95", "Girdi gecikmesi %95", "ms", -1),
    ("cpu_yuzde_ort", "CPU kullanımı", "%", -1),
    ("oyun_ram_mb", "Oyunun RAM'i", "MB", -1),
    ("ram_mb_ort", "Sistem RAM'i", "MB", -1),
    ("sicaklik_max", "En yüksek sıcaklık", "°C", -1),
    ("cpu_mhz_ort", "CPU frekansı", "MHz", 0),
]
OZEL = {
    "cputest": [("cpu_is_hizi", "CPU iş hızı", "iş/sn", 1), ("cpu_is_basina_us", "İş başına süre", "µs", -1)],
    "ramtest": [("ram_kopyalama_mb_sn", "RAM kopyalama", "MB/s", 1), ("ram_triad_mb_sn", "RAM triad", "MB/s", 1),
                ("ram_gecikme_ns", "Rastgele erişim", "ns", -1)],
    "graphictest": [("grafik_mpiksel_sn", "Piksel doldurma", "Mpx/s", 1), ("grafik_efekt_ms", "Efekt çizimi", "ms", -1)],
}
TESTLER = [("cputest", "CPU TESTİ"), ("ramtest", "RAM TESTİ"), ("graphictest", "GRAFİK TESTİ")]


def oku(yol, yarim):
    dosya = Path(yol)
    dosya = dosya / "tum_sonuclar.csv" if dosya.is_dir() else dosya
    if not dosya.is_file():
        sys.exit(f"Bulunamadı: {dosya}")
    with open(dosya, encoding="utf-8", newline="") as f:
        satirlar = list(csv.DictReader(f))
    satirlar = [s for s in satirlar if s.get("yuk_kimligi")]   # guc kesilirken yarim kalmis satirlari at
    kullan = [s for s in satirlar if yarim or s["tamamlandi"] == "1"]
    atilan = len({(s["oyuncu"], s["test"]) for s in satirlar}) - len({(s["oyuncu"], s["test"]) for s in kullan})
    return kullan, atilan


def degerler(satirlar, test, asama, sutun):
    c = []
    for s in satirlar:
        if s["test"] == test and s["asama"] == asama and s.get(sutun):
            c.append(float(s[sutun]))
    return c


def bicim(x):
    return f"{x:.0f}" if abs(x) >= 1000 else f"{x:.1f}" if abs(x) >= 100 else f"{x:.2f}"


def hucre(d):
    if not d:
        return "-"
    return bicim(statistics.fmean(d)) + (f" ± {bicim(statistics.stdev(d))}" if len(d) > 1 else "")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("kart", nargs=2, metavar="AD=KLASOR")
    p.add_argument("--csv", help="sonucu CSV olarak da yaz")
    p.add_argument("--yarim", action="store_true", help="yarida birakilan testleri de kat")
    a = p.parse_args()
    adlar, veri = [], []
    for k in a.kart:
        ad, esit, yol = k.partition("=")
        if not esit:
            sys.exit(f"AD=KLASOR bekleniyordu: {k}")
        satirlar, atilan = oku(yol, a.yarim)
        adlar.append(ad)
        veri.append(satirlar)
        cihaz = ", ".join(sorted({f"{s['cihaz']} ({s['mimari']})" for s in satirlar})) or "kayıt yok"
        print(f"{ad}: {len({s['oyuncu'] for s in satirlar})} oyuncu, {cihaz}"
              + (f"; yarım kalan {atilan} test dışarıda" if atilan else ""))
    kimlik = [{s["yuk_kimligi"] for s in v} for v in veri]
    if len(kimlik[0] | kimlik[1]) > 1:
        print("\n!!! UYARI: yük kimlikleri aynı değil (" + " / ".join(",".join(sorted(k)) or "-" for k in kimlik)
              + "). Testler farklı ayarlarla yapılmış; aşağıdaki sayılar KARŞILAŞTIRILAMAZ.")

    for sutun, ad in (("cekirdek", "çekirdek sayısı"), ("mhz_ust_sinir", "CPU frekans sınırı (MHz)")):
        k = [{s.get(sutun) or "?" for s in v} for v in veri]
        if len(k[0] | k[1]) > 1:
            print(f"\n! Koşullar eşit değil, {ad}: " + " / ".join(",".join(sorted(x)) or "-" for x in k))

    cikti = []
    for test, baslik in TESTLER:
        for asama in ("genel", "agir"):
            ns = [len(degerler(v, test, asama, "fps_ort")) for v in veri]
            if not any(ns):
                continue
            etiket = "tüm test" if asama == "genel" else "yalnız ağır aşama"
            print(f"\n{baslik} - {etiket}   (test sayısı: {ns[0]} / {ns[1]})")
            print(f"  {'':<34}{adlar[0]:>20}{adlar[1]:>20}   daha iyi")
            print("  " + "-" * 92)
            for sutun, ad, birim, yon in ORTAK + OZEL[test]:
                d = [degerler(v, test, asama, sutun) for v in veri]
                if not any(d):
                    continue
                sonuc = ""
                if yon and all(d):
                    x, y = map(statistics.fmean, d)
                    if abs(x - y) <= 0.01 * max(abs(x), abs(y)):
                        sonuc = "eşit (fark < %1)"
                    else:
                        ust = adlar[0] if (x > y) == (yon > 0) else adlar[1]
                        kucuk, buyuk = sorted((x, y))
                        sonuc = ust + (f"  ({buyuk / kucuk:.2f} kat)" if kucuk > 0 else "")
                isim = f"{ad} ({birim})" if birim else ad
                print(f"  {isim:<34}{hucre(d[0]):>20}{hucre(d[1]):>20}   {sonuc}")
        for asama in ASAMALAR:
            for sutun, ad, birim, _ in ORTAK + OZEL[test]:
                d = [degerler(v, test, asama, sutun) for v in veri]
                if any(d):
                    cikti.append([test, asama, ad, birim] + [y for x in d for y in (
                        len(x), statistics.fmean(x) if x else "", statistics.stdev(x) if len(x) > 1 else "")])
    if not cikti:
        sys.exit("Karşılaştırılacak kayıt yok.")
    if a.csv:
        with open(a.csv, "w", encoding="utf-8-sig", newline="") as f:
            w = csv.writer(f)
            w.writerow(["test", "asama", "metrik", "birim"] + [f"{n}_{e}" for n in adlar for e in ("n", "ort", "std")])
            w.writerows(cikti)
        print(f"\nYazıldı: {a.csv}")


if __name__ == "__main__":
    main()
