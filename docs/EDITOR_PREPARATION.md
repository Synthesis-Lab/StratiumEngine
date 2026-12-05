# Editör entegrasyonu için altyapı

Bu belge editör uygulamasından önce tamamlanan runtime sözleşmelerini ve kalan entegrasyon sınırlarını açıklar. Stratium erken geliştirme aşamasındadır; hem 2D hem 3D temelleri vardır ancak bu iki iş akışı henüz özellik-paritesinde değildir.

## Mevcut runtime bağlantı noktaları

- `Engine::PollEvents(callback)` SDL event'lerini SDL3 platform backend'ine iletmeyi sağlar. `SetPaused(true)` oyun update ve Physics adımlarını durdurur, çizimi sürdürür.
- 3D için `PerspectiveCamera::BuildViewProjection()` ve `Engine::BeginFrame(view_projection, viewport)`; 2D için `OrthographicCamera::BuildViewProjection()` ve `Engine::BeginFrame2D(view_projection, viewport)` vardır. Viewport koordinatları drawable pixel cinsindendir.
- 3D `MeshRender` ve 2D `MeshRender2D`, World/Transform tabanlı çizim sağlar. 2D renderable'lar `layer` artan sırada çizilir. `MeshHandle` GPU kaynağı Renderer'a aittir ve sahneye yazılmaz.
- `Renderer::RenderOverlay()` callback'i aktif SDL_GPU render pass'i üzerinde UI çizimi için seam sağlar. `GetNativeWindow()`, `GetNativeDevice()` ve `GetSwapchainFormat()` backend kurulumu için kullanılabilir.
- Engine, AssetManager örneğini sahiplenir; uygulama proje asset root'unu açıkça başlatmalıdır.

## Sahne kaydı v2

SceneSerializer v2 entity adlarını, local Transform'ları, parent ilişkilerini, 2D/3D renderable asset ID'lerini, görünürlük ve 2D layer değerlerini saklar. GPU handle'ları process-local olduğundan dosyaya alınmaz. Scene yüklendikten sonra editörün asset ID'lerini kendi asset kataloğunda çözümleyip yeni GPU mesh'leri oluşturması ve `MeshRender`/`MeshRender2D` handle'larını bağlaması gerekir. v1 Transform-only dosyaları okunabilir.

`RigidBody`, `RigidBody2D` ve özel ECS component havuzları halen desteklenmez; kaydetme işlemi veriyi sessizce atmak yerine hata döndürür. Physics persistence ilk editör aşamasında kapsam dışıdır. Deserialize girdiyi parse edip doğrular ve replacement World'u staging Registry'de hazırladıktan sonra mevcut World'u değiştirir. Scene dosyasında 2D/3D asset referanslarının bulunması, asset kataloğu/Renderer çözümlemesinin motor tarafından otomatik yapıldığı anlamına gelmez.

## Editör MVP'si için kalan kapılar

1. Dear ImGui sürümünü sabitleyip SDL3 platform ve SDL_GPU renderer backend'ini ayrı Windows Editor hedefinde entegre etmek.
2. Gerçek ImGui çizimini aktif SDL_GPU render pass'inde; event yönlendirme, viewport etkileşimi, yeniden boyutlandırma, yüksek DPI ve temiz kapatma ile doğrulamak.
3. Editörün 2D/3D viewport seçimini, asset ID -> GPU mesh çözümlemesini ve boş/eksik asset hatalarını test etmek.
4. Debug/Release ve CTest'e ek olarak 2D/3D renderer, fizik ve GUI smoke kontrollerini çalıştırmak.

Texture/sprite çizimi, batching, Physics component kalıcılığı, gelişmiş asset import ve hot reload kapsam dışıdır; gerektiğinde ayrı sürümlerde eklenmelidir.
