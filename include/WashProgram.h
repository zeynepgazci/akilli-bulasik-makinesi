#pragma once

#include "Types.h"

#include <string>
#include <vector>

namespace dw {

/// Bir fazın parametreleri.
struct PhaseSpec {
    Phase  phase;
    double waterLiters;  // Alınacak su miktarı (kurutmada 0)
    double targetTempC;  // Hedef sıcaklık (0 = ısıtma yok)
    int    durationSec;  // Sirkülasyon / kurutma süresi
};

/// Kullanıcının seçebileceği ek seçenekler.
struct WashOptions {
    bool halfLoad     = false;  // Yarım yük: daha az su, daha kısa süre
    bool extraDry     = false;  // Ekstra kurutma: daha uzun ve sıcak kurutma
    int  delayMinutes = 0;      // Gecikmeli başlatma (dakika)
};

/// Bir yıkama programı (ör. Eko 50°C).
struct WashProgram {
    std::string id;           // Komut satırında kullanılan kısa ad (ör. "eko")
    std::string name;         // Görünen ad
    std::string description;
    std::vector<PhaseSpec> phases;

    /// Seçenekler uygulanmış yeni bir kopya döndürür.
    WashProgram withOptions(const WashOptions& options) const;

    /// Program geçerliyse boş string, değilse hata mesajı döndürür.
    std::string validate() const;

    double totalWaterLiters() const;
};

/// Makinede tanımlı programlar.
class ProgramLibrary {
public:
    static const std::vector<WashProgram>& all();
    static const WashProgram* find(const std::string& id);
};

} // namespace dw
