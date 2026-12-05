# KENE Vocal Riser – Teknik Denetim Raporu

Tarih: 2026-12-05 · Denetlenen: ilk teslim edilen `KeneVocalRiser.zip` · Sonuç: bu pakette düzeltilmiş sürüm

## 0. Yöntem ve DÜZELTME

Önceki mesajımda "bu ortamda ağ yok, derleyemiyorum" demiştim. **Bu yanlıştı**: ortamda GitHub erişimi vardı.
Bu yüzden denetim bu kez gerçek derleme ve gerçek çalıştırmayla yapıldı:

* JUCE 8.0.4 + GCC 13 (Ubuntu 24.04, Linux x86-64) ile VST3, Standalone ve test programı derlendi.
* `Tests/KeneTests.cpp`: 96 kontrollü başsız test düzeneği (aşağıda).
* pluginval (strictness 5 ve 10, GUI testleri hariç) ve ThreadSanitizer çalıştırıldı.

**Yapılmayanlar / doğrulanamayanlar için bkz. bölüm 5. Windows, MSVC ve FL Studio üzerinde HİÇBİR şey denenmedi.**

## 1. Bulunan hatalar (kanıtlı)

Kanıt = `Tests/logs/1_ORIGINAL_kod_test_ciktisi.txt` (orijinal kod) ve `2_DUZELTILMIS...` (düzeltilmiş kod).

| # | Önem | Hata | Kanıt (orijinal kod) | Durum |
|---|------|------|----------------------|-------|
| 1 | Yüksek | **SPACE yakalaması tuştan SONRAKİ bir blok sesi de içeriyordu** (capture, giriş yazıldıktan sonra kopyalanıyordu). 512 örnek @48 kHz'de +10,7 ms; 3 örnekleme hızı/blok boyutunda ölçüldü. | `newest captured sample … diff +512` | Düzeltildi: kopya, bloğun girişi yazılmadan ÖNCE alınıyor. Ölçülen fark artık `+0` örnek. |
| 2 | Yüksek | **Tempo otomasyonunda render fırtınası**: 1 sn'de 25 küçük tempo değişimi → 19 yeniden render (her biri 4 bar'da ~150 ms CPU). Knob sürüklerken de aynı. | `caused 19 re-renders` | Düzeltildi: ayar 120 ms sabit kalınca tek render; <0,5 BPM değişim yok sayılır. Şimdi 1–2 render. |
| 3 | Yüksek | **Host'tan NaN / 0 BPM gelirse sonsuz yeniden render** (`NaN != NaN` her tikte "değişti" sayılıyordu). | FAIL: NaN tempo | Düzeltildi: 20–999 dışı / sonlu olmayan tempo yok sayılıyor. |
| 4 | Yüksek | **Playback sırasında Swell/Space/seçim değişince çalan sesin içine yeni riser "kaynak" yapılıyordu** (aynı konumdan, farklı içerik = sert kesik/tık). Sapma 0,89 (tam ölçek). | `worst deviation … 8.910e-01` | Düzeltildi: yeni riser beklemeye alınır, çalma bitince/boştayken devreye girer. Sapma `0`. |
| 5 | Yüksek | **Yazı tipi yedeksiz**: "Bahnschrift" yoksa JUCE tip yüzü bulunamıyor → debug'da assertion, çizimde **segmentation fault** (bu ortamda yeniden üretildi). Windows'ta JUCE'un sistem yedeği büyük olasılıkla devreye girer ama doğrulanmadı. | `Assertion juce_Font.cpp:123` + exit 139 | Düzeltildi: yüklü yazı tipleri taranır, yoksa sistem varsayılanı kullanılır. |
| 6 | Orta | **Buton metni kesiliyordu** ("ON PLAY"→"ON", "OPTIONS"→"OPTIO") – sabit font boyutu, genişlikten bağımsız. | Ekran görüntüsü | Düzeltildi: metin boşluğa sığacak şekilde ölçeklenir. |
| 7 | Orta | **"Capture Trigger" parametresi anlık değildi**: 1'de takılı kalıyordu; FL'de bağlanan tuşa 2. basış yakalama yapmıyordu. | `trigger parameter value after capture = 1` | Düzeltildi: ses iş parçacığı kenarı görünce mesaj iş parçacığı parametreyi 0'a çeker. |
| 8 | Orta | **Tuş tekrarı**: SPACE basılı tutulunca (OS auto-repeat) her ~30 ms'de yeniden yakalama. | FAIL key-repeat | Düzeltildi: arayüzden gelen isteklerde 250 ms koruma. |
| 9 | Orta | **Çalışmayan görünen butonlar**: riser yokken PLAY/DRAG, REC kapalıyken CAPTURE aktif görünüyor, tıklayınca sessizce hiçbir şey olmuyordu. | FAIL disabled | Düzeltildi: soluk + devre dışı, tooltip nedeni söylüyor ("önce SPACE/CAPTURE"). |
| 10 | Düşük | Derleyici uyarıları: gizlenen `processBlock(double)` aşırı yüklemesi, float `==`, `text`/`flags` gölgelemesi, eksik `switch` durumları. | derleme çıktısı | Düzeltildi; proje kaynaklarında uyarı kalmadı. |
| 11 | Düşük | Render iş parçacığında denormal koruması yoktu. | kod incelemesi | `ScopedNoDenormals` eklendi. (Etkisi ölçülmedi.) |

### Bulunan ama "hata" OLMAYANLAR (test hatalarım)
Denetim sırasında 4 başarısızlık benim testimin hatasıydı (JUCE `triggerClick()`/`setValue()` asenkron; stereo işaret hatası; 120 ms debounce beklemeyen test; TSan altında anlamsız zamanlama sınırları). Bunlar düzeltildi ve ürün hatası olarak SAYILMADI.

