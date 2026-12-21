#include "SimulatedHardware.h"

#include <algorithm>

namespace dw {

namespace {
constexpr double kWaterSpecificHeat = 4186.0;  // J/(kg·°C)
constexpr double kBrokenSensorReading = -55.0; // Kopuk NTC'nin tipik okuması
}

const char* toString(Fault f) {
    switch (f) {
        case Fault::InletBlocked:     return "Su girişi tıkalı";
        case Fault::DrainBlocked:     return "Tahliye tıkalı";
        case Fault::HeaterBroken:     return "Isıtıcı bozuk";
        case Fault::Leak:             return "Sızıntı";
        case Fault::ThermostatStuck:  return "Isıtıcı rölesi yapışık";
        case Fault::TempSensorBroken: return "Sıcaklık sensörü kopuk";
    }
    return "?";
}

SimulatedHardware::SimulatedHardware() : SimulatedHardware(Config{}) {}

SimulatedHardware::SimulatedHardware(const Config& cfg) : cfg_(cfg), temp_(cfg.ambientTempC) {}

double SimulatedHardware::waterTempC() const {
    if (hasFault(Fault::TempSensorBroken)) return kBrokenSensorReading;
    return temp_;
}

void SimulatedHardware::update(double dt) {
    if (dt <= 0.0) return;

    // 1) Su alma: gelen soğuk su mevcut ısıyla karışır.
    if (inlet_ && !hasFault(Fault::InletBlocked)) {
        double add = std::min(cfg_.fillRateLps * dt, cfg_.maxLevelLiters - level_);
        if (add > 0.0) {
            double mass = level_ + cfg_.thermalMassKg;
            temp_ = (temp_ * mass + cfg_.inletWaterTempC * add) / (mass + add);
            level_ += add;
            waterUsed_ += add;
        }
    }

    // 2) Tahliye
    if (drain_) {
        energyJ_ += cfg_.drainPumpPowerW * dt;
        if (!hasFault(Fault::DrainBlocked))
            level_ = std::max(0.0, level_ - cfg_.drainRateLps * dt);
    }

    // 3) Isıtma (yapışık röle durumunda kontrol yazılımı kapatamaz)
    bool heating = (heater_ || hasFault(Fault::ThermostatStuck)) && !hasFault(Fault::HeaterBroken);
    if (heating) {
        double joules = cfg_.heaterPowerW * dt;
        energyJ_ += joules;
        temp_ += joules / ((level_ + cfg_.thermalMassKg) * kWaterSpecificHeat);
    }

    // 4) Çevreye ısı kaybı (Newton soğuma yasası)
    temp_ -= cfg_.heatLossCoeff * (temp_ - cfg_.ambientTempC) * dt;

    // 5) Diğer tüketiciler
    if (circ_) energyJ_ += cfg_.circPumpPowerW * dt;
    if (fan_)  energyJ_ += cfg_.fanPowerW * dt;
}

} // namespace dw
