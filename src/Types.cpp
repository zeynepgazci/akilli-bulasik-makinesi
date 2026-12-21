#include "Types.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace dw {

std::string toString(MachineState s) {
    switch (s) {
        case MachineState::Idle:         return "Beklemede";
        case MachineState::DelayedStart: return "Gecikmeli Başlatma";
        case MachineState::Running:      return "Çalışıyor";
        case MachineState::Paused:       return "Duraklatıldı";
        case MachineState::Cancelling:   return "İptal Ediliyor";
        case MachineState::Finished:     return "Tamamlandı";
        case MachineState::Error:        return "Arıza";
    }
    return "?";
}

std::string toString(Phase p) {
    switch (p) {
        case Phase::PreWash:  return "Ön Yıkama";
        case Phase::MainWash: return "Ana Yıkama";
        case Phase::Rinse:    return "Durulama";
        case Phase::HotRinse: return "Sıcak Durulama";
        case Phase::Drying:   return "Kurutma";
    }
    return "?";
}

std::string toString(Step s) {
    switch (s) {
        case Step::None:  return "-";
        case Step::Fill:  return "Su Alma";
        case Step::Heat:  return "Isıtma";
        case Step::Wash:  return "Sirkülasyon";
        case Step::Drain: return "Tahliye";
        case Step::Dry:   return "Kurutma";
    }
    return "?";
}

std::string toString(ErrorCode e) {
    switch (e) {
        case ErrorCode::None:          return "Arıza yok";
        case ErrorCode::FillTimeout:   return "Su alma zaman aşımı";
        case ErrorCode::DrainTimeout:  return "Tahliye zaman aşımı";
        case ErrorCode::HeaterFailure: return "Isıtıcı arızası";
        case ErrorCode::Leak:          return "Su sızıntısı";
        case ErrorCode::Overheat:      return "Aşırı ısınma";
        case ErrorCode::SensorFailure: return "Sıcaklık sensörü arızası";
    }
    return "?";
}

std::string errorCodeShort(ErrorCode e) {
    switch (e) {
        case ErrorCode::None:          return "--";
        case ErrorCode::FillTimeout:   return "E1";
        case ErrorCode::DrainTimeout:  return "E2";
        case ErrorCode::HeaterFailure: return "E3";
        case ErrorCode::Leak:          return "E4";
        case ErrorCode::Overheat:      return "E5";
        case ErrorCode::SensorFailure: return "E6";
    }
    return "??";
}

std::string errorAdvice(ErrorCode e) {
    switch (e) {
        case ErrorCode::None:          return "";
        case ErrorCode::FillTimeout:   return "Su musluğunun açık olduğunu ve giriş hortumu filtresini kontrol edin.";
        case ErrorCode::DrainTimeout:  return "Tahliye filtresini temizleyin, hortumun bükülmediğini kontrol edin.";
        case ErrorCode::HeaterFailure: return "Isıtıcı rezistans arızalı olabilir. Yetkili servisi arayın.";
        case ErrorCode::Leak:          return "Suyu kapatın, makinenin altını kontrol edin. Yetkili servisi arayın.";
        case ErrorCode::Overheat:      return "Termostat rölesi yapışmış olabilir. Makineyi fişten çekin, servisi arayın.";
        case ErrorCode::SensorFailure: return "NTC sıcaklık sensörü bağlantısı kopuk olabilir. Yetkili servisi arayın.";
    }
    return "";
}

std::string formatDuration(double seconds) {
    long total = std::lround(std::max(0.0, seconds));
    long h = total / 3600;
    long m = (total % 3600) / 60;
    long s = total % 60;
    std::ostringstream os;
    os << std::setfill('0') << std::setw(2) << h << ':'
       << std::setw(2) << m << ':' << std::setw(2) << s;
    return os.str();
}

std::string fixed(double value, int precision) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(precision) << value;
    return os.str();
}

} // namespace dw
