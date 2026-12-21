// Birim testleri - harici bağımlılık gerektirmeyen minimal test çatısı.

#include "Dishwasher.h"
#include "SimulatedHardware.h"
#include "UsageHistory.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace dw;

// ------------------------------------------------------------------ Mini test çatısı

namespace {

struct TestCase {
    const char* name;
    void (*fn)();
};

std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

struct TestFailure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

} // namespace

#define TEST(name)                                   \
    static void name();                              \
    static Registrar registrar_##name(#name, name);  \
    static void name()

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond))                                                                  \
            throw TestFailure(std::string(__FILE__) + ":" + std::to_string(__LINE__) + \
                              "  CHECK(" #cond ")");                                  \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))

// ------------------------------------------------------------------ Yardımcılar

namespace {

/// Her test için temiz bir makine + sanal donanım.
struct Rig {
    SimulatedHardware hw;
    Logger log;
    Dishwasher dw{hw, log};

    void step(double dt = 1.0) {
        hw.update(dt);
        dw.tick(dt);
    }

    /// Koşul sağlanana kadar (en fazla maxSec saniye) simüle eder.
    bool runUntil(const std::function<bool()>& pred, double maxSec = 6 * 3600.0) {
        for (double t = 0; t < maxSec; t += 1.0) {
            if (pred()) return true;
            step();
        }
        return pred();
    }

    bool runToEnd(double maxSec = 6 * 3600.0) {
        return runUntil([&] {
            auto s = dw.state();
            return s == MachineState::Finished || s == MachineState::Error || s == MachineState::Idle;
        }, maxSec);
    }
};

const WashProgram& prog(const char* id) {
    const WashProgram* p = ProgramLibrary::find(id);
    if (!p) throw TestFailure(std::string("program yok: ") + id);
    return *p;
}

} // namespace

// ------------------------------------------------------------------ Testler

TEST(tum_programlar_gecerli) {
    CHECK(!ProgramLibrary::all().empty());
    for (const auto& p : ProgramLibrary::all()) {
        CHECK(p.validate().empty());
        CHECK(ProgramLibrary::find(p.id) == &p);
    }
    CHECK(ProgramLibrary::find("yok-boyle-program") == nullptr);
}

TEST(gecersiz_program_reddedilir) {
    WashProgram bad{"bad", "Bozuk", "", {{Phase::MainWash, 20.0, 50.0, 60}}};
    CHECK(!bad.validate().empty());
    Rig r;
    CHECK(!r.dw.start(bad));
    CHECK_EQ(r.dw.state(), MachineState::Idle);
}

TEST(eko_program_basariyla_tamamlanir) {
    Rig r;
    CHECK(r.dw.start(prog("eko")));
    CHECK_EQ(r.dw.state(), MachineState::Running);
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.state(), MachineState::Finished);
    CHECK(!r.hw.anyActuatorOn());
    CHECK(r.hw.waterLevelLiters() < 0.1);
    CHECK_EQ(r.hw.detergentCount(), 1);
    CHECK_EQ(r.hw.rinseAidCount(), 1);

    const auto& rep = *r.dw.lastReport();
    CHECK(rep.success);
    double expected = prog("eko").totalWaterLiters();  // 12.5 L
    CHECK(rep.waterLiters >= expected && rep.waterLiters < expected + 1.5);
    CHECK(rep.energyKWh > 0.3 && rep.energyKWh < 2.0);
    CHECK(rep.durationSec > 3600 && rep.durationSec < 3 * 3600);
    CHECK_EQ(r.dw.progressPercent(), 100.0);
}

TEST(tum_programlar_tamamlanir) {
    for (const auto& p : ProgramLibrary::all()) {
        Rig r;
        CHECK(r.dw.start(p));
        CHECK(r.runToEnd());
        CHECK_EQ(r.dw.state(), MachineState::Finished);
    }
}

TEST(hedef_sicakliga_ulasilir) {
    Rig r;
    r.dw.start(prog("yogun"));
    double maxTemp = 0;
    r.runUntil([&] {
        maxTemp = std::max(maxTemp, r.hw.trueTempC());
        return r.dw.state() == MachineState::Finished;
    });
    CHECK(maxTemp >= 70.0);
    CHECK(maxTemp < 75.0);  // Termostat hedefi fazla aşmamalı
}

TEST(ilerleme_monoton_artar) {
    Rig r;
    r.dw.start(prog("hizli"));
    double last = 0;
    bool monotonic = true;
    r.runUntil([&] {
        double p = r.dw.progressPercent();
        if (p + 1e-9 < last) monotonic = false;
        last = p;
        return r.dw.state() == MachineState::Finished;
    });
    CHECK(monotonic);
    CHECK_EQ(last, 100.0);
}

