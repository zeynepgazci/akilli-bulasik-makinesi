// Akıllı Bulaşık Makinesi Simülatörü - konsol arayüzü
//
// İki çalışma modu vardır:
//  1) İnteraktif mod (argümansız): menüden program seçilir; program arka plandaki
//     bir simülasyon thread'inde hızlandırılmış zamanla çalışırken kullanıcı
//     kapıyı açabilir, duraklatabilir, arıza enjekte edebilir...
//  2) Komut satırı modu (--program ...): program beklemeden sonuna kadar
//     simüle edilir ve özet yazdırılır. Betikler / CI için uygundur.

#include "Dishwasher.h"
#include "SimulatedHardware.h"
#include "UsageHistory.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

using namespace dw;

namespace {

// ------------------------------------------------------------------ Konsol

bool g_color = true;

const char* RESET  = "\033[0m";
const char* BOLD   = "\033[1m";
const char* RED    = "\033[31m";
const char* GREEN  = "\033[32m";
const char* YELLOW = "\033[33m";
const char* CYAN   = "\033[36m";

std::string c(const char* code, const std::string& text) {
    return g_color ? std::string(code) + text + RESET : text;
}

void setupConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode))
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
}

void printLog(const LogEntry& e) {
    std::string text = Logger::format(e);
    switch (e.level) {
        case LogLevel::Info:    std::cout << text << '\n'; break;
        case LogLevel::Warning: std::cout << c(YELLOW, text) << '\n'; break;
        case LogLevel::Error:   std::cout << c(RED, text) << '\n'; break;
    }
    std::cout.flush();
}

std::string progressBar(double percent, int width = 25) {
    int filled = static_cast<int>(percent / 100.0 * width + 0.5);
    std::string bar = "[";
    for (int i = 0; i < width; ++i) bar += (i < filled ? "#" : ".");
    return bar + "]";
}

// ------------------------------------------------------------------ Uygulama

struct App {
    SimulatedHardware hw;
    Logger            log;
    Dishwasher        machine{hw, log};
    UsageHistory      history{"bulasik_gecmisi.csv"};
    std::mutex        mtx;               // hw + machine + konsol çıktısını korur
    std::atomic<int>  speed{60};         // Simülasyon hızı (x kat)

    App() {
        log.setSink(printLog);
        machine.setCycleCallback([this](const CycleReport& r) {
            if (!history.append(r))
                std::cout << c(YELLOW, "Uyarı: geçmiş dosyasına yazılamadı.") << '\n';
        });
    }
};

std::string statusLine(const App& app) {
    const auto& m = app.machine;
    std::ostringstream os;
    os << c(CYAN, ">> ");
    if (m.state() == MachineState::DelayedStart) {
        os << "Başlamasına kalan: " << formatDuration(m.delayRemainingSeconds());
        return os.str();
    }
    os << progressBar(m.progressPercent()) << ' ' << std::setw(5) << fixed(m.progressPercent()) << "% | "
       << toString(m.currentPhase()) << " / " << toString(m.currentStep()) << " | "
       << fixed(app.hw.waterLevelLiters()) << " L | "
       << fixed(app.hw.waterTempC()) << " °C | kalan ~" << formatDuration(m.remainingSeconds());
    return os.str();
}

