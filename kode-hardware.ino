// ==========================================
// ALARM POHON
// 1 PIEZO + NUMPAD + LCD + LED
//
// Piezo       : A1
//              Resistor 1 kΩ seri menuju A1
//              Resistor 1 MΩ antara A1 dan GND
//
// Keypad 4x4  : R1-R4 ke D9, D8, D7, D6
//               C1-C4 ke D5, D4, D3, D2
//
// LED Hijau   : D11
// LED Merah   : D12
//
// LCD I2C     : SDA A4, SCL A5
//
//
// Pengukuran:
// - Hanya satu kali pengukuran.
// - Tekan A untuk memulai.
// - ketukan palu secara manual.
// - Piezo mendeteksi getaran dan menghentikan timer.
// - Kecepatan = jarak (meter) / waktu (detik).
//
// Tombol:
// INPUT JARAK:
//   0-9 = memasukkan jarak
//   *   = hapus
//   #   = konfirmasi
//
// SIAP:
//   A = mulai pengujian
//   B = cek nilai mentah piezo
//   D = masukkan jarak baru
//
// KONFIRMASI:
//   A = mulai timer
//   D = batalkan
//
// HASIL:
//   A = pengujian baru
//   D = masukkan jarak baru
//
// Library:
//   Keypad
//   LiquidCrystal_I2C
// ==========================================

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <stdlib.h>

// ==========================================
// PIN
// ==========================================

const byte PIEZO_PIN = A1;

const byte LED_HIJAU = 11;
const byte LED_MERAH = 12;

// ==========================================
// KEYPAD
// ==========================================

const byte BARIS = 4;
const byte KOLOM = 4;

char peta[BARIS][KOLOM] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

// Pin baris R1-R4
byte pinBaris[BARIS] = {9, 8, 7, 6};

// Pin kolom C1-C4
byte pinKolom[KOLOM] = {5, 4, 3, 2};

// Membuat objek keypad
Keypad keypad = Keypad(
  makeKeymap(peta),
  pinBaris,
  pinKolom,
  BARIS,
  KOLOM
);

// ==========================================
// LCD
// ==========================================

LiquidCrystal_I2C lcd(0x27, 16, 2);

// ==========================================
// PARAMETER PENGUKURAN
// ==========================================

// Perubahan minimum dari baseline untuk deteksi getaran
const int AMBANG = 2;

// Jumlah pembacaan berturut-turut yang melewati ambang
const byte SAMPEL_BERUNTUN = 2;

// Jeda awal sebelum pengukuran
const unsigned int JEDA_AWAL_MS = 600;

// Batas waktu menunggu getaran
const unsigned long TUNGGU_GETAR_MS = 8000UL;

// Waktu tampilan nilai mentah piezo
const unsigned long DURASI_TES_MS = 3000UL;

// ==========================================
// STATUS PROGRAM
// ==========================================

enum Status {
  INPUT_JARAK,
  SIAP_MULAI,
  KONFIRMASI,
  HASIL
};

Status status = INPUT_JARAK;

// Status hasil pengukuran
enum HasilUkur {
  UKUR_OK,
  TIDAK_ADA_GETAR,
  DIBATALKAN
};

// ==========================================
// VARIABEL
// ==========================================

char bufJarak[5] = "";
byte panjangBuf = 0;

float jarak = 0.0;

int baseline = 0;
int noise = 0;

unsigned long waktuRambatUs = 0;

float kecepatanMps = 0.0;

bool hasilValid = false;

// ==========================================
// FUNGSI LED
// ==========================================

void ledMati() {
  digitalWrite(LED_HIJAU, LOW);
  digitalWrite(LED_MERAH, LOW);
}

// ==========================================
// FUNGSI LCD
// ==========================================

void lcdBaris(byte baris, const char* teks) {
  char buf[17];

  // Mengisi sisa karakter dengan spasi
  snprintf(buf, sizeof(buf), "%-16s", teks);

  lcd.setCursor(0, baris);
  lcd.print(buf);
}

// ==========================================
// FUNGSI SENSOR
// ==========================================

