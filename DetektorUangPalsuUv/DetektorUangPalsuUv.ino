// Detektor Uang Palsu UV — LED UV 365 nm + fotodioda BPW34 + ESP32 + OLED
//
// Uang rupiah asli punya hasil cetak khusus (angka nominal, ornamen, tanda
// tangan) yang MEMENDAR dalam beberapa warna di bawah sinar UV, hanya di
// titik-titik tertentu (Peraturan Bank Indonesia, mis. pecahan Rp10.000
// emisi 2016 dan Rp1.000 emisi 2022). Alat ini menyinari uang dengan LED UV
// 365 nm, lalu fotodioda membaca cahaya tampak dari pendar itu di titik
// fitur pengaman. Hasilnya dibandingkan dengan ambang (threshold) setelah
// dikurangi cahaya ruangan (kalibrasi ambient).
//
// CARA PAKAI:
//   1. Nyalakan alat di ruangan yang tidak terlalu terang, tanpa uang di
//      atas sensor — alat mengukur cahaya ruangan (ambient) sekali.
//   2. Letakkan uang di atas sensor (tepat di titik fitur yang berpendar,
//      mis. angka nominal), tekan tombol CEK.
//   3. LED UV menyala sebentar, fotodioda membaca pendarnya:
//      - Pendar kuat  -> LED HIJAU + OLED "ASLI" (lolos cek awal)
//      - Pendar lemah -> LED MERAH + buzzer + OLED "CURIGA PALSU"
//
// JUJUR SOAL BATAS ALAT INI: ini adalah CEK AWAL, bukan vonis mutlak.
// Kertas palsu umumnya memakai kertas biasa berpencerah optik sehingga
// bisa ikut berpendar — karena itu hasil "ASLI" bukan jaminan 100%.
// Kalau hasil "CURIGA PALSU", cek juga ciri lain: raba tekstur kasar,
// terawang tanda air, dan periksa benang pengaman.
//
// CATATAN FISIKA (supaya tidak salah paham): fotodioda BPW34 membaca
// CAHAYA TAMPAK dari pendar tinta pengaman, BUKAN sinar UV-nya langsung
// (rentang spektral BPW34 430-1100 nm, datasheet Vishay; pendar tinta
// pengaman jatuh di cahaya tampak). LED UV 365 nm hanya sebagai sumber
// eksitasi. JANGAN menatap LED UV langsung — pakai kacamata pelindung UV
// saat pengujian.
//
// Wiring (lihat schematic.png):
//   LED UV 365 nm: anoda -> 5V (VIN), katoda -> kolektor 2N2222,
//     emitor 2N2222 -> GND, basis 2N2222 -> GPIO25 via resistor 1 kOhm
//   Fotodioda BPW34: katoda -> 3V3, anoda -> GPIO34 (ADC) + resistor
//     10 kOhm pull-down ke GND
//   OLED SSD1306 128x64 I2C (0x3C): SDA -> GPIO21, SCL -> GPIO22, VCC -> 3V3
//   LED hijau (ASLI): GPIO26 -> resistor 220 Ohm -> anoda, katoda -> GND
//   LED merah (CURIGA): GPIO27 -> resistor 220 Ohm -> anoda, katoda -> GND
//   Buzzer aktif 5V: + -> GPIO32 (HIGH = bunyi), - -> GND
//   Tombol CEK: GPIO14 -> GND (INPUT_PULLUP, tekan = LOW)
//
// Terverifikasi compile: lihat README.md.

// Telegram (opsional — set 1 bila mau notifikasi saat hasil CURIGA)
#define USE_TELEGRAM 0

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#endif

// ---------------- KONFIGURASI (ubah di sini) ----------------

// Pin
const uint8_t PIN_LED_UV    = 25;  // basis 2N2222, HIGH = LED UV menyala
const uint8_t PIN_FOTODIODA = 34;  // ADC1, hanya input
const uint8_t PIN_LED_HIJAU = 26;  // HIGH = menyala (uang lolos cek awal)
const uint8_t PIN_LED_MERAH = 27;  // HIGH = menyala (uang mencurigakan)
const uint8_t PIN_BUZZER    = 32;  // buzzer aktif, HIGH = bunyi
const uint8_t PIN_TOMBOL    = 14;  // tombol CEK ke GND, INPUT_PULLUP
const uint8_t PIN_SDA       = 21;  // OLED SDA
const uint8_t PIN_SCL       = 22;  // OLED SCL

