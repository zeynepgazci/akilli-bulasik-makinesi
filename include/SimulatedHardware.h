#pragma once

#include "Hardware.h"

#include <set>

namespace dw {

/// Test ve demo amacıyla donanıma enjekte edilebilen arızalar.
enum class Fault {
    InletBlocked,      // Musluk kapalı / giriş filtresi tıkalı  -> E1
    DrainBlocked,      // Tahliye filtresi tıkalı                -> E2
    HeaterBroken,      // Rezistans yanmış                       -> E3
    Leak,              // Sızıntı                                -> E4
    ThermostatStuck,   // Isıtıcı rölesi kapalı konumda yapışmış -> E5
    TempSensorBroken   // NTC kablosu kopuk                      -> E6
};

const char* toString(Fault f);

/// Basit fiziksel modelle çalışan sanal donanım.
///
/// Su seviyesi, sıcaklık (ısıtma + çevreye ısı kaybı + soğuk su karışımı),
/// su ve enerji tüketimi her update() çağrısında hesaplanır.
class SimulatedHardware : public IHardware {
public:
    struct Config {
        double fillRateLps       = 0.25;   // Su alma hızı (L/s)
        double drainRateLps      = 0.5;    // Tahliye hızı (L/s)
        double heaterPowerW      = 2000.0;
        double circPumpPowerW    = 40.0;
        double drainPumpPowerW   = 30.0;
        double fanPowerW         = 15.0;
        double ambientTempC      = 20.0;
        double inletWaterTempC   = 15.0;
        double heatLossCoeff     = 0.0006; // 1/s, Newton soğuma katsayısı
        double thermalMassKg     = 2.0;    // Hazne + bulaşıkların su eşdeğeri kütlesi
        double maxLevelLiters    = 8.0;    // Taşma sınırı
    };

    SimulatedHardware();
    explicit SimulatedHardware(const Config& cfg);

    /// Fizik modelini dt saniye ilerletir.
    void update(double dtSeconds);

    // IHardware
    void setInletValve(bool open) override     { inlet_ = open; }
    void setDrainPump(bool on) override        { drain_ = on; }
    void setCirculationPump(bool on) override  { circ_ = on; }
    void setHeater(bool on) override           { heater_ = on; }
    void setDryingFan(bool on) override        { fan_ = on; }
    void dispenseDetergent() override          { ++detergentCount_; }
    void dispenseRinseAid() override           { ++rinseAidCount_; }

    double waterLevelLiters() const override   { return level_; }
    double waterTempC() const override;
    bool   doorClosed() const override         { return doorClosed_; }
    bool   leakDetected() const override       { return hasFault(Fault::Leak); }
    double waterMeterLiters() const override   { return waterUsed_; }
    double energyMeterKWh() const override     { return energyJ_ / 3.6e6; }

    // Simülasyon kontrolü
    void setDoorClosed(bool closed) { doorClosed_ = closed; }
    void injectFault(Fault f)       { faults_.insert(f); }
    void clearFault(Fault f)        { faults_.erase(f); }
    void clearFaults()              { faults_.clear(); }
    bool hasFault(Fault f) const    { return faults_.count(f) != 0; }
    const std::set<Fault>& faults() const { return faults_; }

    // Aktüatör durumlarını gözlemlemek için (testler / arayüz)
    bool inletOpen() const   { return inlet_; }
    bool drainOn() const     { return drain_; }
    bool circOn() const      { return circ_; }
    bool heaterOn() const    { return heater_; }
    bool fanOn() const       { return fan_; }
    bool anyActuatorOn() const { return inlet_ || drain_ || circ_ || heater_ || fan_; }
    int  detergentCount() const { return detergentCount_; }
    int  rinseAidCount() const  { return rinseAidCount_; }
    double trueTempC() const    { return temp_; }

private:
    Config cfg_;
    double level_    = 0.0;
    double temp_     = 20.0;
    double waterUsed_ = 0.0;
    double energyJ_  = 0.0;
    bool inlet_ = false, drain_ = false, circ_ = false, heater_ = false, fan_ = false;
    bool doorClosed_ = true;
    int detergentCount_ = 0, rinseAidCount_ = 0;
    std::set<Fault> faults_;
};

} // namespace dw
