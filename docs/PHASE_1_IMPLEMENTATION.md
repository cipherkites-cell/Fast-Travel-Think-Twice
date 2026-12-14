# Faz 1 ve Faz 2 uygulama durumu

## Bu teslimatta bulunanlar

- CommonLibSSE-NG tabanlı C++20 SKSE eklenti hedefi ve vcpkg manifesti.
- SKSE yükleme girişi, hedef log adı, INI okuma ve oyun yükleme/yeni oyun mesajlarında geçici durum temizliği.
- `RE::FastTravelConfirmCallback::Run` vtable yakalaması; callback'e ait `MapMenu`, imleç koordinatları ve sayısal yanıt değeri loglanır. Original callback aynen bir kez çağrılır.
- Tekil istek kimliği üreten ve izin verilen durum geçişlerini sınırlayan bağımsız `TravelState` sınıfı.
- Oyun içi tanılama: SKSE Menu Framework sayfasında yakalanan callback sayısı ve son yanıt numarası.
- Ücret tanılaması: aynı sayfa son karar nedenini (ör. marker doğrulanmadı, onay açıldı, ücret alındı) ve son ücret teklifini gösterir.
- Faz 2 ücret prototipi: same-worldspace hedeflerde XY mesafesi kullanılır; 1.000 world unit başına ücret ve taban ücret MCM benzeri menüden ayarlanır. Yerel varsayılan 5 altın taban + her 1.000 birim için 1 altın.
- Vanilla onayının ardından ücret özeti ve ek onay gösterilir. İptal ücretsizdir; altın yetersizse seyahat iptal edilir; onayda ücret bir kere düşülür ve vanilla callback seyahati yürütür.
- Faz 3 risk önizlemesi: varsayılan taban %5, gece +%15, kalkışta yağmur/kar +%10 ve her 10.000 world unit başına +%1; sonuç yapılandırılabilir üst sınırda tutulur. Risk ayarları MCM ve INI üzerinden değiştirilebilir.

## Hook kanıtı ve sınırları

Yerel CommonLibSSE-NG 3.7.0 başlıkları `RE::FastTravelConfirmCallback` sınıfının `IMessageBoxCallback::Run(Message)` sanal metodunu, `MapMenu*`, imleç koordinatları ve ilgili vtable relocation tanımını veriyor. Bu nedenle hook, genel mesaj kutularına değil Fast Travel'a adlandırılmış callback'in `Run` slotuna (vtable slot 1) bağlanır; vanilla callback hook'tan sonra aynı argümanlarla bir kez çağrılır. Callback'e girildiğinde sayısal yanıt ve imleç koordinatları kaydedilir.

