#include "UsageHistory.h"

#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace dw {

namespace {
constexpr char kSep = ';';
const char* kHeader = "tarih;program;sure_dk;su_l;enerji_kwh;sonuc";
}

std::string UsageHistory::nowTimestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%d %H:%M");
    return os.str();
}

bool UsageHistory::append(const CycleReport& r) const {
    bool exists = std::ifstream(path_).good();
    std::ofstream out(path_, std::ios::app);
    if (!out) return false;
    if (!exists) out << kHeader << '\n';
    out << nowTimestamp() << kSep
        << r.programName << kSep
        << std::fixed << std::setprecision(1) << r.durationSec / 60.0 << kSep
        << std::setprecision(1) << r.waterLiters << kSep
        << std::setprecision(3) << r.energyKWh << kSep
        << (r.success ? "TAMAM" : errorCodeShort(r.error)) << '\n';
    return static_cast<bool>(out);
}

std::vector<HistoryRecord> UsageHistory::load() const {
    std::vector<HistoryRecord> records;
    std::ifstream in(path_);
    std::string line;
    bool first = true;
    while (std::getline(in, line)) {
        if (first) { first = false; if (line == kHeader) continue; }
        if (line.empty()) continue;

        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string field;
        while (std::getline(ss, field, kSep)) f.push_back(field);
        if (f.size() != 6) continue;  // Bozuk satırı atla

        try {
            HistoryRecord rec;
            rec.timestamp = f[0];
            rec.program   = f[1];
            rec.minutes   = std::stod(f[2]);
            rec.water     = std::stod(f[3]);
            rec.energyKWh = std::stod(f[4]);
            rec.result    = f[5];
            records.push_back(rec);
        } catch (const std::exception&) {
            // Sayıya çevrilemeyen satırları yok say
        }
    }
    return records;
}

} // namespace dw