// Membaca rata-rata nilai piezo
int bacaRata(byte pin) {
  analogRead(pin);

  long total = 0;

  for (byte i = 0; i < 16; i++) {
    total += analogRead(pin);
  }

  return (int)(total / 16);
}

// Mengukur rentang nilai piezo saat diam
int getarDiam(byte pin) {
  analogRead(pin);

  int mn = 1023;
  int mx = 0;

  for (byte i = 0; i < 80; i++) {
    int nilai = analogRead(pin);

    if (nilai < mn) {
      mn = nilai;
    }

    if (nilai > mx) {
      mx = nilai;
    }

    delay(2);
  }

  return mx - mn;
}

// ==========================================
// TAMPILAN INPUT JARAK
// ==========================================

void tampilInputJarak() {
  char teks[17];

  lcdBaris(0, "Jarak sensor:");

  snprintf(teks, sizeof(teks), "%s cm  #=OK", bufJarak);

  lcdBaris(1, teks);
}

// ==========================================
// TAMPILAN SIAP
// ==========================================

void tampilSiap() {
  char teks[17];

  snprintf(teks, sizeof(teks), "Jarak: %d cm", (int)jarak);

  lcdBaris(0, teks);
  lcdBaris(1, "A=Mulai B=Piezo");
}

// ==========================================
// TAMPILAN KONFIRMASI
// ==========================================

void tampilMenunggu() {
  lcdBaris(0, "Siap mengukur");
  lcdBaris(1, "A=Mulai D=Batal");
}

// ==========================================
// TAMPILAN HASIL
// ==========================================

void tampilHasil() {
  if (!hasilValid) {
    lcdBaris(0, "GETARAN TIDAK ADA");
    lcdBaris(1, "Cek piezo");

    digitalWrite(LED_HIJAU, LOW);
    digitalWrite(LED_MERAH, HIGH);

    return;
  }

  char teks[17];
  char angka[10];

  // Mengubah kecepatan menjadi teks
  dtostrf(kecepatanMps, 5, 2, angka);

  snprintf(teks, sizeof(teks), "V:%s m/s", angka);

  lcdBaris(0, teks);

  // Menampilkan waktu dalam milidetik
  snprintf(
    teks,
    sizeof(teks),
    "Waktu:%lu ms",
    waktuRambatUs / 1000UL
  );

  lcdBaris(1, teks);

  // LED hijau menandakan berhasil
  digitalWrite(LED_HIJAU, HIGH);
  digitalWrite(LED_MERAH, LOW);
}

// ==========================================
// MEMINTA JARAK BARU
// ==========================================

void mintaJarak() {
  status = INPUT_JARAK;

  panjangBuf = 0;
  bufJarak[0] = '\0';

  hasilValid = false;

  ledMati();

  tampilInputJarak();

  Serial.println();
  Serial.println(F("Masukkan jarak (cm), lalu tekan #"));
}

// ==========================================
// CEK NILAI MENTAH PIEZO
// TOMBOL B
// ==========================================

void tesMentah() {
  lcdBaris(0, "Cek piezo 3 dtk");
  lcdBaris(1, "Diamkan sensor");

  Serial.println(F("--- Cek Mentah A1 ---"));

  unsigned long mulai = millis();

  int mn = 1023;
  int mx = 0;

  while (millis() - mulai < DURASI_TES_MS) {
    int nilai = analogRead(PIEZO_PIN);

    if (nilai < mn) {
      mn = nilai;
    }

    if (nilai > mx) {
      mx = nilai;
    }

    // Menampilkan nilai piezo secara langsung
    lcd.setCursor(0, 1);
    lcd.print("Nilai: ");
    lcd.print(nilai);
    lcd.print("       ");

    Serial.print(F("Nilai Piezo: "));
    Serial.println(nilai);

    delay(50);
  }

  noise = mx - mn;

  Serial.print(F("Min: "));
  Serial.print(mn);

  Serial.print(F(" | Max: "));
  Serial.print(mx);

  Serial.print(F(" | Rentang: "));
  Serial.println(noise);

  char teks[17];

  snprintf(teks, sizeof(teks), "Rentang:%d", noise);

  lcdBaris(0, teks);
  lcdBaris(1, "Lihat Serial");

  delay(2000);

  tampilSiap();
}