void printDetailedStatus(const App& app) {
    const auto& m = app.machine;
    const auto& hw = app.hw;
    auto onOff = [](bool b) { return b ? c(GREEN, "AÇIK ") : std::string("kapalı"); };

    std::cout << '\n' << c(BOLD, "---------------- MAKİNE DURUMU ----------------") << '\n';
    std::cout << "Durum        : " << toString(m.state());
    if (m.isPausedByDoor()) std::cout << " (kapı açık)";
    std::cout << '\n';
    if (m.hasProgram()) {
        std::cout << "Program      : " << m.program().name << '\n'
                  << "Faz          : " << m.phaseIndex() + 1 << '/' << m.phaseCount() << ' '
                  << toString(m.currentPhase()) << " - " << toString(m.currentStep()) << '\n'
                  << "İlerleme     : " << progressBar(m.progressPercent()) << ' '
                  << fixed(m.progressPercent()) << "%\n"
                  << "Geçen / Kalan: " << formatDuration(m.elapsedSeconds()) << " / "
                  << formatDuration(m.remainingSeconds()) << '\n';
    }
    if (m.state() == MachineState::Error)
        std::cout << "Arıza        : " << c(RED, errorCodeShort(m.error()) + " " + toString(m.error())) << '\n';
    std::cout << "Su seviyesi  : " << fixed(hw.waterLevelLiters()) << " L\n"
              << "Sıcaklık     : " << fixed(hw.waterTempC()) << " °C\n"
              << "Kapı         : " << (hw.doorClosed() ? "kapalı" : c(YELLOW, "AÇIK")) << '\n'
              << "Su valfi     : " << onOff(hw.inletOpen()) << "   Tahliye pompası: " << onOff(hw.drainOn()) << '\n'
              << "Yıkama pompası: " << onOff(hw.circOn()) << "  Isıtıcı: " << onOff(hw.heaterOn())
              << "  Fan: " << onOff(hw.fanOn()) << '\n';
    if (!hw.faults().empty()) {
        std::cout << "Enjekte arızalar: ";
        for (Fault f : hw.faults()) std::cout << c(RED, toString(f)) << "  ";
        std::cout << '\n';
    }
    std::cout << "Simülasyon hızı: " << app.speed << "x\n"
              << "-----------------------------------------------\n\n";
}

void printReport(const CycleReport& r) {
    std::cout << '\n' << c(BOLD, "================ DÖNGÜ ÖZETİ ================") << '\n'
              << "Program : " << r.programName << '\n'
              << "Sonuç   : " << (r.success ? c(GREEN, "BAŞARILI")
                                            : c(RED, "ARIZA " + errorCodeShort(r.error) + " - " + toString(r.error))) << '\n'
              << "Süre    : " << formatDuration(r.durationSec) << '\n'
              << "Su      : " << fixed(r.waterLiters) << " L\n"
              << "Enerji  : " << fixed(r.energyKWh, 3) << " kWh\n";
    if (!r.success) std::cout << "Öneri   : " << errorAdvice(r.error) << '\n';
    std::cout << "=============================================\n";
}

void printPrograms() {
    std::cout << '\n' << c(BOLD, "Programlar:") << '\n';
    int i = 1;
    for (const auto& p : ProgramLibrary::all()) {
        std::cout << "  " << i++ << ") " << std::left << std::setw(16) << p.name << std::right
                  << " [" << p.id << "] su ~" << fixed(p.totalWaterLiters()) << " L - "
                  << p.description << '\n';
        std::cout << "       Fazlar: ";
        for (std::size_t k = 0; k < p.phases.size(); ++k) {
            const auto& ph = p.phases[k];
            if (k) std::cout << " -> ";
            std::cout << toString(ph.phase);
            if (ph.targetTempC > 0) std::cout << ' ' << fixed(ph.targetTempC, 0) << "°C";
        }
        std::cout << '\n';
    }
    std::cout << '\n';
}

void printHistory(const UsageHistory& history) {
    auto records = history.load();
    std::cout << '\n' << c(BOLD, "Kullanım geçmişi") << " (" << history.path() << ")\n";
    if (records.empty()) {
        std::cout << "  Henüz kayıt yok.\n\n";
        return;
    }
    std::cout << "  " << std::left << std::setw(18) << "Tarih" << std::setw(34) << "Program"
              << std::right << std::setw(8) << "Dakika" << std::setw(8) << "Su(L)"
              << std::setw(9) << "kWh" << "  Sonuç\n";
    double water = 0, energy = 0;
    int ok = 0;
    for (const auto& r : records) {
        std::cout << "  " << std::left << std::setw(18) << r.timestamp << std::setw(34) << r.program
                  << std::right << std::setw(8) << fixed(r.minutes) << std::setw(8) << fixed(r.water)
                  << std::setw(9) << fixed(r.energyKWh, 3) << "  " << r.result << '\n';
        water += r.water;
        energy += r.energyKWh;
        if (r.result == "TAMAM") ++ok;
    }
    std::cout << "  Toplam " << records.size() << " döngü (" << ok << " başarılı), "
              << fixed(water) << " L su, " << fixed(energy, 2) << " kWh enerji.\n\n";
}

