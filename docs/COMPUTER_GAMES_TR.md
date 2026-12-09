# Amiga ve Commodore 64

Magic Box'un yerleşik C++ Games bölümünde Amiga ve Commodore 64 kategorileri
vardır. A500 ve C64 motorları imajın parçasıdır. WHDLoad çalıştırıcısı
bu kurulumda cihazın diskine yüklenmiştir. Cihaz üzerinde yapılan bileşen
kurulumu, yeni bir tam imajın doğrulamasından ayrı bir geliştirme adımıdır.

## Dosyalar ve başlangıç ekranı

Standart oyun kökünün `roms/amiga` altına ADF ve WHDLoad LHA dosyaları,
`roms/c64` altına D64 ve T64 dosyaları yerleştirilir. Varsayılan kök
`/media/hdd/games` dizinidir. Diğer kayıtlı oyun kökleri de kullanılır.
ADF dosyaları A500/OCS çalıştırıcısıyla açılır. LHA arşivleri Amiga AGA
ve CD32 yapılandırmalarını da tanıyan ayrı PUAE çalıştırıcısından açılır.
Silkworm'ün kullanıcıya ait WHDLoad içeriği önyüklenebilir ADF olarak kalır.

Amiga önizlemeleri `videos/amiga` dizinindeki aynı adlı MP4 dosyasından
oynar. Video bulunmayan oyunun `snaps/amiga` dizinindeki PNG'si gösterilir.
Oyun sırasında `bezels/amiga` dizinindeki aynı adlı XRGB yan çerçevesi
donanım sunumunda görünür.

Doğrulanmış ROM sürümleri için hazırlık profili BASIC, yükleyici ve trainer
adımlarını gizli olarak yürütür ve oyunun ilk giriş bekleyen ekranını
kaydeder. Sonraki açılışta bu başlangıç kaydı kullanılır; devam edilmiş bir
oynanış kaydı kullanılmaz. Silkworm profili kontrol seçme ekranını hedefler.
River Raid profili trainer seçeneklerini kapalı tutup ilk oyun ekranını
hedefler. Amiga çalıştırıcısı R3'te kumandanın OK tuşu ve gamepad'in Start
tuşu, profilin klavye işlevine ek olarak joystick ateş sinyalini de gönderir.
Böylece Silkworm'ün kontrol ekranından çıkılıp oyun başlatılabilir; önceki
sürümde yalnız klavye tuşu gönderildiği için oyun tanıtımda kalabiliyordu.
A ateş eder. River Raid'de Start F1'e karşılık
gelir ve oyunu başlatır; A ateş eder. Hazırlık, oyunun henüz tuş kabul
etmediği açılış bölümünü de tamamlar.

Profil bulunmayan oyunların ilk menüsünü görüntüden kendiliğinden tanıma
özelliği yoktur. Bu oyunlarda istenen ilk ekrana bir kez geldikten sonra
kumandadan **Duraklat → Sarı** ile başlangıç noktası kaydedilebilir. Yeniden
açılışta aynı kayıt mekanizması kullanılır. İşlem mevcut başlangıç noktasını
değiştirir; normal ilerleme kaydı değildir. Kaydetme başarısı yönetim
metriklerindeki `game_initial_saved` alanında izlenir (0: sonuç yok,
1: başarısız, 2: başarılı). Oyun/kütüphane diski yazılabilir olmalıdır.

Kayıtlar oyun kökünün `saves/initial` dizinindedir. Tam oyun dosyası, motor
ve gömülü firmware hash'leri veya başlangıç profilleri değişirse eski kayıt yeniden kullanılmaz.
Bilinen D64 hazırlık profili ilk programın hash'ini kullanır; ayrı yüksek
skor dosyasının değişmesi programı başka bir oyun sanmasına yol açmaz.
Hazırlık profilleri `games/computers/startpoints.tsv` içinde sürümlenir.

## Firmware ve lisanslar

