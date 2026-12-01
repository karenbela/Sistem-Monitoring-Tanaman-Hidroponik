# Petunjuk ESP32 — Monitoring Nutrisi Hidroponik + WhatsApp Gateway (Karen)

Dashboard: https://iot-hidroponik.my.id/wa/ · Pengaturan (login): https://iot-hidroponik.my.id/wa/admin/

## 1. Sambungan

| Komponen | Pin modul | Ke ESP32 | Catatan |
|---|---|---|---|
| **Sensor pH** (PH-4502C) | V+ | **5 V (VIN)** langsung | Po lewat pembagi 10 kΩ/20 kΩ ke GPIO 35, `PH_PEMBAGI 1.5`. Relay daya pH opsional, lihat *pH & TDS bergantian* |
| | − / GND | **GND** | |
| | Po / OUT | **GPIO 35** | |
| **Sensor EC / TDS** (analog) | + / VCC | **GPIO 25** (daya dari pin) | `JENIS_EC 2` modul TDS meter. Lihat bagian *pH & TDS bergantian* |
| | − / GND | **GND** | |
| | A / OUT | **GPIO 34** | |
| **DHT22** | + / VCC | **3V3** | Mengukur suhu (kelembapan tidak dipakai) |
| | OUT / DATA | **GPIO 16** | DHT22 polos (4 kaki): resistor 10 kΩ DATA–3V3 |
| | − / GND | **GND** | |
| **Relay 2 kanal** (5 V, kontak 10 A 250 VAC) | VCC / GND | **VIN (5V) / GND** | |
| | IN1 | **GPIO 26** | Selenoid **nutrisi A dan B** (220 V, paralel di satu relay) |
| | IN2 | **GPIO 27** | Selenoid **air keran** (220 V, otomatis ikut pelampung) |
| **Pelampung** (float switch) | 2 kabel | **GPIO 32** dan **GND** | Tanpa resistor (pull-up internal). Lihat *Pelampung + selenoid air keran* |

Semua GND disatukan. Jangan pakai GPIO 0, 2, 5, 12, 15 (pin boot) dan 6–11 (flash).
Ketiga selenoid memakai **220 V AC**. Sambungannya ada di bagian *Selenoid 220 V AC* di bawah. **Jangan pasang dioda
1N4007** di selenoid 220 V AC: dioda itu hanya untuk selenoid DC, dan pada listrik AC akan membuat korsleting.

## 1b. Selenoid 220 V AC (nutrisi A, nutrisi B, air keran) — keselamatan dulu

⚠️ Listrik 220 V bisa mematikan. Sambungan 220 V dikerjakan atau dicek oleh orang yang paham instalasi listrik,
**selalu dalam keadaan steker dicabut**.

Selenoid air keran (relay IN2):

```
Stop kontak L (fasa) ── sekring 2 A ──► COM relay IN2 ── NO ──► selenoid air keran kabel 1
Stop kontak N (netral) ───────────────────────────────────────► selenoid air keran kabel 2
Stop kontak PE/arde (kuning-hijau) ───────────────────────────► badan selenoid (bila logam / ada terminal arde)
```

Selenoid nutrisi A dan B **paralel di satu relay** (IN1, `NUTRISI_SATU_RELAY 1`):

```
Stop kontak L ── sekring 2 A ──► COM relay IN1 ── NO ──┬──► selenoid A kabel 1
                                                       └──► selenoid B kabel 1
Stop kontak N ─────────────────────────────────────────┬──► selenoid A kabel 2
                                                       └──► selenoid B kabel 2
Arde ──► badan selenoid A dan B
```

- A dan B selalu terbuka dan tertutup **bersamaan**. Dashboard tetap menampilkan kartu A dan kartu B dengan status
  yang sama. GPIO 23 tidak dipakai.
- **Selang A dan B jangan disatukan** sebelum masuk bak. Pekatan A dan B yang bertemu langsung mengendap dan bisa
  menyumbat selenoid; biarkan menetes terpisah ke bak larutan.
- Jumlah A dan B bisa sedikit berbeda walau dibuka bersamaan (tergantung tinggi cairan dan selang). Pakai selenoid
  dan selang yang sama, wadah pada ketinggian yang sama, dan isi keduanya sampai tinggi yang sama.