TEST(kapi_acikken_baslatilamaz) {
    Rig r;
    r.hw.setDoorClosed(false);
    CHECK(!r.dw.start(prog("eko")));
    CHECK_EQ(r.dw.state(), MachineState::Idle);
}

TEST(calisirken_ikinci_baslatma_reddedilir) {
    Rig r;
    CHECK(r.dw.start(prog("eko")));
    CHECK(!r.dw.start(prog("hizli")));
    CHECK_EQ(r.dw.program().id, std::string("eko"));
}

TEST(kapi_acilinca_durur_kapaninca_devam_eder) {
    Rig r;
    r.dw.start(prog("eko"));
    r.runUntil([&] { return r.dw.currentStep() == Step::Heat; });
    r.hw.setDoorClosed(false);
    r.step();
    CHECK_EQ(r.dw.state(), MachineState::Paused);
    CHECK(r.dw.isPausedByDoor());
    CHECK(!r.hw.anyActuatorOn());

    double elapsed = r.dw.elapsedSeconds();
    for (int i = 0; i < 120; ++i) r.step();
    CHECK_EQ(r.dw.elapsedSeconds(), elapsed);  // Duraklamada süre ilerlemez

    r.hw.setDoorClosed(true);
    r.step();
    CHECK_EQ(r.dw.state(), MachineState::Running);
    CHECK(r.hw.heaterOn());
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.state(), MachineState::Finished);
}

TEST(kullanici_duraklatma_ve_devam) {
    Rig r;
    r.dw.start(prog("hizli"));
    for (int i = 0; i < 100; ++i) r.step();
    CHECK(r.dw.pause());
    CHECK(!r.hw.anyActuatorOn());
    for (int i = 0; i < 100; ++i) r.step();
    CHECK_EQ(r.dw.state(), MachineState::Paused);  // Kendiliğinden devam etmez
    CHECK(r.dw.resume());
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.state(), MachineState::Finished);
}

TEST(kapi_acikken_devam_edilemez) {
    Rig r;
    r.dw.start(prog("hizli"));
    for (int i = 0; i < 50; ++i) r.step();
    r.dw.pause();
    r.hw.setDoorClosed(false);
    CHECK(!r.dw.resume());
    CHECK_EQ(r.dw.state(), MachineState::Paused);
}

TEST(iptal_suyu_tahliye_eder) {
    Rig r;
    r.dw.start(prog("eko"));
    r.runUntil([&] { return r.hw.waterLevelLiters() > 2.0; });
    CHECK(r.dw.cancel());
    CHECK_EQ(r.dw.state(), MachineState::Cancelling);
    CHECK(r.hw.drainOn());
    CHECK(r.runToEnd(600));
    CHECK_EQ(r.dw.state(), MachineState::Idle);
    CHECK(r.hw.waterLevelLiters() <= 0.05);
    CHECK(!r.hw.anyActuatorOn());
}

TEST(gecikmeli_baslatma) {
    Rig r;
    WashOptions o;
    o.delayMinutes = 30;
    CHECK(r.dw.start(prog("hizli"), o));
    CHECK_EQ(r.dw.state(), MachineState::DelayedStart);
    for (int i = 0; i < 30 * 60 - 1; ++i) r.step();
    CHECK_EQ(r.dw.state(), MachineState::DelayedStart);
    CHECK(!r.hw.anyActuatorOn());
    r.step();
    CHECK_EQ(r.dw.state(), MachineState::Running);
}

TEST(gecikmeli_baslatma_iptal) {
    Rig r;
    WashOptions o;
    o.delayMinutes = 10;
    r.dw.start(prog("hizli"), o);
    CHECK(r.dw.cancel());
    CHECK_EQ(r.dw.state(), MachineState::Idle);
}

TEST(yarim_yuk_daha_az_su_kullanir) {
    Rig full, half;
    WashOptions o;
    o.halfLoad = true;
    full.dw.start(prog("eko"));
    half.dw.start(prog("eko"), o);
    full.runToEnd();
    half.runToEnd();
    CHECK(half.dw.lastReport()->waterLiters < full.dw.lastReport()->waterLiters * 0.75);
    CHECK(half.dw.lastReport()->durationSec < full.dw.lastReport()->durationSec);
}

TEST(ekstra_kurutma_sureyi_uzatir) {
    WashOptions o;
    o.extraDry = true;
    auto normal = prog("eko");
    auto extra = normal.withOptions(o);
    CHECK(extra.phases.back().durationSec > normal.phases.back().durationSec);
    CHECK(extra.name.find("Ekstra") != std::string::npos);
}

TEST(E1_su_girisi_tikali) {
    Rig r;
    r.hw.injectFault(Fault::InletBlocked);
    r.dw.start(prog("eko"));
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.state(), MachineState::Error);
    CHECK_EQ(r.dw.error(), ErrorCode::FillTimeout);
    CHECK(!r.hw.anyActuatorOn());
    CHECK(!r.dw.lastReport()->success);
}