// ------------------------------------------------------------------ Girdi yardımcıları

bool readLine(const std::string& prompt, std::string& out) {
    std::cout << prompt << std::flush;
    return static_cast<bool>(std::getline(std::cin, out));
}

int readInt(const std::string& prompt, int def, int lo, int hi) {
    std::string s;
    while (readLine(prompt, s)) {
        if (s.empty()) return def;
        try {
            int v = std::stoi(s);
            if (v >= lo && v <= hi) return v;
        } catch (const std::exception&) {}
        std::cout << "  Lütfen " << lo << " ile " << hi << " arasında bir sayı girin.\n";
    }
    return def;
}

bool askYesNo(const std::string& prompt) {
    std::string s;
    if (!readLine(prompt + " (e/h) [h]: ", s)) return false;
    return !s.empty() && (s[0] == 'e' || s[0] == 'E' || s[0] == 'y' || s[0] == 'Y');
}

std::optional<Fault> faultFromNumber(int n) {
    switch (n) {
        case 1: return Fault::InletBlocked;
        case 2: return Fault::DrainBlocked;
        case 3: return Fault::HeaterBroken;
        case 4: return Fault::Leak;
        case 5: return Fault::ThermostatStuck;
        case 6: return Fault::TempSensorBroken;
        default: return std::nullopt;
    }
}

std::optional<Fault> faultFromName(const std::string& s) {
    if (s == "giris")   return Fault::InletBlocked;
    if (s == "tahliye") return Fault::DrainBlocked;
    if (s == "isitici") return Fault::HeaterBroken;
    if (s == "sizinti") return Fault::Leak;
    if (s == "role")    return Fault::ThermostatStuck;
    if (s == "sensor")  return Fault::TempSensorBroken;
    return std::nullopt;
}

void printRunHelp() {
    std::cout << c(BOLD, "Çalışma sırasında komutlar (yazıp Enter'a basın):") << '\n'
              << "  s        : ayrıntılı durum         k   : kapıyı aç / kapat\n"
              << "  d        : duraklat                b   : devam et\n"
              << "  i        : iptal (su tahliye edilir)\n"
              << "  h <sayı> : simülasyon hızı (1-5000x), ör. 'h 600'\n"
              << "  a <no>   : arıza enjekte et -> 1 su girişi tıkalı  2 tahliye tıkalı  3 ısıtıcı bozuk\n"
              << "                                 4 sızıntı  5 ısıtıcı rölesi yapışık  6 sensör kopuk\n"
              << "  ?        : bu yardım\n";
}

// ------------------------------------------------------------------ Çalıştırma

bool isTerminal(MachineState s) {
    return s == MachineState::Finished || s == MachineState::Error || s == MachineState::Idle;
}

void handleRunCommand(App& app, const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    if (cmd.empty()) return;

    std::lock_guard<std::mutex> lock(app.mtx);
    if (cmd == "s") {
        printDetailedStatus(app);
    } else if (cmd == "k") {
        app.hw.setDoorClosed(!app.hw.doorClosed());
        std::cout << (app.hw.doorClosed() ? "Kapı kapatıldı." : "Kapı açıldı.") << '\n';
    } else if (cmd == "d") {
        if (!app.machine.pause()) std::cout << "Şu an duraklatılamaz.\n";
    } else if (cmd == "b") {
        if (!app.machine.resume()) std::cout << "Devam edilemiyor.\n";
    } else if (cmd == "i") {
        if (!app.machine.cancel()) std::cout << "Şu an iptal edilemez.\n";
    } else if (cmd == "h") {
        int v = 0;
        if (in >> v && v >= 1 && v <= 5000) {
            app.speed = v;
            std::cout << "Simülasyon hızı: " << v << "x\n";
        } else {
            std::cout << "Kullanım: h <1-5000>\n";
        }
    } else if (cmd == "a") {
        int n = 0;
        in >> n;
        if (auto f = faultFromNumber(n)) {
            app.hw.injectFault(*f);
            std::cout << c(RED, std::string("Arıza enjekte edildi: ") + toString(*f)) << '\n';
        } else {
            std::cout << "Kullanım: a <1-6>  (yardım için ?)\n";
        }
    } else if (cmd == "?") {
        printRunHelp();
    } else {
        std::cout << "Bilinmeyen komut. Yardım için '?' yazın.\n";
    }
}

