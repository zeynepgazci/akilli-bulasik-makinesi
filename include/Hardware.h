#pragma once

namespace dw {

/// Donanım soyutlama katmanı (HAL).
///
/// Kontrol yazılımı (Dishwasher) donanıma yalnızca bu arayüz üzerinden
/// erişir. Böylece aynı kontrol kodu hem simülasyonda hem de gerçek bir
/// mikrodenetleyici üzerinde (ör. GPIO/ADC sürücüleriyle) çalışabilir.
class IHardware {
public:
    virtual ~IHardware() = default;

    // --- Aktüatörler ---
    virtual void setInletValve(bool open)   = 0;  // Su giriş valfi
    virtual void setDrainPump(bool on)      = 0;  // Tahliye pompası
    virtual void setCirculationPump(bool on) = 0; // Sirkülasyon (yıkama) pompası
    virtual void setHeater(bool on)         = 0;  // Isıtıcı rezistans
    virtual void setDryingFan(bool on)      = 0;  // Kurutma fanı
    virtual void dispenseDetergent()        = 0;  // Deterjan haznesini aç
    virtual void dispenseRinseAid()         = 0;  // Parlatıcı ver

    // --- Sensörler ---
    virtual double waterLevelLiters() const = 0;  // Basınç sensörü (seviye)
    virtual double waterTempC() const       = 0;  // NTC sıcaklık sensörü
    virtual bool   doorClosed() const       = 0;  // Kapı kilit anahtarı
    virtual bool   leakDetected() const     = 0;  // Taban şamandırası (Aquastop)

    // --- Sayaçlar ---
    virtual double waterMeterLiters() const = 0;  // Debimetre (toplam su)
    virtual double energyMeterKWh() const   = 0;  // Enerji sayacı (toplam)
};

} // namespace dw
