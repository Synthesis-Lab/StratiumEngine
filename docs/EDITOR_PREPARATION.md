# Editör entegrasyonu ve mevcut ilk sürüm

Stratium erken geliştirme aşamasındadır; 2D ve 3D iş akışları özellik-paritesinde değildir. Dear ImGui tabanlı editör ayrı `StratiumEngine.Editor` hedefindedir ve varsayılan olarak etkin olduğundan CLion CMake hedeflerinde listelenir. Düzenlemelerden sonra CLion CMake profilini yenileyin.

## Mevcut editör işlevleri

- Dockable Hierarchy, Inspector, Scene, Content Browser, Lua ve Output panelleri; sRGB tabanlı merkezi renk paletiyle koyu/açık/cihaz teması seçimi ve panel düzeni kullanıcı tercihleri dizinine yazılır. Cihaz teması değişikliği çalışırken izlenir.
- ECS entity oluşturma/silme/seçme, isim, parent, Transform ve desteklenen mesh render bileşenlerinin düzenlenmesi.
- `Edit` menüsü, toolbar, `Ctrl+Z` ve `Ctrl+Y` ile scene undo/redo; Inspector alanı ve gizmo sürüklemeleri tek işlemde birleştirilir. History yeni/açılan sahnede sıfırlanır; Physics body veya serileştirilemeyen özel ECS component içeren sahnelerde devre dışıdır. History en fazla 64 işlem, 64 MiB/snapshot ve 128 MiB toplam saklanan durumla sınırlıdır.
- Hierarchy üzerinde sağ tık veya `Ctrl+D` ile entity kopyalama; `Delete` ile seçili entity'yi silme. Transform ve desteklenen 2D/3D render bileşenleri kopyalanır; fizik gövdeli entity'ler kayıpsız kopyalama desteklenene kadar reddedilir.
- Kaydedilmemiş değişikliklerle sahne oluşturma/yükleme seçildiğinde kaydetme, değişiklikleri atma veya iptal seçenekleri sunulur. Simülasyon çalışırken sahne kaydetme/yükleme ve yeni sahne oluşturma engellenir.
- Content Browser'dan dahili 2D quad ve 3D cube oluşturma; varsayılan `scenes/main.stratium` sahnesi yüklenir, primitive GPU handle'ları yeniden bağlanır. Proje başlangıç sahnesi `.stratium/project.ini` içinde tutulur.
- Content Browser proje `assets` klasörünü listeler; seçili varlığı veya projeyi `vscode://` protokolüyle harici VS Code'da açar. Gömülü kod editörü yoktur; VS Code ve URL handler sistemde kurulu olmalıdır.
- Sürümlü `EditorAssetCatalog` `.stratium/asset_catalog.v1` altında asset köküne göreli yol tabanlı ID'leri koruyarak tür, boyut ve son yazılma zamanını deterministik kaydeder. **Refresh Asset Catalog** eklenen/değiştirilen/silinen dosyaları gösterir; desteklenmeyen dosyalar katalogda kalır. PNG çözünürlüğü ve GLB CPU import doğrulaması Asset Inspector'da raporlanır. GUID dönüşümü, import ayarları ve hot reload kapsam dışıdır.
- `View > Scene Anti-Aliasing` ile Scene için `1x (Off)`, `2x`, `4x` ve `8x (Max)` seçilebilir. Renderer renk ve derinlik formatları için GPU örnek sayısı desteğini kontrol eder; kullanılamayan seçenekler devre dışı kalır. Seçim kullanıcı tercihleri dizinindeki `msaa.ini` dosyasına kaydedilir. MSAA renk/hedef-depth kaynakları pencere boyutuna göre yenilenir, Scene rengi swapchain'e resolve edilir ve ImGui overlay tek örnekli swapchain pass'inde çizilir.
- Editör, Engine `AssetManager`'ını proje `assets` köküne bağlar. Mesh kataloğunda kararlı ID'li dahili 2D Quad ve 3D Cube bulunur; sahne açılırken bu ID'ler yeni GPU mesh handle'larına çözülür. Çözümlenemeyen mesh referansları Content Browser ve Scene görünümünde listelenir; yalnızca bu mesh'ler atlanır, çözümlenen varlıklar çizilmeye devam eder.
- Scene viewport'ta mesh sınırlarına karşı kamera ışını testiyle renderable entity seçilebilir; 3D'de en yakın kesişim, 2D'de en üstte çizilen görünür layer seçilir. `W` taşıma, `E` döndürme, `R` ölçekleme aracını seçer; gizmo sürüklemeleri yalnızca simülasyon duraklatılmışken etkindir. Snap etkinse taşıma, ölçekleme ve yerleştirme adımları tutarlı aralıklara yuvarlanır. Content Browser varlıkları viewport kameradan üretilen ışınla 2D/3D yerleştirme düzlemlerine bırakılır; geçersiz ışın/kesişim reddedilir.
- Content Browser'daki `.glb` dosyaları 3D Scene viewport'una sürüklenerek eklenebilir. glTF 2.0 statik triangle/triangle-strip/triangle-fan geometrisi, node dönüşümleri, base-color faktörü ve gömülü PNG base-color texture'ları (`TEXCOORD_0`) içe aktarılır; `MASK` alpha cutoff uygulanır. `BLEND` materyaller alpha blending ile opaklardan sonra, mesh origin derinliğine göre geriden öne çizilir; kesişen/tek mesh içindeki üçgenler ayrıca sıralanmaz. Normaller glTF'ten okunur veya eksikse geometriden üretilir; metallic/roughness faktörleri sabit yönlü ışık ve temel GGX/Cook-Torrance modeliyle çizilir. Normal-map ve metallic-roughness texture'ları açıkça reddedilir. Dosya boyutu 256 MiB ile sınırlıdır. İçe aktarılan mesh/texture GPU handle'ları sahneye yazılmaz; sabit asset ID'leriyle sahne tekrar açıldığında kaynaklar AssetManager üzerinden yeniden oluşturulur.
- Content Browser PNG'lerinin türü, byte boyutu ve çözünürlüğü Asset Inspector'da gösterilir. PNG'ler 2D Scene viewport'una sürüklenip imlecin dünya koordinatında sprite oluşturabilir; alternatif olarak **Create Sprite from Selected PNG** seçili PNG'yi kamera merkezine yerleştirir. Texture'lar `AssetManager` üzerinden okunur ve GPU handle'ları editör ömrü boyunca önbelleğe alınır. Inspector sprite tint ve layer değerlerini düzenler.
- Sahne yolları proje köküne göreli `.stratium` dosyalarıdır. `scenes` dizinindeki kayıtlı sahneler Content Browser'da listelenir; sahne açma, kaydetme ve yeni benzersiz sahne oluşturma proje başlangıç sahnesi ayarını günceller. Kaydetme eksik dizinleri oluşturur ve scene dosyasını atomik yazar.
- `AssetManager::Write()` root içinde varlık dosyalarını atomik olarak kaydeder. Content Browser **Create Lua Script** ile `assets` altında dosya oluşturup VS Code'da açar; seçili `.lua` dosyası **Run Selected Lua** ile, simülasyon duraklatılmışken ve 1 MiB sınırıyla çalıştırılır.
- `resources/StratiumIcon.png` SDL pencere ikonunda, aynı görselden üretilen ICO ise Windows uygulama kaynağında kullanılır.
- 2D/3D kamera projeksiyonlu sahne görünümü, Ctrl+S/Ctrl+O ile kaydetme/yükleme ve Play/Pause/Stop. Play başlangıcında edit sahnesi snapshot alınır; Stop simülasyonu durdurup sahne durumunu geri yükler.
- Seçili varlığı F ile kadraja alma; 2D orta-tuş sürüklemeli pan/tekerlek zoom; 3D sağ-tuş orbit, orta-tuş pan ve tekerlek zoom.
- Lua konsolu ve seçili Lua asset'ini çalıştırma, mevcut `ScriptEngine` World API'sini kullanır. Lua çalıştırma simülasyon duraklatılmışken yapılır; scriptler henüz scene component/lifecycle değildir.
- Event/renderer/UI, ayrı editor modülündedir; runtime Dear ImGui'ye bağlanmaz.

