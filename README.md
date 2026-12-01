# Pengembangan Sistem Monitoring Nutrisi Tanaman Hidroponik Berbasis IoT dengan Integrasi WhatsApp Gateway

## Deskripsi

Proyek ini merupakan pengembangan sistem monitoring nutrisi tanaman hidroponik berbasis Internet of Things (IoT) yang menggunakan mikrokontroler ESP32 untuk memantau kondisi tanaman melalui beberapa parameter, yaitu pH, estimasi Electrical Conductivity (EC) berdasarkan pembacaan sensor TDS, dan suhu udara.

Data hasil pemantauan dikirimkan ke server dan ditampilkan melalui dashboard berbasis web. Sistem juga mengintegrasikan WhatsApp Gateway untuk mengirimkan notifikasi secara otomatis terkait perubahan kondisi parameter, status perangkat, serta aktivitas sistem.

Selain pemantauan, sistem dilengkapi mekanisme otomatis untuk pemberian nutrisi A dan B berdasarkan nilai estimasi EC serta pengisian air menggunakan sensor pelampung dan solenoid valve.

## Fitur Utama

- **Monitoring pH:** Memantau tingkat keasaman larutan nutrisi hidroponik.
- **Monitoring EC:** Mengestimasi nilai Electrical Conductivity (EC) berdasarkan pembacaan sensor TDS.
- **Monitoring Suhu:** Memantau suhu udara menggunakan sensor DHT22.
- **Dashboard Web:** Menampilkan data monitoring, grafik, riwayat pembacaan, dan status perangkat.
- **WhatsApp Gateway:** Mengirimkan notifikasi otomatis terkait kondisi parameter dan status sistem.
- **Kalibrasi Sensor:** Menyediakan fitur kalibrasi untuk sensor yang digunakan.
- **Kontrol Nutrisi Otomatis:** Mengendalikan pemberian nutrisi A dan B berdasarkan nilai estimasi EC.
- **Pengisian Air Otomatis:** Mengendalikan pengisian air berdasarkan kondisi sensor pelampung.

## Komponen Perangkat Keras

- ESP32 sebagai mikrokontroler utama.
- Sensor pH untuk mengukur tingkat keasaman.
- Sensor TDS untuk memperoleh data yang digunakan dalam estimasi EC.
- Sensor DHT22 untuk mengukur suhu udara.
- Sensor pelampung (float switch).
- Relay module.
- Solenoid valve untuk pengendalian aliran nutrisi dan air.
- Pompa air dan instalasi hidroponik NFT.

## Teknologi dan Sistem Pendukung

- Internet of Things (IoT)
- ESP32
- Web Dashboard
- Database
- VPS (Virtual Private Server)
- WhatsApp Gateway

## Gambaran Sistem

1. Sensor membaca kondisi pada instalasi hidroponik.
2. ESP32 memproses data hasil pembacaan sensor.
3. Data dikirimkan ke server untuk disimpan dan ditampilkan.
4. Dashboard web menampilkan informasi monitoring secara berkala.
5. Sistem mengirimkan notifikasi melalui WhatsApp Gateway berdasarkan kondisi tertentu.
6. Mekanisme aktuator bekerja untuk mendukung pengendalian nutrisi dan pengisian air secara otomatis.

## Dokumentasi

Dokumentasi berupa gambar instalasi perangkat keras, tampilan dashboard, dan pengujian sistem dapat ditambahkan pada bagian ini.

## Informasi Proyek

**Judul:** Pengembangan Sistem Monitoring Nutrisi Tanaman Hidroponik Berbasis IoT dengan Integrasi WhatsApp Gateway

**Bidang:** Internet of Things (IoT)

**Objek Implementasi:** Tanaman pakcoy dengan sistem hidroponik Nutrient Film Technique (NFT)

**Institusi:** Universitas Klabat

## Lisensi dan Hak Cipta

Program komputer ini merupakan bagian dari penelitian tugas akhir. Penggunaan, penggandaan, pendistribusian, atau modifikasi program diharapkan memperoleh izin dari pemegang hak cipta sesuai ketentuan yang berlaku.
