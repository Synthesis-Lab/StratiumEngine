# Stratium Engine

Stratium Engine, C++20 ile geliştirilen, strateji ve gerçek zamanlı strateji oyunlarına odaklı, modüler bir 3D oyun motorudur. Proje MIT lisanslı, açık kaynak kodlu ve ücretsizdir. MIT lisans koşulları için `LICENSE.txt` dosyasına bakın.

İlk geliştirme aşamasında Windows hedeflenmektedir. Linux ve macOS desteği sonraki geliştirme aşamalarında ele alınacaktır. Core, Graphics renderer'ını başlatıp kare döngüsünü yönetir. SDL3 ve GLM, CMake tarafından sabitlenmiş Git sürümlerinden otomatik alınır; geliştiricilerin bu kütüphaneleri ayrıca kurması gerekmez.

Geliştirme hedefleri ve mevcut ilerleme için [Yol Haritası](ROADMAP.md) dosyasına bakın.

## Mimari hedefler

- **Core:** Yalnızca motor yaşam döngüsünü ve Input, Graphics, Physics, Audio modüllerinin koordinasyonunu içerir; strateji oyunu sistemleri ayrı modüllerde geliştirilir.
- **World/ECS:** Core, ECS Registry'sini sahiplenen `World` sağlar. Entity oluşturma/yok etme World üzerinden, bileşen ve sorgu işlemleri şimdilik `World::GetRegistry()` üzerinden yapılır.
- **Input:** SDL3 event kuyruğundan klavye tuş durumu/kenar olayları, fare düğmeleri ve hareketi, tekerlek, metin ve modifier durumları alınır. `Engine::PollEvents()` her frame başında geçici giriş durumlarını temizleyip SDL olaylarını işler; pencere kapatma/quit durumuna `IsQuitRequested()` ile erişilir.
- **Graphics:** SDL_GPU Vulkan renderer ve ilk 3D triangle-list pipeline'ı eklendi. Renkli vertex'ler, MVP matrisi, depth test ve GPU vertex-buffer upload desteklenir. 2D daha sonra aynı Graphics motorunda ayrı bir pipeline olarak eklenecek; ayrı grafik motoru yapılmayacaktır. İleride kendi Vulkan grafik altyapısına geçiş planlanmaktadır.
- **Physics:** Jolt Physics ile 3D statik/dinamik/kinematik kutu ve küre gövdeleri, sabit zaman adımlı simülasyon ve temel hız/impuls/sorgu API'si. 2D düzlem fiziği için ileride Box2D kullanılabilir; özel fizik motoru hedeflenmemektedir.
- **Audio:** miniaudio ile WAV/FLAC/MP3 ses yükleme, akış olarak çalma, oynat/durdur ve ses seviyesi kontrolü.
- **Assets:** Kök dizin altında dosya tabanlı asset yükleme, path traversal koruması, içerik önbelleği ve generation-checked handle'lar.
- **Scripting:** sol2 üzerinden LuaJIT veya standart Lua 5.4. Lua script'leri World/Transform API'sinin kontrollü bir alt kümesine erişir.
- **Editor:** Dear ImGui.
- **Platformlar:** Şu an yalnızca Windows üzerinde geliştirme ve doğrulama. Linux/macOS daha sonraki geliştirme aşamalarında ele alınacak; mobil destek ileride planlanmaktadır. Konsol ve Web hedeflenmemektedir. DirectX ve Metal kullanılmayacaktır.

## Dizin yapısı

Motor modülleri `modules/` altında, kendi CMake tanımları ve kaynaklarıyla bağımsız tutulur:

```text
modules/
  core/       # Motor yaşam döngüsü ve modül koordinasyonu
  audio/      # miniaudio tabanlı ses
  ecs/        # Bağımsız entity/component registry
  graphics/   # SDL_GPU renderer ve shader'lar
  input/      # SDL3 girdi işleme
  physics/    # Jolt Physics
  assets/     # Dosya tabanlı asset cache'i ve handle yönetimi
  scripting/  # sol2 ve LuaJIT/Lua 5.4 tabanlı script çalıştırma
```

