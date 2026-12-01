// Sistem Monitoring Nutrisi Tanaman Hidroponik Berbasis IoT dengan Integrasi WhatsApp Gateway
// Skripsi: Karen Beladona Kudemus (Informatika, Universitas Klabat). Dashboard: https://iot-hidroponik.my.id/wa/
//
// ESP32 membaca pH, EC, dan suhu (DHT22), lalu mengirim data
// ke server. Server menyimpan data, menampilkan dashboard, dan mengirim notifikasi WhatsApp.
// Relay: selenoid nutrisi A dan B hanya UJI MANUAL lewat Serial Monitor (batasan 1.5.2); selenoid air keran otomatis
// mengikuti pelampung. Ketiga selenoid 220 V AC (lihat PETUNJUK.md bagian keselamatan).
//
// Library (Library Manager): "DHT sensor library" (Adafruit), "Adafruit Unified Sensor". Board: "ESP32 Dev Module".
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <math.h>
#include <DHT.h>

// ======================= 1. ISI PENGATURAN INI =======================
// Wi-Fi TIDAK wajib diisi di sini. Cara mengisi/mengganti Wi-Fi tanpa upload ulang:
//   a) Web: https://iot-hidroponik.my.id/wa/admin/ > Wi-Fi ESP32 (ESP32 harus masih online di Wi-Fi lama), atau
//   b) Hotspot: bila tidak ada Wi-Fi yang tersambung, ESP32 membuka hotspot "Hidroponik-Setup"
//      (password di AP_PASSWORD). Sambungkan HP, halaman pengaturan muncul (atau buka http://192.168.4.1).
// Isian di bawah hanya dipakai sekali sebagai Wi-Fi awal bila ESP32 belum menyimpan Wi-Fi.
#define WIFI_SSID      "GANTI_WIFI_SSID"
#define WIFI_PASSWORD  "GANTI_WIFI_PASSWORD"
#define AP_NAMA        "Hidroponik-Setup"
#define AP_PASSWORD    "hidroponik123"           // minimal 8 karakter; sebaiknya diganti
#define DEVICE_TOKEN   "GANTI_TOKEN_PERANGKAT"   // dari file device_token.txt (jangan dibagikan)

// ======================= 2. SENSOR YANG TERPASANG (1 = ada, 0 = belum) =======================
#define PAKAI_PH        1
#define PAKAI_EC        1
#define PAKAI_DHT22     1
#define JENIS_EC        2     // 2 = modul TDS meter (dipakai Karen), 1 = modul analog EC (mis. Gravity EC DFR0300)

// ======================= 3. PIN =======================
#define PIN_EC            34  // analog ADC1
#define PIN_PH            35  // analog ADC1
#define PIN_DHT22         16
#define PIN_RELAY_NUTRISI_A 26  // relay IN1 -> selenoid nutrisi A (dan B bila NUTRISI_SATU_RELAY 1)
#define PIN_RELAY_NUTRISI_B 23  // relay IN3 -> selenoid nutrisi B (hanya bila NUTRISI_SATU_RELAY 0)
// 1 = selenoid nutrisi A dan B disambung paralel ke SATU relay (IN1, GPIO 26): keduanya selalu terbuka/tertutup
//     bersamaan; dashboard tetap menampilkan kartu A dan B dengan status yang sama. GPIO 23 tidak dipakai.
// 0 = A dan B memakai relay sendiri-sendiri (B di IN3, GPIO 23).
#define NUTRISI_SATU_RELAY  1
#define PIN_RELAY_AIR       27  // relay IN2 -> selenoid keran air

// ======================= 3b. pH & TDS BERGANTIAN =======================
// Probe pH dan TDS yang menyala bersamaan di larutan yang sama saling mengganggu (arus TDS ikut terbaca pH).
// 1 = bergantian: TDS dinyalakan hanya saat dibaca; pH dibaca tiap N menit (diatur di web) dengan TDS mati.
// 0 = cara lama: keduanya menyala terus (untuk perbandingan pengujian).
#define MODE_BERGANTIAN   1
#define PIN_DAYA_TDS      25  // VCC modul TDS langsung dari pin ini (TDS ±3–6 mA, 3,3 V)
// Relay daya pH TIDAK wajib. 0 = tanpa relay: modul pH menyala terus (V+ ke 5V), dan pH dibaca setiap kiriman
//     saat TDS mati (urutan + delay saja). 1 = dengan relay: modul pH hanya dinyalakan tiap N menit (diatur di web).
#define PAKAI_RELAY_DAYA_PH 0
#define PIN_DAYA_PH       33  // IN relay/MOSFET yang memutus 5 V modul pH (hanya bila PAKAI_RELAY_DAYA_PH 1)
#define DAYA_PH_AKTIF_LOW 1   // 1 bila relay daya pH menyala saat IN = LOW
#define TDS_STABIL_MS     1500  // tunggu setelah TDS dinyalakan sebelum dibaca
#define JEDA_SETELAH_TDS_MS 2000 // tunggu setelah TDS dimatikan sebelum pH dibaca (mode kalibrasi)

// ======================= 4. KALIBRASI =======================
// Cara utama: kalibrasi lewat web (https://iot-hidroponik.my.id/wa/admin/kalibrasi.php). ESP32 selalu mengirim
// tegangan mentah pH dan TDS; server menghitung pH dan EC dari kalibrasi web. Isian di bawah hanya cadangan
// (dipakai bila kalibrasi web belum ada / ketik BANTU di Serial Monitor).
#define EC_K        0.0f   // 0 = belum dikalibrasi di ESP32. Ketik: KAL EC 1.413
#define PH_MV_7     0.0f   // ketik KAL PH7 (probe di buffer pH 7,00)
#define PH_MV_4     0.0f   // ketik KAL PH4 (probe di buffer pH 4,00)
#define PH_PEMBAGI  1.0f   // 1.0 modul pH 3,3 V; 1.5 bila modul 5 V (PH-4502C) lewat pembagi 10k/20k

