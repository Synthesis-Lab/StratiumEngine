# Editor entegrasyonu ve mevcut durum (Türkçe)

Alpha, Editor arayüzü yerine Lua ana girişli [Runtime/Framework](LUA_GUIDE.md) üzerinden kullanılır. Bu belge ayrı Dear ImGui/SDL3/SDL_GPU Editor'ının mimarisini ve mevcut entegrasyonlarını bakım referansı olarak kaydeder. Editor standart Alpha yapılandırmasına dahil değildir ve Beta'ya kadar dondurulmuştur; `windows-editor-maintenance` yalnızca regresyon doğrulaması içindir ve Editor değişikliğine izin vermez. Resmî geliştirme/doğrulama hedefi Windows'tur; mevcut dondurulmuş iş akışları için [Editor rehberine](EDITOR_GUIDE.md), ürün öncelikleri için [yol haritasına](ROADMAP.md) bakın.

## Proje ve çalışma alanı

- Editor sahne açmadan proje merkezinde başlar. Kütüphane; proje oluşturma/içe aktarma, ad düzenleme, arama, sıralama, favori, yakın zamanda açılanlar ve kullanıcının seçtiği dizinlerin sınırlı taramasını destekler.
- Kütüphaneden proje kaldırmak proje dosyalarını silmez. Import, `.stratium/project.toml` ve başlangıç sahnesi yollarını doğrular; eski `project.ini` okunabilir.
- Yeni proje `scenes/main.stratium` içinde Camera/Light/Quad bileşenleri olan bir 2D sahneyle başlar. **File > New Scene** üzerinden yeni 2D ya da 3D sahne oluşturulur: 2D Camera/Light/Quad, 3D Camera/Light/Cube.
- Pencere başlığı proje yokken `Stratium Engine`, proje açıkken `<sahne> - <proje> - Stratium Engine` biçimindedir.
- Scene düzenleme ve Game runtime görünümü ayrı panellerdir. Game, Play sırasında sahnedeki birincil Camera'nın Transform ve projection değerlerini kullanır; editörün Scene orbit kamerasını kullanmaz.
- Ayrı paneller: Hierarchy, Inspector, File System, Asset Inspector, Audio, Debugger, Scene ve Game. File System yalnızca proje kökü içindeki dosyalara erişir.
- View menüsünde Stratium Dark/Light, UI Scale, Editor Font ve Scene MSAA ayarları bulunur. Scale değişimi temel ImGui stilini sıfırlayıp ölçeği bir kez uygular; tekrarlı ölçekleme `WindowBorderHoverPadding` değerini sıfırlamaz.

## ECS ve sahne düzenleme

- Hierarchy entity oluşturma/silme/seçme, adlandırma, kopyalama ve parent seçimini sağlar. Inspector Transform, renderable, Camera, Light ve Lua Script bileşenlerini düzenler.
- Scene 2D/3D türünü belge üzerinde saklar. 2D ve 3D renderable component'ları bir sahnede karıştırılmaz; UI, primitive oluşturma ve model import işlemlerinde tür uyumu doğrulanır.
- Yeni sahnede Scene view için editör kamerası; Play sırasında Game paneli için birincil scene Camera kullanılır. Camera değerleri Inspector'da değiştirilebilir.
- Light component'i yönlü/noktasal tür, renk, intensity ve enabled değerlerini taşır ve kaydedilir. Renderer şu anda 3D çizim için yalnızca ilk etkin scene Light'ı uygular.
- Undo/redo, transform ve scene editing işlemlerini snapshot history üzerinden geri alır. Physics body'li veya desteklenmeyen component havuzlu sahnelerde güvenli geri yükleme mümkün olmadığından history kapatılır.
- Play başlangıcında edit scene snapshot'ı alınır; Stop, scene type dahil edit scene'i ve dirty state'i geri yükler.

## Asset ve File System akışı