## Mevcut runtime bağlantı noktaları

- `Engine::PollEvents(callback)` SDL event'lerini SDL3 platform backend'ine iletmeyi sağlar. `SetPaused(true)` oyun update ve Physics adımlarını durdurur, çizimi sürdürür.
- 3D için `PerspectiveCamera::BuildViewProjection()` ve `Engine::BeginFrame(view_projection, viewport)`; 2D için `OrthographicCamera::BuildViewProjection()` ve `Engine::BeginFrame2D(view_projection, viewport)` vardır. Viewport koordinatları drawable pixel cinsindendir.
- 3D `MeshRender` ve 2D `MeshRender2D`, World/Transform tabanlı çizim sağlar. 2D renderable'lar `layer` artan sırada çizilir. `MeshHandle` GPU kaynağı Renderer'a aittir ve sahneye yazılmaz.
- `Renderer::RenderOverlay()` callback'i aktif SDL_GPU render pass'i üzerinde UI çizimi için seam sağlar. `GetNativeWindow()`, `GetNativeDevice()` ve `GetSwapchainFormat()` backend kurulumu için kullanılabilir.
- Engine, AssetManager örneğini sahiplenir; editör bunu proje `assets` köküyle başlatır. Diğer uygulamalar asset root'u açıkça yapılandırmalıdır.