// ======================= 5. RELAY (hanya uji manual) =======================
#define RELAY_WIRING_CONFIRMED 0   // 0 = pin relay tidak disentuh sama sekali
#define RELAY_AKTIF_LOW        1   // 1 bila relay menyala saat IN = LOW
#define RELAY_MAKS_DETIK       10  // batas satu kali uji

// ======================= 6. PELAMPUNG + SELENOID AIR KERAN (otomatis) =======================
// Pelampung TURUN (air berkurang) -> relay air (GPIO 27) menyala -> selenoid air keran TERBUKA.
// Pelampung NAIK sampai atas (air cukup) -> selenoid air keran TERTUTUP.
// Pengaman: bila terbuka lebih dari PELAMPUNG_MAX_OPEN_MS dan pelampung belum naik (keran mati / pelampung macet),
// selenoid ditutup paksa, status GANGGUAN dikirim ke server (WA), dan tetap tertutup sampai RESET PELAMPUNG.
// Hanya aktif bila RELAY_WIRING_CONFIRMED = 1 (kabel relay sudah dicek).
#define PAKAI_PELAMPUNG          1
#define PIN_PELAMPUNG            32    // satu kabel pelampung ke GPIO 32, satu lagi ke GND (INPUT_PULLUP)
#define PELAMPUNG_LEVEL_ATAS     LOW   // level pin saat pelampung NAIK (air cukup). Cek dengan perintah PELAMPUNG;
                                       // bila terbalik (air penuh terbaca "turun"), ganti menjadi HIGH
#define PELAMPUNG_DEBOUNCE_MS    2000UL     // pelampung harus diam 2 detik (riak air diabaikan)
#define PELAMPUNG_MAX_OPEN_MS    600000UL   // 10 menit; sesuaikan dengan ukuran wadah dan aliran keran
#define PELAMPUNG_MIN_CLOSED_MS  60000UL    // jeda minimal 1 menit sebelum membuka lagi
// ==============================================================================================

#if PAKAI_DHT22
static DHT dht(PIN_DHT22, DHT22);
#endif
#if RELAY_WIRING_CONFIRMED
#define RELAY_ON  (RELAY_AKTIF_LOW ? LOW : HIGH)
#define RELAY_OFF (RELAY_AKTIF_LOW ? HIGH : LOW)
#endif

#define FIRMWARE_VERSION "wa-hidroponik-1.4.0"
static const char *API_KIRIM = "https://iot-hidroponik.my.id/wa/api/kirim.php";
static const char *API_WIFI = "https://iot-hidroponik.my.id/wa/api/wifi.php";

// CA root untuk HTTPS; jangan dihapus.
static const char ROOT_CA_PEM[] PROGMEM = R"PEM(-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)PEM";

struct Bacaan {
  float ph = NAN, ec = NAN, suhu = NAN;
  float mvPh = NAN, mvEc = NAN;
};

static uint32_t intervalMs = 30000;       // diperbarui dari server (Pengaturan > Interval kirim)
static uint32_t terakhirKirim = 0;
static bool sudahKirim = false;
static uint8_t gagalBeruntun = 0;
static int relayNutrisiA = -1, relayNutrisiB = -1, relayAir = -1;   // -1 = relay belum aktif (dashboard: "Belum aktif")
static int pelampungNaik = -1;                  // -1 = tidak dipakai, 1 = naik (air cukup), 0 = turun (air berkurang)
static bool airGangguan = false;

// ================================ jaringan ================================
// Dua Wi-Fi disimpan di memori ESP32 (NVS): slot 0 = terakhir berhasil, slot 1 = cadangan. ESP32 mencoba keduanya.
static Preferences wprefs;
static String wSsid[2], wPass[2];
static long wifiVersi = 0, wifiGagalVersi = 0;   // versi pengaturan web yang sudah dipakai / yang gagal
static uint8_t gagalSambung = 0;
static bool portalAktif = false;
static uint32_t portalMulai = 0, portalCobaTerakhir = 0;
static WebServer portal(80);
static String portalBaruS, portalBaruP;
static bool portalAdaBaru = false;
static DNSServer dns;

static void wifiMuat() {
  wprefs.begin("wifi", false);
  for (int i = 0; i < 2; ++i) { wSsid[i] = wprefs.getString(i ? "s1" : "s0", ""); wPass[i] = wprefs.getString(i ? "p1" : "p0", ""); }
  wifiVersi = wprefs.getLong("versi", 0);
  wifiGagalVersi = wprefs.getLong("gagal", 0);
  if (wSsid[0] == "" && !String(WIFI_SSID).startsWith("GANTI_")) { wSsid[0] = WIFI_SSID; wPass[0] = WIFI_PASSWORD; }
}

static void wifiSimpan() {
  for (int i = 0; i < 2; ++i) { wprefs.putString(i ? "s1" : "s0", wSsid[i]); wprefs.putString(i ? "p1" : "p0", wPass[i]); }
  wprefs.putLong("versi", wifiVersi);
  wprefs.putLong("gagal", wifiGagalVersi);
}

// Jadikan jaringan ini utama; yang lama menjadi cadangan.
static void wifiJadikanUtama(const String &ssid, const String &pass) {
  if (wSsid[0] != ssid) { wSsid[1] = wSsid[0]; wPass[1] = wPass[0]; }
  wSsid[0] = ssid; wPass[0] = pass;
  if (wSsid[1] == ssid) { wSsid[1] = ""; wPass[1] = ""; }
}