## 2. İstenen başlıklara göre sonuçlar

1. **Kaynak inceleme / C++ ve JUCE hataları:** Orijinal kod Linux'ta hatasız derlendi; yukarıdaki 10–11 numaralı uyarılar ve 5 numaralı çökme bulundu.
2. **CMakeLists.txt:** CMake 4.5 + JUCE 8.0.4 ile yapılandırma ve VST3/Standalone derlemesi başarılı; `moduleinfo.json` üretildi. Windows için uyarı: Release'teki LTO bağlama yavaştır (ilk build dakikalar sürebilir). Eklenen: `-DKENE_BUILD_TESTS=ON`.
3. **SPACE yakalama:** 4 s dairesel buffer; sarma noktasında boşluk/tekrar yok (60 000 örnek karşılaştırıldı); sol/sağ hizalı; ses iş parçacığında bellek ayırma/serbest bırakma **0**; hata #1 ve #8 düzeltildi.
4. **Reverse / Swell / Space:** Space %0'da çıkış, kaynağın tersi × `t^1.6` ile bağıl hata 1e-7; 5 Swell uzunluğunun hepsi doğru; Space %70'te vokalden önce reverse-reverb yükselişi ölçüldü; NaN yok; normalize −1 dBFS.
5. **Kesilme/takılma/CPU:** 512@48 kHz'de boştaki `processBlock` ≈ 0,2 µs, 4 s'lik yakalama kopyası bloğu ≈ 0,15–0,19 ms (blok bütçesinin %1,8'i), riser çalarken ≈ 2 µs. 3 sn'lik stres testinde (yakalama/parametre/oynatma/export kasırgası) ses iş parçacığında 0 ayırma, çıkış hep sonlu. Render (4 bar, Space %100) ≈ 150 ms, ayrı iş parçacığında.
6. **WAV export / preview:** 24 bit, 2 kanal, doğru örnekleme hızı, uzunluk eşit, gidiş-dönüş hatası 1,2e-7 (= 24 bit LSB); üzerine yazma eklemiyor; preview çıkışı (dry + riser) örnek-örnek özdeş.
7. **Butonlar:** REC, MANUAL, ON PLAY, CAPTURE, PLAY, knob'lar ve OPTIONS menüsünün seçim presetleri ve normalize işlemleri test edildi (menünün "Capture now" maddesi ayrıca denenmedi). **Test edilemeyenler:** DRAG ile gerçek sürükle-bırak, "Export WAV…" dosya penceresi, fare ile seçim kutusunu sürükleme (fare olayı simülasyonu kurulmadı).
8. **Derlemeyi engelleyen hata:** Linux/GCC'de yok. **MSVC'de derlenip derlenmediği bilinmiyor.**

## 3. Düzeltilmiş dosyalar
`Source/PluginProcessor.h/.cpp`, `Source/KeneUI.h`, `Source/PluginEditor.h/.cpp`, `Source/RiserDisplay.cpp`, `CMakeLists.txt` (test seçeneği) değişti. `Source/RiserEngine.*`, `Parameters.h`, `Common.h`, `RiserDisplay.h` aynı. Tasarım değişmedi.

## 4. Doğrulama sonuçları (Linux/GCC)

| Doğrulama | Orijinal | Düzeltilmiş |
|---|---|---|
| Derleme (VST3, Standalone, Release) | geçti | geçti |
| 96 kontrollü test düzeneği | 9 başarısız + çökme (exit 139) | **96/96 geçti** (Debug ve Release) |
| pluginval (GUI testleri hariç) | SUCCESS (seviye 5) | SUCCESS (seviye 5 ve 10) |
| ThreadSanitizer | – | **0 veri yarışı uyarısı** (3 zamanlama kontrolü TSan yavaşlığı yüzünden anlamsız, ürün hatası değil) |

pluginval orijinaldeki hataların HİÇBİRİNİ yakalamadı; bu yüzden özel testler gerekliydi.

## 5. HÂLÂ DOĞRULANMAMIŞ / BİLİNEN SINIRLAR

**Hiç denenmedi:** MSVC ile derleme · Windows'ta çalışma · FL Studio 24'te yükleme, tarama, ses · SPACE tuşunun FL'de eklentiye ulaşması (ulaşmazsa CAPTURE düğmesi veya "Capture Trigger" kullanılır) · FL Smart disable etkisi · ON PLAY'in FL taşıma durumunu doğru okuması · DRAG ile gerçek dosya sürükleme (Windows DoDragDrop) · "Bahnschrift" ile görünüm · gerçek ses kartı/gecikme · uzun süreli kararlılık · mono bus · proje kaydet/yükle (FL içinde).

**Bilinen tasarım sınırları (hata değil, düzeltilmedi):**
* Space %0 + uzun Swell: riserın başı sessizdir (vokalin öncesi doldurulacak reverb yok).
* Yakalama, tuş → mesaj iş parçacığı → ses iş parçacığı gecikmesi kadar (birkaç ms + ≤1 blok) "geç" olabilir; sıfır gecikme mümkün değil.
* Riser −1 dBFS'e normalize edilir ve dry sesin ÜSTÜNE eklenir; toplam 0 dBFS'i aşabilir.
* `getTailLengthSeconds()` = 0: giriş sessizken bazı host'lar eklentiyi uyutabilir.
* Yakalanan ses ve riser proje dosyasına kaydedilmez (parametreler kaydedilir).
* İşlemci `Timer`'ı kurucuda başlatılır; kurucunun ana (mesaj) iş parçacığında çağrıldığı varsayılır.
* JUCE lisansı: ücretsiz/kişisel sürümde açılış ekranı görünebilir; ticari dağıtım için JUCE lisansını kontrol et.
