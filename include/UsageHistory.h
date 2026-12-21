#pragma once

#include "Dishwasher.h"

#include <string>
#include <vector>

namespace dw {

struct HistoryRecord {
    std::string timestamp;
    std::string program;
    double      minutes   = 0.0;
    double      water     = 0.0;
    double      energyKWh = 0.0;
    std::string result;  // "TAMAM" veya arıza kodu (ör. "E3")
};

/// Tamamlanan döngüleri CSV dosyasına kaydeder ve geri okur.
class UsageHistory {
public:
    explicit UsageHistory(std::string path) : path_(std::move(path)) {}

    bool append(const CycleReport& report) const;
    std::vector<HistoryRecord> load() const;
    const std::string& path() const { return path_; }

    static std::string nowTimestamp();

private:
    std::string path_;
};

} // namespace dw