// Pengukuran fotodioda (ADC 12-bit, 0-4095). Fotodioda: katoda ke 3V3,
// anoda ke GPIO34 + pull-down 10 kOhm — makin terang pendar, makin tinggi
// nilai ADC. Nilai diukur sebagai SELISIH terhadap cahaya ruangan, jadi
// angka mutlaknya tergantung jarak dan terang ruangan.
const uint8_t  JUMLAH_SAMPEL      = 20;   // bacaan dirata-rata per pengukuran
const uint16_t WAKTU_STABIL_MS    = 200;  // tunggu LED UV stabil sebelum baca
const uint16_t AMBANG_PENDAR      = 300;  // selisih ADC di atas ini = pendar
                                           // kuat (ASLI). Nilai awal — kalau
                                           // hasil selalu ASLI/CURIGA, naikkan
                                           // atau turunkan setelah uji dengan
                                           // uang asli di ruanganmu.

// Tombol dan bunyi
const uint32_t DEBOUNCE_TOMBOL_MS = 50;   // abaikan pantulan tombol
const uint16_t DURASI_BUNYI_MS    = 300;  // sekali bunyi 300 ms
const uint8_t  BUNYI_CURIGA_KALI  = 3;    // hasil curiga: bunyi 3 kali

// OLED SSD1306 128x64, alamat I2C 0x3C
const uint8_t  LEBAR_OLED   = 128;
const uint8_t  TINGGI_OLED  = 64;
const uint8_t  ALAMAT_OLED  = 0x3C;

// Telegram (opsional) — diatur di atas file, di dekat include.
//   USE_TELEGRAM (0) — kirim notifikasi Telegram saat hasil CURIGA.
//   Set 1 untuk aktif.
#if USE_TELEGRAM
const char* WIFI_SSID = "NamaWiFi";
const char* WIFI_PASS = "SandiWiFi";
const char* BOT_TOKEN = "123456:ABCDEF";
const char* CHAT_ID   = "123456789";
#endif

// ---------------- STATE ----------------

Adafruit_SSD1306 oled(LEBAR_OLED, TINGGI_OLED, &Wire, -1);

#if USE_TELEGRAM
WiFiClientSecure clientTelegram;
UniversalTelegramBot bot(BOT_TOKEN, clientTelegram);
#endif

uint16_t nilaiAmbient = 0;   // ADC fotodioda saat LED UV mati (cahaya ruangan)
uint16_t nilaiTerakhir = 0;   // selisih pendar pada cek terakhir
bool     hasilTerakhirAsli = false;  // hasil cek terakhir
bool     sudahPernahCek = false;     // ada hasil cek untuk ditampilkan
uint32_t tombolTerakhirMs = 0;       // waktu tekan tombol terakhir (debounce)
bool     tombolSebelumnya = HIGH;    // state tombol sebelumnya

// ---------------- FUNGSI ----------------

// Rata-rata N bacaan ADC fotodioda (meredam noise).
uint16_t bacaRataRata() {
  uint32_t jumlah = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlah += analogRead(PIN_FOTODIODA);
    delay(5);
  }
  return (uint16_t)(jumlah / JUMLAH_SAMPEL);
}

// Ukur cahaya ruangan dengan LED UV mati. Panggil sekali di setup, tanpa
// uang di atas sensor, supaya selisih pendar tidak tertutup cahaya ruangan.
void kalibrasiAmbient() {
  digitalWrite(PIN_LED_UV, LOW);
  delay(WAKTU_STABIL_MS);
  nilaiAmbient = bacaRataRata();
  Serial.print("Ambient (LED UV mati): ");
  Serial.println(nilaiAmbient);
}

// Bunyikan buzzer aktif sebanyak `kali`, masing-masing DURASI_BUNYI_MS.
void bunyiBuzzer(uint8_t kali) {
  for (uint8_t i = 0; i < kali; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(DURASI_BUNYI_MS);
    digitalWrite(PIN_BUZZER, LOW);
    if (i + 1 < kali) {
      delay(DURASI_BUNYI_MS);
    }
  }
}

// Tampilkan status di OLED: baris 1 judul, baris 2 hasil besar,
// baris 3-4 nilai ukur.
void tampilkanOled(const char* judul, const char* hasil,
                   uint16_t nilaiTerang, uint16_t selisih) {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 0);
  oled.println(judul);
  oled.setTextSize(2);
  oled.setCursor(0, 16);
  oled.println(hasil);
  oled.setTextSize(1);
  oled.setCursor(0, 40);
  oled.print("Terang: ");
  oled.println(nilaiTerang);
  oled.setCursor(0, 52);
  oled.print("Pendar: ");
  oled.print(selisih);
  oled.print(" (ambang ");
  oled.print(AMBANG_PENDAR);
  oled.println(")");
  oled.display();
}

