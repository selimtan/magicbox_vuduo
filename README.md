# magicbox_vuduo

Magic Box OS, **orijinal Vu+ Duo / BCM7335** için OpenPLi 9.2 tabanlıdır. Son tamamlanan imaj R9'dur. Bu çalışma ağacı, R10 için Magic Box uygulamasını bütünüyle C++'a taşıyan geliştirme sürümüdür. Yeni C++ core gerçek alıcıya kuruldu; Python başlatılmadan GUI açılışı, normal IPTV, favoriler ve temel Medya testleri geçti. Nostalji yayınının görüntüsü ve yeni tam imaj henüz doğrulanmadı.

Başlangıç doğrudan `main/enigma.cpp` → `eMagicBoxApplication` yoludur. Ekranlar, sekmeler, hesaplar, PIN, zaman kaydırma, oynatma ve Settings akışları C++ kullanır. Python Screen/session/launcher çalıştırılmaz; SWIG modülü ve Python ekran ağacı kurulmaz. Çekirdeğin eski servis ABI'si nedeniyle libPython bağlantısı korunur, yorumlayıcı başlatılmaz. Derleme ve cihaz bakım araçları uygulamadan ayrıdır.

## Özellikler

- TV, IPTV, Nostalji TV, Medya, Games, Favorites ve Settings sekmeleri.
- Games altında MIPS32r1 için derlenen Final Burn Alpha CPS1, CPS2 ve NeoGeo çekirdekleri; C++ görüntü, ALSA ses ve USB oyun kolu girişi.
- Uydu kanal listeleri, buket/kategori gezinmesi ve Türksat TKGS istemcisi.
- Xtream uyumlu IPTV hesabı, kategori önbelleği ve 500 ms seçim beklemesinden sonra iptal edilebilir ön izleme.
- TV/IPTV ortak favorileri; sarı tuşla ekleme/çıkarma ve satır sonunda yıldız.
- Medya sekmesinde native dosya/klasör listesi ve oynatıcı; atlama, ses/altyazı seçimi, oynatma listesi ve kaldığı yerden devam etme.
- Tam ekran IPTV'de sağ/sol kanal değiştirme; yukarı/aşağı ile listeye dönüş.
- Sekiz satırlık sayfalama, eğik sekmeler, kenar yumuşatma ve altta yeşil Sony tarzı ses göstergesi.
- Tam ekran kanal değişiminde görüntünün üzerinde alt bilgi şeridi.
- Yalnız Türkçe ve İngilizce arayüz/dil paketleri.
- Katmanda tanımlanan Magic Box güncelleme depoları ve güven sertifikası.

## Nostalji TV kaynak güncellemesi

IPTV'nin yanındaki Nostalji TV sekmesi, ayrı Xtream hesabında tam adı Nostalji TV olan kanalı bulup doğrudan tam ekran açar. Mevcut IPTV hesabı korunur. Hesap, Settings → Nostalji TV hesabı üzerinden girilir ve yalnız cihazın `/etc/enigma2/magicbox-nostalji/account.json` dosyasında 0600 izinle saklanır. Bağlantı bilgileri kaynak veya genel imaj içinde bulunmaz. Kanal kimliği sabitlenmez; sunucudan alınır. Liste/ağ işlemleri arayüz iş parçacığını bekletmez; mevcut PIN ve zaman kaydırma kontrolleri kullanılır.

Bu kaynak değişikliği, tamamlanmış R9 ZIP'inden sonradır. Yeni toplu imajın derleme ve cihaz doğrulama bilgileri tamamlandığında ayrıca kaydedilir; mevcut R9 kayıtları kendi sürümüne aittir.

16 Kasım 2026 cihaz denemesinde ayrı hesap, tek kanal adı çözümü ve sağlayıcının M3U adresiyle eşleşme doğrulandı. Ancak aynı yayın adresinden hem bilgisayar hem alıcı veri beklerken zaman aşımına uğradı; Nostalji için çalışan görüntü kanıtı yoktur. Bu test geçmeden R10 imajı derlenmez.

