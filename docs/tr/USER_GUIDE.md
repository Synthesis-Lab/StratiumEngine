# Öğrenme rehberi ve kullanım kılavuzu (Türkçe)

Alpha'nın birincil kullanım yolu Lua ana girişli Runtime/Framework'tür: Editor kullanmadan veya oyuna özel C++ host yazmadan proje `main.lua` dosyasını çalıştırın. Bu rehber ayrıca embedding ve ileri seviye entegrasyonlar için düşük seviyeli C++ modül API'lerini anlatır; örneklerdeki `engine`, başlatılmış bir `Stratium::Engine` örneğidir. Resmî geliştirme/doğrulama hedefi Windows'tur. [Lua Runtime/Framework rehberinden](LUA_GUIDE.md) başlayın veya kurulum için [Derleme ve test](BUILDING.md) belgesine bakın.

## Alpha Runtime/Framework hızlı başlangıç

Bir proje `main.lua` giriş dosyası ve isteğe bağlı `assets/` dizininden oluşur. Runtime host motor servislerini başlatır ve isteğe bağlı `init()`, `update(dt)`, `draw()` ve `quit()` callback'lerini çağırır. CLion/CMake, 2D ve 3D örnekleri için ayrı çalıştırma hedefleri sunar:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target StratiumEngine.Runtime.App StratiumEngine.Runtime.App.Lua3D
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

`StratiumEngine.Runtime.App`, `examples/lua-2d` dizinini; `StratiumEngine.Runtime.App.Lua3D`, `examples/lua-3d` dizinini başlatır. İkisi de güncel kaynak `main.lua` dosyasını çalıştırma anında okur; script değişiklikleri Runtime'ı yeniden derlemeyi gerektirmez. Callback sözleşmesi ve güncel `stratium.*` modülleri [Lua rehberinde](LUA_GUIDE.md) açıklanır. Bu akış için C++ tarafından `Engine` veya `ScriptEngine` oluşturmanız gerekmez.

## 1. Modüller ve mimari

Motor modülleri `modules/` altında bağımsız CMake hedefleri olarak düzenlenir:

| Modül | Sorumluluk |
|---|---|
| Runtime | Core ile Scripting'i Core→Scripting bağımlılığı kurmadan bağlayan Lua uygulama host'u |
| Core | Engine yaşam döngüsü, World koordinasyonu ve zamanlama |
| ECS | Generation-checked entity'ler ve sparse-set component havuzları |
| Graphics | Vulkan üzerinden SDL_GPU ile 2D/3D mesh çizimi |
| Input | SDL3 klavye, fare ve event kuyruğu |
| Physics | Jolt ile 3D ve Box2D ile 2D rigid body simülasyonu |
| Audio | miniaudio ile ses yükleme ve oynatma |
| Assets | Kök dizin kısıtlı dosya yükleme ve bellek içi cache |
| Scripting | sol2 üzerinden LuaJIT veya Lua 5.4 çalıştırma |

Build ağacında modüller `Stratium::Runtime`, `Stratium::Core`, `Stratium::ECS`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::Assets` ve `Stratium::Scripting` hedefleriyle sunulur. Alpha uygulama katmanı olarak `Stratium::Runtime` önerilir; diğer C++ API'leri özel host ve düşük seviyeli entegrasyonlar için kullanılabilir.

## 2. Engine ve World

`Engine` bir `World` örneği sağlar. World entity yaşam döngüsünü ve Transform hiyerarşisini yönetir. Düşük seviyeli component ekleme ve sorgulama için `World::GetRegistry()` kullanılabilir.

```cpp
auto& world = engine.GetWorld();
const auto entity = world.CreateEntity();
world.AddTransform(entity).SetLocalPosition({1.0f, 2.0f, 3.0f});

const auto parent = world.CreateEntity();
world.AddTransform(parent).SetLocalPosition({5.0f, 0.0f, 0.0f});
if (!world.SetParent(entity, parent) || !world.UpdateTransforms()) {
    // Hiyerarşi hatasını ele al.
}