// ==========================================
// KONFIRMASI PENGUKURAN
// ==========================================

bool konfirmasiPengukuran() {
  tampilMenunggu();

  Serial.println();
  Serial.println(F("Tekan A untuk mulai timer."));
  Serial.println(F("Tekan D untuk membatalkan."));

  while (true) {
    char tombol = keypad.getKey();

    if (tombol == 'A') {
      Serial.println(F("Timer akan dimulai."));
      return true;
    }

    if (tombol == 'D') {
      Serial.println(F("Pengujian dibatalkan."));
      return false;
    }
  }
}

// ==========================================
// PENGUKURAN PIEZO
// ==========================================

// Timer dimulai saat mulai menunggu getaran.
// Timer berhenti saat piezo mendeteksi getaran.
HasilUkur ukurSekali(unsigned long &waktuUs) {
  unsigned long mulaiUs = micros();
  unsigned long mulaiMs = millis();

  unsigned long cekTombol = mulaiMs;

  byte beruntun = 0;

  while (true) {
    int nilai = analogRead(PIEZO_PIN);

    // Menghitung perubahan dari baseline
    int perubahan = abs(nilai - baseline);

    // Memeriksa apakah getaran melewati ambang
    if (perubahan >= AMBANG) {
      beruntun++;

      if (beruntun >= SAMPEL_BERUNTUN) {
        waktuUs = micros() - mulaiUs;

        return UKUR_OK;
      }
    } else {
      beruntun = 0;
    }

    unsigned long sekarang = millis();

    // Batas waktu pengukuran
    if (sekarang - mulaiMs >= TUNGGU_GETAR_MS) {
      return TIDAK_ADA_GETAR;
    }

    // Tombol D untuk membatalkan pengukuran
    if (sekarang - cekTombol >= 50UL) {
      cekTombol = sekarang;

      if (keypad.getKey() == 'D') {
        return DIBATALKAN;
      }
    }
  }
}

// ==========================================
// MENJALANKAN PENGUJIAN
// ==========================================

void jalankanPengujian() {
  status = KONFIRMASI;

  // Meminta konfirmasi
  if (!konfirmasiPengukuran()) {
    status = SIAP_MULAI;

    ledMati();

    tampilSiap();

    return;
  }

  lcdBaris(0, "Siapkan Palu");
  lcdBaris(1, "Bunyikan manual");

  delay(JEDA_AWAL_MS);

  // Mengambil baseline sebelum timer
  baseline = bacaRata(PIEZO_PIN);

  lcdBaris(0, "Timer berjalan");
  lcdBaris(1, "Lepas Ketukan");

  unsigned long waktuUs = 0;

  // Melakukan satu kali pengukuran
  HasilUkur hasil = ukurSekali(waktuUs);

  // Jika dibatalkan
  if (hasil == DIBATALKAN) {
    status = SIAP_MULAI;

    ledMati();

    tampilSiap();

    return;
  }

  // Jika tidak ada getaran
  if (hasil == TIDAK_ADA_GETAR) {
    hasilValid = false;

    Serial.println(F("Tidak ada getaran terdeteksi."));

    tampilHasil();

    status = HASIL;

    return;
  }

  // Menyimpan waktu hasil pengukuran
  waktuRambatUs = waktuUs;

  // Mengubah jarak cm menjadi meter
  float jarakMeter = jarak / 100.0;

  // Mengubah waktu mikrodetik menjadi detik
  float waktuDetik = waktuRambatUs / 1000000.0;

  // Rumus kecepatan:
  // Kecepatan = Jarak / Waktu
  if (waktuDetik > 0.0) {
    kecepatanMps = jarakMeter / waktuDetik;

    hasilValid = true;
  } else {
    hasilValid = false;
  }

  // Menampilkan hasil ke Serial Monitor
  Serial.println(F("======================"));

  Serial.print(F("Jarak: "));
  Serial.print(jarak, 1);
  Serial.println(F(" cm"));

  Serial.print(F("Waktu: "));
  Serial.print(waktuDetik, 6);
  Serial.println(F(" detik"));

  Serial.print(F("Kecepatan rambatan: "));
  Serial.print(kecepatanMps, 2);
  Serial.println(F(" m/s"));

  tampilHasil();

  status = HASIL;
}