## Games

Oyunlar `/media/hdd/games/roms/cps1`, `cps2` ve `neogeo` klasörlerindeki ZIP dosyalarından açılır. USB için aynı düzen `/media/usb/games/roms` altındadır. Cihazdaki isteğe bağlı `/etc/enigma2/magicbox-games/paths.json` dosyasının `roots` dizisi ek arama yolları belirtir. Bu kişisel dosya, ROM ve BIOS dosyaları genel imaja eklenmez. NeoGeo BIOS arşivi oyunun yanında bulunmalıdır; ZIP dosyaları açılmaz. Liste yalnız sabit kaynak revizyonlarının desteklediği ROM adlarını gösterir; dosyanın içindeki ROM parçalarının da ilgili çekirdekle uyumlu olması gerekir.

Kumandada 0/kırmızı kredi, OK/yeşil başlat, yön tuşları hareket, 1–3 yumruk, 4–6 tekme, Pause duraklat/devam ve Exit Games listesine dönüştür. Menü oyunu kapatıp Settings açar. USB oyun kolları standart Linux evdev düğmelerini kullanır; iki oyuncu girişi vardır. Kayıt veya zaman kaydırma sürerken oyun açılmaz.

Kaynak revizyonları `games/upstream.json`, native çalıştırıcı `games/frontend.cpp`, paket tarifleri `meta-magicbox/recipes-games` içindedir. Katalog `tools/macos/generate-games-catalog.py` ile bu sabit kaynak arşivlerinden yeniden üretilir. Oyun yolu ve arayüz Python başlatmaz.

Normal Games akışında VSync açık, kare atlama ve hazır kare ezme kapalıyken sesli cihaz ölçümleri SF2 için **59,63 FPS**, Street Fighter Alpha için **59,62 FPS**, Metal Slug için **59,50 FPS** verdi. Ölçümler 30/45/30 saniyelik oynanışa ve gerçek seçilen yüzey onaylarına dayanır. Üç ölçümde ses underrun sıfırdı; Metal Slug açılışında ayrıca 13 underrun kaldı. Bu sonuçlar orijinal Duo ve sınanan sürücü/ABI içindir. Ayrıntılar ve ses kalitesi profili [native VSync notlarında](games/NATIVE_VSYNC.md), başka Vu+/Enigma2 sistemine uyarlama talimatları [taşıma promptunda](docs/EMULATOR_PORT_PROMPT_TR.txt) bulunur.

## Ekran görüntüleri

TV, IPTV, Medya ve tam ekran kanal bilgi şeridinin cihaz testlerinden alınan [dört ekran görüntüsü](docs/screenshots/README.md) `docs/screenshots/` klasöründedir.

## Kaynak düzeni

| Dizin | İçerik |
| --- | --- |
| `enigma2/` | Güncel yamaları uygulanmış, okunabilir Enigma2 kaynakları. Yerleşik arayüz: `main/enigma.cpp`, `lib/gui/emagicbox*` ve `lib/magicbox/`. |
| `EnhancedMovieCenter/` | Önceki sürümün okunabilir EMC kaynakları; native C++ imajına kurulmaz. |
| `servicemp3/` | IPTV iptali, video metadata ve yerel dosya atlama düzeltmeleri uygulanmış oynatıcı kaynakları. |
| `meta-magicbox/` | Asıl derleme katmanı: tarifler, yamalar, skin, görseller, bootlogo ve fabrika ayarları. |
| `openpli-oe-core` | Resmî OpenPLi derleme deposuna, doğrulanmış commit'te sabitlenmiş Git alt modülü. |
| `scripts/` | İmaj derleme, biçim/gizlilik denetimi ve tam imaj paketlerinden feed hazırlama araçları. |
| `source-manifest.json` | Güncel katman dosyalarının SHA256 özetleri ve upstream/BSP commit'leri. |
| `SOURCE_PROVENANCE.json` | Kaynak snapshotlarının upstream ve yama bilgileri. |
| `releases/R9.json` | Son yerel imajın sürüm, SHA256 ve doğrulama özeti. |