- Bila nanti A dan B ingin dikendalikan sendiri-sendiri: ubah `NUTRISI_SATU_RELAY` menjadi 0 dan pindahkan
  selenoid B ke relay IN3 (GPIO 23, perlu relay 4 kanal).

- Yang diputus relay adalah **fasa (L)**, bukan netral. Cek dengan tespen: tespen menyala di kabel L.
- Pakai **NO** (normally open), jangan NC. Saat ESP32 mati, restart, atau Wi-Fi putus, relay lepas dan selenoid
  tertutup.
- Pilih selenoid jenis **NC (normally closed)**, yaitu tertutup saat tidak dialiri listrik. Kalau listrik padam,
  nutrisi dan air keran tidak mengalir terus.
- Relay modul biasa (SRD-05VDC-SL-C) tertulis **10A 250VAC**; arus selenoid 220 V kecil (± 0,05–0,1 A), jadi cukup.
  Satu sekring 2 A di jalur L bersama sudah melindungi ketiganya.
- Bila modul relay punya jumper **JD-VCC**, biarkan terpasang (relay ikut 5 V dari VIN).
- Kabel 220 V memakai kabel listrik (mis. NYMHY 2×0,75 mm² atau 3×0,75 mm² dengan arde), bukan kabel jumper.
- Modul relay dan semua sambungan 220 V ditaruh di **kotak panel tertutup**, jauh dari air dan dari larutan
  nutrisi; sisi 220 V jangan bisa tersentuh tangan. ESP32 dan sensor tetap di sisi tegangan rendah.
- Bila ada, sambungkan stop kontak ke jalur listrik yang punya **ELCB/RCBO 30 mA** (pengaman bocor arus), karena
  sistem hidroponik dekat air.
- Opsional: varistor (MOV) 275 VAC paralel di kedua kabel selenoid untuk mengurangi percikan kontak relay.

**Urutan uji yang aman:**
1. Steker 220 V **dicabut**. Upload sketch dengan `RELAY_WIRING_CONFIRMED 1`, lalu ketik `UJI RELAY NUTRISI 2`
   dan turunkan pelampung. Pastikan relay yang benar berbunyi klik dan LED-nya menyala.
2. Kalau relay menyala terbalik (menyala saat seharusnya mati), ubah `RELAY_AKTIF_LOW` lalu ulangi langkah 1.
3. Setelah urutan relay benar, **steker tetap dicabut** saat menyambung kabel 220 V. Periksa ulang, tutup kotak
   panel, baru steker dicolokkan. Ulangi uji langkah 1 dan pastikan setiap selenoid membuka.

## 2. Arduino IDE

1. Board **ESP32 Dev Module** (paket "esp32 by Espressif").
2. Library: **DHT sensor library** (Adafruit) dan **Adafruit Unified Sensor**.
3. Isi bagian 1 sketch: Wi-Fi dan `DEVICE_TOKEN` (salin dari file `device_token.txt`, minta ke dosen pembimbing;
   jangan dibagikan).
4. Upload, buka Serial Monitor **115200** (pilih "Newline"), ketik `BACA`.

## 3. Kalibrasi (wajib sebelum data dipakai)

- **EC:** probe di larutan standar 1413 µS/cm → ketik `KAL EC 1.413` → salin baris `#define EC_K ...` ke sketch.
- **pH:** probe di buffer 7,00 → `KAL PH7`; bilas; buffer 4,00 → `KAL PH4` → salin kedua baris.
- Upload ulang. Sebelum dikalibrasi, EC dan pH dikirim **kosong** (tidak ada angka karangan).

## 4. Catatan untuk naskah

- Sistem memantau **pH, EC, dan suhu (DHT22)**. Suhu larutan dan kelembapan tidak dipakai. Batas suhu tanaman
  (kangkung 22–30 °C, pakcoy 18–25 °C) diterapkan pada suhu DHT22; bila perlu, ubah di halaman Pengaturan.
- Tanpa sensor suhu larutan, EC dihitung pada suhu acuan 25 °C (galat sekitar 2% per °C selisih suhu air dari 25 °C).
- Relay nutrisi (A dan B pada satu relay) hanya **uji manual** (`UJI RELAY NUTRISI 2`), sesuai batasan 1.5.2. Relay air keran sejak versi 1.3.0 otomatis mengikuti pelampung (lihat bagian akhir). Pin relay
  tidak disentuh sampai `RELAY_WIRING_CONFIRMED` = 1.
