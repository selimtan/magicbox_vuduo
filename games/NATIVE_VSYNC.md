# Native Games sunum şartları

Hedef cihaz orijinal Vu+ Duo / BCM7335'tir. Magic Box ekranları, başlatıcı,
kontroller, oyun motorları ve görüntü devri C++/C/kernel kodudur. Python yalnız
host derleme ve cihazı yöneten test araçlarında kullanılabilir.

- VSync zorunludur. Her emülasyon turu tam bir video karesi üretir.
- Üç giriş yuvası dolunca üretici bekler. Hazır kare değiştirilmez veya atılmaz.
- GPU dönüşümü tamamlandıktan sonra NEXUS'un gerçek seçilen yüzey onayı beklenir.
  Framebuffer hazırlık belleğindeki değişiklik FPS kanıtı sayılmaz.
- C++ arayüz, çizim kuyruğunu durdurur ve oyuna 7 MiB gAccel belleği ayırır.
  Kernel modülü bütün giriş/çıkış adreslerini bu tahsisin sınırlarında doğrular.
- Parent görüntü tanıtıcısını tutar. Normal veya hatalı çocuk çıkışında önce GPU,
  eski çıkış modu, yüzey, geometri, callback'ler ve belleğin geri yüklenmesi
  doğrulanır. Başarısız geri dönüşte bellek ve çizim kilidi korunur.
- Duraklatma ve normal kapanış kabul edilmiş tüm kareleri sırayla tamamlar.
- CPS1/SF2, CPS2/Street Fighter Alpha ve NeoGeo/Metal Slug sesli oynanışta gerçek
  en az 50 FPS ve kısa ölçüm pencerelerinde de en az 50 FPS sağlamalıdır.

Kaynaklar `upstream.json` revizyonlarına sabittir; `cores/*-optimized.patch`
yamaları bu temiz girdilere uygulanır. C68K/CZ80 uyarlamalarının ek kaynağı
`dmitrysmagin/fba-a320` revizyonu
`68af7cc0065757c688595adc409f5d47977793ae`'dir. Arşiv SHA256:
`91fb74dc5d9548d576adaf5128a9e52e2d2da9a2d7070a8b1f9a92e27f5c2ea4`.
Özgün telif bildirimleri yamalarda korunur. Oyun ROM'ları imaja dahil edilmez.

Mevcut adaylarda FM interpolasyon ayarı 0'dır. NeoGeo sesi yaklaşık 16 kHz,
CPS sesleri yaklaşık 22 kHz'de sentezlenip gerçek 48 kHz PCM çıkışına çevrilir;
48 kHz çıkış, 48 kHz kaynak ses kalitesi anlamına gelmez. Başlangıç tamponu
6144 örnektir (yaklaşık 128 ms). Önceki özel testlerde NeoGeo açılışında ses
underrun'ları görüldü; aktif oynanışta sıfır olan sonuç bu açılış kusurunu çözmez.

Gamepad eklenmeden önce 17 Kasım normal C++ Games testleri, geçici yönetici zamanlama ayarı olmadan
donanımın seçtiği yüzey onaylarından ölçüldü:

| Oyun | Süre | Ortalama FPS | En düşük 1 s FPS | Ölçümde ses underrun |
|---|---:|---:|---:|---:|
| SF2 / CPS1 | 30 s | 59,63 | 58,64 | 0 |
| Street Fighter Alpha / CPS2 | 45 s | 59,62 | 57,82 | 0 |
| Metal Slug / NeoGeo | 30 s | 59,50 | 52,00 | 0 |

VSync açıktı; kare atlama veya hazır kare ezme yoktu. Kuyruk duraklatılıp
boşaltıldığında üretilen/video/gönderilen/seçilen yüzey onaylı kare sayıları
eşitti. Gerçek seçilen yüzey görüntüleri oynanışın ilerlediğini gösterdi.
Ana emülasyon CPU1, ses ve görüntü işçileri CPU0 üzerinde çalışır; oyun
sırasında GUI CPU0'da daha düşük önceliktedir. Çıkışta eski GUI işlemci
maskeleri ve öncelikleri geri yüklenir. Ses işi ve emülasyon saatleri aynı
kalır; bu düzeltme yalnız iş parçacığı yerleşimini değiştirir.

Pause/devam, ses/mute, Menu, standby/uyanma ve sahip olunan çocuk işlemin
beklenmedik kapanışında geri dönüş testleri geçti. Enigma19/FBA7/presenter2
paketleri bu önceki testlerde kullanıldı. Metal Slug'ın ölçüm öncesi açılışında 13
underrun kaldı; açılış sorunu çözülmüş değildir. ALSA sayaçları ve seçilen
yüzey yakalaması, fiziksel HDMI ses kaydı değildir. Yeni tam imaj üretilmedi.

Games ve Settings içindeki Gamepad Settings, yerleşik C++ ekranıdır. Start'a
2 saniye basmak X'ten başlayan eşlemeyi açar; tuşa basıp bırakmak sıradaki
kontrole geçer. Start'a tekrar 2 saniye basmak mevcut değişiklikleri atomik
kaydeder ve menüye döner. Back veya B'ye 2 saniye basmak kaydetmeden döner.
Kumandada yeşil başlat/kaydet, mavi atla/sonraki gamepad, EXIT iptal içindir.