// ==========================================
// MEMULAI PENGUKURAN
// ==========================================

void mulaiPengukuran() {
  ledMati();

  lcdBaris(0, "Mohon tenang...");
  lcdBaris(1, "Diamkan sensor");

  // Menunggu getaran akibat tombol mereda
  delay(JEDA_AWAL_MS);

  // Mengecek noise sensor saat diam
  noise = getarDiam(PIEZO_PIN);

  if (noise > AMBANG) {
    status = SIAP_MULAI;

    Serial.println(F("----------------------"));
    Serial.println(F("Sensor terlalu berisik."));

    Serial.print(F("Noise piezo: "));
    Serial.println(noise);

    Serial.print(F("Batas noise: "));
    Serial.println(AMBANG);

    lcdBaris(0, "Sensor berisik!");
    lcdBaris(1, "Cek kabel/sensor");

    delay(2500);

    tampilSiap();

    return;
  }

  // Mengambil baseline sebelum pengukuran
  baseline = bacaRata(PIEZO_PIN);

  Serial.println(F("----------------------"));

  Serial.print(F("Baseline diam: "));
  Serial.println(baseline);

  Serial.print(F("Noise diam: "));
  Serial.println(noise);

  // Menjalankan satu kali pengukuran
  jalankanPengujian();
}

// ==========================================
// SETUP
// ==========================================

void setup() {
  Serial.begin(9600);

  // Referensi ADC Arduino
  analogReference(DEFAULT);

  // Mengatur LED sebagai output
  pinMode(LED_HIJAU, OUTPUT);
  pinMode(LED_MERAH, OUTPUT);

  ledMati();

  // Inisialisasi LCD
  lcd.init();
  lcd.backlight();

  lcdBaris(0, "ALARM POHON");
  lcdBaris(1, "1 piezo siap");

  Serial.println(F("======================"));
  Serial.println(F("ALARM POHON"));
  Serial.println(F("1 PIEZO + NUMPAD + LCD + LED"));
  Serial.println(F("======================"));

  delay(1500);

  // Meminta input jarak
  mintaJarak();
}

// ==========================================
// LOOP
// ==========================================

void loop() {
  char tombol = keypad.getKey();

  switch (status) {

    // ======================================
    // INPUT JARAK
    // ======================================

    case INPUT_JARAK:

      // Input angka 0-9
      if (tombol >= '0' && tombol <= '9' && panjangBuf < 4) {
        bufJarak[panjangBuf++] = tombol;

        bufJarak[panjangBuf] = '\0';

        tampilInputJarak();
      }

      // Hapus input
      else if (tombol == '*') {
        panjangBuf = 0;

        bufJarak[0] = '\0';

        tampilInputJarak();
      }

      // Konfirmasi jarak
      else if (tombol == '#' && panjangBuf > 0) {
        float nilaiJarak = atof(bufJarak);

        if (nilaiJarak > 0) {
          jarak = nilaiJarak;

          status = SIAP_MULAI;

          Serial.print(F("Jarak dikonfirmasi: "));
          Serial.print(jarak, 1);
          Serial.println(F(" cm"));

          tampilSiap();
        }
      }

      break;

    // ======================================
    // SIAP MEMULAI PENGUJIAN
    // ======================================

    case SIAP_MULAI:

      // Tombol A = mulai pengujian
      if (tombol == 'A') {
        mulaiPengukuran();
      }

      // Tombol B = cek nilai mentah piezo
      else if (tombol == 'B') {
        tesMentah();
      }

      // Tombol D = masukkan jarak baru
      else if (tombol == 'D') {
        mintaJarak();
      }

      break;

    // ======================================
    // KONFIRMASI
    // ======================================

    case KONFIRMASI:
      // Ditangani oleh konfirmasiPengukuran()
      break;

    // ======================================
    // HASIL
    // ======================================

    case HASIL:

      // Tombol A = pengujian baru
      if (tombol == 'A') {
        mulaiPengukuran();
      }

      // Tombol D = masukkan jarak baru
      else if (tombol == 'D') {
        mintaJarak();
      }

      break;
  }
}