- Aturan notifikasi sesuai Bab 2.13: pesan dikirim saat status berubah (normal → tidak normal, atau kembali normal);
  selama status sama tidak ada pesan ulang (atau pengingat tiap N menit bila diatur). Perangkat yang berhenti
  mengirim data lebih dari 10 menit memicu pesan "Perangkat OFFLINE".

## 5. WhatsApp Gateway

Di halaman Pengaturan pilih **Fonnte** (isi token dari akun Fonnte) atau **WhatsApp Cloud API** (isi access token,
phone number ID, dan nama template yang disetujui Meta dengan satu variabel isi). Tambahkan nomor penerima, lalu tekan
**Kirim uji**. Token disimpan di folder privat server, bukan di database atau di sketch.


## Kalibrasi lewat web (cara utama)
1. Buka https://iot-hidroponik.my.id/wa/admin/kalibrasi.php (login Pengaturan), tekan **Mulai mode kalibrasi**
   (ESP32 mengirim tiap 5 detik selama 15 menit).
2. **pH:** celupkan ke buffer 7,00 → tunggu "stabil" → *Simpan titik pH 7*; bilas, buffer 4,00 → *Simpan titik pH 4* → *Aktifkan*.
3. **TDS → EC:** celupkan ke larutan kalibrasi TDS, isi nilai **ppm** di label (mis. 1000 ppm), faktor 0,5 → *Simpan & aktifkan*.
   Sistem tetap menyimpan dan menampilkan **EC (mS/cm)**: EC = ppm ÷ 0,5 ÷ 1000 (1000 ppm = 2,0 mS/cm).
4. ESP32 tidak perlu di-upload ulang: ESP32 mengirim tegangan mentah, server yang menghitung pH dan EC.
Kalibrasi lewat Serial (`KAL PH7`, `KAL PH4`, `KAL EC`) tetap ada sebagai cadangan.


## Wi-Fi tanpa upload ulang (versi 1.1.0)
Nama dan password Wi-Fi tidak perlu ditulis di kode. Ada dua cara mengisinya:

