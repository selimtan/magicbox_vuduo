# Magic Box OS · Vu+ Duo

Magic Box OS, **orijinal Vu+ Duo (Broadcom BCM7335)** için OpenPLi 9.2 tabanlı bir sistem. **Games** menüsünden arcade oyunlarını, SNES ve Mega Drive kartuşlarını, Amiga ve Commodore 64 oyunlarını kumanda veya USB oyun koluyla açabilirsiniz. Oyunları Python yorumlayıcısını başlatmadan yerleşik C++ arayüz ve MIPS32 çalıştırıcıları açar.

## Cihazda kurulu sistemler

Tablo, geliştirmede kullanılan fiziksel Vu+ Duo'nun HDD'sindeki oyun kütüphanesini gösteriyor. Kendi kurulumunuzda oyunları HDD veya USB üzerinden ekleyebilirsiniz.

| Games menüsü | ROM klasörü | Kurulu içerik |
| --- | --- | --- |
| CPS1 | `cps1` | 34 oyun. Street Fighter II, Final Fight ve Cadillacs & Dinosaurs. |
| CPS2 | `cps2` | 40 oyun. Street Fighter Alpha, Giga Wing ve 19XX. |
| CPS3 | `cps3` | 6 oyun. Street Fighter III serisi, JoJo oyunları ve Red Earth. |
| NeoGeo | `neogeo` | 141 oyun ve 240p Test Suite. Metal Slug ve The King of Fighters serileri. |
| Sega Arcade | `sega` | Shadow Dancer. |
| Atari Arcade | `atari` | Atari Games Tetris. |
| Arcade Classics | `arcade` | Pac-Man, Wizard of Wor, Michael Jackson’s Moonwalker ve Teenage Mutant Ninja Turtles (1989). |
| SNES | `snes` | 1.246 kartuş. PAL ve NTSC oyunları. |
| Mega Drive | `megadrive` | 901 kartuş ve 240p Test Suite. PAL ve NTSC oyunları. |
| Amiga | `amiga` | Silkworm ve Giana Sisters için A500/OCS (ADF). Ayrıca 1.587 Amiga ve 94 CD32 WHDLoad arşivi (LHA). |
| Commodore 64 | `c64` | River Raid. D64 ve T64 desteği. |
| OpenBOR | `openbor` | 164 PAK. Oyunlar kendi OpenBOR motorunda çalışır. |

**Games → Recompile**, Street Fighter II ve Giga Wing için ROM'lardaki 68000 ve Z80 kodundan statik olarak üretilen deneysel MIPS32 çalıştırıcıları açar. İki oyunun standart sürümleri CPS1 ve CPS2 menülerinde de bulunur. Recompile girişleri standart 55 FPS ölçüm kapsamının dışında tutulur. [Recompile derleme notları](games/recompile/README.md)

## Görüntü, ses ve kontroller

- **HDMI ve SCART.** HDMI'da 720p60 çıkış, isteğe bağlı Scanlines filtresi ve oyuna özel yan çerçeveler (bezel) var. Dikey 1941, 19XX ve Dimahoo kendi görüntü oranlarında gösterilir. **Games → Settings → Oyunlarda 240p (SCART)** ayarı, tüplü TV'de PAL oyunlar için 240p50, NTSC ve arcade oyunları için 240p60 seçer. Çıkışta önceki görüntü modu geri yüklenir.
- **Donanım VSync.** Broadcom NEXUS, ekrana seçtiği yüzeyi onaylar. Kuyruk dolduğunda motor bekler. Kare atlama ve hazır kare ezme kapalıdır. Ses ALSA üzerinden çıkar. [Sunum ve ses notları](games/NATIVE_VSYNC.md)
- **Ekran göstergeleri.** FPS sayacı, donanımın onayladığı kareleri sayar. Giriş gecikmesi göstergesi, kumanda veya oyun kolu girdisinden ilgili karenin donanım onayına kadar geçen süreyi ölçer.
- **Oyun kolu ve kumanda.** USB evdev üzerinden iki oyuncu girişi ve cihaz modeline göre tuş eşleme var. Eşleme **Games → Settings → Gamepad Options** üzerinden yapılır. Kumandada OK oyunu açar, Pause duraklatır ve Exit oyun listesine döner.
- **Kütüphane önizlemeleri.** Games listesi aynı adlı MP4 dosyasını oynatır. Amiga'da video bulunmadığında PNG ekran görüntüsü gösterilebilir. SNES ve Mega Drive kütüphanelerindeki video önizlemeleri ve oyun çerçeveleri cihazda denendi.

