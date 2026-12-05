# KENE Vocal Riser (VST3, JUCE 8, CMake)

Girişi sürekli dairesel bir buffer'a kaydeder; SPACE'e (veya ekrandaki CAPTURE düğmesine) basınca tuştan **önceki** sesi yakalar,
ters çevirir, reverse-reverb ve yükselen ses eğrisi (Swell) ekler; önizleme, sürükle-bırak ve 24 bit WAV export sunar.

> **Test durumu (dürüst özet):** Kod Linux/GCC'de derlendi ve 96 kontrollü testten, pluginval'den ve ThreadSanitizer'dan geçti.
> **Windows/MSVC ve FL Studio üzerinde HİÇBİR ŞEY denenmedi.** Ayrıntı: `AUDIT_REPORT.md`.

## Kontroller ne yapar
| Kontrol | Davranış |
|---|---|
| **SPACE** | Son 4,0 sn girişi yakalar. Riser kaynağı bunun içindeki *seçim*dir (varsayılan: son **0,60 sn**). Eklenti penceresi klavye odağındayken çalışır. Basılı tutma (tuş tekrarı) 250 ms korumayla yok sayılır. |
| **CAPTURE düğmesi** | SPACE ile aynı. FL klavyeyi engellerse yedek. REC kapalıyken devre dışı. |
| **Capture Trigger parametresi** | Gizli host parametresi. FL'de bir MIDI tuşuna/kontrolcüye bağlanabilir. Yükselen kenar = yakalama; sonra kendiliğinden 0'a döner. |
| **REC** | Açık: giriş sürekli buffer'a yazılır. Kapalı: kayıt durur, yakalama devre dışı. |
| **Seçim kutusu** | Sürükle = taşı, kenarlar = boyut, tıkla = ortala. Her değişiklik riser'ı yeniden üretir. |
| **SWELL** | Toplam riser uzunluğu: 1/4, 1/2, 1, 2, 4 bar (host BPM'ine senkron; host vermezse 120). |
| **SPACE** | %0–100 reverse-reverb. %0 = düz ters vokal. |
| **MANUAL / ON PLAY** | MANUAL: riser sadece PLAY / basılı tutarak çalar. ON PLAY: host taşıması başlayınca da çalar. |
| **PLAY** | Riser'ı eklenti çıkışından, dokunulmamış girişin üzerine çalar. Riser yokken devre dışı. |
| **Riser şeridi** | Basılı tut = dinle; dışarı sürükle = WAV bırak. |
| **DRAG** | Sürükle = gerçek dosya sürükleme; tıkla = Export WAV penceresi. Riser yokken devre dışı. |
| **OPTIONS** | Şimdi yakala, seçim uzunluğu (0,30/0,60/1/2/4 sn), normalize, Export WAV. |

Riser zinciri: seçim → Swell uzunluğunda bir buffer'ın başına yerleştirilir → tüm buffer'a reverb (kuyruk boş kısma düşer) →
tüm buffer ters çevrilir → `t^1.6` yükselen kazanç → 2 ms kenar yumuşatma → isteğe bağlı −1 dBFS normalize.
Render ayrı bir iş parçacığında yapılır; ses iş parçacığı sadece örnek kopyalar ve hazır riser'ı karıştırır.
Çalan bir riser'ın üzerine yeni render ASLA bindirilmez; çalma bitince yenisine geçilir.

## Windows 10/11 (x64) derleme kılavuzu

### 1. Araçlar (bir kez)
1. **Visual Studio 2022 Build Tools** (veya Community): https://visualstudio.microsoft.com/downloads/ → **Desktop development with C++** iş yükü (MSVC v143, Windows SDK, "C++ CMake tools").
2. **CMake ≥ 3.22** (üstteki seçenek kurduysa gerekmez): https://cmake.org/download/ → "Add to PATH".
3. **Git**: https://git-scm.com/download/win (CMake, JUCE'u indirmek için kullanır).

### 2. Derleme (PowerShell)
```powershell
cd C:\yol\KeneVocalRiser
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target KeneVocalRiser_VST3
```
İlk yapılandırma JUCE 8.0.4'ü indirir (birkaç dakika). Yerel JUCE kullanmak için: `-DFETCHCONTENT_SOURCE_DIR_JUCE=C:\JUCE`.
Release'te LTO bağlama yavaştır; ilk derleme uzun sürebilir.

Çıktı: `build\KeneVocalRiser_artefacts\Release\VST3\KENE Vocal Riser.vst3`

DAW'sız deneme için bağımsız uygulama:
```powershell
cmake --build build --config Release --target KeneVocalRiser_Standalone
```

### 3. Testleri çalıştırmak (isteğe bağlı)
```powershell
cmake -B build -DKENE_BUILD_TESTS=ON
cmake --build build --config Debug --target KeneTests
build\KeneTests_artefacts\Debug\KeneTests.exe
```
Son satır `==== 96 checks passed, 0 FAILED ====` olmalı. (Test programı Windows'ta ilk kez derleniyor olacak: derleme hatası çıkarsa bildir.)

### 4. VST3'ü kur
PowerShell'i **Yönetici olarak** aç:
```powershell
Copy-Item -Recurse -Force "build\KeneVocalRiser_artefacts\Release\VST3\KENE Vocal Riser.vst3" "C:\Program Files\Common Files\VST3\"
```

### 5. FL Studio 24
1. **Options → Manage plugins**; arama yollarında `C:\Program Files\Common Files\VST3` olduğundan emin ol.
2. **Find installed plugins** (Start scan). "KENE Vocal Riser" listede görünmeli ve kara listede olmamalı.
3. **Efekt** olarak yükle: Mixer → boş bir insert slotu → *Select plugin* → "KENE Vocal Riser" (vokalin kanalına).
4. Vokali çal, istediğin cümleden hemen sonra **CAPTURE**'a (veya SPACE'e) bas. Riser birkaç ms içinde alttaki şeritte görünür.
5. **PLAY** ile dinle; **ON PLAY** ile her taşıma başlangıcında otomatik çaldır.
6. DRAG düğmesi/şeridi ile Playlist'e sürükle veya OPTIONS → Export WAV.

FL notları (doğrulanmadı, kendi sisteminde kontrol et):
* FL, eklenti penceresi odaktayken bile SPACE'i taşıma için tutabilir → CAPTURE düğmesini veya **Capture Trigger** parametresini bir MIDI tuşuna bağlayarak kullan (wrapper → parametre listesi → sağ tık → *Link to controller*).
* FL'nin *Smart disable* özelliği giriş sessizken efekti uyutabilir; vokal çalmıyorken PLAY sessiz kalırsa o slot için kapat.
* Yakalanan ses ve riser proje dosyasına kaydedilmez; parametreler (seçim dahil) kaydedilir.

## Bilinen sınırlar
Space %0 + uzun Swell'de riserın başı sessizdir · yakalama birkaç ms (≤1 blok) gecikmeli olabilir · riser dry sesin üstüne eklendiği için toplam 0 dBFS'i aşabilir ·
`getTailLengthSeconds()=0` · JUCE lisansı (ücretsiz sürümde açılış ekranı) ticari dağıtım öncesi kontrol edilmelidir.

## Kendi bilgisayarında derlemek istemiyorsan: GitHub ile derletme (önerilen, program kurmadan)
`.github/workflows/build-windows.yml` dosyası GitHub'un ücretsiz Windows sunucusunda Microsoft derleyicisiyle (MSVC) VST3'ü derler ve indirilebilir zip yapar.
Bu yol henüz denenmedi (GitHub hesabına erişimim yok). Adımlar için sohbetteki anlatıma bak.
