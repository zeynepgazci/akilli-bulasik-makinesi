#include "WashProgram.h"

#include <algorithm>

namespace dw {

WashProgram WashProgram::withOptions(const WashOptions& o) const {
    WashProgram p = *this;
    for (auto& ph : p.phases) {
        if (o.halfLoad && ph.phase != Phase::Drying) {
            ph.waterLiters *= 0.65;
            ph.durationSec = static_cast<int>(ph.durationSec * 0.85);
        }
        if (o.extraDry) {
            if (ph.phase == Phase::Drying)
                ph.durationSec = static_cast<int>(ph.durationSec * 1.5);
            if (ph.phase == Phase::HotRinse)
                ph.targetTempC = std::min(ph.targetTempC + 5.0, 75.0);
        }
    }
    if (o.halfLoad) p.name += " + Yarım Yük";
    if (o.extraDry) p.name += " + Ekstra Kurutma";
    return p;
}

std::string WashProgram::validate() const {
    if (id.empty())     return "Program kimliği boş";
    if (phases.empty()) return "Programda hiç faz yok";
    for (const auto& ph : phases) {
        if (ph.durationSec <= 0) return "Faz süresi pozitif olmalı: " + toString(ph.phase);
        if (ph.phase == Phase::Drying) {
            if (ph.waterLiters != 0.0) return "Kurutma fazında su alınmaz";
        } else {
            if (ph.waterLiters < 1.0 || ph.waterLiters > 6.0)
                return "Su miktarı 1-6 L aralığında olmalı: " + toString(ph.phase);
        }
        if (ph.targetTempC < 0.0 || ph.targetTempC > 75.0)
            return "Hedef sıcaklık 0-75 °C aralığında olmalı: " + toString(ph.phase);
    }
    return "";
}

double WashProgram::totalWaterLiters() const {
    double sum = 0.0;
    for (const auto& ph : phases) sum += ph.waterLiters;
    return sum;
}

const std::vector<WashProgram>& ProgramLibrary::all() {
    static const std::vector<WashProgram> programs = {
        {"eko", "Eko 50°C",
         "Normal kirli bulaşıklar için en az enerji ve su tüketen program.",
         {
             {Phase::PreWash,  3.0,  0.0,  300},
             {Phase::MainWash, 3.5, 50.0, 1800},
             {Phase::Rinse,    3.0,  0.0,  300},
             {Phase::HotRinse, 3.0, 65.0,  600},
             {Phase::Drying,   0.0,  0.0, 1800},
         }},
        {"yogun", "Yoğun 70°C",
         "Tencere, tava ve çok kirli bulaşıklar için.",
         {
             {Phase::PreWash,  3.5, 45.0,  600},
             {Phase::MainWash, 4.0, 70.0, 2100},
             {Phase::Rinse,    3.5,  0.0,  420},
             {Phase::Rinse,    3.5,  0.0,  420},
             {Phase::HotRinse, 3.5, 70.0,  600},
             {Phase::Drying,   0.0,  0.0, 2100},
         }},
        {"hizli", "Hızlı 45°C",
         "Az kirli bulaşıklar için kısa program.",
         {
             {Phase::MainWash, 3.0, 45.0, 900},
             {Phase::HotRinse, 3.0, 55.0, 300},
             {Phase::Drying,   0.0,  0.0, 600},
         }},
        {"hassas", "Hassas 40°C",
         "Cam ve hassas bulaşıklar için düşük sıcaklıkta yıkama.",
         {
             {Phase::PreWash,  3.0,  0.0,  240},
             {Phase::MainWash, 3.5, 40.0, 1500},
             {Phase::Rinse,    3.0,  0.0,  300},
             {Phase::HotRinse, 3.0, 55.0,  480},
             {Phase::Drying,   0.0,  0.0, 1500},
         }},
        {"onyikama", "Ön Yıkama",
         "Makine dolana kadar bekleyecek bulaşıkları ıslatmak için.",
         {
             {Phase::PreWash, 3.0, 0.0, 480},
         }},
    };
    return programs;
}

const WashProgram* ProgramLibrary::find(const std::string& id) {
    for (const auto& p : all())
        if (p.id == id) return &p;
    return nullptr;
}

} // namespace dw