Her modül kendi `include/` ve `src/` dizinlerini barındırır; modüle özgü varlıklar (ör. shader'lar) da ilgili modülün yanında bulunur. Kök `CMakeLists.txt` modülleri bir araya getirir, `CMakePresets.json` CLion'un CMake profilleriyle kullanılabilir.

CMake modülleri build-tree'de `Stratium::Core`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::ECS`, `Stratium::Assets` ve `Stratium::Scripting` namespace alias hedefleriyle sunulur. ECS, harici runtime modüllerine bağımlı olmayan header-only bir C++20 kütüphanesidir. Assets modülü dosya sistemi dışında runtime bağımlılığı getirmez.

## World kullanımı

`Engine` kendi `World` örneğini sağlar. World entity yaşam döngüsünü yönetir; ECS Registry'ye düşük seviyeli erişim component ekleme ve sorgulama için kullanılabilir:

```cpp
auto& world = engine.GetWorld();
const auto entity = world.CreateEntity();
world.AddTransform(entity).SetLocalPosition({1.0f, 2.0f, 3.0f});

const auto parent = world.CreateEntity();
world.AddTransform(parent).SetLocalPosition({5.0f, 0.0f, 0.0f});
if (!world.SetParent(entity, parent) || !world.UpdateTransforms()) {
    // Hiyerarsi gecersizse hatayi ele al.
}

const glm::mat4 world_matrix = world.TryGetTransform(entity)->GetWorldMatrix();
```

World, generation-checked ECS entity yaşam döngüsünü, isteğe bağlı Transform bileşenlerini ve parent-child transform hiyerarşisini sağlar. Parent silinince doğrudan çocuklar parent'sız kalır ve local transform'larını korur. Component ekleme ve sorgu gibi düşük seviyeli ECS işlemleri `World::GetRegistry()` üzerinden yapılabilir. `Graphics::MeshRender` bileşeni Transform ile beraber World'a eklenirse `Engine::BeginFrame()` görünür mesh'leri otomatik çizer.

```cpp
if (!engine.Initialize()) {
    // engine.GetLastError() ile başlatma hatasını incele.
    return;
}

const Stratium::Graphics::Vertex3D triangle[] = {
    {{-0.5f, -0.5f, 0.5f}, {1.0f, 0.2f, 0.2f}},
    {{ 0.5f, -0.5f, 0.5f}, {0.2f, 1.0f, 0.2f}},
    {{ 0.0f,  0.5f, 0.5f}, {0.2f, 0.2f, 1.0f}},
};
const auto entity = engine.GetWorld().CreateEntity();
engine.GetWorld().AddTransform(entity).SetLocalPosition({0.0f, 0.0f, 0.5f});
const auto mesh = engine.GetRenderer().CreateMesh(triangle);
if (!mesh) {
    // engine.GetRenderer().GetLastError() ile mesh yükleme hatasını incele.
    engine.Shutdown();
    return;
}
engine.GetWorld().GetRegistry().Emplace<Stratium::Graphics::MeshRender>(
    entity,
    Stratium::Graphics::MeshRender{mesh});

if (engine.BeginFrame() == Stratium::Graphics::FrameResult::Ready) {
    // MeshRender bileşenleri bu BeginFrame sırasında otomatik çizilmiştir.
    engine.EndFrame();
}

engine.GetWorld().DestroyEntity(entity);
engine.GetRenderer().DestroyMesh(mesh);
engine.Shutdown();
```

`MeshRender` renderer'a ait `MeshHandle`'ı **sahiplenmez**: entity/component silinmesi GPU mesh kaynağını serbest bırakmaz; mesh `Renderer::DestroyMesh()` ile, frame dışında açıkça yok edilmelidir. Henüz kamera bileşeni olmadığından world matrix, renderer'a MVP olarak gönderilir (view/projection identity). `BeginFrame()` transform hiyerarşisini günceller ve çizim hatasında frame'i kapatıp `FrameResult::Error` döndürür; ayrıntı `Engine::GetLastError()` üzerinden okunabilir.

## Engine tick ve sabit zaman adımı

`Engine::Tick()` geçen süreyi SDL performans sayacından ölçer. Test veya harici saat kullanımı için geçen süreyi `Tick(elapsed_seconds, ...)` ile vermek mümkündür. Tick sabit aralıklı callback'leri ve Physics adımlarını çalıştırır, ardından değişken aralıklı callback'i çağırıp Transform world matrix'lerini günceller:

```cpp
Stratium::EngineTimingConfig timing_config;
timing_config.fixed_timestep = 1.0f / 60.0f;
timing_config.max_frame_delta = 0.25f;
timing_config.max_fixed_steps_per_frame = 8;

if (!engine.Initialize({}, timing_config)) {
    // engine.GetLastError() ile başlatma hatasını incele.
}

Stratium::TickCallbacks callbacks;
callbacks.fixed_update = [](Stratium::World& world, float fixed_delta) {
    // Sabit zaman adımındaki oyun/fizik öncesi işlemler.
};
callbacks.update = [](Stratium::World& world, float frame_delta) {
    // Kare başına değişken zaman adımındaki işlemler.
};

Stratium::EngineTiming timing;
if (!engine.Tick(callbacks, &timing)) {
    // engine.GetLastError() ile tick hatasını incele.
}
```

Uzun kareler `max_frame_delta` ile sınırlanır ve kare başına sabit güncelleme sayısı `max_fixed_steps_per_frame` ile sınırlandırılır. Atılan süre ve render interpolasyonu için `EngineTiming` raporlanır. `Tick()` kullanırken Physics'i ayrıca `StepPhysics()` ile ilerletmeyin; doğrudan frame kontrolünde eski `PollEvents()`/`StepPhysics()`/`BeginFrame()`/`EndFrame()` API'leri kullanılmaya devam edilebilir.

## ECS kullanımı

ECS, generation kontrollü entity handle'ları ve sparse-set bileşen havuzları sağlar. Entity yok edildiğinde ona ait tüm bileşenler kaldırılır; aynı slot tekrar kullanılsa bile eski handle geçersiz kalır.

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

`Each` sırasında entity/component yapısını değiştiren çağrılar `std::logic_error` ile reddedilir; yalnızca mevcut component verileri değiştirilebilir. ECS testleri CTest ile `cmake --build --preset windows-debug --target test` komutuyla çalıştırılabilir.

## Girdi kullanımı

Her oyun döngüsünde `PollEvents()` çağrısı SDL3 olaylarını toplar ve o frame'e ait giriş kenarlarını günceller. Basılı tuş durumu frame'ler arasında korunur; `WasKeyPressed` ve `WasKeyReleased` yalnızca ilgili frame için true olur.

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

## İlk 3D çizim

`Stratium::Engine` Graphics renderer'ını başlatır. Üçgen-list mesh'leri vertex başına konum/renk ile oluşturabilir, her karede bir model-view-projection matrisiyle çizebilirsiniz. Vertex ve fragment shader'ları Vulkan SDK içindeki `glslc` kullanılabiliyorsa derleme sırasında SPIR-V'e çevrilir; SDK yoksa depodaki SPIR-V shader'ları kullanılır. SDK kurulu olduğu halde önceden derlenmiş shader'ları kullanmak için `STRATIUM_RECOMPILE_SHADERS=OFF` ayarlanabilir.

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

Bu, ilk 3D pipeline temelidir; kamera/scene yönetimi, materyaller, indeksli geometri ve 2D pipeline henüz eklenmedi. 2D pipeline daha sonra aynı Renderer ve SDL_GPU motorunu kullanacaktır.

## Fizik kullanımı

Physics modülü Jolt Physics v5.3.0'ı CMake `FetchContent` ile indirip derler; ilk yapılandırma sırasında ağ erişimi gerekir. Aşağıdaki örnek, yerçekimi altında bir dinamik kutu oluşturup sabit zaman adımlı fiziği çalıştırır:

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

`PhysicsWorld` ayrıca statik zeminler, küreler, gövde kaldırma, doğrusal hız ayarlama ve impuls uygulamayı destekler. `Engine::Initialize()` Physics'i başlatır; `Engine::Shutdown()` kapatır. Simülasyon adımı oyun döngüsünden açıkça `StepPhysics(delta_seconds)` ile çağrılır.

Entity'ye fizik bağlamak için önce Transform ekleyin, sonra `World::AddRigidBody()` kullanın. Dynamic gövdelerde Physics simülasyonu Transform'un konum/dönüşünü günceller; Static ve Kinematic gövdelerde Transform, her sabit Physics adımından önce gövdeye aktarılır:

```cpp
const auto entity = engine.GetWorld().CreateEntity();
engine.GetWorld().AddTransform(entity).SetLocalPosition({0.0f, 4.0f, 0.0f});

Stratium::Physics::BodySettings body_settings;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
const auto* body = engine.GetWorld().AddRigidBody(entity, body_settings);
if (!body) {
    // engine.GetLastError() ile Physics/body oluşturma hatasını incele.
}

engine.StepPhysics(1.0f / 60.0f); // Bir sabit Physics adımı çalıştırıp Transform'u senkronize eder.
const auto position = engine.GetWorld().TryGetTransform(entity)->GetLocalPosition();

engine.GetWorld().DestroyEntity(entity); // Bağlı Physics body de serbest bırakılır.
```

Physics body'leri transform hiyerarşisinde root entity olmalıdır; body eklenmiş entity'yi parent yapmak reddedilir. Dynamic body'nin Transform'u Physics otoritesindedir; Static/Kinematic Transform değişiklikleri Physics'e aktarılır. `World::RemoveRigidBody()` body kaynağını serbest bırakır. `World::GetRegistry().Remove<RigidBody>()` yerine bu metodu kullanın; `MeshRender` gibi `RigidBody` da Physics handle'ının sahibi World tarafından yönetilir. Entity başına collider scale'i henüz Transform scale'inden otomatik uygulanmaz.

## Ses kullanımı

Audio modülü miniaudio v0.11.26'yı CMake `FetchContent` ile indirip projeye bağlar; miniaudio'yu sisteme kurmak gerekmez. Kısa efektleri belleğe çözmek veya büyük/uzun dosyaları akış olarak çalmak mümkündür:

```cpp
const auto sound = engine.GetAudio().LoadSound("assets/audio/confirmation.wav");
if (sound) {
    engine.GetAudio().SetVolume(sound, 0.8f);
    engine.GetAudio().Play(sound);
}
```

`AudioEngine` ayrıca durdurma, ses kaldırma ve master volume kontrolünü sağlar. `LoadSound(path, true)` dosyayı akış halinde yükler; varsayılan `false` seçeneği dosyayı decode ederek yükler. `Engine::Initialize()` ses aygıtını başlatır, `Engine::Shutdown()` sesleri ve aygıtı temizler.

## Asset yönetimi

`Stratium::Assets::AssetManager` bir asset kök dizininden metin veya ikili dosya yükler. Aynı normalize edilmiş yol tekrar yüklendiğinde cache'deki aynı handle döner ve her `Load()` bir referans edinir; asset son referans `Unload()` ile bırakıldığında serbest kalır. Eski handle'lar generation kontrolüyle geçersiz kalır:

```cpp
#include "StratiumEngine/Assets/AssetManager.hpp"

Stratium::Assets::AssetManager assets;
if (!assets.Initialize({"assets"})) {
    // assets.GetLastError() başlatma hatasını verir.
}

const auto script = assets.Load("scripts/startup.lua");
if (!script) {
    // Asset yoksa veya yol kök dizinin dışına çıkıyorsa hata verilir.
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

Yollar asset köküne göreli olmalıdır; mutlak yollar ve `..` bileşenleri reddedilir, symlink ile kök dışına çıkış da engellenir. Dosyalar şimdilik bütünüyle belleğe alınır; GPU mesh/texture ve Audio kaynaklarına özgü importer, streaming ve async yükleme sonraki asset aşamalarında eklenecektir. Bu modül şu an bağımsızdır; asset kökünü uygulama başlatırken açıkça verin.

## Lua scripting

`Stratium::Scripting::ScriptEngine`, sol2 ile Lua runtime'ını yönetir. Başlangıçta LuaJIT, CMake ile seçilebilir; World erişimi şu an entity oluşturma/yok etme ve Transform local position okuma/yazma ile sınırlıdır:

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

`ExecuteFile(path)` host tarafından verilen dosyayı çalıştırır. Lua ortamında yalnızca base, math, string ve table kütüphaneleri varsayılan olarak açılır; `io`, `os`, `debug`, `package`, `dofile` ve `loadfile` sunulmaz. Coroutine kütüphanesi `ScriptConfig` ile isteğe bağlıdır. Bu kısıtlama genel amaçlı güvenlik sandbox'ı değildir; yalnızca güvenilen oyun script'lerini çalıştırın. ScriptEngine kapatılmadan önce bağlı `World` nesnesinin yaşamaya devam etmesi gerekir.

`STRATIUM_LUA_BACKEND` CMake seçeneği `AUTO`, `LUAJIT` veya `LUA54` değerlerini alır. `AUTO`, MinGW, `mingw32-make` ve LuaJIT'in Makefile'ı için gereken POSIX shell (ör. Git for Windows) bulunduğunda LuaJIT 2.1'i; aksi halde Lua 5.4.8'i seçer. LuaJIT backend'i şu an MinGW ile sınırlıdır ve POSIX shell gerektirir; LuaJIT DLL'si uygulama executable'ının yanına dağıtılmalıdır. sol2 ve Lua runtime kaynakları yapılandırma sırasında otomatik indirilir.

## Gereksinimler

- CLion ile gelen CMake (veya CMake 3.21+), ilk yapılandırmada SDL3, GLM, Jolt, miniaudio ve seçilen Lua runtime kaynaklarını indirmek için internet erişimi
- C++20 destekleyen MSVC, GCC veya Clang
- Windows ve Ninja
- SDL3/GLM ayrı kurulumu gerekmez. Vulkan SDK build için isteğe bağlıdır; kuruluysa GLSL shader'larını `glslc` ile yeniden derleyebilir.

SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0` ve miniaudio `0.11.26` sürümleri CMake `FetchContent` ile sabitlenmiştir. SDL_GPU renderer'ı Vulkan backend'ini seçer; SDK olmadan da yapılandırma ve build yapılabilir, ancak çalıştırma zamanında Vulkan destekleyen grafik sürücüsü gerekir. `STRATIUM_VULKAN_SDK_ROOT` veya `VULKAN_SDK`, isteğe bağlı olarak `glslc` aracını bulmak için kullanılabilir.

## Derleme

CLion'da `windows-debug` veya `windows-release` CMake preset'ini seçin; IDE'nin gömülü CMake ve Ninja araçları kullanılabilir. Linux/macOS preset'leri şu an yapılandırılmamıştır.

Windows'ta CLion dışından PowerShell ile:

```powershell
$cmake = "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe"
$ninja = "$env:LOCALAPPDATA\Programs\CLion\bin\ninja\win\x64\ninja.exe"
& $cmake --preset windows-debug -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug
```

Linux/macOS'ta CLion'un CMake profili veya sisteminizde kurulu Ninja ile karşılık gelen preset'i kullanın.

## Katkı

Öneri ve hata bildirimleri için issue açabilir veya pull request gönderebilirsiniz.