static bool cobaSatu(const String &ssid, const String &pass, uint32_t batasMs) {
  if (ssid == "") return false;
  Serial.printf("Menghubungkan Wi-Fi \"%s\" ...\n", ssid.c_str());
  WiFi.disconnect(false, false);
  WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr);
  const uint32_t mulai = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - mulai < batasMs) { delay(200); if (portalAktif) dns.processNextRequest(); }
  if (WiFi.status() == WL_CONNECTED) { Serial.printf("Wi-Fi \"%s\" terhubung, IP %s, sinyal %d dBm\n", ssid.c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI()); return true; }
  return false;
}

static bool cobaTersimpan() {
  for (int i = 0; i < 2; ++i) {
    if (cobaSatu(wSsid[i], wPass[i], 15000)) {
      if (i == 1) { wifiJadikanUtama(wSsid[1], wPass[1]); wifiSimpan(); }
      return true;
    }
  }
  return false;
}

static String jsonEsc(const String &s) {
  String o; for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((uint8_t)c >= 0x20) o += c; }
  return o;
}

static String esc(const String &s) {
  String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; }
  return o;
}

static void halamanPortal(const String &info) {
  const int n = WiFi.scanNetworks();
  String opsi;
  for (int i = 0; i < n && i < 20; ++i) opsi += "<option value=\"" + esc(WiFi.SSID(i)) + "\">" + esc(WiFi.SSID(i)) + " (" + WiFi.RSSI(i) + " dBm)</option>";
  WiFi.scanDelete();
  String h = F("<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
               "<title>Pengaturan Wi-Fi</title><style>body{font-family:sans-serif;max-width:420px;margin:20px auto;padding:0 14px;background:#f2f6f4}"
               "h2{color:#0b4f3c}input,select,button{width:100%;padding:11px;margin:6px 0 12px;font-size:16px;box-sizing:border-box;border-radius:8px;border:1px solid #bbb}"
               "button{background:#16946b;color:#fff;border:0}.i{background:#fff;padding:10px;border-radius:8px}</style></head><body>"
               "<h2>&#128167; Pengaturan Wi-Fi ESP32</h2><p>Monitoring Nutrisi Hidroponik</p>");
  if (info.length()) h += "<p class=i>" + info + "</p>";
  h += "<p class=i>Wi-Fi tersimpan: <b>" + esc(wSsid[0] == "" ? String("-") : wSsid[0]) + "</b>" + (wSsid[1] != "" ? ", cadangan <b>" + esc(wSsid[1]) + "</b>" : String("")) + "</p>";
  h += F("<form method=post action=/simpan><label>Pilih Wi-Fi</label><select onchange=\"document.getElementById('s').value=this.value\"><option value=''>-- hasil pindai --</option>");
  h += opsi;
  h += F("</select><label>Nama Wi-Fi (SSID)</label><input id=s name=ssid maxlength=32 required><label>Password</label>"
         "<input name=pass type=password maxlength=63><button>Simpan &amp; sambungkan</button></form>"
         "<p><a href=/>Pindai ulang</a></p></body></html>");
  portal.send(200, "text/html", h);
}

static void portalStart() {
  if (portalAktif) return;
  Serial.printf("Hotspot pengaturan \"%s\" aktif. Sambungkan HP, lalu buka http://192.168.4.1\n", AP_NAMA);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_NAMA, AP_PASSWORD);
  dns.start(53, "*", WiFi.softAPIP());
  portal.on("/", HTTP_GET, [] { halamanPortal(""); });
  portal.on("/simpan", HTTP_POST, [] {
    const String ssid = portal.arg("ssid"), pass = portal.arg("pass");
    if (ssid.length() == 0 || ssid.length() > 32 || (pass.length() && (pass.length() < 8 || pass.length() > 63))) {
      halamanPortal("SSID wajib diisi; password 8–63 karakter (kosong bila Wi-Fi terbuka)."); return;
    }
    portal.send(200, "text/html", "<meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font-family:sans-serif;padding:20px'>"
                "<h3>Menyambung ke " + esc(ssid) + " ...</h3><p>Bila berhasil, hotspot ini tertutup sendiri dan data mulai terkirim. "
                "Bila gagal, hotspot tetap ada: sambungkan lagi dan periksa password.</p>");
    portalBaruS = ssid; portalBaruP = pass; portalAdaBaru = true;   // dicoba di portalLoop(), bukan di dalam handler
  });
  portal.onNotFound([] { portal.sendHeader("Location", "http://192.168.4.1/"); portal.send(302, "text/plain", ""); });
  portal.begin();
  portalAktif = true;
  portalMulai = portalCobaTerakhir = millis();
}

static void portalStop() {
  if (!portalAktif) return;
  portal.stop(); dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA);
  portalAktif = false;
  Serial.println("Hotspot pengaturan ditutup.");
}

// Dipanggil di loop(): layani hotspot; tutup bila sudah tersambung; coba Wi-Fi tersimpan tiap 2 menit bila tak ada HP di hotspot.
static void portalLoop() {
  if (!portalAktif) return;
  dns.processNextRequest();
  portal.handleClient();
  if (portalAdaBaru) {
    portalAdaBaru = false;
    delay(500);   // biarkan halaman "Menyambung..." terkirim ke HP
    if (cobaSatu(portalBaruS, portalBaruP, 20000)) { wifiJadikanUtama(portalBaruS, portalBaruP); wifiSimpan(); }
    else Serial.println("Wi-Fi dari hotspot GAGAL tersambung.");
  }
  if (WiFi.status() == WL_CONNECTED && millis() - portalMulai > 5000) { gagalSambung = 0; portalStop(); return; }
  if (millis() - portalCobaTerakhir > 120000 && WiFi.softAPgetStationNum() == 0) { portalCobaTerakhir = millis(); cobaTersimpan(); }
}