## Sahne kaydı v4

SceneSerializer v4 entity adlarını, local Transform'ları, parent ilişkilerini, 2D/3D renderable asset ID'lerini, görünürlük/layer ayarlarını, 2D sprite yol/tint'ini ve 2D/3D Physics shape, motion, collider ve material ayarlarını saklar. Runtime Physics handle ve hızları kaydedilmez; body'ler sahne yüklenince Transform'dan yeniden yaratılır. GPU handle'ları da dosyaya alınmaz. v1-v3 sahneleri okunabilir.

Physics body'leri root Transform gerektirir. Deserialize girdiyi doğrular, Physics body'lerini staging World'de kurar ve ancak başarılı olunca mevcut World'u değiştirir; hatalı sahne mevcut ECS ve Physics body'lerini korur. Physics component ayarları Serialize edilebilir, ancak özel ECS component havuzları desteklenmez ve hata olarak raporlanır.

## Sınırlamalar ve sonraki kapılar

1. Renk paleti şu an sabit sRGB token'ları ve yerleşik koyu/açık/cihaz temalarıyla sınırlıdır; kullanıcı tanımlı palet ve tema özelleştirme henüz yoktur.
2. Gizmo için düzlem kısıtları ve viewport etkileşimleri için GUI otomasyonunu geliştirmek.
3. glTF normal-map ve metallic-roughness texture'ları, skinning ve animation desteğini Renderer/import pipeline'ına eklemek.
4. Özel ECS component'leri için uygun reflection/metadata sözleşmesini belirlemek; bu havuzlar mevcut serializer tarafından reddedilir.
5. Lua Script component lifecycle, script dosyası düzenleme/hot reload ve güvenli deferred ECS değişikliklerini tasarlamak.
6. Debug/Release ve CTest'e ek olarak 2D/3D renderer, fizik ve GUI smoke kontrollerini çalıştırmak.

Play snapshot'ları Physics settings dahil SceneSerializer kapsamındadır; özel ECS component içeren sahnelerde Play başlatılmaz ve desteklenmeyen verinin hatası gösterilir. Physics hızları sahne dosyasında korunmaz. GLB import statik geometriyle ve gömülü PNG base-color texture, `TEXCOORD_0` ve `OPAQUE`/`MASK`/temel `BLEND` materyallerle sınırlıdır; normals, metallic/roughness faktörleri ve temel sabit ışık GGX shading'i desteklenir. Normal-map/metallic-roughness texture'ları, JPEG/harici görseller, texture transform/sampler override'ları, animasyon/skinning ve dış URI buffer'ları desteklenmez. Transparan sorting mesh origin bazındadır. Asset ID'leri dosya yoluna dayalı kalır; GUID dönüşümü, import ayarları ve hot reload sonraki aşamalardır. Batching, sprite sheet/animasyon ve Lua scene lifecycle da kapsam dışıdır.
