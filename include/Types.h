#pragma once

#include <string>

namespace dw {

/// Makinenin üst seviye durumu (durum makinesinin durumları).
enum class MachineState {
    Idle,          // Beklemede, program seçilebilir
    DelayedStart,  // Gecikmeli başlatma geri sayımı
    Running,       // Program çalışıyor
    Paused,        // Kullanıcı veya kapı tarafından duraklatıldı
    Cancelling,    // İptal edildi, su tahliye ediliyor
    Finished,      // Program başarıyla tamamlandı
    Error          // Arıza oluştu, servis/sıfırlama gerekli
};

/// Bir yıkama programını oluşturan fazlar.
enum class Phase {
    PreWash,   // Ön yıkama
    MainWash,  // Ana yıkama (deterjan)
    Rinse,     // Soğuk durulama
    HotRinse,  // Sıcak durulama (parlatıcı)
    Drying     // Kurutma
};

/// Her fazın içindeki alt adımlar.
enum class Step {
    None,
    Fill,   // Su alma
    Heat,   // Isıtma
    Wash,   // Sirkülasyon (yıkama / durulama)
    Drain,  // Tahliye
    Dry     // Kurutma
};

/// Arıza kodları (gerçek makinelerdeki E1, E2 ... kodlarına benzer).
enum class ErrorCode {
    None,
    FillTimeout,    // E1
    DrainTimeout,   // E2
    HeaterFailure,  // E3
    Leak,           // E4
    Overheat,       // E5
    SensorFailure   // E6
};

std::string toString(MachineState s);
std::string toString(Phase p);
std::string toString(Step s);
std::string toString(ErrorCode e);

/// "E1", "E2" ... biçiminde kısa arıza kodu.
std::string errorCodeShort(ErrorCode e);

/// Kullanıcıya gösterilecek çözüm önerisi.
std::string errorAdvice(ErrorCode e);

/// Saniyeyi "SS:DD:ss" biçimine çevirir.
std::string formatDuration(double seconds);

/// Sabit ondalık basamaklı sayı biçimlendirme.
std::string fixed(double value, int precision = 1);

} // namespace dw