#if USE_TELEGRAM
void kirimTelegramCuriga(uint16_t selisih) {
  String pesan = "Detektor UV: uang CURIGA PALSU! Pendar hanya ";
  pesan += String(selisih);
  pesan += " (ambang ";
  pesan += String(AMBANG_PENDAR);
  pesan += "). Cek ciri lain: raba, terawang.";
  bot.sendMessage(CHAT_ID, pesan, "");
}
#endif

// Satu kali pengecekan: nyalakan LED UV, baca pendar, matikan LED UV,
// bandingkan dengan ambang, tampilkan hasil + lampu + buzzer.
void lakukanPengecekan() {
  digitalWrite(PIN_LED_UV, HIGH);
  delay(WAKTU_STABIL_MS);
  uint16_t nilaiTerang = bacaRataRata();
  digitalWrite(PIN_LED_UV, LOW);

  uint16_t selisih = (nilaiTerang > nilaiAmbient)
                         ? (nilaiTerang - nilaiAmbient) : 0;
  nilaiTerakhir = selisih;
  hasilTerakhirAsli = (selisih >= AMBANG_PENDAR);
  sudahPernahCek = true;

  Serial.print("Terang: ");
  Serial.print(nilaiTerang);
  Serial.print(", ambient: ");
  Serial.print(nilaiAmbient);
  Serial.print(", pendar: ");
  Serial.print(selisih);
  Serial.print(" -> ");
  Serial.println(hasilTerakhirAsli ? "ASLI" : "CURIGA PALSU");

  if (hasilTerakhirAsli) {
    digitalWrite(PIN_LED_HIJAU, HIGH);
    digitalWrite(PIN_LED_MERAH, LOW);
    tampilkanOled("Detektor UV 365 nm", "ASLI", nilaiTerang, selisih);
    bunyiBuzzer(1);
  } else {
    digitalWrite(PIN_LED_HIJAU, LOW);
    digitalWrite(PIN_LED_MERAH, HIGH);
    tampilkanOled("Detektor UV 365 nm", "CURIGA!", nilaiTerang, selisih);
    bunyiBuzzer(BUNYI_CURIGA_KALI);
#if USE_TELEGRAM
    kirimTelegramCuriga(selisih);
#endif
  }
}

// ---------------- SETUP & LOOP ----------------

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED_UV, OUTPUT);
  pinMode(PIN_LED_HIJAU, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_TOMBOL, INPUT_PULLUP);
  digitalWrite(PIN_LED_UV, LOW);
  digitalWrite(PIN_LED_HIJAU, LOW);
  digitalWrite(PIN_LED_MERAH, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  Wire.begin(PIN_SDA, PIN_SCL);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, ALAMAT_OLED)) {
    Serial.println("OLED tidak ditemukan di 0x3C!");
    while (true) {
      delay(1000);
    }
  }
  tampilkanOled("Detektor UV 365 nm", "KALIBRASI", 0, 0);

#if USE_TELEGRAM
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  clientTelegram.setInsecure();
#endif

  kalibrasiAmbient();
  tampilkanOled("Detektor UV 365 nm", "SIAP CEK", nilaiAmbient, 0);
  Serial.println("Siap. Letakkan uang, tekan tombol CEK.");
}

void loop() {
  bool tombolSekarang = digitalRead(PIN_TOMBOL);
  uint32_t sekarangMs = millis();

  // Tombol ditekan (LOW, aktif) dengan debounce -> lakukan pengecekan.
  if (tombolSekarang == LOW && tombolSebelumnya == HIGH &&
      (sekarangMs - tombolTerakhirMs) > DEBOUNCE_TOMBOL_MS) {
    tombolTerakhirMs = sekarangMs;
    lakukanPengecekan();
  }
  tombolSebelumnya = tombolSekarang;

  // Tampilan idle: hasil cek terakhir tetap tampil; sebelum cek pertama,
  // tampilkan ambient supaya pengguna tahu sensor hidup.
  if (!sudahPernahCek) {
    static uint32_t oledTerakhirMs = 0;
    if (sekarangMs - oledTerakhirMs > 1000) {
      oledTerakhirMs = sekarangMs;
      tampilkanOled("Detektor UV 365 nm", "SIAP CEK",
                    bacaRataRata(), 0);
    }
  }

  delay(10);
}