const glm::mat4 world_matrix = world.TryGetTransform(entity)->GetWorldMatrix();
```

Entity handle'ları generation kontrolü kullanır; silinen entity'nin eski handle'ı slot yeniden kullanıldığında geçerli hale gelmez. Parent silindiğinde çocuklar parent olmadan kalır ve local Transform değerlerini korur.

Entity'ler hierarchy paneli için isimle oluşturulabilir; `World::SetEntityName()` ile yeniden adlandırılabilir ve `GetRegistry().GetAliveEntities()` ile canlı handle listesi alınabilir. `World::Clear()` tüm entity'leri siler ve World tarafından yönetilen Physics body'lerini serbest bırakır.

## 3. ECS

ECS registry bağımsız olarak da kullanılabilir:

```cpp
#include "StratiumEngine/ECS/ECS.hpp"

struct Position {
    float x;
    float y;
    float z;
};

Stratium::ECS::Registry registry;
const auto entity = registry.CreateEntity();
registry.Emplace<Position>(entity, Position{1.0f, 2.0f, 3.0f});

registry.Each<Position>([](Stratium::ECS::Entity, Position& position) {
    position.x += 1.0f;
});
```

`Each` callback'i içindeyken entity veya component yapısını değiştirmek `std::logic_error` ile reddedilir. Callback içinde var olan component verileri değiştirilebilir. Deferred command buffer henüz bulunmamaktadır.

## 4. Engine döngüsü ve sabit zaman adımı

`Engine::Tick()` geçen süreyi SDL performans sayacından alır. Test veya harici saat için elapsed time doğrudan verilebilir. Tick, sabit güncellemeleri ve Physics adımlarını çalıştırır; ardından değişken güncellemeyi çağırır ve Transform matrislerini günceller.

```cpp
Stratium::EngineTimingConfig timing_config;
timing_config.fixed_timestep = 1.0f / 60.0f;
timing_config.max_frame_delta = 0.25f;
timing_config.max_fixed_steps_per_frame = 8;

if (!engine.Initialize({}, timing_config)) {
    // engine.GetLastError() ile hatayı incele.
}

Stratium::TickCallbacks callbacks;
callbacks.fixed_update = [](Stratium::World& world, float fixed_delta) {
    // Sabit zaman adımındaki oyun güncellemesi.
};
callbacks.update = [](Stratium::World& world, float frame_delta) {
    // Kare başına değişken zaman adımındaki güncelleme.
};

Stratium::EngineTiming timing;
if (!engine.Tick(callbacks, &timing)) {
    // engine.GetLastError() ile hatayı incele.
}
```

Uzun frame'ler `max_frame_delta` ile sınırlanır; sabit adım sayısı `max_fixed_steps_per_frame` değerini aşmaz. `EngineTiming` atılan süreyi ve interpolation alpha değerini raporlar. `Tick()` kullanırken Physics'i ayrıca `StepPhysics()` ile ilerletmeyin. Alternatif olarak event, physics, frame başlatma ve frame bitirme adımları manuel yürütülebilir.

Editör event entegrasyonu için `PollEvents(callback)` SDL event'lerini uygulama callback'ine aktarır. `SetPaused(true)` sabit ve değişken update callback'lerini ve Physics adımlarını durdurur, fakat pencerenin çizimine izin verir; tekrar devam ederken birikmiş süre sıfırlanır.

## 5. Girdi

Her frame başında `PollEvents()` çağrısı SDL3 event kuyruğunu işler ve o frame'e ait geçici giriş durumlarını günceller:

```cpp
engine.PollEvents();
if (engine.IsQuitRequested()) {
    // Oyun döngüsünden çık.
}