static bool pengaturanTerisi() { return !String(DEVICE_TOKEN).startsWith("GANTI_"); }

static bool sambungWifi() {
  if (WiFi.status() == WL_CONNECTED) { gagalSambung = 0; return true; }
  if (portalAktif) return false;                    // hotspot sedang dipakai; dicoba dari portalLoop()
  WiFi.mode(WIFI_STA);
  if (cobaTersimpan()) { gagalSambung = 0; return true; }
  if (wSsid[0] == "" || ++gagalSambung >= 3) portalStart();   // belum ada Wi-Fi, atau 3x gagal berturut-turut
  else Serial.println("Wi-Fi GAGAL; dicoba lagi pada pengiriman berikutnya.");
  return false;
}

// Ambil teks dari JSON sederhana: "kunci":"nilai" (server menolak SSID/password berisi " atau \)
static String ambilTeks(const String &json, const char *kunci) {
  const String k = String("\"") + kunci + "\":\"";
  const int i = json.indexOf(k);
  if (i < 0) return "";
  const int a = i + k.length(), b = json.indexOf('"', a);
  return b < 0 ? "" : json.substring(a, b);
}

// Wi-Fi baru dari halaman Pengaturan web: coba; berhasil -> utama; gagal -> kembali ke Wi-Fi lama, yang baru jadi cadangan.
static void terapkanWifiServer(long versiServer) {
  WiFiClientSecure client;
  client.setCACert(ROOT_CA_PEM);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, API_WIFI)) return;
  http.addHeader("X-Device-Token", DEVICE_TOKEN);
  const int kode = http.GET();
  const String j = http.getString();
  http.end();
  if (kode != 200) { Serial.printf("Ambil Wi-Fi dari server -> HTTP %d\n", kode); return; }
  const String ssid = ambilTeks(j, "ssid"), pass = ambilTeks(j, "password");
  if (ssid == "") return;
  if (ssid == WiFi.SSID() && ssid == wSsid[0] && pass == wPass[0]) { wifiVersi = versiServer; wifiSimpan(); return; }
  const String lamaS = wSsid[0], lamaP = wPass[0];
  Serial.printf("Pengaturan Wi-Fi baru dari web (versi %ld): \"%s\". Mencoba...\n", versiServer, ssid.c_str());
  if (cobaSatu(ssid, pass, 20000)) {
    wifiJadikanUtama(ssid, pass);
    wifiVersi = versiServer;
  } else {
    Serial.println("Wi-Fi baru GAGAL; kembali ke Wi-Fi lama. Yang baru disimpan sebagai cadangan.");
    wSsid[1] = ssid; wPass[1] = pass;
    wifiGagalVersi = versiServer;
    cobaSatu(lamaS, lamaP, 20000);
  }
  wifiSimpan();
}

static String angka(float v, int d) { return isfinite(v) ? String(v, d) : String("null"); }
static String status01(int v) { return v < 0 ? String("null") : String(v); }

// Ambil angka dari JSON sederhana: "kunci":123
static long ambilAngka(const String &json, const char *kunci, long bawaan) {
  const String k = String("\"") + kunci + "\":";
  const int i = json.indexOf(k);
  return i < 0 ? bawaan : json.substring(i + k.length()).toInt();
}

static uint32_t pemanasanPhMs = 60000;    // dari web
static uint32_t phIntervalMs = 600000;   // dari web: Pengaturan > Jadwal baca sensor
static bool modeKalibrasi = false;

static int kirim(const Bacaan &b, bool phTunda, bool ecTunda) {
  if (!sambungWifi()) return -1;
  WiFiClientSecure client;
  client.setCACert(ROOT_CA_PEM);
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, API_KIRIM)) return -2;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Token", DEVICE_TOKEN);
  http.addHeader("X-Firmware-Version", FIRMWARE_VERSION);
  const String body = String("{\"ph\":") + angka(b.ph, 2) + ",\"ec\":" + angka(b.ec, 3) + ",\"suhu_udara\":" + angka(b.suhu, 2) +
                      ",\"mv_ph\":" + angka(b.mvPh, 1) + ",\"mv_ec\":" + angka(b.mvEc, 1) + ",\"jenis_ec\":" + String(JENIS_EC) +
                      ",\"relay_nutrisi_a\":" + status01(relayNutrisiA) + ",\"relay_nutrisi_b\":" + status01(NUTRISI_SATU_RELAY ? relayNutrisiA : relayNutrisiB) + ",\"relay_air\":" + status01(relayAir) +
                      ",\"pelampung\":" + status01(pelampungNaik) + ",\"air_gangguan\":" + (pelampungNaik < 0 ? "null" : (airGangguan ? "true" : "false")) +
                      ",\"ph_tunda\":" + (phTunda ? "true" : "false") + ",\"ec_tunda\":" + (ecTunda ? "true" : "false") +
                      ",\"wifi_ssid\":\"" + jsonEsc(WiFi.SSID()) + "\",\"wifi_rssi\":" + String(WiFi.RSSI()) +
                      ",\"wifi_versi\":" + String(wifiVersi) + ",\"wifi_gagal_versi\":" + String(wifiGagalVersi) + "}";
  const int kode = http.POST(body);
  const String jawab = http.getString();
  Serial.printf("Kirim -> HTTP %d %s\n", kode, jawab.c_str());
  http.end();
  if (kode == 201) {
    const long iv = ambilAngka(jawab, "interval_detik", 30);
    if (iv >= 5 && iv <= 3600) intervalMs = (uint32_t)iv * 1000UL;   // 5 s saat mode kalibrasi web
    modeKalibrasi = jawab.indexOf("\"mode_kalibrasi\":true") >= 0;
    const long pi = ambilAngka(jawab, "ph_interval_menit", 10), pw = ambilAngka(jawab, "ph_pemanasan_detik", 60);
    if (pi >= 1 && pi <= 60) phIntervalMs = (uint32_t)pi * 60000UL;
    if (pw >= 20 && pw <= 180) pemanasanPhMs = (uint32_t)pw * 1000UL;
    const long wv = ambilAngka(jawab, "wifi_versi", 0);
    if (wv > wifiVersi && wv != wifiGagalVersi) terapkanWifiServer(wv);
    const int ip = jawab.indexOf("\"ph\":"), ie = jawab.indexOf("\"ec\":");
    if (ip >= 0 || ie >= 0) Serial.printf("Nilai dari server (kalibrasi web): pH %s, EC %s mS/cm\n",
                                          ip >= 0 ? jawab.substring(ip + 5, jawab.indexOf(',', ip)).c_str() : "-",
                                          ie >= 0 ? jawab.substring(ie + 5, jawab.indexOf(',', ie)).c_str() : "-");
  }
  return kode;
}

