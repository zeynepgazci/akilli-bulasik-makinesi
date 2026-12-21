#pragma once

#include "Hardware.h"
#include "Logger.h"
#include "Types.h"
#include "WashProgram.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dw {

/// Biten (başarılı veya arızalı) bir yıkama döngüsünün özeti.
struct CycleReport {
    std::string programName;
    double      durationSec = 0.0;
    double      waterLiters = 0.0;
    double      energyKWh   = 0.0;
    bool        success     = false;
    ErrorCode   error       = ErrorCode::None;
};

/// Bulaşık makinesi kontrol birimi.
///
/// Olay güdümlü bir sonlu durum makinesidir (FSM). tick(dt) periyodik olarak
/// çağrılır; her çağrıda sensörler okunur, güvenlik kontrolleri yapılır ve
/// aktüatörler mevcut faz/adıma göre sürülür.
///
///   Idle -> [DelayedStart] -> Running <-> Paused
///                               |  \-> Cancelling -> Idle
///                               |-> Finished
///                               \-> Error
class Dishwasher {
public:
    using CycleCallback = std::function<void(const CycleReport&)>;

    Dishwasher(IHardware& hw, Logger& log);

    // --- Kullanıcı komutları (başarılıysa true döner) ---
    bool start(const WashProgram& program, const WashOptions& options = {});
    bool pause();
    bool resume();
    bool cancel();
    bool reset();   // Finished/Error -> Idle

    /// Kontrol döngüsünü dt saniye ilerletir.
    void tick(double dtSeconds);

    // --- Durum sorguları ---
    MachineState state() const        { return state_; }
    ErrorCode    error() const        { return error_; }
    Step         currentStep() const  { return step_; }
    bool         hasProgram() const   { return hasProgram_; }
    const WashProgram& program() const { return program_; }
    Phase        currentPhase() const;
    std::size_t  phaseIndex() const   { return phaseIdx_; }
    std::size_t  phaseCount() const   { return program_.phases.size(); }
    bool         isPausedByDoor() const { return state_ == MachineState::Paused && pausedByDoor_; }

    double elapsedSeconds() const        { return elapsed_; }   // Çalışma süresi (duraklama hariç)
    double delayRemainingSeconds() const { return delayRemaining_; }
    double estimatedTotalSeconds() const { return totalEstimate_; }
    double remainingSeconds() const;
    double progressPercent() const;

    const std::optional<CycleReport>& lastReport() const { return lastReport_; }
    void setCycleCallback(CycleCallback cb) { callback_ = std::move(cb); }

private:
    void beginCycle();
    void beginPhase(std::size_t index);
    void enterStep(Step step);
    void applyStepActuators();
    void advance();
    void runStep();
    void finish();
    void fail(ErrorCode code, const std::string& detail);
    bool safetyCheck();
    void pauseInternal(bool byDoor);
    void resumeInternal();
    void allOff();
    void report(bool success);

    const PhaseSpec& spec() const { return program_.phases[phaseIdx_]; }
    static std::vector<Step> stepsFor(const PhaseSpec& ps);
    static double estimatePhase(const PhaseSpec& ps);
    double completedWork() const;

    void info(const std::string& m)  { log_.log(LogLevel::Info, clock_, m); }
    void warn(const std::string& m)  { log_.log(LogLevel::Warning, clock_, m); }
    void logError(const std::string& m) { log_.log(LogLevel::Error, clock_, m); }

    IHardware& hw_;
    Logger&    log_;

    MachineState state_ = MachineState::Idle;
    ErrorCode    error_ = ErrorCode::None;
    WashProgram  program_;
    bool         hasProgram_ = false;

    std::size_t phaseIdx_ = 0;
    std::size_t stepIdx_  = 0;
    Step        step_     = Step::None;
    bool        preDrain_ = false;      // Döngü başındaki artık su tahliyesi
    bool        pausedByDoor_ = false;
    bool        doorWaitLogged_ = false;

    double clock_ = 0.0;           // Toplam simülasyon saati (log zamanı)
    double elapsed_ = 0.0;         // Döngünün çalışma süresi
    double stepTime_ = 0.0;
    double phaseElapsed_ = 0.0;
    double delayRemaining_ = 0.0;
    double heatRefTime_ = 0.0;     // Isıtıcı bekçisi (watchdog) referansları
    double heatRefTemp_ = 0.0;

    std::vector<double> phaseEstimates_;
    double totalEstimate_ = 0.0;
    double completedEstimate_ = 0.0;

    double waterStart_ = 0.0;
    double energyStart_ = 0.0;

    std::optional<CycleReport> lastReport_;
    CycleCallback callback_;
};

} // namespace dw