## Emülasyon çalışmaları ve cihaz ölçümleri

CPS ve Neo Geo motorları Final Burn Alpha tabanlı. SNES'te Snes9x, Mega Drive'da PicoDrive, C64'te Frodo ve genel WHDLoad/CD32 yolunda PUAE kullanılıyor.

BCM7335 üzerinde daha fazla işin bir kare süresine sığması için CPS motorlarında çizim, Neo Geo'da sprite belleği ve çizim sırası elden geçirildi. Teenage Mutant Ninja Turtles'ta Z80 ve ses sentezi ikinci çekirdeğe taşındı. C64'te VIC'in renk indeksleri doğrudan donanım paletine veriliyor. Bazı SNES ve Mega Drive kartuşları için oyuna özel çekirdek ve zamanlama profilleri de var.

| Gerçek Vu+ Duo örneği | Süre | Ortalama FPS | Kayan 1 saniye alt sınırı | ALSA tampon kesintisi |
| --- | ---: | ---: | ---: | ---: |
| Street Fighter II (CPS1) | 30 sn | 59,63 | 58 | 0 |
| Street Fighter Alpha (CPS2) | 30 sn | 59,67 | 58 | 0 |
| Metal Slug (NeoGeo) | 45 sn | 59,26 | 58 | 0 |
| Teenage Mutant Ninja Turtles (Arcade Classics, kurulum sonrası) | 101 sn | 59,77 | 57 | 0 |
| Batman Returns (Amiga, oyuna özel çalıştırıcı) | 66 sn | 50,01 | 49 | 0 |
| River Raid (C64, SCART 240p50, kurulum sonrası) | 74 sn | 50,00 | 49 | 0 |

VSync bu ölçümlerde açıktı. Kare atlama ve ezme kapalıydı. ALSA sayacı açılıştan ölçüm sonuna kadar izlendi. River Raid ölçümünde 3.715 PAL yenilemesinin her birine bir kare düştü. Standart arcade hedefi, oynanışta bir saniyelik pencerelerde en az 55 FPS ve açılış dahil sıfır ALSA kesintisi. Tablodaki sonuçlar Kasım ve Aralık 2026'da ölçülen sahnelere ve motor sürümlerine ait.

CPS3, Moonwalker'ın arcade sürümü ve genel Amiga WHDLoad/CD32 yolu ölçülen örneklerde hedef hızın altında kaldı. SNES, Mega Drive ve OpenBOR'da performans oyuna göre değişiyor.

[Games cihaz ölçümleri](docs/GAMES_20261118_TR.md) · [CPS2](docs/CPS2_20261118_TR.md) · [Atari Arcade](docs/ATARI_GAMES_TR.md) · [Amiga ve C64](docs/COMPUTER_GAMES_TR.md)

## Oyun dosyalarını yerleştirme

HDD'de `/media/hdd/games/roms/<sistem>`, USB'de `/media/usb/games/roms/<sistem>` düzenini kullanın. `<sistem>` yerine tablodaki klasör adını yazın. Ek arama yolları cihazdaki `/etc/enigma2/magicbox-games/paths.json` dosyasının `roots` dizisine eklenebilir.

Arcade ROM'larını ZIP olarak bırakın. Dosya adı ve içindeki ROM parçaları motorun desteklediği sürümle eşleşmeli. Neo Geo BIOS arşivini oyunların yanına koyun. Amiga için ADF veya WHDLoad LHA, C64 için D64 veya T64, SNES için SFC veya SMC, Mega Drive için MD veya BIN ve OpenBOR için PAK kullanabilirsiniz. Amiga firmware düzeni [Amiga ve C64 notlarında](docs/COMPUTER_GAMES_TR.md) açıklanır.

Önizlemeler için aynı adlı MP4'ü oyun kökündeki `videos/<sistem>` dizinine, Amiga ekran görüntüsünü `snaps/amiga` dizinine koyun. HDMI yan çerçeveleri `/media/hdd/games/bezels/<sistem>` altında aynı adlı XRGB dosyasından yüklenir. Kayıt veya zaman kaydırma sürerken Games oyun başlatmaz.

## TV, IPTV ve Medya