ADF çalıştırıcısı için kullanıcının Batocera kütüphanesinden sağladığı Kickstart 1.3 ve 2.04,
`/usr/share/magicbox/games/bios/amiga` altında işletim sistemi kökünde
bulunur. Çalışırken BIOS için HDD/NAS aranmaz. İmaj tarifi özel derleme
girdilerinden bu dosyaları alır ve kesin hash'lerini denetler. ROM ve oyun
baytları kaynak deposuna veya genel güncelleme akışına dahil edilmez.
`magicbox-amiga-firmware` yalnız imaj üretim girdisidir.

WHDLoad çalıştırıcısı Kickstart dosyalarını HDD üzerindeki
`/media/hdd/games/bios/amiga-whdload` dizininden alır. İsteğe bağlı
`magicbox-amiga-whdload` tarifi, GPLv2 lisanslı libretro PUAE
`80a612b323d55d68fac818a5e147606585ea942a` revizyonunu derler.

Amiga: angree/sf2000-uae-amiga-emulator,
`49c7d1bf88fb75ed13da598d835ebf90e3e4f116`, GPLv2+.
C64: libretro/frodo-libretro,
`891d20102a8894dd4fce73fb8bd2f623483fd05f`, GPLv2+.
Kesin indirme hash'leri `games/computers/upstream.json` dosyasındadır.
Kaynak yamaları ve lisans metinleri aynı dizindedir.

Amiga R2 motoru doğrudan `magicbox-game-amiga` C++ çalıştırıcısına bağlanır.
`libmagicbox-amiga.a` yalnız derleme girdisidir; imaja kurulmaz. C64 motoru
kendi yerleşik çalıştırıcısı üzerinden yüklenir. Amiga başlangıç kayıtları
çalışan dosyanın hash'ine bağlanır; eski motor kaydı yeni kodla karıştırılmaz.