TEST(E2_tahliye_tikali) {
    Rig r;
    r.hw.injectFault(Fault::DrainBlocked);
    r.dw.start(prog("eko"));
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.error(), ErrorCode::DrainTimeout);
    CHECK(r.hw.waterLevelLiters() > 1.0);
}

TEST(E3_isitici_arizasi) {
    Rig r;
    r.hw.injectFault(Fault::HeaterBroken);
    r.dw.start(prog("eko"));
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.error(), ErrorCode::HeaterFailure);
    CHECK_EQ(r.dw.currentPhase(), Phase::MainWash);  // İlk ısıtma ana yıkamada
}

TEST(E4_sizinti_guvenlik_tahliyesi) {
    Rig r;
    r.dw.start(prog("eko"));
    for (int i = 0; i < 600; ++i) r.step();
    r.hw.injectFault(Fault::Leak);
    r.step();
    CHECK_EQ(r.dw.error(), ErrorCode::Leak);
    CHECK(r.hw.drainOn());       // Güvenlik tahliyesi
    CHECK(!r.hw.inletOpen());
    CHECK(!r.hw.heaterOn());
}

TEST(E5_asiri_isinma) {
    Rig r;
    r.hw.injectFault(Fault::ThermostatStuck);
    r.dw.start(prog("eko"));
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.error(), ErrorCode::Overheat);
}

TEST(E6_sensor_arizasi) {
    Rig r;
    r.dw.start(prog("eko"));
    for (int i = 0; i < 100; ++i) r.step();
    r.hw.injectFault(Fault::TempSensorBroken);
    r.step();
    CHECK_EQ(r.dw.error(), ErrorCode::SensorFailure);
}

TEST(sizintida_baslatilamaz) {
    Rig r;
    r.hw.injectFault(Fault::Leak);
    CHECK(!r.dw.start(prog("eko")));
}

TEST(arizadan_sonra_sifirlama) {
    Rig r;
    r.hw.injectFault(Fault::HeaterBroken);
    r.dw.start(prog("hizli"));
    r.runToEnd();
    CHECK_EQ(r.dw.state(), MachineState::Error);
    CHECK(!r.dw.start(prog("hizli")));  // Arızadayken başlatılamaz
    r.hw.clearFaults();
    CHECK(r.dw.reset());
    CHECK_EQ(r.dw.state(), MachineState::Idle);
    CHECK(r.dw.start(prog("hizli")));
    CHECK(r.runToEnd());
    CHECK_EQ(r.dw.state(), MachineState::Finished);  // Kalan su ön tahliyede atıldı
}

TEST(dongu_bildirimi_cagrilir) {
    Rig r;
    int calls = 0;
    r.dw.setCycleCallback([&](const CycleReport& rep) {
        ++calls;
        CHECK(rep.success);
    });
    r.dw.start(prog("onyikama"));
    r.runToEnd();
    CHECK_EQ(calls, 1);
}

TEST(gecmis_dosyasi_yaz_oku) {
    const char* path = "test_gecmis.csv";
    std::remove(path);
    UsageHistory h(path);
    CycleReport ok{"Eko 50°C", 7200, 12.7, 0.85, true, ErrorCode::None};
    CycleReport bad{"Hızlı 45°C", 900, 3.1, 0.1, false, ErrorCode::HeaterFailure};
    CHECK(h.append(ok));
    CHECK(h.append(bad));
    auto recs = h.load();
    std::remove(path);
    CHECK_EQ(recs.size(), std::size_t(2));
    CHECK_EQ(recs[0].program, std::string("Eko 50°C"));
    CHECK(std::fabs(recs[0].minutes - 120.0) < 0.01);
    CHECK_EQ(recs[0].result, std::string("TAMAM"));
    CHECK_EQ(recs[1].result, std::string("E3"));
}

TEST(sure_bicimlendirme) {
    CHECK_EQ(formatDuration(0), std::string("00:00:00"));
    CHECK_EQ(formatDuration(3725), std::string("01:02:05"));
    CHECK_EQ(formatDuration(-5), std::string("00:00:00"));
    CHECK_EQ(errorCodeShort(ErrorCode::Leak), std::string("E4"));
}

// ------------------------------------------------------------------ Çalıştırıcı

int main() {
    int failed = 0;
    for (const auto& t : registry()) {
        try {
            t.fn();
            std::cout << "[  OK  ] " << t.name << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "[ FAIL ] " << t.name << "\n         " << e.what() << '\n';
        }
    }
    std::cout << '\n' << (registry().size() - failed) << '/' << registry().size()
              << " test başarılı.\n";
    return failed == 0 ? 0 : 1;
}