const auto& input = engine.GetInput();
if (input.WasKeyPressed(SDL_SCANCODE_ESCAPE)) {
    // Escape bu frame'de basıldı.
}
if (input.IsMouseButtonDown(SDL_BUTTON_LEFT)) {
    // Sol fare düğmesi basılı.
}
```

Basılı tuş durumu frame'ler arasında korunur; `WasKeyPressed` ve `WasKeyReleased` yalnızca ilgili frame'de true olur. Input API'si fare hareketi, tekerlek, metin ve modifier durumlarını da içerir.

## 6. Graphics ve ilk 3D mesh

`Engine::Initialize()` renderer'ı başlatır. Mesh vertex'leri konum ve renk içerir; `DrawMesh()` model-view-projection matrisi alır:

```cpp
#include "StratiumEngine/Core/Core.hpp"

Stratium::Engine engine;
Stratium::Graphics::RendererConfig config;
if (!engine.Initialize(config)) {
    // engine.GetLastError() hata ayrıntısını verir.
}

const Stratium::Graphics::Vertex3D triangle[] = {
    {{-0.7f, -0.6f, 0.5f}, {1.0f, 0.1f, 0.1f}},
    {{ 0.7f, -0.6f, 0.5f}, {0.1f, 1.0f, 0.1f}},
    {{ 0.0f,  0.7f, 0.5f}, {0.1f, 0.1f, 1.0f}},
};
auto mesh = engine.GetRenderer().CreateMesh(triangle);
if (engine.BeginFrame() == Stratium::Graphics::FrameResult::Ready) {
    engine.GetRenderer().DrawMesh(mesh, glm::mat4(1.0f));
    engine.EndFrame();
}
engine.GetRenderer().DestroyMesh(mesh);
engine.Shutdown();
```

`Graphics::MeshRender` bileşeni Transform'lu entity'ye eklendiğinde `Engine::BeginFrame()` görünür 3D mesh'i otomatik çizer. `Graphics::PerspectiveCamera::BuildViewProjection()` ile viewport'a uygun view-projection matrisi kurup `BeginFrame(view_projection, viewport)` aşırı yüklemesini kullanabilirsiniz. Kamera sistemi temel düzeydedir; materyal sistemi ve indeksli geometri henüz yoktur.

Perspektifli 3D doğrulama örneği `StratiumEngine.3D.Demo` hedefidir. Örnek Vulkan backend'ini doğrular, kamera matrislerini uygulama tarafında kurar, renkli dönen küpü `DrawMesh()` ile ve bir ECS üçgenini otomatik `MeshRender` yolu ile çizer. Çalıştırma komutları [Derleme ve test](BUILDING.md) belgesindedir.

`Graphics::PerspectiveCamera::BuildViewProjection()` viewport'un gerçek pixel ölçülerinden aspect ratio hesaplar. Editör tipi çizim için `Engine::BeginFrame(view_projection, viewport)` görünür ECS mesh'lerini verilen drawable-pixel viewport'una çizer. `Renderer::RenderOverlay()` aktif SDL_GPU render pass'i üzerinde Dear ImGui gibi bir overlay backend'inin çizim callback'ini çalıştırır; `PollEvents(callback)`, `GetNativeWindow()`, `GetNativeDevice()` ve `GetSwapchainFormat()` backend entegrasyonuna yardımcı olur. SDL GPU command buffer/render pass pointer'ları yalnızca callback ve aktif frame boyunca kullanılmalıdır. API sırası ve yüksek DPI notları [Editör entegrasyon temeli](EDITOR_PREPARATION.md) belgesindedir.

`MeshHandle` generation kontrolü taşır; `Renderer::IsMeshValid()` ile non-owning ECS references doğrulanabilir. Renderer mesh kaynağının sahibidir; aktif frame sırasında `DestroyMesh()` çağrılamaz. `MeshRender` handle'ı owning değildir.

### 2D pipeline

SDL_GPU renderer ayrıca Vulkan backend'inde çalışan, alfa karıştırmalı ve depth test kullanmayan 2D pipeline sunar. 2D mesh'leri `Vertex2D` verisiyle frame dışında oluşturun; renk RGBA'dır. Tekil çizimler için `DrawMesh2D()` kullanılabilir. World/ECS üzerinden katmanlı çizimde `MeshRender2D` bileşenini kullanın; `Engine::BeginFrame2D(view_projection, viewport)` Transform'ları günceller ve görünür 2D entity'lerini layer sırasına göre çizer. `OrthographicCamera` pixel tabanlı kamera sınırlarından, viewport aspect ratio'sunu koruyan view-projection matrisi üretir:

```cpp
#include <glm/ext/matrix_clip_space.hpp>

