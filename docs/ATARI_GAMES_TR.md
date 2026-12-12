# Atari Arcade — Tetris

Games → Atari Arcade → Tetris (set 1), Atari Games'in 1988 arcade sürümüdür.
Yerleşik C++ çalıştırıcısı `/usr/lib/magicbox/games/magicbox-game-atari`,
oyun dosyasını HDD'deki `games/roms/atari/atetris.zip` yolundan açar.
ROM genel imaja veya kaynak deposuna eklenmez. Motor imaj tarifine dahildir;
RetroArch veya Python başlatıcısı kullanılmaz.

F310'un mevcut eşlemesi kullanılır: kısa Back / kumandada 0 jeton,
Start / OK başlangıç, A / kumandada 4 döndürme, yönler hareket ve aşağı indirme.
Atari kartındaki döndürme tuşuyla başlatmaya ek olarak standart Start da
aynı kart girişine bağlanır. Start sonrası zorluk A ile onaylanır; oyunun
özgün How to Play animasyonu tamamlanınca oyun alanı gelir. Genel Gamepad
Settings ekranı diğer kumandalar
ve yeniden eşleme için korunur.

Çekirdek, diğer arcade gruplarının sabit FBA sürümünden ayrı derlenir.
Yalnız Tetris sürücü ailesi ve gereken 6502, Slapstic, çizim ve ses bileşenleri
bağlanır. Altı katalog kaydı bulunur; cihaz kabulü `atetris` ana seti içindir.
Eski FBA'da eksik olan özgün kartın iki POKEY ses çipi eklenmiştir. Ses,
CPU dilimleri arasına dağıtılır; IRQ, VBlank ve çevrim artığı güncel sürücü
akışına uyarlanır. Harici hiscore.dat işlemci taraması kullanılmaz;
kartın NVRAM saklaması korunur.

Kaynaklar:

- [libretro/fbalpha2012, sabit 0ce3153](https://github.com/libretro/fbalpha2012/tree/0ce31536bef3162fe7e69ff5f555334ec4913cef): temel sürücü, CPU, koruma ve libretro portu.
- [FBNeo POKEY, sabit bec4e25](https://github.com/finalburnneo/FBNeo/blob/bec4e253945b1196c943707a12bc73e561f35b73/src/burn/snd/pokey.cpp): POKEY uygulaması ve başlığı; özgün MAME telifleri korunur.
- [FBNeo Atari Tetris sürücüsü](https://github.com/finalburnneo/FBNeo/blob/bec4e253945b1196c943707a12bc73e561f35b73/src/burn/drv/pre90s/d_atetris.cpp): ses bağlantısı, Start ve kart zamanlaması için başvuru.

Uyarlama `games/cores/atari-optimized.patch` içinde, yerel derleme listesi
`games/atari/Makefile` içindedir. Tarif iki özgün lisans metnini imaja
`/usr/share/licenses/magicbox-fba-atari/` altında kurar. Kaynak ve yama
hash'leri paket toplama sırasında gerçek derleme girdileriyle karşılaştırılır.


18 Kasım 08:53 gerçek Vu+ Duo testi: 60 saniyede 3600 donanım onaylı kare,
59.997 FPS ortalama, en düşük bir saniyede 59.694 FPS.
Açılış ve ölçüm toplam ALSA underrun sıfır, ses hatası sıfır; ses verisi sıfır
değildir. VSync açık, kare atlama ve hazır kare ezme kapalıdır. Kısa
duraklatmada üretilen, gönderilen ve gösterilen kare sayaçları eşitlenmiş;
gerçek seçilen OSD yüzeyi alınmış ve oyun tekrar sürdürülmüştür.
F310 (046d:c21d) algılandı; otomatik native tuş girdileriyle oynandı,
fiziksel gamepad tuşlarına basıldığı iddia edilmez. TV ses45/açık korundu.
Bu sonuç tek oyun setinin sınırlı oynanış penceresidir.

Çalıştırıcı 448036 bayt, HDD'deki oyun ZIP'i 53444 bayttır.
Enigma25, Games dispatcher magicbox9 ve Atari magicbox1 cihazda kuruldu.
Tam R10 imajı oluşturulmadı ve flash yapılmadı; kalan imaj işi yaklaşık %60.

Normal çıkıştan sonra Tetris yeniden açılıp oynandı. Games kökündeki sekiz
satır ve F310 Gamepad Settings ekranı doğrulandı. SF2 ayrıca 10 saniye
59.679 FPS ve toplam sıfır underrun verdi. Mevcut diğer motor/aygıt
dosyaları değiştirilmedi; 15 güncel dağıtım girdisi hash ile doğrulandı.

Son kabul ölçümü, How to Play yönergeleri bittikten sonraki gerçek oyun
alanında başlatıldı. İlk yönergeleri de içeren deneme, son FPS sonucu olarak
kullanılmadı. Jetonun kredi eklediği ve Start ile zorluk seçimine geçildiği
gerçek cihaz görüntüleriyle ayrıca doğrulandı.
