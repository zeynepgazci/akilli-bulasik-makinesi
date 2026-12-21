#include "Dishwasher.h"

#include <algorithm>

namespace dw {

namespace {
// Kontrol parametreleri (gerçek bir makinenin "firmware sabitleri")
constexpr double kNominalFillRate    = 0.2;    // L/s, zaman aşımı için kötümser değer
constexpr double kEmptyLevel         = 0.05;   // L, bu seviyenin altı "boş" sayılır
constexpr double kDrainTimeout       = 180.0;  // s
constexpr double kHeaterWatchWindow  = 180.0;  // s, bu sürede ...
constexpr double kHeaterMinRise      = 1.0;    // ... en az bu kadar °C artış beklenir
constexpr double kHeatTimeout        = 45.0 * 60.0;
constexpr double kThermostatHyst     = 2.0;    // °C
constexpr double kOverheatC          = 85.0;
constexpr double kSensorMinC         = -20.0;
constexpr double kSensorMaxC         = 110.0;

// Süre tahmini için tipik değerler
constexpr double kEstFillRate  = 0.25;  // L/s
constexpr double kEstDrainRate = 0.5;   // L/s
constexpr double kEstHeatRate  = 0.08;  // °C/s
constexpr double kEstInletC    = 15.0;

double fillTimeout(double liters) { return liters / kNominalFillRate * 2.0 + 60.0; }
}

Dishwasher::Dishwasher(IHardware& hw, Logger& log) : hw_(hw), log_(log) {
    allOff();
}

// ---------------------------------------------------------------- Komutlar

bool Dishwasher::start(const WashProgram& base, const WashOptions& options) {
    if (state_ != MachineState::Idle && state_ != MachineState::Finished) {
        warn("Başlatılamadı: makine şu an '" + toString(state_) + "' durumunda.");
        return false;
    }
    if (std::string err = base.validate(); !err.empty()) {
        warn("Başlatılamadı: geçersiz program (" + err + ").");
        return false;
    }
    if (!hw_.doorClosed()) {
        warn("Başlatılamadı: kapı açık! Lütfen kapıyı kapatın.");
        return false;
    }
    if (hw_.leakDetected()) {
        warn("Başlatılamadı: sızıntı algılandı (Aquastop aktif).");
        return false;
    }

    program_    = base.withOptions(options);
    hasProgram_ = true;
    error_      = ErrorCode::None;
    lastReport_.reset();

    phaseEstimates_.clear();
    totalEstimate_ = 0.0;
    for (const auto& ph : program_.phases) {
        double e = estimatePhase(ph);
        phaseEstimates_.push_back(e);
        totalEstimate_ += e;
    }

    info("Program seçildi: " + program_.name + " (tahmini süre " +
         formatDuration(totalEstimate_) + ", ~" + fixed(program_.totalWaterLiters()) + " L su)");

    if (options.delayMinutes > 0) {
        state_ = MachineState::DelayedStart;
        delayRemaining_ = options.delayMinutes * 60.0;
        doorWaitLogged_ = false;
        info("Gecikmeli başlatma: program " + std::to_string(options.delayMinutes) +
             " dakika sonra başlayacak.");
    } else {
        beginCycle();
    }
    return true;
}

bool Dishwasher::pause() {
    if (state_ != MachineState::Running) return false;
    pauseInternal(false);
    info("Program kullanıcı tarafından duraklatıldı.");
    return true;
}

bool Dishwasher::resume() {
    if (state_ != MachineState::Paused) return false;
    if (!hw_.doorClosed()) {
        warn("Devam edilemiyor: kapı açık.");
        return false;
    }
    resumeInternal();
    info("Program devam ediyor.");
    return true;
}

bool Dishwasher::cancel() {
    switch (state_) {
        case MachineState::DelayedStart:
            state_ = MachineState::Idle;
            hasProgram_ = false;
            delayRemaining_ = 0.0;
            info("Gecikmeli başlatma iptal edildi.");
            return true;
        case MachineState::Running:
        case MachineState::Paused:
            allOff();
            state_ = MachineState::Cancelling;
            step_ = Step::Drain;
            stepTime_ = 0.0;
            hw_.setDrainPump(true);
            warn("Program iptal edildi. Haznedeki su tahliye ediliyor...");
            return true;
        default:
            return false;
    }
}

bool Dishwasher::reset() {
    if (state_ != MachineState::Finished && state_ != MachineState::Error) return false;
    allOff();
    state_ = MachineState::Idle;
    error_ = ErrorCode::None;
    step_ = Step::None;
    hasProgram_ = false;
    info("Makine sıfırlandı, beklemede.");
    return true;
}

// ---------------------------------------------------------------- Kontrol döngüsü

void Dishwasher::tick(double dt) {
    if (dt <= 0.0) return;
    clock_ += dt;

    switch (state_) {
        case MachineState::Idle:
        case MachineState::Finished:
        case MachineState::Error:
            return;

        case MachineState::DelayedStart:
            if (hw_.leakDetected()) {
                fail(ErrorCode::Leak, "Bekleme sırasında sızıntı algılandı.");
                return;
            }
            delayRemaining_ = std::max(0.0, delayRemaining_ - dt);
            if (delayRemaining_ > 0.0) return;
            if (!hw_.doorClosed()) {
                if (!doorWaitLogged_) {
                    warn("Bekleme süresi doldu ancak kapı açık; kapı kapanınca başlayacak.");
                    doorWaitLogged_ = true;
                }
                return;
            }
            beginCycle();
            return;

        case MachineState::Paused:
            if (hw_.leakDetected()) {
                fail(ErrorCode::Leak, "Taban haznesinde su algılandı.");
                return;
            }
            if (pausedByDoor_ && hw_.doorClosed()) {
                info("Kapı kapandı, program kaldığı yerden devam ediyor.");
                resumeInternal();
            }
            return;

        case MachineState::Cancelling:
            if (!safetyCheck()) return;
            stepTime_ += dt;
            if (hw_.waterLevelLiters() <= kEmptyLevel) {
                allOff();
                state_ = MachineState::Idle;
                step_ = Step::None;
                hasProgram_ = false;
                info("İptal tamamlandı, makine beklemede.");
            } else if (stepTime_ > kDrainTimeout) {
                fail(ErrorCode::DrainTimeout, "İptal sırasında su tahliye edilemedi.");
            }
            return;

        case MachineState::Running:
            if (!safetyCheck()) return;
            if (!hw_.doorClosed()) {
                pauseInternal(true);
                warn("Kapı açıldı! Güvenlik için tüm pompalar ve ısıtıcı durduruldu.");
                return;
            }
            elapsed_ += dt;
            stepTime_ += dt;
            if (!preDrain_) phaseElapsed_ += dt;
            runStep();
            return;
    }
}

void Dishwasher::runStep() {
    const PhaseSpec& ps = spec();
    switch (step_) {
        case Step::Fill:
            if (hw_.waterLevelLiters() >= ps.waterLiters) {
                hw_.setInletValve(false);
                info("Su alımı tamamlandı (" + fixed(hw_.waterLevelLiters()) + " L).");
                advance();
            } else if (stepTime_ > fillTimeout(ps.waterLiters)) {
                fail(ErrorCode::FillTimeout, "Hedeflenen su seviyesine ulaşılamadı (" +
                     fixed(hw_.waterLevelLiters()) + " / " + fixed(ps.waterLiters) + " L).");
            }
            break;

        case Step::Heat: {
            double t = hw_.waterTempC();
            if (t >= ps.targetTempC) {
                hw_.setHeater(false);
                info("Hedef sıcaklığa ulaşıldı (" + fixed(t) + " °C).");
                advance();
                break;
            }
            // Bekçi: ısıtıcı açıkken sıcaklık artmıyorsa rezistans arızalıdır.
            if (stepTime_ - heatRefTime_ >= kHeaterWatchWindow) {
                if (t - heatRefTemp_ < kHeaterMinRise) {
                    fail(ErrorCode::HeaterFailure, "Isıtıcı açık olmasına rağmen sıcaklık " +
                         fixed(kHeaterWatchWindow / 60.0, 0) + " dakikadır yükselmiyor.");
                    break;
                }
                heatRefTime_ = stepTime_;
                heatRefTemp_ = t;
            }
            if (stepTime_ > kHeatTimeout)
                fail(ErrorCode::HeaterFailure, "Isıtma süresi aşıldı.");
            break;
        }

        case Step::Wash:
            if (ps.targetTempC > 0.0) {  // Termostat (histerezisli aç/kapa kontrol)
                double t = hw_.waterTempC();
                if (t < ps.targetTempC - kThermostatHyst) hw_.setHeater(true);
                else if (t >= ps.targetTempC)             hw_.setHeater(false);
            }
            if (stepTime_ >= ps.durationSec) {
                hw_.setHeater(false);
                advance();
            }
            break;

        case Step::Drain:
            if (hw_.waterLevelLiters() <= kEmptyLevel) {
                hw_.setDrainPump(false);
                advance();
            } else if (stepTime_ > kDrainTimeout) {
                fail(ErrorCode::DrainTimeout, "Su " + fixed(kDrainTimeout / 60.0, 0) +
                     " dakikada tahliye edilemedi (kalan " + fixed(hw_.waterLevelLiters()) + " L).");
            }
            break;

        case Step::Dry:
            if (stepTime_ >= ps.durationSec) advance();
            break;

        case Step::None:
            break;
    }
}

// ---------------------------------------------------------------- Akış

void Dishwasher::beginCycle() {
    state_ = MachineState::Running;
    elapsed_ = 0.0;
    completedEstimate_ = 0.0;
    phaseIdx_ = 0;
    phaseElapsed_ = 0.0;
    pausedByDoor_ = false;
    waterStart_ = hw_.waterMeterLiters();
    energyStart_ = hw_.energyMeterKWh();
    preDrain_ = true;
    info("Döngü başladı. Önce haznede kalmış su tahliye ediliyor.");
    enterStep(Step::Drain);
}

void Dishwasher::beginPhase(std::size_t index) {
    phaseIdx_ = index;
    phaseElapsed_ = 0.0;
    stepIdx_ = 0;
    info("Faz " + std::to_string(index + 1) + "/" + std::to_string(phaseCount()) +
         " başladı: " + toString(spec().phase));
    enterStep(stepsFor(spec())[0]);
}

void Dishwasher::enterStep(Step step) {
    step_ = step;
    stepTime_ = 0.0;
    allOff();
    applyStepActuators();

    const PhaseSpec& ps = spec();
    switch (step) {
        case Step::Fill:
            info("Su alınıyor (hedef " + fixed(ps.waterLiters) + " L).");
            break;
        case Step::Heat:
            heatRefTime_ = 0.0;
            heatRefTemp_ = hw_.waterTempC();
            info("Isıtılıyor: " + fixed(heatRefTemp_) + " °C -> " + fixed(ps.targetTempC) + " °C.");
            break;
        case Step::Wash:
            if (ps.phase == Phase::MainWash) {
                hw_.dispenseDetergent();
                info("Deterjan haznesi açıldı.");
            } else if (ps.phase == Phase::HotRinse) {
                hw_.dispenseRinseAid();
                info("Parlatıcı verildi.");
            }
            break;
        case Step::Dry:
            info("Kurutma başladı (" + formatDuration(ps.durationSec) + ").");
            break;
        default:
            break;
    }
}

void Dishwasher::applyStepActuators() {
    switch (step_) {
        case Step::Fill:  hw_.setInletValve(true); break;
        case Step::Heat:  hw_.setCirculationPump(true); hw_.setHeater(true); break;
        case Step::Wash:  hw_.setCirculationPump(true); break;  // ısıtıcıyı termostat yönetir
        case Step::Drain: hw_.setDrainPump(true); break;
        case Step::Dry:   hw_.setDryingFan(true); break;
        case Step::None:  break;
    }
}

void Dishwasher::advance() {
    if (preDrain_) {
        preDrain_ = false;
        beginPhase(0);
        return;
    }
    const auto steps = stepsFor(spec());
    ++stepIdx_;
    if (stepIdx_ < steps.size()) {
        enterStep(steps[stepIdx_]);
        return;
    }
    completedEstimate_ += phaseEstimates_[phaseIdx_];
    if (phaseIdx_ + 1 < phaseCount())
        beginPhase(phaseIdx_ + 1);
    else
        finish();
}

void Dishwasher::finish() {
    allOff();
    state_ = MachineState::Finished;
    step_ = Step::None;
    info("Program tamamlandı! Süre: " + formatDuration(elapsed_) + ". Bulaşıklarınız hazır.");
    report(true);
}

void Dishwasher::fail(ErrorCode code, const std::string& detail) {
    allOff();
    if (code == ErrorCode::Leak) hw_.setDrainPump(true);  // Sızıntıda güvenlik tahliyesi
    error_ = code;
    state_ = MachineState::Error;
    logError(errorCodeShort(code) + " - " + toString(code) + ": " + detail);
    report(false);
}

bool Dishwasher::safetyCheck() {
    if (hw_.leakDetected()) {
        fail(ErrorCode::Leak, "Taban haznesinde su algılandı, su girişi kesildi.");
        return false;
    }
    double t = hw_.waterTempC();
    if (t < kSensorMinC || t > kSensorMaxC) {
        fail(ErrorCode::SensorFailure, "Geçersiz sıcaklık okuması: " + fixed(t) + " °C.");
        return false;
    }
    if (t > kOverheatC) {
        fail(ErrorCode::Overheat, "Su sıcaklığı güvenlik sınırını aştı (" + fixed(t) + " °C).");
        return false;
    }
    return true;
}

void Dishwasher::pauseInternal(bool byDoor) {
    allOff();
    state_ = MachineState::Paused;
    pausedByDoor_ = byDoor;
}

void Dishwasher::resumeInternal() {
    state_ = MachineState::Running;
    pausedByDoor_ = false;
    applyStepActuators();
    if (step_ == Step::Heat) {  // Duraklama sırasındaki soğuma bekçiyi tetiklemesin
        heatRefTime_ = stepTime_;
        heatRefTemp_ = hw_.waterTempC();
    }
}

void Dishwasher::allOff() {
    hw_.setInletValve(false);
    hw_.setDrainPump(false);
    hw_.setCirculationPump(false);
    hw_.setHeater(false);
    hw_.setDryingFan(false);
}

void Dishwasher::report(bool success) {
    CycleReport r;
    r.programName = hasProgram_ ? program_.name : "-";
    r.durationSec = elapsed_;
    r.waterLiters = hw_.waterMeterLiters() - waterStart_;
    r.energyKWh   = hw_.energyMeterKWh() - energyStart_;
    r.success     = success;
    r.error       = error_;
    lastReport_ = r;
    if (callback_) callback_(r);
}

// ---------------------------------------------------------------- Yardımcılar

Phase Dishwasher::currentPhase() const {
    return hasProgram_ ? spec().phase : Phase::PreWash;
}

std::vector<Step> Dishwasher::stepsFor(const PhaseSpec& ps) {
    if (ps.phase == Phase::Drying) return {Step::Dry};
    std::vector<Step> steps{Step::Fill};
    if (ps.targetTempC > 0.0) steps.push_back(Step::Heat);
    steps.push_back(Step::Wash);
    steps.push_back(Step::Drain);
    return steps;
}

double Dishwasher::estimatePhase(const PhaseSpec& ps) {
    if (ps.phase == Phase::Drying) return ps.durationSec;
    double t = ps.waterLiters / kEstFillRate + ps.durationSec + ps.waterLiters / kEstDrainRate;
    if (ps.targetTempC > 0.0) t += std::max(0.0, ps.targetTempC - kEstInletC) / kEstHeatRate;
    return t;
}

double Dishwasher::completedWork() const {
    if (!hasProgram_ || phaseEstimates_.empty()) return 0.0;
    double current = preDrain_ ? 0.0 : std::min(phaseElapsed_, phaseEstimates_[phaseIdx_] * 0.98);
    return completedEstimate_ + current;
}

double Dishwasher::progressPercent() const {
    if (state_ == MachineState::Finished) return 100.0;
    if (!hasProgram_ || totalEstimate_ <= 0.0) return 0.0;
    if (state_ == MachineState::DelayedStart) return 0.0;
    return std::min(99.9, 100.0 * completedWork() / totalEstimate_);
}

double Dishwasher::remainingSeconds() const {
    switch (state_) {
        case MachineState::DelayedStart:
            return delayRemaining_ + totalEstimate_;
        case MachineState::Running:
        case MachineState::Paused:
            return std::max(0.0, totalEstimate_ - completedWork());
        default:
            return 0.0;
    }
}

} // namespace dw
