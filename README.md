# 🍽️ Akıllı Bulaşık Makinesi Simülatörü

![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)
![CMake](https://img.shields.io/badge/build-CMake-green.svg)
![License: MIT](https://img.shields.io/badge/license-MIT-yellow.svg)

Bir bulaşık makinesinin **gömülü kontrol yazılımını** C++17 ile modelleyen bir simülatör.
Proje gerçek bir makinedeki kontrol kartının yaptığı işleri taklit eder: programları
fazlara ve adımlara bölerek çalıştırır, sensörleri okur, aktüatörleri sürer, güvenlik
kontrolleri yapar ve arıza durumunda **E1–E6** hata kodları üretir.

Kontrol yazılımı donanıma bir **donanım soyutlama katmanı (HAL)** üzerinden eriştiği için
aynı `Dishwasher` sınıfı, `IHardware` arayüzünün gerçek bir uygulamasıyla (ör. bir
mikrodenetleyicinin GPIO/ADC sürücüleriyle) değiştirilmeden kullanılabilir.

---

## ✨ Özellikler

- **Sonlu durum makinesi (FSM)**: Beklemede → Gecikmeli Başlatma → Çalışıyor ⇄ Duraklatıldı → Tamamlandı / Arıza / İptal
- **5 yıkama programı**: Eko 50°C, Yoğun 70°C, Hızlı 45°C, Hassas 40°C, Ön Yıkama
- **Seçenekler**: Yarım yük, ekstra kurutma, gecikmeli başlatma (0–24 saat)
- **Fizik simülasyonu**: su seviyesi, ısıtma (P = m·c·ΔT), çevreye ısı kaybı (Newton soğuma yasası), soğuk su karışımı
- **Termostat**: histerezisli aç/kapa sıcaklık kontrolü
- **Güvenlik**:
  - Kapı açılınca tüm pompalar ve ısıtıcı anında durur, kapanınca kaldığı yerden devam eder
  - Isıtıcı bekçisi (watchdog): ısıtıcı açıkken sıcaklık artmıyorsa arıza verir
  - Sızıntıda su girişini keser ve güvenlik tahliyesi yapar (Aquastop)
  - Aşırı ısınma ve sensör kopukluğu tespiti
- **Arıza enjeksiyonu**: çalışma sırasında arıza oluşturup makinenin tepkisini izleyebilirsiniz
- **Su ve enerji tüketimi ölçümü**, kalan süre tahmini ve ilerleme çubuğu
- **Kullanım geçmişi**: her döngü CSV dosyasına kaydedilir
- **Çoklu thread**: simülasyon arka planda hızlandırılmış zamanla (1x–5000x) çalışırken komut verilebilir
- **27 birim testi** ve GitHub Actions ile Linux / Windows / macOS üzerinde otomatik derleme + test

---

## 🏗️ Mimari

```
┌──────────────────────────────────────────────┐
│  main.cpp  (konsol arayüzü, menü, thread'ler)│
└───────────────┬──────────────────────────────┘
                │ komutlar: start / pause / resume / cancel
                ▼
┌──────────────────────────────────────────────┐      ┌──────────────┐
│  Dishwasher  (kontrol birimi, durum makinesi)│ ───▶ │   Logger     │
│  - faz/adım sıralama, termostat, watchdog    │      └──────────────┘
│  - güvenlik kontrolleri, süre tahmini        │      ┌──────────────┐
└───────────────┬──────────────────────────────┘ ───▶ │ UsageHistory │ (CSV)
                │ IHardware (HAL)                     └──────────────┘
                ▼
┌──────────────────────────────────────────────┐
│  SimulatedHardware (fizik modeli + arızalar) │  ← gerçek donanım sürücüsüyle
└──────────────────────────────────────────────┘    değiştirilebilir
```

### Durum makinesi

```mermaid
stateDiagram-v2
    [*] --> Beklemede
    Beklemede --> GecikmeliBaslatma: start (gecikme > 0)
    Beklemede --> Calisiyor: start
    GecikmeliBaslatma --> Calisiyor: süre doldu
    GecikmeliBaslatma --> Beklemede: iptal
    Calisiyor --> Duraklatildi: pause / kapı açıldı
    Duraklatildi --> Calisiyor: resume / kapı kapandı
    Calisiyor --> IptalEdiliyor: iptal
    Duraklatildi --> IptalEdiliyor: iptal
    IptalEdiliyor --> Beklemede: su tahliye edildi
    Calisiyor --> Tamamlandi: son faz bitti
    Calisiyor --> Ariza: güvenlik ihlali
    Tamamlandi --> Beklemede: reset
    Ariza --> Beklemede: reset (servis)
```

### Bir fazın adımları

Her yıkama/durulama fazı şu adımlardan oluşur; kurutma fazında yalnızca **Kurutma** adımı vardır:

```
Su Alma ──▶ Isıtma (hedef sıcaklık varsa) ──▶ Sirkülasyon (termostatlı) ──▶ Tahliye
```

Ana yıkamanın sirkülasyon adımında deterjan, sıcak durulamada parlatıcı verilir.
Her döngü, haznede kalmış olabilecek suyun tahliyesiyle başlar.

---

## ⚠️ Arıza kodları

| Kod | Anlamı                    | Algılama yöntemi                                        |
|-----|---------------------------|---------------------------------------------------------|
| E1  | Su alma zaman aşımı       | Hedef seviyeye beklenen sürede ulaşılamadı              |
| E2  | Tahliye zaman aşımı       | Su 3 dakikada boşaltılamadı                             |
| E3  | Isıtıcı arızası           | Watchdog: ısıtıcı açıkken 3 dk'da < 1 °C artış          |
| E4  | Su sızıntısı              | Taban şamandırası; su kesilir, tahliye pompası çalışır |
| E5  | Aşırı ısınma              | Sıcaklık > 85 °C (ör. yapışmış röle)                    |
| E6  | Sıcaklık sensörü arızası  | Okuma -20 °C … 110 °C aralığı dışında                    |

---

## 🔧 Derleme

Gereksinimler: C++17 destekli bir derleyici (GCC 8+, Clang 7+, MSVC 2019+) ve CMake 3.14+.

```bash
cmake -S . -B build
cmake --build build --config Release
```

Testleri çalıştırmak için:

```bash
ctest --test-dir build -C Release --output-on-failure
```

CMake kullanmadan doğrudan g++ ile:

```bash
g++ -std=c++17 -O2 -Iinclude src/*.cpp -o bulasik -pthread
```

> **Windows:** Visual Studio'da *"Open Folder"* ile proje klasörünü açmanız yeterlidir, CMake otomatik algılanır.
> Program Türkçe karakterler için konsolu otomatik olarak UTF-8'e geçirir.

---

## ▶️ Kullanım

### İnteraktif mod

```bash
./build/bulasik
```

Menüden program seçip başlattıktan sonra simülasyon arka planda çalışır ve şu komutları verebilirsiniz:

| Komut      | İşlev                                              |
|------------|----------------------------------------------------|
| `s`        | Ayrıntılı durum (sensörler, aktüatörler)           |
| `k`        | Kapıyı aç / kapat                                  |
| `d` / `b`  | Duraklat / devam et                                |
| `i`        | İptal (su tahliye edilir)                          |
| `h 600`    | Simülasyon hızını 600x yap                         |
| `a 3`      | Arıza enjekte et (1–6, liste için `?`)             |

Örnek çıktı:

```
[00:05:33] BİLGİ  Isıtılıyor: 15.9 °C -> 50.0 °C.
[00:12:47] BİLGİ  Hedef sıcaklığa ulaşıldı (50.0 °C).
[00:12:47] BİLGİ  Deterjan haznesi açıldı.
>> [######...................]  22.1% | Ana Yıkama / Sirkülasyon | 3.5 L | 49.1 °C | kalan ~01:12:40
k
Kapı açıldı.
[00:21:10] UYARI  Kapı açıldı! Güvenlik için tüm pompalar ve ısıtıcı durduruldu.
k
Kapı kapatıldı.
[00:21:42] BİLGİ  Kapı kapandı, program kaldığı yerden devam ediyor.
```

### Komut satırı modu

Programı beklemeden sonuna kadar simüle eder (betikler ve CI için):

```bash
./build/bulasik --list                              # programları listele
./build/bulasik --program eko                       # Eko programını çalıştır
./build/bulasik --program yogun --half --extra-dry  # seçeneklerle
./build/bulasik --program hizli --fault isitici     # E3 arızasını gözlemle
./build/bulasik --history                           # kullanım geçmişi
```

Çıkış kodu: `0` = başarılı, `1` = arıza, `2+` = kullanım hatası.

---

## 📁 Proje yapısı

```
├── include/
│   ├── Types.h              # Enum'lar (durum, faz, adım, hata kodu) ve yardımcılar
│   ├── WashProgram.h        # Program/faz tanımları ve program kütüphanesi
│   ├── Hardware.h           # IHardware: donanım soyutlama arayüzü
│   ├── SimulatedHardware.h  # Fizik modeli + arıza enjeksiyonu
│   ├── Dishwasher.h         # Kontrol birimi (durum makinesi)
│   ├── Logger.h             # Olay günlüğü
│   └── UsageHistory.h       # CSV kullanım geçmişi
├── src/                     # Uygulama dosyaları + main.cpp
├── tests/test_main.cpp      # 27 birim testi (bağımlılıksız mini test çatısı)
├── .github/workflows/ci.yml # Linux/Windows/macOS derleme ve test
└── CMakeLists.txt
```

## 🧩 Yeni program eklemek

`src/WashProgram.cpp` içindeki `ProgramLibrary::all()` listesine bir kayıt eklemeniz yeterli:

```cpp
{"cam", "Cam 35°C", "Kristal bardaklar için.",
 {
     {Phase::MainWash, 3.0, 35.0, 1200},   // faz, su (L), sıcaklık (°C), süre (s)
     {Phase::HotRinse, 3.0, 50.0,  300},
     {Phase::Drying,   0.0,  0.0,  900},
 }},
```

## 🔌 Gerçek donanıma taşımak

`IHardware` arayüzünü uygulayan bir sınıf yazın (valfler/pompalar için röle çıkışları,
sıcaklık için NTC + ADC, seviye için basınç sensörü) ve `Dishwasher`'a verin.
`tick()` fonksiyonunu bir zamanlayıcı kesmesinden veya ana döngüden periyodik olarak
çağırmanız yeterlidir; kontrol mantığında değişiklik gerekmez.

## 📄 Lisans

MIT — ayrıntılar için [LICENSE](LICENSE) dosyasına bakın.