1. **Hotspot pengaturan (pertama kali, atau bila tidak ada Wi-Fi yang tersambung).** ESP32 membuka hotspot
   **Hidroponik-Setup** (password `hidroponik123`, bisa diganti di `AP_PASSWORD`). Sambungkan HP ke hotspot itu;
   halaman pengaturan muncul sendiri (atau buka http://192.168.4.1). Pilih Wi-Fi, isi password, tekan
   **Simpan & sambungkan**. Bila berhasil, hotspot tertutup sendiri.
2. **Dari web (Pengaturan → Wi-Fi ESP32).** Isi Wi-Fi baru **sebelum** router lama dimatikan, karena ESP32 harus masih
   online untuk menerimanya. ESP32 mengambilnya pada kiriman data berikutnya dan mencobanya:
   - berhasil → Wi-Fi baru dipakai;
   - gagal → ESP32 kembali ke Wi-Fi lama, dan Wi-Fi baru disimpan sebagai cadangan. Bila Wi-Fi lama hilang, ESP32
     otomatis mencoba cadangan itu.

   Hasilnya terlihat di Pengaturan: Wi-Fi yang sedang dipakai, kekuatan sinyal, dan status pengaturan.

ESP32 menyimpan **dua Wi-Fi** (utama dan cadangan) di memorinya, jadi tetap tersimpan meski listrik padam.
Perintah Serial Monitor: `WIFI INFO`, `WIFI SETUP` (buka hotspot sekarang), `WIFI HAPUS`.


## pH & TDS bergantian (versi 1.2.1)
Probe pH dan TDS di larutan yang sama saling mengganggu bila menyala bersamaan: arus kecil dari probe TDS ikut terbaca
oleh probe pH. Sumber gangguannya adalah **TDS**, jadi cukup TDS yang dimatikan saat pH dibaca.

**Bawaan: tanpa relay (`PAKAI_RELAY_DAYA_PH 0`)**, cukup dengan urutan dan delay:
1. TDS mati (sejak kiriman sebelumnya) → **pH dibaca** (3 kali, diambil nilai tengahnya).
2. TDS dinyalakan dari GPIO 25 → tunggu 1,5 detik → **TDS dibaca** → TDS dimatikan.
3. Kiriman berikutnya 30 detik kemudian; TDS sudah mati cukup lama sebelum pH dibaca lagi.

Modul pH menyala terus (V+ ke 5 V), sehingga pH terbaca **setiap kiriman**. Satu-satunya perubahan kabel:
**VCC modul TDS dipindah dari 3V3 ke GPIO 25.** Modul TDS ±3–6 mA, cukup dari pin. Cek tulisan arus di modul;
bila lebih dari 20 mA, pakai transistor.

> Tanpa memindah VCC TDS ke GPIO, delay saja **tidak menolong**: modul TDS yang tersambung terus ke 3V3 tetap
> mengalirkan arus ke larutan selama pH dibaca.

**Pilihan: dengan relay daya pH (`PAKAI_RELAY_DAYA_PH 1`).** Modul pH ikut dimatikan dan hanya dinyalakan tiap *N* menit
(diatur di Pengaturan → Jadwal baca sensor), dengan pemanasan 60 detik. Di antara pembacaan, dashboard menampilkan
pH terakhir ("diukur pukul …"). Relay: IN → GPIO 33, COM → 5 V, NO → V+ modul pH. Pakai ini hanya bila uji
menunjukkan modul pH yang menyala terus masih terganggu.

**Mode kalibrasi** (halaman Kalibrasi) tetap jalan di kedua pilihan: pH dibaca setiap 5 detik saat TDS mati.

`MODE_BERGANTIAN 0` mengembalikan cara lama (TDS dan pH menyala terus). Pakai ini untuk **pengujian perbandingan** di
Bab 4: ukur larutan yang sama dengan mode 0 dan mode 1, lalu bandingkan dengan pH meter acuan di Kalibrasi →
Uji akurasi.


## Pelampung + selenoid air keran otomatis (versi 1.3.0)

- **Pelampung turun** (air di wadah berkurang) → relay IN2 (GPIO 27) menyala → **selenoid air keran terbuka**.
- **Pelampung naik sampai atas** (air cukup) → **selenoid air keran tertutup**.
- Pelampung harus diam 2 detik sebelum dianggap berubah, supaya riak air tidak membuat selenoid buka-tutup. Setelah
  menutup, selenoid menunggu minimal 1 menit sebelum boleh membuka lagi.
- **Pengaman:** bila selenoid sudah terbuka 10 menit tetapi pelampung belum naik (keran mati, selang lepas, pelampung
  macet), selenoid **ditutup paksa** supaya air tidak meluap, lalu web mengirim WA *"Pengisian air keran bermasalah"*.
  Selenoid tetap tertutup sampai diketik `RESET PELAMPUNG` di Serial Monitor atau ESP32 di-reset. Lama 10 menit bisa
  diubah di `PELAMPUNG_MAX_OPEN_MS` sesuai ukuran wadah dan aliran keran.
- Dashboard menampilkan kartu **Selenoid air keran** (Terbuka / Tertutup / Gangguan), posisi pelampung, dan sejak
  kapan. Kartu **Selenoid nutrisi A** dan **Selenoid nutrisi B** juga tampil (Terbuka / Tertutup, selalu sama karena satu relay). Sebelum
  `RELAY_WIRING_CONFIRMED` = 1, ketiga kartu menampilkan **Belum aktif**.

**Cara mengaktifkan:**
1. Pasang pelampung: satu kabel ke GPIO 32, satu ke GND.
2. Cek kabel relay, lalu ubah `#define RELAY_WIRING_CONFIRMED 0` menjadi `1` dan upload. Selama masih 0, pin relay
   tidak disentuh sama sekali (pelampung tidak aktif).
3. Ketik `PELAMPUNG` di Serial Monitor sambil menaikkan pelampung dengan tangan: harus terbaca **NAIK**. Bila terbalik,
   ganti `PELAMPUNG_LEVEL_ATAS LOW` menjadi `HIGH` lalu upload ulang.
4. Uji tanpa keran dulu: turunkan pelampung → terdengar relay klik dan selenoid terbuka; naikkan → tertutup.

**Catatan untuk naskah:** batasan 1.5.2 menyebut relay/solenoid hanya rancangan (uji manual). Pengisian air otomatis dengan
pelampung ini menambah cakupan, jadi batasan dan Bab 3/4 perlu disesuaikan bila fitur ini dipakai.
