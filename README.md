ESP32-C6 APRS-IS Web Beacon & Mesajlaşma Düğümü

Bu firmware, amatör telsizciler için RF bağlantısı gerektirmeden doğrudan APRS-IS omurgasına çıkan bir IP beacon ve mesajlaşma düğümüdür (ESP32C6-APRS 1.4). Ev/ofis Wi-Fi'si üzerinden konum paketi (=) basar, TCPIP* yoluyla mesaj gönderir, kendi çağrı işaretinize (buildStation()) düşen :: mesajlarını oturum pencerelerinde yakalar ve tüm ayarları aprs.local üzerinden yönetmenize izin verir.

Önemli Not: Bu bir RF digipeater veya iGate değildir; TCPIP* üzerinden çalışan bir APRS-IS istemcisidir. Kendi çağrı işaretiniz ve geçerli passcode değerinizle kullanın.

İstasyon Kurulumu (QTH & Kimlik)
Çağrı ve SSID: DEF_CALLSIGN ve DEF_SSID (örneğin TA1XXX ve -6) değerlerini ayarlayın; kod CALLSIGN + SSID birleşimini büyük harfe çevirip user girişinde ve hedef eşleştirmede kullanır.
APRS Passcode: DEF_APRS_PASS alanına çağrı işaretinize ait doğrulama kodunu girin. Sunucu yanıtında verified görülmezse paketler salt okunur/doğrulanmamış sayılabilir.
Konum ve Sembol: DEF_LAT (DDMM.MMN/S) ve DEF_LON (DDDMM.MME/W) koordinatlarını, birincil/ikincil sembolleri (symPri, symSec — varsayılan /-) ve comment alanındaki QRZ/istasyon bilgisini girin.
Sunucu ve Periyot: Varsayılan sunucu/port 87.192.37.56:14580 (yerel/özel APRS-IS hub); delaySec 60–86400 sn aralığındadır (varsayılan 600 sn).
Derleme ve Yükleme: web_ui.h (INDEX_HTML) ile birlikte Arduino-ESP32 / PlatformIO üzerinden yükleyin; 115200 baud monitörden IP'yi alın veya [http://aprs.local/](http://aprs.local/) adresini açın.
Paket Formatları ve Operasyonel Davranış
Konum Beacon'ı: <ISTASYON>>APRS,TCPIP*:=<LAT><symPri><LON><symSec><COMMENT>
Mesaj Gönderimi: <ISTASYON>>APRS,TCPIP*::TARGET   :<METIN>{<ID> — hedef 9 karaktere boşlukla tamamlanır, mesaj 1–67 karakterle sınırlıdır.
Filtre ve Loglama: Bağlantıda filter m/<ISTASYON> istenir; yalnızca target == buildStation() olan :: mesajları {id ACK etiketi ayıklanarak son 30 IN/OUT kaydına eklenir.
Kalıcılık: Değişiklikler NVS (aprs_cfg) üzerinde tutulur; wifiSsid veya wifiPass değişirse istasyon otomatik yeniden bağlanır.
Sahada Bilinmesi Gereken Kısıtlar
Sürekli RX yok: Gelen mesajlar yalnızca aprsConnectAndLogin, sendAprsBeacon ve sendAprsMessage sırasındaki kısa okuma pencerelerinde yakalanır; kaçırdığınız trafiği aprs.fi bağlantısı üzerinden kontrol edin.
Bloklayan TCP & HTTP: delay() ve readStringUntil() çağrıları beacon anında web arayüzünü geciktirebilir.
Ağ güvenliği: Web panelinde parola veya TLS yoktur; port yönlendirme yapmayın.
Ayrıştırıcı sınırı: extractJsonField hafif bir metin ayrıştırıcıdır; mesaj veya yorumlarda karmaşık kaçış karakterlerinden kaçının.