Derleme tarifleri resmî kaynakları sabit commit'te alır ve `meta-magicbox` yamalarını uygular. Buradaki üç okunabilir kaynak ağacı, aynı yamalar uygulanmış snapshotlardır. Bu ağaçlarda geliştirme yapıldığında ilgili katman yaması ve `source-manifest.json` da güncellenmelidir.

## Derleme

Desteklenen ortam Ubuntu 20.04 Linux'tur. Normal bir kullanıcıyla çalıştırın; ilk hazırlık `sudo` ile bağımlılıkları kurar ve gerekirse 8 GiB swap hazırlar. Derleme indirmeleri/çalışma alanı için yeterli disk ve bellek ayırın.

```sh
git clone https://github.com/selimtan/magicbox_vuduo.git "$HOME/magicbox-source"
cd "$HOME/magicbox-source"
LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 \
  MAGICBOX_BUILD_TARGET=magicbox-image MAGICBOX_BUILD_JOBS=4 \
  bash scripts/vm-setup-build.sh
```

Bağımlılıklar ve `en_US.UTF-8` yerel ayarı önceden hazırsa `MAGICBOX_DEPS_READY=1` eklenebilir. Yardımcı betik resmî OpenPLi deposunu `$HOME/openpli-oe-core` altında hazırlar, BSP'leri sabit sürümlerde alır ve `MACHINE=vuduo` ile `magicbox-image` hedefini derler. Daha küçük makinelerde `MAGICBOX_BUILD_JOBS=2` kullanılabilir.

Çıktı: `$HOME/openpli-oe-core/build/tmp/deploy/images/vuduo/magicbox-2.0.0-vuduo_usb.zip`.

OpenPLi derleme metadata'sını bu depo içinde incelemek için isteğe bağlı olarak:

```sh
git submodule update --init openpli-oe-core
```

Derleme yardımcısı kendi OpenPLi checkout'unu hazırladığından bu son komut imaj üretimi için zorunlu değildir. Diğer paketlerin kaynakları sabit upstream tariflerinden derleme sırasında alınır; bu depo bütün Linux dağıtım kaynaklarının tek bir vendored kopyası değildir.

## R9 doğrulaması

R9, yerel bilgisayardaki Linux ortamında derlendi; 6.808 görev başarılı oldu. Değişen 48 Enigma2 kaynak dosyası, 126 görsel dosyası, MIPS32/o32 hard float ikilileri ve imajın tam 589 paketi kontrol edildi. ZIP'in UBI/UBIFS ve çekirdek biçimi, dil sınırı ve bilinen kişisel IPTV bilgilerinin yokluğu doğrulandı.

Bu Git deposu kaynak kodunu içerir; flashlanabilir ZIP, IPK deposu, sanal makine diskleri veya cihaz yedekleri içermez. R9 ZIP'inin bu kayıt hazırlanırken alıcıda açılış testi yapılmamıştır. Bütün ekranların 500 ms hedefini sağladığı veya fiziksel TKGS yayınının uçtan uca doğrulandığı iddia edilmez.

## Özel veriler ve lisanslar

Kişisel IPTV sunucusu/kullanıcı adı/parola, favoriler, NAS bağlantısı, SSH anahtarları ve sunucu yönetim bilgileri bu depoya dahil değildir. Kullanıcının hesabı cihazda girilir ve cihazda saklanır. Genel güncelleme adresi ve kamuya açık güven sertifikası imajın gerekli derleme girdileridir; kendi sunucunuzla kullanacaksanız bunları katmanda değiştirin.

Her upstream bileşenin lisansı ve telif bildirimleri korunmuştur; ayrıntılar için [LICENSE.md](LICENSE.md) dosyasına bakın.
