# Detektor Uang Palsu UV — LED UV 365 nm + Fotodioda + ESP32

Uang seratus ribumu asli atau palsu? Alat kecil ini menyinari uang dengan
LED UV 365 nm, lalu menilai pendarnya dalam sedetik — jadi uang yang
mencurigakan ketahuan sebelum kamu rugi.

Uang rupiah asli punya hasil cetak khusus (angka nominal, ornamen, tanda
tangan) yang **memendar dalam beberapa warna di bawah sinar UV, hanya di
titik-titik tertentu** (Peraturan Bank Indonesia, mis. pecahan Rp10.000
emisi 2016 dan Rp1.000 emisi 2022). Fotodioda BPW34 membaca cahaya tampak
dari pendar itu di titik fitur pengaman, ESP32 membandingkan dengan ambang
setelah dikurangi cahaya ruangan (kalibrasi ambient), lalu hasilnya tampil
di OLED: pendar kuat → LED hijau + "ASLI", pendar lemah → LED merah +
buzzer + "CURIGA PALSU".

Video penjelasan (60 detik):
https://youtube.com/shorts/yyHI6IL7f0U

## Jujur soal batas alat ini

Ini adalah **cek awal, bukan vonis mutlak**. Kertas palsu umumnya memakai
kertas biasa berpencerah optik sehingga seluruh permukaannya bisa ikut
berpendar putih terang — karena itu hasil "ASLI" bukan jaminan 100%.
Kalau hasil "CURIGA PALSU", cek juga ciri lain: raba tekstur kasar,
terawang tanda air, dan periksa benang pengaman.

## Keamanan

**Jangan menatap LED UV 365 nm langsung** — pakai kacamata pelindung UV
saat pengujian. LED UV di sini hanya sebagai sumber eksitasi; fotodioda
BPW34 membaca cahaya tampak dari pendar tinta pengaman, bukan sinar UV-nya
langsung (rentang spektral BPW34 430–1100 nm, datasheet Vishay).

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| LED UV 365 nm | Sumber eksitasi (sinari fitur pengaman) |
| Transistor NPN 2N2222 | Saklar LED UV (arus LED lebih besar dari pin GPIO) |
| Resistor 1 kΩ | Resistor basis 2N2222 |
| Fotodioda BPW34 | Membaca cahaya tampak dari pendar |
| Resistor 10 kΩ | Pull-down anoda fotodioda ke GND |
| OLED SSD1306 128x64 I2C (0x3C) | Tampil hasil ASLI / CURIGA PALSU |
| LED hijau | Menyala bila hasil ASLI |
| LED merah | Menyala bila hasil CURIGA PALSU |
| Resistor 220 Ω (x2) | Pembatas arus LED hijau + merah |
| Buzzer aktif 5V | Bunyi 3x saat hasil CURIGA PALSU |
| Tombol | Tekan = cek uang |

## Wiring

| Dari | Ke |
|---|---|
| LED UV anoda | 5V (VIN ESP32) |
| LED UV katoda | Kolektor 2N2222 |
| 2N2222 emitor | GND |
| 2N2222 basis | ESP32 GPIO25 via resistor 1 kΩ |
| Fotodioda katoda | ESP32 3V3 |
| Fotodioda anoda | ESP32 GPIO34 (ADC) + resistor 10 kΩ ke GND |
| OLED SDA | ESP32 GPIO21 |
| OLED SCL | ESP32 GPIO22 |
| OLED VCC | ESP32 3V3 |
| LED hijau anoda | ESP32 GPIO26 via resistor 220 Ω |
| LED merah anoda | ESP32 GPIO27 via resistor 220 Ω |
| LED hijau/merah katoda | GND |
| Buzzer + | ESP32 GPIO32 (aktif HIGH) |
| Buzzer - | GND |
| Tombol | ESP32 GPIO14 → GND (INPUT_PULLUP) |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

1. Saat dinyalakan, alat mengukur cahaya ruangan (ambient) sekali, tanpa
   uang di atas sensor dan LED UV mati.
2. Letakkan uang di atas sensor (tepat di titik fitur yang berpendar,
   mis. angka nominal), tekan tombol CEK.
3. LED UV menyala 200 ms, fotodioda membaca 20 sampel ADC dan dirata-rata.
4. Selisih (pendar − ambient) dibandingkan dengan ambang 300:
   selisih ≥ ambang → LED hijau + OLED "ASLI" + bunyi 1x;
   selisih < ambang → LED merah + OLED "CURIGA PALSU" + buzzer 3x
   (+ notifikasi Telegram bila `USE_TELEGRAM` 1).
5. Uang asli lolos dalam sedetik; yang mencurigakan langsung ketahuan.

## Konfigurasi (di awal sketch)

- `AMBANG_PENDAR` (300) — ambang selisih ADC (12-bit, 0–4095). Nilai
  awal — **kalibrasi di tempat**: ukur selisih uang asli dan uang yang
  dicurigai di ruanganmu, lalu set ambang di antara keduanya.
- `JUMLAH_SAMPEL` (20) — jumlah bacaan ADC yang dirata-rata tiap cek.
- `WAKTU_STABIL_MS` (200) — jeda setelah LED UV menyala sebelum membaca.
- `DURASI_BUNYI_MS` (300) / `BUNYI_CURIGA_KALI` (3) — bunyi buzzer.
- `DEBOUNCE_TOMBOL_MS` (50) — debounce tombol CEK.
- `USE_TELEGRAM` (0) — kirim notifikasi Telegram saat hasil CURIGA.
  Set 1 untuk aktif, lalu isi `WIFI_SSID`, `WIFI_PASS`, `BOT_TOKEN`,
  `CHAT_ID`.

## Library yang dibutuhkan

| Library | Versi | Keterangan |
|---|---|---|
| Adafruit SSD1306 | 2.5.18 | OLED 128x64 I2C |
| Adafruit GFX Library | 2.0.0 | Grafis OLED (dependensi SSD1306) |
| Adafruit BusIO | — | Dependensi SSD1306 |
| UniversalTelegramBot | 1.3.0 | Notifikasi Telegram (bila USE_TELEGRAM 1) |
| ArduinoJson | 6.21.5 | Parsing Telegram (WAJIB v6 — v7 tidak dipakai di sini) |

Semua library di atas juga tersedia sebagai ZIP di folder [`libraries/`](libraries/)
— install lewat Arduino IDE: Sketch → Include Library → Add .ZIP Library.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 DetektorUangPalsuUv
```

Terverifikasi 5 Des 2026: sketch 333.857 byte (25% flash),
RAM 24.880 byte (7%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