MIPS çalıştırıcısı `-mno-shared -fno-pic -fno-PIE -mplt` ile derlenir.
GCC'nin bu MIPS modu, yerel sembollere daha kısa erişim ve doğrudan çağrı
üretebilir. [GCC MIPS seçenekleri](https://gcc.gnu.org/onlinedocs/gcc-10.3.0/gcc/MIPS-Options.html)
bu modun ABI kapsamını açıklar. Gerçek cihaz kazancı ayrıca ölçülür.

CPU'nun profil tabanlı optimizasyon girdisi `amiga-famec.gcda`, açıklaması
`amiga-pgo.json` dosyasındadır. Profil yalnız derleme sırasında kullanılır;
oyun/firmware baytları veya çalışma sırasında profil toplayan kod içermez.
GCC 10.3.0 ve eşleşen CPU kaynakları gerekir. Tarif, bulunamayan veya
uyuşmayan profili derleme hatası sayar. Kaynak ya da derleyici değişince
eğitim yenilenmelidir.

FAME/C için dallanma düzenini olumsuz etkileyen dört GCC dönüşümü kapatıldı;
bu seçenekler diğer motor dosyalarına yayılmadı. Ses işleyicisindeki büyük
kod açılımı kaldırıldı. Çizicide kullanılmayan eski satır/palet
karşılaştırmaları kaldırıldı ve chip RAM adres çevirisi aynı sınır denetimi
korunarak satır içine alındı. Bütün satırlar ve kareler çizilmeye devam eder.
500 deterministik oynanış karesinde referans ve optimize motorun tam RGB565
görüntü ve PCM hash'leri birebir eşleşti. Bu karşılaştırma gerçek cihazdaki
FPS ve ALSA ölçümünden ayrı bir doğruluk kontrolüdür.

## Zamanlama ve doğrulama

Kare atlama ve hazır kare ezme kapalıdır. Native NEXUS FIFO yolu donanımın
seçilen yüzey onayını bekler. ADF çalıştırıcısı tüm kareleri çizer ve FAME/C
kullanır. CPU hızını düşürme veya scanline atlama uygulanmaz. C64 Frodo PC PAL 50 Hz,
SID 44,1 kHz kullanır. Örnek başına ses callback'leri bir emüle karede
toplanarak ALSA'ya tek parti halinde aktarılır. Ses 48 kHz'e sürekli fazlı
sabit noktalı interpolasyonla çevrilir.

ADF çalıştırıcısı sesi 22,05 kHz'de sentezler. Motor gerçek zamanda 50 kareyi
tamamlayamadığında ses dönüşüm oranı işlem temposu ve tampon doluluğuna
uyarlanır. Böylece ses ve oyun aynı tempoda kalır; düşük FPS sırasında sesin
temposu ve perdesi de düşer. Bu mekanizma kare atlamaz ve FPS artışı sayılmaz.
C64'ün sabit ses saati bu uyarlamadan etkilenmez.

C64 snapshot düzeltmeleri: RFILE yazımının öğe sayısını döndürmesi,
unserialize sırasında POSIX dosya yazımı, VIC bitmap işaretçisinin geri
kurulması ve gerçek VBlank sınırında kare bitirme. Disk yüklemesi ortasında
alınan eski Frodo snapshot'ları canlı IEC dosya konumunu içermez; başlangıç
noktası yüklemenin tamamlandığı ekranda alınmalıdır.

Host testleri, başsız MIPS snapshot testleri, normal Games cihaz testi ve
tam imaj açılış testi farklı kanıtlardır. FPS ve ses kabulü için normal
Games'te gerçek oynanış, ALSA teslimi, donanım sunum sayacı ve duraklatma
sonunda kuyruk eşitliği birlikte ölçülmelidir. TV'nin sessiz tutulması ses
sentezinin kapatıldığı anlamına gelmez.

17 Kasım 2026'da orijinal Duo/BCM7335 üzerinde kesin yerel paket çıktısıyla
Amiga R2 ve bilgisayar çalıştırıcısı R2 ile iki oyunun 30'ar saniyelik
sesli oynanışı ölçüldü. TV sessizdi. Tuşlar cihazdaki C++ test aracıyla
gönderildi; ölçüm sırasında her tuş için FTP bağlantısı açılmadı:

| Oyun | Ortalama donanım sunumu | En düşük 1 saniye | ALSA underrun |
|---|---:|---:|---:|
| Amiga — Silkworm | 50,025 FPS | 47,799 FPS | 0 |
| C64 — River Raid | 49,995 FPS | 48,935 FPS | 0 |

Her iki testte VSync açık, kare atlama ve hazır kare ezme kapalıydı.
Duraklatıp kuyruk boşaltıldığında emüle edilen, çizilen, gönderilen ve
donanımca onaylanan kare sayıları eşitti. Başlangıç ekranı ve kayıtlı
başlangıç noktasından yeniden açılış ayrıca doğrulandı. Tuşlar sentetik
gönderildi; fiziksel F310 tuşlarına basılarak test yapılmadı.

Silkworm'ün önceki 40,46 FPS ortalaması 50,02 FPS'e çıktı; bu oyun için
PAL 50 FPS ortalama hedefi doğrulandı. Bir saniyelik kısa düşüşler devam
ediyor; sürekli 50 FPS alt sınırı doğrulanmış değildir. River Raid nominal
PAL 50 hızında çalıştı: 30,003 saniyede donanımca onaylanan 1.500 kare.
Bu sonuçlar diğer oyunların aynı performansı vereceğini kanıtlamaz.

Amiga'nın 60 saniyelik ek ölçümleri yaklaşık 50 FPS ortalama verdi; son
yakalamalar Continue ekranına geldiği için bunlar baştan sona aktif
oynanış kabulü olarak kullanılmadı. Tablodaki 30 saniyelik aralıklardan
sonra gerçek oynanış görüntüsü ayrıca doğrulandı. Kurulu 11 bileşenin
hash'i, özel ayarlar ve iç kökteki firmware doğrulandı. Eski kullanılmayan
Amiga paylaşımlı motoru yedeklenip kaldırıldı; statik motorla yeniden açılış
geçti. Nostalji yayın doğrulaması ve R10 tam imaj açılışı kapsam dışındadır.


18 Kasım güncellemesi: Giana Sisters eklendi; ilk resimden seçim ve ateş
yoluyla gerçek oynanış, başlangıç kaydından yeniden açılış ve sıfır toplam
ALSA underrun doğrulandı. Güncel tablo ve kapsam GAMES_20261118_TR.md
dosyasındadır. Bilgisayar çalıştırıcısı magicbox5, Amiga motoru magicbox2
ve C64 motoru magicbox1 kullanılır.
