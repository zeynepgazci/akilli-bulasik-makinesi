#pragma once

#include <deque>
#include <functional>
#include <string>

namespace dw {

enum class LogLevel { Info, Warning, Error };

struct LogEntry {
    double      simTime;  // Simülasyon saati (s)
    LogLevel    level;
    std::string message;
};

/// Olay günlüğü. Son N kaydı bellekte tutar ve isteğe bağlı olarak
/// her kaydı bir "sink" fonksiyonuna (ör. konsol) iletir.
class Logger {
public:
    using Sink = std::function<void(const LogEntry&)>;

    explicit Logger(std::size_t maxEntries = 1000) : maxEntries_(maxEntries) {}

    void setSink(Sink sink) { sink_ = std::move(sink); }
    void log(LogLevel level, double simTime, const std::string& message);

    const std::deque<LogEntry>& entries() const { return entries_; }
    void clear() { entries_.clear(); }

    /// "[00:12:30] UYARI  mesaj" biçiminde metin.
    static std::string format(const LogEntry& e);
    static const char* levelName(LogLevel level);

private:
    std::size_t maxEntries_;
    std::deque<LogEntry> entries_;
    Sink sink_;
};

} // namespace dw