// ================================ sensor ================================
static float medianMilivolt(int pin) {
  const int n = 31;
  uint32_t v[n];
  for (int i = 0; i < n; ++i) { v[i] = analogReadMilliVolts(pin); delay(15); }
  for (int i = 1; i < n; ++i) { uint32_t x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; --j; } v[j + 1] = x; }
  return (float)v[n / 2];
}

// EC mentah (mS/cm pada 25 °C, sebelum faktor kalibrasi K).
static float ecMentah(float mv, float suhu) {
  const float komp = 1.0f + 0.0185f * (suhu - 25.0f);
#if JENIS_EC == 2
  const float v = (mv / 1000.0f) / (1.0f + 0.02f * (suhu - 25.0f));          // TDS meter: rumus pabrik, faktor TDS 0,5
  const float tds = (133.42f * v * v * v - 255.86f * v * v + 857.39f * v) * 0.5f;  // ppm
  (void)komp;
  return tds * 2.0f / 1000.0f;                                                   // ppm -> mS/cm
#else
  return (1000.0f * mv / 820.0f / 200.0f) / komp;                                // modul analog EC (Gravity)
#endif
}

// ---------- daya sensor ----------
static bool dayaPh = false, dayaTds = false;
static uint32_t phNyalaSejak = 0;
static void setDayaTds(bool on) {
#if MODE_BERGANTIAN
  digitalWrite(PIN_DAYA_TDS, on ? HIGH : LOW);
#endif
  dayaTds = on;
}
static void setDayaPh(bool on) {
#if MODE_BERGANTIAN && PAKAI_RELAY_DAYA_PH
  digitalWrite(PIN_DAYA_PH, (on ^ (bool)DAYA_PH_AKTIF_LOW) ? HIGH : LOW);
#endif
#if !PAKAI_RELAY_DAYA_PH
  on = true;                      // tanpa relay: modul pH selalu menyala (sudah hangat sejak ESP32 hidup)
#endif
  if (on && !dayaPh) phNyalaSejak = millis();
  dayaPh = on;
}

static float bacaSuhu() {
  float s = NAN;
#if PAKAI_DHT22
  for (int i = 0; i < 3 && !isfinite(s); ++i) {
    const float t = dht.readTemperature();
    if (isfinite(t)) s = t; else delay(2100);
  }
  if (!isfinite(s)) Serial.println("DHT22 tidak terbaca (cek kabel DATA ke GPIO 16).");
#endif
  return s;
}

// TDS: nyalakan sebentar, baca, matikan (mode bergantian).
static void bacaEc(Bacaan &b) {
#if PAKAI_EC
  const bool tadi = dayaTds;
  if (MODE_BERGANTIAN && !tadi) { setDayaTds(true); delay(TDS_STABIL_MS); }
  b.mvEc = medianMilivolt(PIN_EC);
  if (MODE_BERGANTIAN && !tadi) setDayaTds(false);
  // Tanpa sensor suhu larutan, kompensasi suhu EC memakai 25 °C (galat ±2% per °C selisih suhu air dari 25 °C).
  if (EC_K > 0.0f) b.ec = ecMentah(b.mvEc, 25.0f) * EC_K;
#else
  (void)b;
#endif
}

// pH: dipanggil hanya saat TDS mati dan modul pH sudah melewati pemanasan.
static void bacaPh(Bacaan &b) {
#if PAKAI_PH
  float m[3];
  for (int i = 0; i < 3; ++i) { m[i] = medianMilivolt(PIN_PH) * PH_PEMBAGI; delay(300); }
  if (m[0] > m[1]) std::swap(m[0], m[1]);
  if (m[1] > m[2]) std::swap(m[1], m[2]);
  if (m[0] > m[1]) std::swap(m[0], m[1]);
  b.mvPh = m[1];
  if (PH_MV_7 > 0.0f && PH_MV_4 > 0.0f && fabsf(PH_MV_7 - PH_MV_4) > 50.0f)
    b.ph = 7.0f + (b.mvPh - PH_MV_7) * (4.0f - 7.0f) / (PH_MV_4 - PH_MV_7);
  // tanpa PH_MV_7/PH_MV_4: pH dihitung server dari tegangan bila kalibrasi web sudah ada
#else
  (void)b;
#endif
}

// Untuk perintah Serial (BACA, KAL ...): baca semuanya sekarang, berurutan, tanpa menunggu jadwal.
static Bacaan bacaSemua() {
  Bacaan b;
  b.suhu = bacaSuhu();
  bacaEc(b);
#if PAKAI_PH
  if (MODE_BERGANTIAN) {
    if (!dayaPh) setDayaPh(true);
    const uint32_t sisa = millis() - phNyalaSejak < pemanasanPhMs ? pemanasanPhMs - (millis() - phNyalaSejak) : 0;
    if (sisa) { Serial.printf("Menunggu pemanasan modul pH %lu detik...\n", (unsigned long)(sisa / 1000)); delay(sisa); }
    delay(JEDA_SETELAH_TDS_MS);
  }
  bacaPh(b);
#endif
  return b;
}

