APRS Türkiye'den TA2DBP Burak Durhan'ın teknik katkılarıyla mevcut yazılımı bir adım daha ileri taşıdık. Güncel sürümün saha ve donanım doğrulaması ESP32-C6 üzerinde başarıyla tamamlandı. TA1XC Ozan.

# ESP32-C6 SuperMini APRS-IS İstasyonu

RF verici gerektirmeden **APRS-IS** ağına bağlanan, Türkçe web arayüzlü ESP32-C6 SuperMini yazılımı.

> **Güvenlik ve Kullanım Notu:** Web arayüzü HTTP (TLS yok) kullanır; güvenilir ağlarda çalıştırın. Parolalar ve APRS passcode NVS'de düz metin tutulur. Bu yazılım RF yayını yapmaz.

## Gereksinimler
- **Donanım:** ESP32-C6 Mini ve USB-C kablo
- **Yazılım:** ESP32-C6 destekli güncel **ESP32 Arduino Core**
- **Kütüphaneler (Core ile gelir):** `WiFi`, `WebServer`, `WiFiClient`, `Preferences`, `DNSServer`, `nvs_flash`

## Derleme ve Yükleme
1. Kodu kaydedin.
2. Kart olarak **ESP32-C6 Dev Module** (veya SuperMini profili) seçin.
3. **USB CDC On Boot** seçeneğini aktif edin (seri `DIAG` çıktısı için).
4. Kodu yükleyin ve `115200` baud Seri Monitör'ü açın.

## İlk Kurulum
1. Cihaz yapılandırılmamışsa `APRS-C6-KURULUM` hotspot'unu yayınlar (varsayılan parola kodda `c1234567`).
2. `http://192.168.4.1` adresine gidin.
3. Wi-Fi SSID/parola, çağrı işareti, 5 haneli APRS passcode, en az 12 karakter yönetici parolası, yorum ve koordinatları girin.
4. Kaydettikten sonra cihaz ~1 saniye içinde Wi-Fi'ye bağlanır.

## Web Rotaları
- `/` — Durum paneli, son paket/mesaj ve manuel beacon butonu
- `/settings` — İstasyon/Wi-Fi/AP ayarları ve `FABRIKA` sıfırlama
- `/messages` — APRS mesaj gönderimi ve geçmişi
