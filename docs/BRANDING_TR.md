# Magic Box OS ürün kimliği

İşletim sisteminin kullanıcıya görünen adı **Magic Box OS**'tur. Başka bir
imajın adı veya logosu radyo/müzik ekranında, ekran koruyucuda, varsayılan
kanal simgesinde, görüntü sınırı testinde, cihaz bilgilerinde veya hata
ekranında kullanılmaz.

`enigma2/data/magicbox-radio.svg` radyo arka planının düzenlenebilir
kaynağıdır. `tools/macos/generate-branding.py` bu kaynağı BCM7335'in
`showSinglePic` yoluna uygun tek MPEG-2 I karesine dönüştürür. Aynı araç
varsayılan logo, picon, ekran koruyucu ve 720p/1080p sınır testi PNG'lerini
SVG kaynaklarından üretir; `meta-magicbox/conf/branding.json` dosyasına
onaylanan sekiz görselin SHA256 değerlerini yazar. Açılış resmi mevcut
Magic Box görselidir. Sınır testi beyaz dış kenarı, %5 ve %10 iç sınırları
ve 16:9 daireyi gerçek piksel boyutunda korur.

Ürün kimliği `magicbox-config`, `base-files`, `os-release` ve `enigma-info`
tariflerinde de açıkça tanımlıdır. C++ hata metni ve HTTP istemcisi Magic
Box OS kimliğini kullanır. Dağıtıma alınmayan eski Python kaynaklarındaki
görünen varsayılan skin/yardım metinleri de güncellenmiştir; bunlar native
C++ uygulamaya Python eklemez.

`meta-magicbox/lib/magicbox_branding.py` genel imajın rootfs aşamasında
zorunlu çalışır. Sistem kimliğini, tam görsel hash'lerini, eski skin/logo
kalıntılarını, XML ekran metinlerini, gerçek en/tr gettext kataloglarını
ve eski C++ hata/istemci dizelerini denetler. Tanınmayan radyo görseli veya
eski imaj kimliği imaj üretimini başarısız kılar. `scripts/test-branding.py`
gerçek kaynak/görsel/kataloglarla olumlu ve olumsuz fixture kontrollerini
çalıştırır. Bu denetim tek başına yeni bir tam imajın boot kanıtı değildir.

Kaynak kökeni, upstream Git adresleri, lisanslar, telif bildirimleri ve
çevirmen adları doğru tutulur. Bunlar ürünün işletim sistemi adı olarak
sunulmaz; toplu metin değişimiyle başka kişi veya projelerin katkıları
Magic Box'a aitmiş gibi gösterilmez.

17 Kasım cihaz doğrulaması: kaynak ağacında 603 raster görsel incelendi;
VU'da 545 görselin envanteri çıkarıldı. Enigma23 paketi kurulduktan sonra
sekiz onaylı görselin hash'i ve kullanıcıya görünen metinlerin denetimi
geçti. `RADYO 45'LİK` açıldığında yeni arka plan gerçek cihaz yakalamasında
doğrulandı. Menüye çıkış ve normal IPTV'nin değişen birleşik görüntüsü
geçti. Özel hesaplar, favoriler, NAS tercihi ve ses durumu korundu. Bu tur
radyo sesini yeniden doğrulama veya R10 tam imaj/flash kabulü değildir.

Derlemede `SRCREV_pn-enigma2` açıkça sabitlenir: upstream `reporefs.conf`
içindeki paket override'ı yalnız `SRCREV` yazıldığında etkili kalabiliyordu.
Toplama aracı artık uygulanan Magic Box commit'inin ebeveynini de sabit
upstream revizyonuyla karşılaştırır. Önceki çalışma kaynağındaki TLS
düzeltmesi (`38637ceb9e3ef4658a3bc2f6f0e6f34102a11b7b`) okunabilir
snapshot/native yamada korunur; eski Python ağacının kurulmasını gerektirmez.