void runInteractive(App& app, const WashProgram& program, const WashOptions& options) {
    {
        std::lock_guard<std::mutex> lock(app.mtx);
        if (!app.machine.start(program, options)) return;
    }
    printRunHelp();

    std::atomic<bool> done{false};
    std::thread sim([&] {
        double sinceStatus = 1e9;  // ilk turda hemen durum satırı bas
        while (true) {
            {
                std::lock_guard<std::mutex> lock(app.mtx);
                app.hw.update(1.0);
                app.machine.tick(1.0);
                sinceStatus += 1.0;

                auto st = app.machine.state();
                if (isTerminal(st)) {
                    if (st != MachineState::Idle && app.machine.lastReport())
                        printReport(*app.machine.lastReport());
                    std::cout << "\nAna menüye dönmek için Enter'a basın..." << std::endl;
                    done = true;
                    return;
                }
                if ((st == MachineState::Running || st == MachineState::DelayedStart) && sinceStatus >= 300.0) {
                    std::cout << statusLine(app) << std::endl;
                    sinceStatus = 0.0;
                }
            }
            std::this_thread::sleep_for(std::chrono::microseconds(1'000'000 / std::max(1, app.speed.load())));
        }
    });

    std::string line;
    while (!done && std::getline(std::cin, line)) {
        if (done) break;
        handleRunCommand(app, line);
    }
    if (!std::cin) {
        std::lock_guard<std::mutex> lock(app.mtx);
        std::cout << "Girdi kapandı; program sonuna kadar çalıştırılıyor...\n";
    }
    sim.join();

    std::lock_guard<std::mutex> lock(app.mtx);
    if (app.machine.state() == MachineState::Finished) app.machine.reset();
}

void startFlow(App& app) {
    printPrograms();
    const auto& programs = ProgramLibrary::all();
    int choice = readInt("Program numarası (0 = geri): ", 0, 0, static_cast<int>(programs.size()));
    if (choice == 0) return;

    WashOptions opt;
    opt.halfLoad = askYesNo("Yarım yük?");
    opt.extraDry = askYesNo("Ekstra kurutma?");
    opt.delayMinutes = readInt("Gecikmeli başlatma (dakika, 0-1440) [0]: ", 0, 0, 1440);
    runInteractive(app, programs[choice - 1], opt);
}

void serviceReset(App& app) {
    std::lock_guard<std::mutex> lock(app.mtx);
    app.hw.clearFaults();
    app.hw.setDoorClosed(true);
    if (app.machine.state() == MachineState::Error || app.machine.state() == MachineState::Finished)
        app.machine.reset();
    std::cout << "Servis: tüm arızalar giderildi, kapı kapatıldı.\n";
}

void interactiveMain(App& app) {
    std::cout << c(BOLD, "\n   ~~~ AKILLI BULAŞIK MAKİNESİ SİMÜLATÖRÜ ~~~\n");
    while (true) {
        {
            std::lock_guard<std::mutex> lock(app.mtx);
            std::cout << "\n" << c(BOLD, "ANA MENÜ") << "  (durum: " << toString(app.machine.state());
            if (app.machine.state() == MachineState::Error)
                std::cout << " " << c(RED, errorCodeShort(app.machine.error()));
            std::cout << ", kapı: " << (app.hw.doorClosed() ? "kapalı" : "açık") << ")\n"
                      << "  1) Program seç ve başlat\n"
                      << "  2) Programları listele\n"
                      << "  3) Kullanım geçmişi\n"
                      << "  4) Simülasyon hızı (şu an " << app.speed << "x)\n"
                      << "  5) Kapıyı aç / kapat\n"
                      << "  6) Servis: arızaları gider ve makineyi sıfırla\n"
                      << "  7) Makine durumu\n"
                      << "  0) Çıkış\n";
        }
        std::string s;
        if (!readLine("Seçiminiz: ", s)) return;
        if (s == "1") startFlow(app);
        else if (s == "2") printPrograms();
        else if (s == "3") printHistory(app.history);
        else if (s == "4") app.speed = readInt("Yeni hız (1-5000x): ", app.speed, 1, 5000);
        else if (s == "5") {
            std::lock_guard<std::mutex> lock(app.mtx);
            app.hw.setDoorClosed(!app.hw.doorClosed());
            std::cout << (app.hw.doorClosed() ? "Kapı kapatıldı.\n" : "Kapı açıldı.\n");
        }
        else if (s == "6") serviceReset(app);
        else if (s == "7") { std::lock_guard<std::mutex> lock(app.mtx); printDetailedStatus(app); }
        else if (s == "0") { std::cout << "Güle güle!\n"; return; }
        else std::cout << "Geçersiz seçim.\n";
    }
}

