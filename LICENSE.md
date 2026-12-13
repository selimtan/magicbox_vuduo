# Lisanslar ve kaynak kökeni

Bu depo birden fazla upstream bileşenin kaynak snapshotlarını ve Magic Box imaj katmanını içerir. Tek bir yeni lisans, upstream dosyalarının kendi lisanslarının yerine geçmez.

- Enigma2: `enigma2/LICENSE` ve dosya başlıkları.
- Enhanced Movie Center: `EnhancedMovieCenter/LICENSE` ve dosya başlıkları.
- ServiceMP3: `servicemp3/COPYING` ve dosya başlıkları.
- Final Burn Alpha CPS1/CPS2/NeoGeo: `games/licenses/` içindeki özgün lisans metinleri, `games/upstream.json` ve çekirdek yamalarındaki telif bildirimleri.
- C68K/CZ80 uyarlamaları: ilgili `games/cores/*-optimized.patch` dosyalarında korunan özgün telif bildirimleri; ek kaynak revizyonu `games/NATIVE_VSYNC.md` içinde belirtilmiştir.
- Final Burn Alpha CPS1/CPS2/NeoGeo: `games/licenses/` altındaki sabit upstream revizyonlarının lisans metinleri; C68K/CZ80 uyarlamalarının telif bildirimleri ilgili yamalarda korunur.
- OpenPLi/OpenEmbedded: sabitlenmiş upstream depo ve paket tariflerindeki lisans bildirimleri.
- Yazı tipi: `meta-magicbox/recipes-openpli/enigma2/files/magicbox/assets/OFL.txt`.
- Magic Box değişiklikleri: karşılık gelen kaynak bileşenlerinin dosya başlıkları/lisansları ve katman tariflerindeki `LICENSE` / `LIC_FILES_CHKSUM` alanları.

Upstream commit'leri ve yama özetleri `SOURCE_PROVENANCE.json` ile `source-manifest.json` içinde kayıtlıdır. Kaynak dağıtırken ilgili lisansları ve telif bildirimlerini koruyun.