Magic Box OS'ta uydu kanal listeleri, Türksat TKGS istemcisi, kategori önbellekli Xtream IPTV, TV/IPTV favorileri, internet radyosu ve kaldığı yerden devam eden yerel medya oynatıcısı var. Nostalji TV ayrı Xtream hesabıyla açılır. Bu sekmede hareketli yayın görüntüsü fiziksel cihazda doğrulandı. Uygulama doğrudan `main/enigma.cpp` → `eMagicBoxApplication` yoluyla başlar. Arayüz Türkçe ve İngilizce gelir. [TV, IPTV ve Medya ekran görüntüleri](docs/screenshots/README.md)

## Kaynak düzeni

| Dizin veya dosya | İçerik |
| --- | --- |
| `games/` | Oyun çalıştırıcıları, motor yamaları ve BCM7335 görüntü sunum sürücüsü. Sabit arcade kaynakları `games/upstream.json` dosyasında. |
| `meta-magicbox/recipes-games/` | Çekirdek, katalog, çalıştırıcı ve görüntü paketlerinin BitBake tarifleri. |
| `enigma2/` | Yamaları uygulanmış Enigma2 kaynakları. Yerleşik arayüz `main/enigma.cpp`, `lib/gui/emagicbox*` ve `lib/magicbox/` içinde. |
| `EnhancedMovieCenter/` ve `servicemp3/` | Önceki EMC sürümünün kaynakları ve yamalanmış medya servisi. |
| `meta-magicbox/` | İmajın asıl derleme katmanı. Tarifler, yamalar, görseller ve fabrika ayarları. |
| `openpli-oe-core` | Resmî OpenPLi derleme deposuna sabitlenmiş Git alt modülü. |
| `scripts/` ve `tools/macos/` | Derleme, katalog üretimi ve doğrulama araçları. |
| `source-manifest.json` ve `SOURCE_PROVENANCE.json` | Kaynak revizyonları, yama kökenleri ve katman dosyalarının SHA256 özetleri. |

Derleme, sabit upstream kaynaklarına `meta-magicbox` yamalarını uygular. Okunabilir kaynak ağacında yapılan değişiklikleri ilgili katman yamasına ve kaynak manifestine de aktarın. Başka bir Vu+ veya Enigma2 cihazına uyarlamak için [emülatör taşıma notlarına](docs/EMULATOR_PORT_PROMPT_TR.txt) bakın.

## Derleme ve imaj durumu

R9, son tamamlanan tam imajdır. BitBake'te 6.808 görev ve imajdaki 589 paket doğrulandı. R9 ZIP'inin alıcıda açılış testi bekliyor. Yukarıdaki Games özellikleri R10 geliştirme dalından fiziksel cihaza ayrı ayrı kurulan paketlerle test edildi. R10 tam USB imajı henüz üretilmedi. [R9 doğrulama kaydı](releases/R9.json)

Desteklenen derleme ortamı Ubuntu 20.04 Linux'tur. Betiği normal kullanıcıyla çalıştırın. İlk hazırlık bağımlılıkları `sudo` ile kurar ve gerekirse 8 GiB swap hazırlar.

```sh
git clone --branch magicbox-native-cpp https://github.com/selimtan/magicbox_vuduo.git "$HOME/magicbox-source"
cd "$HOME/magicbox-source"
LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 \
  MAGICBOX_BUILD_TARGET=magicbox-image MAGICBOX_BUILD_JOBS=4 \
  bash scripts/vm-setup-build.sh
```

Bağımlılıklar ve `en_US.UTF-8` yerel ayarı hazırsa `MAGICBOX_DEPS_READY=1` ekleyebilirsiniz. Betik sabit OpenPLi ve BSP kaynaklarını hazırlayıp `MACHINE=vuduo` ile derler. Çıktı `$HOME/openpli-oe-core/build/tmp/deploy/images/vuduo/magicbox-2.0.0-vuduo_usb.zip` yoluna yazılır.

OpenPLi metadata'sını bu deponun içinde incelemek için alt modülü ayrıca alabilirsiniz.

```sh
git submodule update --init openpli-oe-core
```

## Özel veriler ve lisanslar

Bu Git deposu kaynak kodunu ve paket tariflerini içerir. Oyun ROM'ları, özel firmware girdileri, kişisel hesaplar, cihaz yedekleri ve flashlanabilir ZIP'ler ayrı saklanır. Upstream lisansları ve telif bildirimleri bileşenlerle birlikte korunur. [Lisanslar](LICENSE.md)