const Stratium::Graphics::Vertex2D triangle_2d[] = {
    {{100.0f, 100.0f}, {1.0f, 0.1f, 0.1f, 1.0f}},
    {{220.0f, 100.0f}, {0.1f, 1.0f, 0.1f, 1.0f}},
    {{160.0f, 220.0f}, {0.1f, 0.1f, 1.0f, 0.7f}},
};
auto mesh_2d = engine.GetRenderer().CreateMesh2D(triangle_2d);
auto& world = engine.GetWorld();
const auto entity_2d = world.CreateEntity("Colored triangle");
world.AddTransform(entity_2d).SetLocalPosition({160.0f, 160.0f, 0.0f});
world.GetRegistry().Emplace<Stratium::Graphics::MeshRender2D>(
    entity_2d, Stratium::Graphics::MeshRender2D{mesh_2d, 0, true});

Stratium::Graphics::OrthographicCamera camera_2d;
camera_2d.right = static_cast<float>(window_width);
camera_2d.bottom = static_cast<float>(window_height);
glm::mat4 view_projection{1.0f};
if (!camera_2d.BuildViewProjection(window_width, window_height, view_projection)) {
    // Geçersiz viewport veya kamera ayarlarını ele al.
}

if (engine.BeginFrame2D(
        view_projection,
        {0.0f, 0.0f, static_cast<float>(window_width),
         static_cast<float>(window_height)}) == Stratium::Graphics::FrameResult::Ready) {
    engine.EndFrame();
}
engine.GetRenderer().DestroyMesh(mesh_2d);
```

2D ve 3D çizim için ayrı `BeginFrame2D()` ve 3D `BeginFrame()` yollarını kullanın; her frame tek bir projection/viewport modu içindir. `MeshRender2D::layer` küçük değerden büyük değere çizim sırasını belirler. 2D renderer RGBA8 texture, PNG/JPEG/JPG ve sınırlı KTX2 yüklemeyi, vertex UV'lerini ve sprite tint/alpha değerlerini destekler. SceneSerializer JSON şema v1 yazar ve legacy metin v1–6 dosyalarını okumayı sürdürür; iç serializer sürümü v7'dir ve scene type, Camera, Light, Sprite Sheet metadata/oynatma durumunu saklar. Physics runtime handle/hızları ve GPU handle'ları kaydedilmez. Proje dosyaları, Asset Catalog ve kullanıcı ayarları da JSON/TOML biçimlerini kullanır.

Editörde File System panelinden `assets` altındaki desteklenen görseli seçip sprite oluşturun ya da 2D Scene viewport'una sürükleyin. Texture `AssetManager` üzerinden yüklenir, GPU kaynağı editör boyunca önbelleğe alınır ve yeni 2D Quad'a atanır. Inspector'dan layer ve tint düzenlenebilir. KTX2 kapsamı tek katmanlı 2D RGBA8 UNORM/SRGB ile base mip'tir; Basis/supercompressed ve GPU block-compressed formatlar desteklenmez. PNG Sprite Sheet grid metadata'sı ve kare oynatma desteklenir; named region, padding/spacing, metadata hot reload ve batching henüz yoktur.

File System WAV ve OGG Vorbis dosyalarını tanır. Audio paneli ses önizlemesi ve ses düzeyi kontrolü sağlar; preview sesi durdurulduğunda veya Editor kapatıldığında bırakılır.

Shader'lar için `glslc` kullanılabiliyorsa GLSL, build sırasında SPIR-V'e çevrilir; değilse repodaki önceden derlenmiş shader'lar kullanılır. Ayrıntılar için [Derleme ve test](BUILDING.md) belgesine bakın.

`StratiumEngine.2D.Renderer.Demo`, Box2D kullanmadan temel 2D renderer'ı gösterir: renkli üçgen ve dikdörtgenler, alpha blending, çizim sırası ve Transform tabanlı animasyon. Vulkan penceresinde çalışır; sınırlı smoke test için `--frames=120` verilebilir.

## 7. 3D Physics

Physics modülü Jolt Physics kullanır. Aşağıdaki örnek bağımsız bir dinamik kutu gövdesi oluşturup simülasyonu manuel ilerletir:

```cpp
Stratium::Physics::BodySettings body_settings;
body_settings.shape = Stratium::Physics::ShapeType::Box;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
body_settings.position = {0.0f, 4.0f, 0.0f};
body_settings.half_extents = {0.5f, 0.5f, 0.5f};
const auto body = engine.GetPhysics().CreateBody(body_settings);

