# Editör entegrasyonu için altyapı

Bu belge, Dear ImGui editörünün ilk sürümü için hazırlanan çalışma zamanı sözleşmelerini açıklar. Editör arayüzü bu değişikliğin kapsamında değildir.

## İlk sürümün kapsamı

- SDL3 kullanan Windows masaüstü uygulaması.
- Stratium'ın etkin SDL_GPU render pass'inde çizim yapan SDL3 platform ve SDL_GPU renderer backend'leriyle Dear ImGui.
- 3D sahne viewport'u, entity hiyerarşisi, Transform denetçisi, Oynat/Duraklat, sürümlü sahne kaydetme/yükleme ve hata/çıktı paneli.
- Viewport, editör penceresinin swapchain'i içinde bir dikdörtgendir. Texture, sprite içe aktarma, ayrı süreçte oynatma ve hot reload kapsam dışıdır.

Dear ImGui ve backend'lerini Core'a değil, editör hedefine ekleyin. Editör hedefi eklenirken upstream Dear ImGui sürümünü sabitleyin. SDL_GPU backend'i yerel SDL penceresine/cihazına ve swapchain renk biçimine ihtiyaç duyar; çizimi Renderer'ın sağladığı command buffer/render pass üzerinden yapar.

## Çalışma zamanı entegrasyon sırası

1. `Engine::Initialize()` çağrılır.
2. `Engine::PollEvents(callback)` üzerinden alınan her SDL event'i ImGui SDL3 platform backend'ine iletilir.
3. Oyun çalışırken `Engine::Tick()` kullanılır. `Engine::SetPaused(true)` callback'leri ve Physics adımlarını durdururken pencerenin çizilmeye devam etmesini sağlar; devam edildiğinde sabit adım birikimi sıfırlanır.
4. `Graphics::PerspectiveCamera::BuildViewProjection()` ile viewport'un drawable-pixel ölçülerini kullanarak view-projection matrisi oluşturulur.
5. `Engine::BeginFrame(view_projection, viewport_pixels)` çağrılır. Bu çağrı Transform'ları günceller ve görünür 3D `MeshRender` entity'lerini viewport dikdörtgeninde çizer.
6. Gerekirse editöre ait 2D overlay'ler çizilir. ImGui çiziminden önce `Renderer::ResetViewport()`, ardından arayüzü aynı render pass'te çizmek için `Renderer::RenderOverlay(callback)` çağrılır.
7. `Engine::EndFrame()` çağrılır.

Viewport dikdörtgeni SDL'in mantıksal pencere koordinatlarını değil drawable pixel'lerini kullanır. ImGui koordinatlarını dönüştürürken `Renderer::GetDrawableSize()` ve ekran ölçeği hesaba katılmalıdır. `GetNativeWindow()`, `GetNativeDevice()` ve `GetSwapchainFormat()` SDL_GPU backend başlatma bağlamını sağlar. Callback, Renderer'a ait command buffer/render pass işaretçilerini etkin frame sonrasına saklamamalıdır.

## Sahiplik ve sahne kuralları

- `Engine`, `Assets::AssetManager` örneğinin sahibidir ve kapanırken onu kapatır. Proje asset root'unu `engine.GetAssets().Initialize(config)` ile açıkça başlatın; asset'ler çalışma dizininden kendiliğinden yüklenmez.
- GPU mesh kaynaklarının sahibi Renderer'dır. `MeshHandle` generation kontrolü kullanır; sahiplenmeyen ECS referanslarını kullanmadan önce `IsMeshValid()` çağrılmalı ve `DestroyMesh()` etkin frame dışında kullanılmalıdır. `MeshRender` mesh kaynağının sahibi değildir.
- `World::CreateEntity(name)`, `SetEntityName()`, `GetEntityName()` ve `GetRegistry().GetAliveEntities()` hiyerarşi panelinin ihtiyaç duyduğu verileri sağlar. `World::Clear()` entity'leri temizlemeden önce World'un yönettiği Physics body'lerini bırakır.
- Sahne biçimi v1 entity adlarını, local Transform konum/dönüş/ölçek değerlerini ve parent bağlantılarını saklar. Dosyada magic tanımlayıcı, sürüm ve sınırlı entity sayısı bulunur; parse, sürüm ve cycle hataları açıkça bildirilir. World değiştirilmeden önce belgenin tamamı doğrulanır.
- Sahne v1, `RigidBody`, `RigidBody2D` ve `MeshRender` bileşenlerini bilerek reddeder: çalışma zamanı Physics durumu ve ham GPU handle'ları kararlı sahne tanımlayıcıları değildir. Kaydetme işlemi bu bileşenleri atlamak yerine hata verir. Gelecek bir sahne sürümü process-local handle yerine serileştirilmiş asset kimlikleri ve body ayarlarını kullanmalıdır.
- Sahne v1, uygulama verilerini sessizce atlamamak için bilinmeyen/özel ECS component pool'larını da reddeder. Serileştirilen her entity bir Transform taşımalıdır.

## Doğrulama kapsamı

`StratiumEngine.Core.Scene.Tests`; sahne round-trip'lerini, adları, Transform'ları, hiyerarşiyi, geçersiz sürümleri, cycle'ları ve desteklenmeyen bileşenleri test eder. `StratiumEngine.Graphics.Camera.Tests`; kamera projection'ını ve geçersiz viewport/kamera girdilerini kapsar. 3D renderer demosu Vulkan üzerinde kamera kullanan `Engine::BeginFrame`, viewport çizimini ve aynı-pass overlay callback'ini çalıştırır.

Bu değişiklik editör için çalışma zamanı bağlantı noktalarını hazırlar; gömülü viewport'un tamamlandığı anlamına gelmez. Dear ImGui henüz eklenmemiştir ve sahne biçimi render edilebilir asset referanslarını veya Physics bileşenlerini henüz serileştirmez. Bunlar açıkça sonraki aşamanın işleridir.