CommonLib enum değerlerini `kUnk0..2` olarak adlandırıyor. Açık kaynak Papyrus Extender fast-travel hook'u `a_message == 1` durumunda onaylanan hedefi yakalayıp devam ediyor, kapatma durumunda callback'i `0` ile çağırıyor; bu nedenle `1=Onay`, `0=İptal` eşlemesi kullanılıyor ([kaynak](https://github.com/powerof3/PapyrusExtenderSSE/blob/master/src/Game/HookedEventHandler.cpp)). Hedef marker `MapMenu` runtime verisindeki `mapMarker` handle'ından alınıyor.

Ücret hesaplaması onaylanmış MapMenu hedefi üzerinden yapılır. Aynı worldspace doğrulanabiliyorsa mesafe XY düzleminde Skyrim world unit olarak hesaplanır; Z/yükseklik farkı ücreti şişirmez. Worldspace bilinmiyor veya farklıysa modlu/uzak hedef desteklenmeye devam eder; koordinatlar karşılaştırılmadığından yalnızca taban ücret alınır ve onay penceresi bunu bildirir. Fiyat bilinen mesafede `taban + ceil(mesafe / 1000) * birim ücret` formülüdür. `ExtraMapMarker` extra-data zinciri hiçbir hedefte okunmaz. İkinci onay kutusu oluşturulamazsa da ücret almadan vanilla seyahate devam edilir.

Kullanıcı kısa seyahatte ücret penceresini kabul ettiğini, altının kesildiğini ve Whiterun'a ulaştığını doğruladı. Risk yüzdesi ve gece/hava modifierlarının yeni DLL'de oyun içi doğrulaması bekliyor. İptal, yetersiz altın ve çapraz-worldspace seyahat fallback'i de ayrıca kontrol edilmeli.

## Derleme

Visual Studio C++ x64 araçları, CMake ve vcpkg kurulu bir Developer PowerShell'de. Ortak proje klasöründeki CommonLibSSE-NG 3.7.0 arşivini `build/CommonLibSSE-NG-3.7.0` konumuna açın:

```powershell
$env:VCPKG_ROOT = 'C:\vcpkg'
Expand-Archive -LiteralPath (Join-Path (Split-Path $PWD) 'CommonLibSSE-NG-3.7.0.zip') -DestinationPath build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static-md -DFTTT_COMMONLIB_SOURCE_DIR="$PWD/build/CommonLibSSE-NG-3.7.0"
cmake --build build
```

CommonLib'nin eski vcpkg registry paketi MSVC 19.51 ile derleyici iç hatası verdiği için bu proje yerel CommonLibSSE-NG 3.7.0 kaynağına bağlanır. `x64-windows-static-md` tripleti fmt/spdlog kodunu plugin DLL'ine statik bağlar. Hazır paket `dist/SKSE/Plugins/` altında yalnızca plugin DLL'i ve isteğe bağlı INI içerir. DLL PE bağımlılık listesinde fmt.dll/spdlog.dll yoktur. Oyunda denenmeden Skyrim 1.6.1170 runtime uyumluluğu veya seyahat tespitinin çalıştığı iddia edilmemelidir.

## Faz 2 oyun içi kontrol listesi

Faz 2 DLL'i derlendi ve MO2 etkin moduna kopyalandı. Oyun içi ücret akışı henüz kullanıcı tarafından denenmedi.

1. MO2'den `SKSE` çalıştırıcısıyla oyunu başlat. F1 → `Fast Travel Think Twice` → `Settings` sayfasında `Callbacks observed` sayacını ve `Last fare decision` satırını gör.
2. Ücret ayarlarının açık olduğunu doğrula. Varsayılan ücret 5 altın taban + her 1.000 world unit için 1 altındır.
3. Haritadan yakın bir hedef seçip ilk vanilya penceresinde Evet'e bas. Mesafe ve altın ücretini gösteren ikinci pencere açılmalı.
4. İkinci pencerede Cancel seç; oyuncu seyahat etmemeli ve altını değişmemeli.
5. Aynı isteği tekrar edip Travel seç; seyahat gerçekleşmeli ve gösterilen altın yalnızca bir kez düşmeli.
6. Ücret alınmazsa F1 menüsündeki `Last fare decision` metnini kullanarak hedefin hangi doğrulamadan geçmediğini gör.
7. Mümkünse altını ücretin altına indirip dene; eklenti uyarı verip seyahati durdurmalı.
8. Ücret ayarını F1 menüsünden değiştir, oyunu yeniden açıp ayarın kaydedildiğini doğrula. Değerler `Documents/My Games/Skyrim Special Edition/SKSE/Plugins/FastTravelThinkTwice.ini` içinde saklanır.

Bu liste çalıştırılmış bir test raporu değildir. Yeni DLL'in derlemesi başarılıdır; son ücret akışının oyun içi testi gerekir. Önceki sürümde modun kendi log dosyası oluşmadı; yeni sürüm callback sayısını ve son callback sonucunu oyun içi Settings sayfasında gösterir.

Bu kontrol listesi çalıştırılmış test raporu değildir. Bu ortamda Skyrim AE 1.6.1170 runtime'ı ve oyunda doğrulama yapılmadı.

Kurulu ortam kontrolünde MO2 `Default` profilinde hem `SKSE Menu Framework` hem `Fast Travel Think Twice` etkin. Framework'ün MO2 mod metadata'sı Nexus 3.23 paketini gösteriyor. Yeni, statik bağımlılıklı eklenti DLL'i aktif MO2 mod klasörüne kopyalandı. Oyun penceresi burada açılmadı; son adımda F1 menüsünü ve sayfa içi ayar değişimini kullanıcı oyunda doğrulamalı.

### Log yoksa kontrol et

- `bEnableLogging=true` olduğundan emin ol; SKSE log dizinindeki `FastTravelThinkTwice.log` dosyasını kontrol et.
- Başlangıç satırındaki runtime `1.6.1170` olmalı ve hook kurulum satırı görünmeli.
- INI'de `bEnableMod=true` olmalı; ayardan yeni değiştirdiysen INI kaydedilir, oyunu yeniden başlatman gerekmez.
- Hook kurulu ama Fast Travel callback satırı çıkmıyorsa oyun içi callback doğrulaması veya SKSE Menu Framework sürüm uyumu için logu incele.
