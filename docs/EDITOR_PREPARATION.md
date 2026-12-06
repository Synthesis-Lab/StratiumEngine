# Editör entegrasyonu ve mevcut ilk sürüm

Stratium erken geliştirme aşamasındadır; 2D ve 3D iş akışları özellik-paritesinde değildir. Dear ImGui tabanlı editör ayrı `StratiumEngine.Editor` hedefindedir ve varsayılan olarak etkin olduğundan CLion CMake hedeflerinde listelenir. Düzenlemelerden sonra CLion CMake profilini yenileyin.

## Mevcut editör işlevleri

- Dockable Hierarchy, Inspector, Scene, Content Browser, Lua ve Output panelleri; koyu/açık tema ve panel düzeni kullanıcı tercihleri dizinine yazılır.
- ECS entity oluşturma/silme/seçme, isim, parent, Transform ve desteklenen mesh render bileşenlerinin düzenlenmesi.
- Hierarchy üzerinde sağ tık veya `Ctrl+D` ile entity kopyalama; `Delete` ile seçili entity'yi silme. Transform ve desteklenen 2D/3D render bileşenleri kopyalanır; fizik gövdeli entity'ler kayıpsız kopyalama desteklenene kadar reddedilir.
- Kaydedilmemiş değişikliklerle sahne oluşturma/yükleme seçildiğinde kaydetme, değişiklikleri atma veya iptal seçenekleri sunulur. Simülasyon çalışırken sahne kaydetme/yükleme ve yeni sahne oluşturma engellenir.
- Content Browser'dan dahili 2D quad ve 3D cube oluşturma; sahne açılışında mevcut `scene.stratium` yüklenir, primitive GPU handle'ları yeniden bağlanır.
- Content Browser proje `assets` klasörünü listeler; seçili varlığı veya projeyi `vscode://` protokolüyle harici VS Code'da açar. Gömülü kod editörü yoktur; VS Code ve URL handler sistemde kurulu olmalıdır.
- Editör, Engine `AssetManager`'ını proje `assets` köküne bağlar. Mesh kataloğunda kararlı ID'li dahili 2D Quad ve 3D Cube bulunur; sahne açılırken bu ID'ler yeni GPU mesh handle'larına çözülür. Çözümlenemeyen mesh referansları Content Browser ve Scene görünümünde listelenir; yalnızca bu mesh'ler atlanır, çözümlenen varlıklar çizilmeye devam eder.
- `assets/StratiumIcon.png` SDL pencere ikonunda, aynı görselden üretilen ICO ise Windows uygulama kaynağında kullanılır.
- 2D/3D kamera projeksiyonlu sahne görünümü, Ctrl+S/Ctrl+O ile kaydetme/yükleme ve Engine Play/Pause.
- Seçili varlığı F ile kadraja alma; 2D orta-tuş sürüklemeli pan/tekerlek zoom; 3D sağ-tuş orbit, orta-tuş pan ve tekerlek zoom.
- Lua konsolu, mevcut `ScriptEngine` World API'sini kullanır. Lua çalıştırma simülasyon duraklatılmışken yapılır; scriptler scene component/lifecycle değildir.
- Event/renderer/UI, ayrı editor modülündedir; runtime Dear ImGui'ye bağlanmaz.

## Mevcut runtime bağlantı noktaları

- `Engine::PollEvents(callback)` SDL event'lerini SDL3 platform backend'ine iletmeyi sağlar. `SetPaused(true)` oyun update ve Physics adımlarını durdurur, çizimi sürdürür.
- 3D için `PerspectiveCamera::BuildViewProjection()` ve `Engine::BeginFrame(view_projection, viewport)`; 2D için `OrthographicCamera::BuildViewProjection()` ve `Engine::BeginFrame2D(view_projection, viewport)` vardır. Viewport koordinatları drawable pixel cinsindendir.
- 3D `MeshRender` ve 2D `MeshRender2D`, World/Transform tabanlı çizim sağlar. 2D renderable'lar `layer` artan sırada çizilir. `MeshHandle` GPU kaynağı Renderer'a aittir ve sahneye yazılmaz.
- `Renderer::RenderOverlay()` callback'i aktif SDL_GPU render pass'i üzerinde UI çizimi için seam sağlar. `GetNativeWindow()`, `GetNativeDevice()` ve `GetSwapchainFormat()` backend kurulumu için kullanılabilir.
- Engine, AssetManager örneğini sahiplenir; editör bunu proje `assets` köküyle başlatır. Diğer uygulamalar asset root'u açıkça yapılandırmalıdır.

## Sahne kaydı v2

SceneSerializer v2 entity adlarını, local Transform'ları, parent ilişkilerini, 2D/3D renderable asset ID'lerini, görünürlük ve 2D layer değerlerini saklar. GPU handle'ları process-local olduğundan dosyaya alınmaz. Editör desteklenen dahili primitive ID'lerini yeni GPU mesh'lerine çözümler; diğer ID'ler tanılama panelinde görünür ve çizilmez. Harici mesh import/asset ID kataloğu henüz mevcut değildir. v1 Transform-only dosyaları okunabilir.

`RigidBody`, `RigidBody2D` ve özel ECS component havuzları halen desteklenmez; kaydetme işlemi veriyi sessizce atmak yerine hata döndürür. Physics persistence ilk editör aşamasında kapsam dışıdır. Deserialize girdiyi parse edip doğrular ve replacement World'u staging Registry'de hazırladıktan sonra mevcut World'u değiştirir. Scene dosyasında 2D/3D asset referanslarının bulunması, asset kataloğu/Renderer çözümlemesinin motor tarafından otomatik yapıldığı anlamına gelmez.

## Sınırlamalar ve sonraki kapılar

1. Asset kataloğu/import ve asset ID -> GPU mesh çözümlemesini eklemek; çözümlenemeyen görünür mesh'ler şu an önizlemeyi durdurur.
2. Viewport kamera etkileşimi, araçlar, asset sürükle-bırak ve görsel düzenleme iş akışlarını geliştirmek.
3. Physics component kalıcılığı ve tüm ECS component'leri için uygun reflection/metadata sözleşmesini belirlemek. Physics ve özel component içeren sahneler mevcut serializer tarafından reddedilir.
4. Play mode için edit scene snapshot/restore; şu an Play/Pause yalnızca engine simülasyonunu durdurup başlatır, runtime değişiklikleri geri alınmaz.
5. Lua Script component lifecycle, script dosyası düzenleme/hot reload ve güvenli deferred ECS değişikliklerini tasarlamak.
6. Debug/Release ve CTest'e ek olarak 2D/3D renderer, fizik ve GUI smoke kontrollerini çalıştırmak.

Texture/sprite çizimi, batching, Physics component kalıcılığı, gelişmiş asset import ve hot reload kapsam dışıdır; gerektiğinde ayrı sürümlerde eklenmelidir.