static void cetak(const Bacaan &b) {
  Serial.printf("pH %s (%s mV) | EC %s mS/cm (%s mV) | Suhu %s °C\n",
                angka(b.ph, 2).c_str(), angka(b.mvPh, 0).c_str(), angka(b.ec, 3).c_str(), angka(b.mvEc, 0).c_str(),
                angka(b.suhu, 1).c_str());
}

// ================================ relay (uji manual) ================================
static void ujiRelay(int pin, int &status, const char *nama, float detik) {
#if RELAY_WIRING_CONFIRMED
  if (detik <= 0 || detik > RELAY_MAKS_DETIK) { Serial.printf("Durasi 0–%d detik.\n", RELAY_MAKS_DETIK); return; }
  Serial.printf("Relay %s MENYALA %.1f detik...\n", nama, detik);
  status = 1;
  digitalWrite(pin, RELAY_ON);
  delay((uint32_t)(detik * 1000.0f));
  digitalWrite(pin, RELAY_OFF);
  status = 0;
  Serial.printf("Relay %s mati.\n", nama);
#else
  (void)pin; (void)status; (void)nama; (void)detik;
  Serial.println("Relay NONAKTIF (RELAY_WIRING_CONFIRMED = 0).");
#endif
}

// ================================ pelampung + selenoid air keran ================================
#define PELAMPUNG_JALAN (PAKAI_PELAMPUNG && RELAY_WIRING_CONFIRMED)
#if PELAMPUNG_JALAN
#include "pelampung_katup.h"
static PelampungKatup pelampung([] {
  PelampungConfig c;
  c.debounce_ms = PELAMPUNG_DEBOUNCE_MS;
  c.max_open_ms = PELAMPUNG_MAX_OPEN_MS;
  c.min_closed_ms = PELAMPUNG_MIN_CLOSED_MS;
  return c;
}());
static bool airBerubah = false;   // kirim segera ke server saat selenoid membuka / menutup

static void pelampungLoop() {
  const bool naik = digitalRead(PIN_PELAMPUNG) == PELAMPUNG_LEVEL_ATAS;
  pelampung.update(millis(), naik);
  const int buka = pelampung.valveOpen() ? 1 : 0;
  digitalWrite(PIN_RELAY_AIR, buka ? RELAY_ON : RELAY_OFF);
  const bool gangguan = pelampung.state() == PelampungState::GANGGUAN;
  if (buka != relayAir || gangguan != airGangguan) airBerubah = true;
  relayAir = buka;
  airGangguan = gangguan;
  pelampungNaik = pelampung.floatDebounced();
  PelampungEvent e;
  if (pelampung.takeEvent(e)) {
    Serial.printf(e.kind == PelampungEventKind::SELESAI ? "Pelampung naik: selenoid air keran DITUTUP (terbuka %lu detik).\n"
                                                        : "GANGGUAN: selenoid air terbuka %lu detik tanpa pelampung naik -> ditutup paksa. Ketik RESET PELAMPUNG.\n",
                  (unsigned long)(e.duration_ms / 1000));
  }
}
#else
static bool airBerubah = false;
static void pelampungLoop() {}
#endif

// ================================ perintah Serial Monitor ================================
static void bantuan() {
  Serial.println("Perintah Serial Monitor (115200, Newline):");
  Serial.println("  BACA                  baca semua sensor (tanpa kirim)");
  Serial.println("  KIRIM                 baca dan kirim ke server sekarang");
  Serial.println("  KAL EC 1.413          probe EC di larutan standar 1413 µS/cm -> nilai EC_K");
  Serial.println("  KAL PH7 / KAL PH4     probe pH di buffer 7,00 / 4,00 -> nilai PH_MV_7 / PH_MV_4");
#if NUTRISI_SATU_RELAY
  Serial.println("  UJI RELAY NUTRISI 2   nyalakan relay nutrisi (selenoid A dan B bersamaan) 2 detik (uji)");
#else
  Serial.println("  UJI RELAY NUTRISI A 2 nyalakan selenoid nutrisi A 2 detik (uji)");
  Serial.println("  UJI RELAY NUTRISI B 2 nyalakan selenoid nutrisi B 2 detik (uji)");
#endif
  Serial.println("  UJI RELAY AIR 2       nyalakan relay keran air 2 detik (uji; tidak bisa bila pelampung aktif)");
  Serial.println("  PELAMPUNG             tampilkan posisi pelampung dan status selenoid air");
  Serial.println("  RESET PELAMPUNG       hapus status GANGGUAN setelah keran/pelampung diperiksa");
  Serial.println("  WIFI INFO             Wi-Fi tersimpan dan yang sedang tersambung");
  Serial.println("  WIFI SETUP            buka hotspot pengaturan Wi-Fi sekarang");
  Serial.println("  WIFI HAPUS            hapus semua Wi-Fi tersimpan (lalu hotspot terbuka)");
  Serial.println("Salin baris #define yang dicetak ke bagian 4 sketch, lalu upload ulang.");
}

