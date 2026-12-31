#pragma once
#include <string>

// Oyuncu numaralarini kalici tutar. Numara, diskteki oyuncuN klasorleri + sayac dosyasindan bulunur;
// cihaz fisten cekilse bile siradaki oyuncu her zaman bir fazlasidir, eski kayit ezilmez.
class PlayerStore {
public:
    explicit PlayerStore(std::string root);
    int nextNumber() const;
    int claimNext();                                             // klasoru acar, numarayi kullanilmis sayar
    std::string dir(int player) const { return root_ + "/oyuncu" + std::to_string(player); }
    const std::string& root() const { return root_; }
    double freeMb() const;
    bool writable() const { return ok_; }

private:
    std::string root_;
    bool ok_ = false;
};

// Dosyayi once gecici adla yazip diske isletir, sonra yerine koyar: elektrik kesilse yarim dosya kalmaz.
bool writeFileSafely(const std::string& path, const std::string& content);
bool appendFileSafely(const std::string& path, const std::string& content);