engine.StepPhysics(delta_seconds);
if (const auto state = engine.GetPhysics().GetBodyState(body)) {
    const glm::vec3 position = state->position;
}
```

Entity'ye body bağlamak için önce Transform ekleyip World API'sini kullanın:

```cpp
const auto entity = engine.GetWorld().CreateEntity();
engine.GetWorld().AddTransform(entity).SetLocalPosition({0.0f, 4.0f, 0.0f});

Stratium::Physics::BodySettings body_settings;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
const auto* body = engine.GetWorld().AddRigidBody(entity, body_settings);
if (!body) {
    // World/Engine hata bilgisini incele.
}

engine.StepPhysics(1.0f / 60.0f);
const auto position = engine.GetWorld().TryGetTransform(entity)->GetLocalPosition();

engine.GetWorld().DestroyEntity(entity); // Bağlı body de serbest bırakılır.
```

Dynamic body'lerde Physics, Transform'un konum/dönüşünü günceller. Static ve Kinematic body'lerde Transform, sabit Physics adımından önce gövdeye aktarılır. Physics body'leri Transform hiyerarşisinde root olmalıdır. Collider scale'i Transform scale'inden otomatik uygulanmaz. `World::RemoveRigidBody()` kullanın; registry üzerinden doğrudan component kaldırmak Physics kaynağını temizlemez.

Çalışan 3D fizik örneği `StratiumEngine.3D.Physics.Demo` hedefidir. Jolt ile kutu ve küre rigid body'lerini statik zemine düşürür; World dinamik body konum/dönüşlerini ECS Transform'larına aktarır ve örnek aynı Transform'lardan perspektifli sahneyi çizer. Örnek Vulkan backend'ini doğrular; `--frames=120` seçeneğiyle sınırlı çalıştırıldığında Physics ilerlemesini ve Transform senkronizasyonunu kontrol eder.

## 8. 2D Physics (Box2D)

`Physics2DWorld`, Box2D tabanlı 2D gövde dünyasıdır. `Engine` bunu otomatik başlatır; `World` üzerinden eklenen body'leri `Tick()`/`StepPhysics()` sırasında otomatik senkronize eder. 2D koordinatları metre, açıları radyan cinsindendir:

```cpp
auto& world = engine.GetWorld();
const auto floor = world.CreateEntity();
world.AddTransform(floor).SetLocalPosition({0.0f, -1.0f, 0.0f});
Stratium::Physics::Body2DSettings floor_settings;
floor_settings.shape = Stratium::Physics::Shape2DType::Box;
floor_settings.motion = Stratium::Physics::Body2DMotion::Static;
floor_settings.half_extents = {10.0f, 0.5f};
if (!world.AddRigidBody2D(floor, floor_settings)) {
    // world.GetLastError() ile hatayı incele.
}

