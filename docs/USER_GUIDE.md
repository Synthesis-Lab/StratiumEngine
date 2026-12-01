# Öğrenme rehberi ve kullanım kılavuzu

Bu rehber motorun mevcut API yüzeyini küçük adımlarla tanıtır. Örneklerdeki `engine`, başlatılmış bir `Stratium::Engine` örneğini ifade eder. Motorun ilk geliştirme hedefi Windows'tur. Yapılandırma ve derleme için [Derleme ve test](BUILDING.md) belgesine bakın.

## 1. Modüller ve mimari

Motor modülleri `modules/` altında bağımsız CMake hedefleri olarak düzenlenir:

| Modül | Sorumluluk |
|---|---|
| Core | Engine yaşam döngüsü, World koordinasyonu ve zamanlama |
| ECS | Generation-checked entity'ler ve sparse-set component havuzları |
| Graphics | SDL_GPU tabanlı ilk 3D mesh çizimi |
| Input | SDL3 klavye, fare ve event kuyruğu |
| Physics | Jolt Physics ile 3D rigid body simülasyonu |
| Audio | miniaudio ile ses yükleme ve oynatma |
| Assets | Kök dizin kısıtlı dosya yükleme ve bellek içi cache |
| Scripting | sol2 üzerinden LuaJIT veya Lua 5.4 çalıştırma |

Build ağacında modüller `Stratium::Core`, `Stratium::ECS`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::Assets` ve `Stratium::Scripting` hedefleriyle sunulur.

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

`Graphics::MeshRender` bileşeni Transform'lu entity'ye eklendiğinde `Engine::BeginFrame()` görünür mesh'i otomatik çizer. Component, renderer'a ait `MeshHandle`'ı sahiplenmez; entity silmek GPU kaynağını serbest bırakmaz. Mesh'i `Renderer::DestroyMesh()` ile frame dışında serbest bırakın. Henüz kamera bileşeni bulunmadığından World matrisi MVP olarak kullanılır ve view/projection identity'dir. Mevcut renderer'da kamera, materyal sistemi, indeksli geometri ve 2D pipeline henüz yoktur.

Shader'lar için `glslc` kullanılabiliyorsa GLSL, build sırasında SPIR-V'e çevrilir; değilse repodaki önceden derlenmiş shader'lar kullanılır. Ayrıntılar için [Derleme ve test](BUILDING.md) belgesine bakın.

## 7. Physics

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

## 8. Audio

Audio modülü miniaudio kullanır. Ses dosyaları varsayılan olarak belleğe decode edilir; `streaming=true` ile akış halinde yüklenebilir:

```cpp
const auto sound = engine.GetAudio().LoadSound("assets/audio/confirmation.wav");
if (sound) {
    engine.GetAudio().SetVolume(sound, 0.8f);
    engine.GetAudio().Play(sound);
}
```

`AudioEngine` durdurma, ses kaldırma ve master volume kontrolünü de sağlar. `Engine::Initialize()` ses aygıtını başlatır ve `Engine::Shutdown()` sesleri ve aygıtı temizler.

## 9. Assets

`AssetManager`, verilen asset root altından metin veya binary dosyaları yükler. Aynı normalize edilmiş yol tekrar yüklenirse cache'deki handle döner ve her yükleme bir referans edinir:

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

Mutlak yollar, `..` bileşenleri ve root dışına yönelen symlink'ler reddedilir. Son referans `Unload()` ile bırakılınca içerik bellekten çıkar; slot tekrar kullanılınca generation değişir ve eski handle geçersiz kalır. Dosyalar şu an bütünüyle belleğe yüklenir. Asset Manager Engine tarafından otomatik sahiplenilmez; root dizinini uygulama başlangıcında açıkça verin. GPU/Audio importer'ları, streaming ve async yükleme henüz eklenmemiştir.

## 10. Lua scripting

`ScriptEngine`, sol2 ile seçilen Lua runtime'ını çalıştırır. Şu an Lua'ya açılan World API'si entity oluşturma/silme ve Transform local position okuma/yazma ile sınırlıdır:

```cpp
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

Stratium::Scripting::ScriptEngine scripts;
if (!scripts.Initialize(engine.GetWorld())) {
    // scripts.GetLastError() başlatma hatasını verir.
}

if (!scripts.Execute(R"(
    local entity = Stratium.create_entity()
    Stratium.set_position(entity, 1.0, 2.0, 3.0)
)", "startup")) {
    // scripts.GetLastError() Lua hatasını ve chunk adını içerir.
}
```

`ExecuteFile(path)` host tarafından verilen dosyayı çalıştırır. Varsayılan olarak base, math, string ve table kütüphaneleri açılır; `io`, `os`, `debug`, `package`, `dofile` ve `loadfile` açılmaz. Coroutine kütüphanesi `ScriptConfig` ile isteğe bağlıdır. Bu kısıtlama güvenlik sandbox'ı değildir; yalnızca güvenilen script'leri çalıştırın. `ScriptEngine` kapatılmadan önce bağlı `World` yaşamaya devam etmelidir.

`STRATIUM_LUA_BACKEND` değeri `AUTO`, `LUAJIT` veya `LUA54` olabilir. `AUTO`, gerekli MinGW araçları ve POSIX shell bulunduğunda LuaJIT 2.1'i, aksi halde Lua 5.4.8'i seçer. LuaJIT şu an MinGW ile sınırlıdır ve uygulamanın yanında `lua51.dll` gerektirir. Ayrıntılar için [Derleme ve test](BUILDING.md) belgesine bakın.

## Sonraki adımlar

Mevcut sınırlamalar ve planlanan geliştirmeler [Yol haritası](ROADMAP.md) dosyasında takip edilir.