İki oyuncunun evdev girişleri, analog tetikler, D-pad ve sol analog desteklenir.
Sürücü tarafından tanınan USB HID ve XInput cihazları eklenince bulunur;
çıkarılınca basılı girişler temizlenir. Eşleme modeli
`/etc/enigma2/magicbox-games/gamepads/<model-kimliği>.map` altında tutulur.
Start oyuncu başlatır, Back jeton ekler; oyun sırasında Back'i 2 saniye
basılı tutmak Games menüsüne döner. F310'un XInput sürücüsü aynı sabit
Vu Duo kernel kaynağından derlenir. Başka bir alıcıya bu modül kopyalanmaz.

17 Kasım Gamepad Settings entegrasyonu: Enigma21 / FBA8 / presenter2 /
gamepad-driver1 cihazda kuruldu. Gerçek F310 sürücüye bağlandı. Ayrı sanal
evdev cihazıyla 12 senaryo geçti: uzun Start, X'ten başlayan tam eşleme,
kısmi kayıt, X/Y değişimi, Back/B iptali, yeniden bağlanınca kalıcılık,
analog tetikler, bağımsız D-pad/analog bırakma ve üç çekirdekte giriş yolu.
Bu otomatik senaryolar fiziksel F310 tuşlarına basıldığı anlamına gelmez.

F310 bağlı ve TV çıkışı sessizken her oyunda 10 saniyelik sesli aktif
oynanış yeniden ölçüldü: SF2 59,78 FPS (en düşük 1 s: 58,65), Street Fighter
Alpha 59,69 (58,58), Metal Slug 59,07 (58,72). Ölçümlerde ses underrun'ı 0,
VSync açık, atlama/ezme kapalı ve duraklatılmış kuyruğun bütün kare sayıları
eşitti. Metal Slug ölçüm öncesi açılışında ayrıca 11 underrun vardı; bu sorun
çözülmüş değildir. Yeni genel imaj / flash yapılmadı.


18 Kasım güncellemesi: CPS1 magicbox10, CPS2/NeoGeo magicbox9, Sega
magicbox4 ve bilgisayar çalıştırıcısı magicbox5 gerçek cihazda doğrulandı.
Önceki açılış ses kesintisi notları tarihîdir; son kurulu oyun ölçümlerinde
açılış dahil toplam underrun sıfırdır. Güncel süre/FPS/minimum/kapsam tablosu
docs/GAMES_20261118_TR.md içindedir. Genel R10 imajı/flash yapılmadı.

## 19 Kasım CPS1

CPS1 magicbox14, 1941, Mercs ve Varth için 3:4 portre görüntüsünü
döndürür ve GPU ile ortalar. Capcom World 2, Mega Man, Muscle Bomber Duo
ve Saturday Night Slam Masters, palet taşmasına bağlı ikinci çizimi
önlemek için RGB565 kareyi doğrudan sunum kuyruğunun yuvasına çizer.
Bu yollar 12 yuvalı kayıpsız VSync kuyruğunu kullanır. Diğer yatay
oyunlarda üç yuva ve çekirdeğin nominal kare zamanlaması kullanılır.

Pokonyan sürücüsü ile Forgotten Worlds ve Willow arşiv varyantları
FBNeo'nun sabit kaynak revizyonundan uyarlandı. Eski CRC tabloları
korundu. Yeni ROM varyantları ZIP içindeki kesin boyut ve CRC değerleriyle
seçilir. İmaj tarifi FBAlpha ve FBNeo lisanslarını kaydeder.
[FBNeo CPS1 sürücüsü](https://github.com/finalburnneo/FBNeo/blob/8963ce1b4e504d63963582eaa1fee6f4e3d31da3/src/burn/drv/capcom/d_cps1.cpp).

## 19 Kasım Neo Geo

Neo Geo magicbox16, Puzzle De Pon! R! için iki doğrulanmış metin ROM
boyutunu destekler. The Irritating Maze ve Pop 'n Bounce mevcut gamepad
yönlerinden göreli analog hareket alır. Büyük oyunlarda sprite şifre
çözme arabelleği ve ADPCM verisi, yerel diskte süreç ömürlü bir dosya
eşlemesi kullanabilir. RAM'de kalan sprite verisi çizim sırasında doğrudan
okunur. PCM2 örnek dönüşümü, büyük bir kopya ayırmadan sıralı bellek
erişimiyle çalışır. Yedi veri düzeninde çıktı önceki dönüşümle bayt bayt
karşılaştırıldı. VSync açık ve hazır kare ezme ile atlama kapalıdır.

68000 `STOP` sırasında boşta geçen sıralama dilimleri çekirdek saatine
eklenir. İşlemci yalnızca maskeyi geçen kesmeyle yürütmeye döner. Linux
MIPS testi `STOP`, maskeli kesme ve kabul edilen kesme yolunu doğruladı.
Neo Drift Out, The King of Fighters ’99 ve Zed Blade için ALSA başlangıç
ve hedef tamponu 8 yerine 12 dönemdir. BCM7335'te fark yaklaşık 85 ms'dir.