static void proses(String p) {
  p.trim();
  p.toUpperCase();
  if (p == "BANTU" || p == "HELP") { bantuan(); return; }
  if (p == "BACA") { cetak(bacaSemua()); return; }
  if (p == "WIFI INFO") {
    Serial.printf("Utama: \"%s\" | cadangan: \"%s\" | tersambung: %s (%d dBm) | versi web %ld, gagal %ld | hotspot %s\n",
                  wSsid[0].c_str(), wSsid[1].c_str(), WiFi.status() == WL_CONNECTED ? WiFi.SSID().c_str() : "-", WiFi.RSSI(),
                  wifiVersi, wifiGagalVersi, portalAktif ? "AKTIF" : "mati");
    return;
  }
  if (p == "WIFI SETUP") { portalStart(); return; }
  if (p == "WIFI HAPUS") { wSsid[0] = wPass[0] = wSsid[1] = wPass[1] = ""; wifiVersi = wifiGagalVersi = 0; wifiSimpan(); WiFi.disconnect(); portalStart(); return; }
  if (p == "KIRIM") { const Bacaan b = bacaSemua(); cetak(b); kirim(b, false, false); return; }
  if (p.startsWith("KAL EC")) {
#if PAKAI_EC
    const float standar = p.substring(6).toFloat();
    const Bacaan b = bacaSemua();
    const float suhu = 25.0f;
    const float raw = ecMentah(b.mvEc, suhu);
    if (standar <= 0 || raw <= 0) { Serial.println("Kalibrasi EC gagal: perlu nilai standar dan tegangan EC > 0."); return; }
    Serial.printf("Tegangan EC %.0f mV (suhu acuan %.0f °C). Salin ke sketch:\n#define EC_K %.4ff\n", b.mvEc, suhu, standar / raw);
#else
    Serial.println("PAKAI_EC masih 0.");
#endif
    return;
  }
  if (p == "KAL PH7" || p == "KAL PH4") {
#if PAKAI_PH
    const float mv = medianMilivolt(PIN_PH) * PH_PEMBAGI;
    Serial.printf("Tegangan pH %.0f mV. Salin ke sketch:\n#define %s %.0ff\n", mv, p == "KAL PH7" ? "PH_MV_7" : "PH_MV_4", mv);
#else
    Serial.println("PAKAI_PH masih 0.");
#endif
    return;
  }
#if NUTRISI_SATU_RELAY
  // satu relay untuk A dan B: semua bentuk perintah menguji relay yang sama
  if (p.startsWith("UJI RELAY NUTRISI A") || p.startsWith("UJI RELAY NUTRISI B")) { ujiRelay(PIN_RELAY_NUTRISI_A, relayNutrisiA, "nutrisi A+B", p.substring(19).toFloat()); return; }
  if (p.startsWith("UJI RELAY NUTRISI")) { ujiRelay(PIN_RELAY_NUTRISI_A, relayNutrisiA, "nutrisi A+B", p.substring(17).toFloat()); return; }
#else
  if (p.startsWith("UJI RELAY NUTRISI A")) { ujiRelay(PIN_RELAY_NUTRISI_A, relayNutrisiA, "nutrisi A", p.substring(19).toFloat()); return; }
  if (p.startsWith("UJI RELAY NUTRISI B")) { ujiRelay(PIN_RELAY_NUTRISI_B, relayNutrisiB, "nutrisi B", p.substring(19).toFloat()); return; }
  if (p.startsWith("UJI RELAY NUTRISI")) { Serial.println("Sebutkan A atau B, mis. UJI RELAY NUTRISI A 2"); return; }
#endif
#if PELAMPUNG_JALAN
  if (p == "PELAMPUNG") {
    Serial.printf("Pin pelampung: %s (= %s) | stabil: %s | selenoid air: %s%s\n", digitalRead(PIN_PELAMPUNG) == LOW ? "LOW" : "HIGH",
                  digitalRead(PIN_PELAMPUNG) == PELAMPUNG_LEVEL_ATAS ? "NAIK" : "TURUN",
                  pelampungNaik < 0 ? "-" : (pelampungNaik ? "naik/air cukup" : "turun/air berkurang"), relayAir == 1 ? "TERBUKA" : "tertutup",
                  airGangguan ? " | GANGGUAN" : "");
    return;
  }
  if (p == "RESET PELAMPUNG") { pelampung.reset(millis()); airBerubah = true; Serial.println("Status gangguan dihapus; selenoid air bekerja lagi mengikuti pelampung."); return; }
  if (p.startsWith("UJI RELAY AIR")) { Serial.println("Relay air dikendalikan pelampung. Uji dengan menurunkan pelampung."); return; }
#else
  if (p == "PELAMPUNG" || p == "RESET PELAMPUNG") { Serial.println("Pelampung NONAKTIF (perlu PAKAI_PELAMPUNG 1 dan RELAY_WIRING_CONFIRMED 1)."); return; }
  if (p.startsWith("UJI RELAY AIR")) { ujiRelay(PIN_RELAY_AIR, relayAir, "keran air", p.substring(13).toFloat()); return; }
#endif
  if (p.length()) Serial.println("Perintah tidak dikenal. Ketik BANTU.");
}