// ------------------------------------------------------------------ Komut satırı modu

void printUsage(const char* exe) {
    std::cout << "Kullanım:\n"
              << "  " << exe << "                      İnteraktif mod\n"
              << "  " << exe << " --list               Programları listele\n"
              << "  " << exe << " --history            Kullanım geçmişini göster\n"
              << "  " << exe << " --program <id> [seçenekler]   Programı anında simüle et\n\n"
              << "Seçenekler:\n"
              << "  --half              Yarım yük\n"
              << "  --extra-dry         Ekstra kurutma\n"
              << "  --delay <dakika>    Gecikmeli başlatma\n"
              << "  --fault <ad>        Arıza enjekte et: giris|tahliye|isitici|sizinti|role|sensor\n"
              << "  --quiet             Yalnızca özeti yazdır\n"
              << "  --no-color          Renkli çıktıyı kapat\n";
}

int batchRun(App& app, const std::string& id, const WashOptions& opt,
             std::optional<Fault> fault, bool quiet) {
    const WashProgram* program = ProgramLibrary::find(id);
    if (!program) {
        std::cerr << "Bilinmeyen program: " << id << " (--list ile listeleyin)\n";
        return 2;
    }
    if (quiet) app.log.setSink(nullptr);
    if (fault) app.hw.injectFault(*fault);
    if (!app.machine.start(*program, opt)) return 3;

    const double maxSimSeconds = 48 * 3600.0;  // Güvenlik sınırı
    for (double t = 0; t < maxSimSeconds && !isTerminal(app.machine.state()); t += 1.0) {
        app.hw.update(1.0);
        app.machine.tick(1.0);
    }
    if (!app.machine.lastReport()) {
        std::cerr << "Simülasyon zaman sınırına ulaştı.\n";
        return 4;
    }
    printReport(*app.machine.lastReport());
    return app.machine.state() == MachineState::Finished ? 0 : 1;
}

} // namespace

int main(int argc, char* argv[]) {
    setupConsole();

    std::string programId;
    WashOptions opt;
    std::optional<Fault> fault;
    bool quiet = false, list = false, history = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) { std::cerr << a << " bir değer bekliyor.\n"; std::exit(2); }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") { printUsage(argv[0]); return 0; }
        else if (a == "--list") list = true;
        else if (a == "--history") history = true;
        else if (a == "--program") programId = next();
        else if (a == "--half") opt.halfLoad = true;
        else if (a == "--extra-dry") opt.extraDry = true;
        else if (a == "--delay") {
            try { opt.delayMinutes = std::stoi(next()); }
            catch (const std::exception&) { std::cerr << "--delay sayı bekliyor.\n"; return 2; }
        }
        else if (a == "--fault") {
            std::string name = next();
            fault = faultFromName(name);
            if (!fault) { std::cerr << "Bilinmeyen arıza: " << name << '\n'; return 2; }
        }
        else if (a == "--quiet") quiet = true;
        else if (a == "--no-color") g_color = false;
        else { std::cerr << "Bilinmeyen argüman: " << a << "\n\n"; printUsage(argv[0]); return 2; }
    }

    App app;
    if (list)    { printPrograms(); return 0; }
    if (history) { printHistory(app.history); return 0; }
    if (!programId.empty()) return batchRun(app, programId, opt, fault, quiet);

    interactiveMain(app);
    return 0;
}
