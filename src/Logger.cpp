#include "Logger.h"
#include "Types.h"

namespace dw {

void Logger::log(LogLevel level, double simTime, const std::string& message) {
    entries_.push_back({simTime, level, message});
    while (entries_.size() > maxEntries_) entries_.pop_front();
    if (sink_) sink_(entries_.back());
}

const char* Logger::levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Info:    return "BİLGİ";
        case LogLevel::Warning: return "UYARI";
        case LogLevel::Error:   return "HATA ";
    }
    return "?";
}

std::string Logger::format(const LogEntry& e) {
    return "[" + formatDuration(e.simTime) + "] " + levelName(e.level) + "  " + e.message;
}

} // namespace dw