- `Editor::Initialize()` Engine `AssetManager`-ı proje `assets/` köküne bağlar. Asset ID'leri proje köküne göre çözülür; mutlak yol, traversal ve root dışına çıkan symlink reddedilir.
- `Stratium::FileSystem::file_system` listeme, metin okuma/yazma, dizin oluşturma, yeniden adlandırma ve silme işlemlerini belirlenmiş proje kökü içinde sınırlar.
- Asset catalog `.stratium/asset_catalog.v1` altında deterministik JSON metadata tutar. Asset import coverage format bazlıdır; Inspector CPU doğrulaması ve kullanıcıya açık unsupported/error tanıları sağlar.
- GLB/OBJ 3D model import'u yalnızca 3D sahneye, sprite/görsel yerleştirme yalnızca 2D sahneye yapılır. GPU mesh/texture handle'ları scene dosyasında saklanmaz; asset ID'lerinden yeniden kurulur.
- WAV/OGG sesleri Audio panelinde önizlenebilir. Lua script'leri `assets/` altında tutulur; detaylar [Lua rehberinde](LUA_GUIDE.md).

## Kalıcılık ve geriye uyumluluk

- Proje ayarları `.stratium/project.toml`, Editor tercihleri kullanıcı dizinindeki `editor.toml` içinde tutulur. Proje merkezi JSON kütüphanesi atomik yazılır.
- SceneSerializer JSON şema v1 yazar; dahili scene serializer v7 scene type, Camera, Light, Transform/hierarchy, renderable asset ID'leri, Physics ayarları, Lua Script referansları ve Sprite Sheet metadata/oynatma durumunu saklar. Eski 1–6 sürümleri okunabilir.
- Legacy scene sürümleri 1–6 okunabilir. Eski sahnelerin türü renderable verilerinden çıkarılır; belirsiz veya karışık 2D/3D içerik reddedilir. Runtime/GPU handle'ları ve Physics hızları saklanmaz.
- Sahne yükleme doğrulaması staging World üzerinde yapılır; başarısız dosya mevcut World'ü değiştirmez. Özel ECS component pool'ları serialize edilemiyorsa açık hata döner.

## Renderer/runtime entegrasyonu

- `Engine::PollEvents(callback)` SDL event'lerini uygulama/overlay katmanına iletir. `Engine::SetPaused(true)` simulation ve Physics adımlarını durdurur, render döngüsünü korur.
- 2D için `OrthographicCamera`/`Engine::BeginFrame2D`, 3D için `PerspectiveCamera`/`Engine::BeginFrame` kullanılır. Editor viewport ölçüleri drawable pixel cinsindendir.
- Renderer Scene geometrisini swapchain viewport'una çizer; Dear ImGui overlay post-resolve UI pass'inde çizilir. Scene MSAA 1x/2x/4x/8x seçeneklerini yalnızca GPU destekliyorsa sunar.
- Runtime modülleri Dear ImGui'ye bağlanmaz; Editor uygulaması UI ve proje iş akışının sahibidir.

## Doğrulama ve sınırlamalar

- Standart Alpha CTest yalnızca runtime modüllerini kapsar. `windows-editor-maintenance` preset'i Editor CPU testlerini etkinleştirir; SDL_GPU cihaz testleri ayrı entegrasyon testleridir.
- Editor üretime hazır değildir ve Beta'ya kadar tamamen dondurulmuştur; Alpha'da Editor kaynak kodu veya özellik değişikliği yapılmaz. Standart Alpha build'lerinden çıkarılmıştır; bakım preset'i yalnızca regresyon doğrulamasıdır. İlk güvenilirlik kapısı Windows Debug/Release build ve kayıtlı CTest sonuçlarıdır; GPU gerektiren testler ayrıdır. Windows export ve platform genişletmesi kapı sonrasında ayrıca kararlaştırılır; Linux/macOS desteği taahhüt edilmez.
- Lua instruction/heap limitleri kaynak sınırlarıdır, güvenlik sandbox'ı değildir; yalnızca güvenilir script'ler çalıştırılmalıdır.