const auto ball = world.CreateEntity();
world.AddTransform(ball).SetLocalPosition({0.0f, 3.0f, 0.0f});
Stratium::Physics::Body2DSettings ball_settings;
ball_settings.shape = Stratium::Physics::Shape2DType::Circle;
ball_settings.motion = Stratium::Physics::Body2DMotion::Dynamic;
ball_settings.radius = 0.5f;
if (!world.AddRigidBody2D(ball, ball_settings)) {
    // world.GetLastError() ile hatayı incele.
}

engine.StepPhysics(1.0f / 60.0f);
const glm::vec3 synchronized_position = world.TryGetTransform(ball)->GetLocalPosition();
```

`World::AddRigidBody2D()` Transform'daki XY konum ve Z ekseni dönüşünden Box2D gövdesini oluşturur. Dinamik body'lerin XY konum/dönüşü her fizik adımından sonra Transform'a yazılır; Z konumu korunur. Statik ve kinematik body'lerde Transform, adım öncesi Box2D'ye aktarılır. Body'ler generation-checked handle'larla yönetilir, yalnızca root entity'lere eklenebilir ve aynı entity'de 3D `RigidBody` ile birlikte kullanılamaz. Entity silinmesi veya `World::RemoveRigidBody2D()` body kaynağını serbest bırakır. `engine.GetPhysics2D()` düşük seviyeli Box2D durum ve kuvvet işlemlerine erişim sağlar.

Çalışan SDL_GPU/Vulkan pencere örneği `StratiumEngine.2D.Demo` hedefidir. Derleme kılavuzundaki komutla başlatabilir; `--frames=120` seçeneğiyle 120 frame çizip otomatik kapatabilirsiniz.

## 9. Audio

Audio modülü miniaudio kullanır. Ses dosyaları varsayılan olarak belleğe decode edilir; `streaming=true` ile akış halinde yüklenebilir:

```cpp
const auto sound = engine.GetAudio().LoadSound("assets/audio/confirmation.wav");
if (sound) {
    engine.GetAudio().SetVolume(sound, 0.8f);
    engine.GetAudio().Play(sound);
}
```

`AudioEngine` durdurma, ses kaldırma ve master volume kontrolünü de sağlar. `Engine::Initialize()` ses aygıtını başlatır ve `Engine::Shutdown()` sesleri ve aygıtı temizler.

## 10. Assets

`AssetManager`, verilen asset root altından metin veya binary dosyaları yükler ve root içinde kalacak şekilde atomik dosya değiştirme ile `Write()` üzerinden kalıcı varlık oluşturup güncelleyebilir. Aynı normalize edilmiş yol tekrar yüklenirse cache'deki handle döner ve her yükleme bir referans edinir:

```cpp
#include "StratiumEngine/Assets/AssetManager.hpp"

Stratium::Assets::AssetManager assets;
if (!assets.Initialize({"assets"})) {
    // assets.GetLastError() başlatma hatasını verir.
}

const auto script = assets.Load("scripts/startup.lua");
if (!script) {
    // Dosya bulunamadı veya yol root dışına çıkıyor.
}
else if (const auto* data = assets.Get(script)) {
    const std::string_view source = data->GetText();
    const std::span<const std::byte> bytes = data->GetBytes();
}

