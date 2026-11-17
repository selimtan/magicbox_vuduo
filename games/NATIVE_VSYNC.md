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

17 Kasım normal C++ Games testleri geçici yönetici zamanlama ayarı olmadan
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
paketleri yerel cihazda kuruludur. Metal Slug'ın ölçüm öncesi açılışında 13
underrun kaldı; açılış sorunu çözülmüş değildir. ALSA sayaçları ve seçilen
yüzey yakalaması, fiziksel HDMI ses kaydı değildir. Yeni tam imaj üretilmedi.