// ================================ setup / loop ================================
void setup() {
#if RELAY_WIRING_CONFIRMED
  // Level OFF ditulis sebelum pin menjadi output supaya relay tidak sempat menyala saat boot.
  digitalWrite(PIN_RELAY_NUTRISI_A, RELAY_OFF); pinMode(PIN_RELAY_NUTRISI_A, OUTPUT); digitalWrite(PIN_RELAY_NUTRISI_A, RELAY_OFF);
#if !NUTRISI_SATU_RELAY
  digitalWrite(PIN_RELAY_NUTRISI_B, RELAY_OFF); pinMode(PIN_RELAY_NUTRISI_B, OUTPUT); digitalWrite(PIN_RELAY_NUTRISI_B, RELAY_OFF);
#endif
  digitalWrite(PIN_RELAY_AIR, RELAY_OFF); pinMode(PIN_RELAY_AIR, OUTPUT); digitalWrite(PIN_RELAY_AIR, RELAY_OFF);
  relayNutrisiA = 0; relayNutrisiB = 0; relayAir = 0;
#endif
#if PELAMPUNG_JALAN
  pinMode(PIN_PELAMPUNG, INPUT_PULLUP);
  pelampungNaik = -1;
#elif PAKAI_PELAMPUNG
  // (pesan dicetak setelah Serial siap)
#endif
  Serial.begin(115200);
  delay(400);
  Serial.printf("\nMonitoring Nutrisi Hidroponik %s\n", FIRMWARE_VERSION);
#if PELAMPUNG_JALAN
  Serial.println("Pelampung AKTIF: turun -> selenoid air keran terbuka, naik -> tertutup (GPIO 32 -> relay air GPIO 27).");
#elif PAKAI_PELAMPUNG
  Serial.println("Pelampung belum aktif: set RELAY_WIRING_CONFIRMED 1 setelah kabel relay dicek.");
#endif
#if PAKAI_DHT22
  dht.begin();
#endif
#if PAKAI_EC || PAKAI_PH
  analogReadResolution(12);
#endif
#if MODE_BERGANTIAN
  pinMode(PIN_DAYA_TDS, OUTPUT); setDayaTds(false);
#if PAKAI_RELAY_DAYA_PH
  digitalWrite(PIN_DAYA_PH, DAYA_PH_AKTIF_LOW ? HIGH : LOW); pinMode(PIN_DAYA_PH, OUTPUT);
  Serial.println("Mode pH/TDS BERGANTIAN aktif dengan relay daya pH (TDS GPIO 25, relay pH GPIO 33).");
#else
  Serial.println("Mode pH/TDS BERGANTIAN aktif tanpa relay (TDS GPIO 25; pH dibaca saat TDS mati).");
#endif
  setDayaPh(false);
#endif
  wifiMuat();
  WiFi.mode(WIFI_STA);
  if (!pengaturanTerisi()) Serial.println("PENGATURAN BELUM DIISI: ganti DEVICE_TOKEN. Sensor tetap bisa dicek dengan BACA.");
  if (wSsid[0] == "") portalStart(); else sambungWifi();
  bantuan();
}

// ---------- jadwal bergantian ----------
// TDS hanya menyala ±1,5 detik saat dibaca. Modul pH dinyalakan tiap phIntervalMs, ditunggu pemanasan, dibaca
// (saat itu TDS pasti mati), lalu dimatikan. Saat mode kalibrasi web, modul pH menyala terus dan dibaca tiap kiriman.
static bool phJendela = false;
#if MODE_BERGANTIAN && PAKAI_RELAY_DAYA_PH
static bool phPernah = false;
static uint32_t phTerakhirMs = 0;
#endif

static bool phSiap() { return dayaPh && millis() - phNyalaSejak >= pemanasanPhMs; }

static void siklusKirim() {
  Bacaan b;
  bool phTunda = false;
  b.suhu = bacaSuhu();
#if !MODE_BERGANTIAN
  bacaEc(b);
  bacaPh(b);
#else
#if !PAKAI_RELAY_DAYA_PH
  // Tanpa relay: TDS sudah mati sejak kiriman sebelumnya (≥ 5 detik), jadi pH dibaca dulu, baru TDS.
  if (phSiap()) bacaPh(b); else phTunda = true;          // hanya di menit pertama setelah ESP32 menyala
  (void)phJendela;
#else
  if (modeKalibrasi) {
    if (!dayaPh) setDayaPh(true);
    phJendela = false;
    if (phSiap()) bacaPh(b); else phTunda = true;      // TDS mati sejak kiriman sebelumnya (≥ 5 detik)
  } else {
    if (!phJendela && dayaPh) setDayaPh(false);         // keluar dari mode kalibrasi
    if (!phJendela && (!phPernah || millis() - phTerakhirMs >= phIntervalMs)) {
      setDayaPh(true); phJendela = true;
      Serial.printf("Modul pH dinyalakan; dibaca setelah pemanasan %lu detik.\n", (unsigned long)(pemanasanPhMs / 1000));
    }
    if (phJendela && phSiap()) {
      bacaPh(b);
      setDayaPh(false); phJendela = false; phPernah = true; phTerakhirMs = millis();
    } else phTunda = true;
  }
#endif
  bacaEc(b);                                            // setelah pH: TDS menyala sebentar lalu mati lagi
#endif
  cetak(b);
  if (phTunda) Serial.println("(pH belum dibaca pada siklus ini: server menampilkan nilai pH terakhir)");
  const int kode = kirim(b, phTunda, false);
  // gagal karena Wi-Fi (kode -1) tidak dihitung: restart tidak menolong dan akan menutup hotspot pengaturan
  gagalBeruntun = (kode == 201 || kode == 429 || kode == 422 || kode == -1) ? 0 : gagalBeruntun + 1;  // 422 = semua sensor kosong
  if (gagalBeruntun >= 20) { Serial.println("Gagal kirim 20 kali berturut-turut; ESP32 dimulai ulang."); delay(500); ESP.restart(); }
}

void loop() {
  if (Serial.available()) proses(Serial.readStringUntil('\n'));
  portalLoop();
  pelampungLoop();
  const uint32_t now = millis();
  // pH selesai pemanasan: kirim segera (minimal 11 detik setelah kiriman terakhir, batas server 10 detik)
  const bool phMenunggu = MODE_BERGANTIAN && PAKAI_RELAY_DAYA_PH && phJendela && phSiap() && now - terakhirKirim >= 11000;
  const bool airSegera = airBerubah && now - terakhirKirim >= 11000;   // selenoid air baru membuka/menutup
  if (pengaturanTerisi() && (!sudahKirim || now - terakhirKirim >= intervalMs || phMenunggu || airSegera)) {
    airBerubah = false;
    terakhirKirim = now;
    sudahKirim = true;
    siklusKirim();
  }
  delay(50);
}