if (script) {
    assets.Unload(script);
}
assets.Shutdown();
```

Mutlak yollar, `..` bileşenleri ve root dışına yönelen symlink'ler reddedilir. Son referans `Unload()` ile bırakılınca içerik bellekten çıkar; slot tekrar kullanılınca generation değişir ve eski handle geçersiz kalır. Dosyalar şu an bütünüyle belleğe yüklenir. `Engine` bir AssetManager örneğinin sahibidir ve kapatırken onu temizler; proje asset root'unu `engine.GetAssets().Initialize(config)` ile açıkça başlatın. GPU/Audio importer'ları, streaming ve async yükleme henüz eklenmemiştir.

`Write(relative_path, content)` varlığı assets root altına atomik olarak kaydeder; geçersiz/root dışına çıkan yollar reddedilir ve daha önce cache'e alınmış aynı varlığın içeriği mevcut handle'lar korunarak yenilenir. Bu API, AssetManager'ın serialize edilmiş ECS/Renderer nesnelerini değil dosya tabanlı asset içeriğini kalıcılaştırır.

`SceneSerializer` JSON şema v1 biçiminde yazar; dahili scene serializer v7 entity adını, Transform ve hierarchy bilgisini, render asset referanslarını, Physics ayarlarını, Lua Script'i, scene type, Camera, Light ve Sprite Sheet metadata/oynatma durumunu saklar. Eski 1–6 sürümlerindeki scene dosyaları okunabilir. Runtime handle'ları ve Physics hızları saklanmaz; Physics body'leri kaydedilen Transform'lardan yeniden oluşturulur. Scene başına yalnızca 2D veya 3D renderable türlerinden biri kullanılabilir. Her entity Transform taşımalıdır. Özel ECS component havuzları desteklenmez; kaydetme bunları sessizce atmak yerine hata döndürür.

Genel oyun verileri için `JsonDataSerializer`, kullanıcı payload'ını `stratium.data` formatı ve şema sürümü v1 içeren bir JSON envelope'ında saklar. JSON payload'ı obje, dizi veya skaler değer olabilir; hatalı belge ya da desteklenmeyen sürüm deserialize hatası verir ve mevcut hedef JSON değerini değiştirmez:

```cpp
nlohmann::json data{{"level", 3}, {"unlocked", nlohmann::json::array({"forest"})}};
std::string document;
std::string error;
if (!Stratium::JsonDataSerializer::Serialize(data, document, error)) {
    // Report the serialization error.
}

nlohmann::json loaded;
if (!Stratium::JsonDataSerializer::Deserialize(document, loaded, error)) {
    // Report the parse or schema validation error.
}
```

## 11. ScriptEngine entegrasyonu (ileri seviye C++)

Alpha Runtime host'u `main.lua` için `Engine` ve `ScriptEngine` yaşam döngüsünü zaten yönetir; uygulama callback'leri ve güncel `stratium.*` API'si için [Lua Runtime/Framework rehberini](LUA_GUIDE.md) kullanın. Daha düşük seviyeli kontrol gerektiğinde özel bir C++ host `ScriptEngine`'i doğrudan gömebilir:

```cpp
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

Stratium::Scripting::ScriptEngine scripts;
if (!scripts.Initialize(engine.GetWorld())) {
    // scripts.GetLastError() başlatma hatasını verir.
}

if (!scripts.Execute(R"(
    local Stratium = require("stratium")
    local entity = Stratium.Entity.create("Example")
    Stratium.Transform.set_position(
        entity, Stratium.Math.vec3(1.0, 2.0, 3.0))
)", "startup")) {
    // scripts.GetLastError() Lua hatasını ve chunk adını içerir.
}
```

Editor tarafından yönetilen entity script'leri ayrı ve mevcut Editor'a bağlı bir iş akışıdır; Alpha Runtime/Framework kullanımı için gerekli değildir. Callback'ler, kısıtlar ve uygulama API'si [Lua rehberinde](LUA_GUIDE.md) belgelenir. Lua güvenilir oyun mantığı içindir; instruction ve bellek sınırları güvenlik sandbox'ı değildir. Gömülü `ScriptEngine` kapanmadan önce bağlı `World` yaşamaya devam etmelidir.

`STRATIUM_LUA_BACKEND` değeri `AUTO`, `LUAJIT` veya `LUA54` olabilir. `AUTO`, gerekli MinGW araçları ve POSIX shell bulunduğunda LuaJIT 2.1'i, aksi halde Lua 5.4.8'i seçer. LuaJIT şu an MinGW ile sınırlıdır ve uygulamanın yanında `lua51.dll` gerektirir. Ayrıntılar için [Derleme ve test](BUILDING.md) belgesine bakın.

## Sonraki adımlar

Mevcut sınırlamalar ve planlanan geliştirmeler [Yol haritası](ROADMAP.md) dosyasında takip edilir.
