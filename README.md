# ESP32-C6 APRS-IS Web Beacon ve Mesajlaşma
Aprs Türkiyeden Burak Beye desteklerinden dolayı çok teşekkürler.

Bu yazılım, telsiz (RF) kullanmadan Wi-Fi üzerinden doğrudan **APRS-IS** ağına bağlanan bir konum (beacon) ve mesajlaşma düğümüdür. Web arayüzü (`http://aprs.local`) üzerinden ayarlanır; ayarlar kapanıp açılsa bile hafızada (`Preferences` / NVS) kalır.

> **Not:** Bu kod RF digipeater veya iGate değildir. Sadece internet (`TCPIP*`) üzerinden çalışan bir APRS-IS istemcisidir.

## Ne Yapar?

- Belirlediğiniz aralıkta (varsayılan 600 sn) konum paketi gönderir.
- Web panelinden tek tıkla anlık beacon basar.
- Çağrı işaretine APRS mesajı gönderir ve gelen/giden son 30 mesajı gösterir.
- Çağrı işareti, SSID, passcode, koordinat, sembol ve Wi-Fi ayarlarını kaydeder.

## Kurulum

1. `web_ui.h` dosyasının (`INDEX_HTML`) proje klasöründe olduğundan emin olun.
2. Koddaki varsayılan değerleri veya ilk açılışta web panelini düzenleyin:
   - Çağrı işareti ve SSID (örnek: `TA1XXX`, `-6`)
   - APRS `passcode`
   - Koordinat (`DDMM.MMN/S`, `DDDMM.MME/W`) ve sembol (`/-`) veya Haritadan Nokta Seçin.
   - Wi-Fi adı ve şifresi
3. Arduino IDE veya PlatformIO ile yükleyin.
4. Seri monitörden (115200 baud) IP'yi görün ya da `http://aprs.local` adresini açın.

## Kısa Kurallar

- **Çağrı işareti:** 3–9 karakter (`A-Z`, `0-9`, `-`)
- **Beacon aralığı:** 60–86400 saniye
- **Mesaj uzunluğu:** 1–67 karakter
- **Yorum alanı:** En fazla 80 karakter

## Bilmeniz Gereken Sınırlar

- **Sürekli dinleme yok:** Gelen mesajlar yalnızca bağlanma, beacon ve mesaj gönderme sırasında kontrol edilir.
- **Arayüz geçici takılabilir:** TCP bekleme süreleri sırasında web sayfası bir an gecikebilir.
- **Güvenlik:** Web panelinde şifre veya HTTPS yoktur; internete port açmayın.
