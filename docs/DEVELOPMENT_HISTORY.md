# Stratium Engine development history

This document records the project's development decisions, implementation milestones, validation history, and current direction. It is intended to give future contributors and AI coding sessions enough context to continue work without treating prototypes as finished production features.

**Languages:** [Türkçe](#türkçe) | [English](#english)

## Türkçe

### Projenin amacı ve kapsamı

Stratium Engine, C++20 ile geliştirilen; strateji ve gerçek zamanlı strateji oyunlarına odaklanan modüler, açık kaynaklı, 2D ve 3D oyun geliştirmeyi hedefleyen bir oyun motorudur. Proje MIT lisanslıdır ve erken geliştirme aşamasındadır. Birincil geliştirme ve doğrulama hedefi Windows'tur. Mobil ilk hedef değildir; konsol, Web, DirectX ve Metal şu anki kapsamda yoktur.

Bu motor geliştirme sürecinde modüller önce çalışır prototip/temel API seviyesine getirilmektedir. Yol haritasında “tamamlandı” görünen temel altyapılar üretim kalitesinde tüm iş akışlarının tamamlandığı anlamına gelmez.

### Mimari ve teknoloji kararları

| Alan | Karar |
|---|---|
| Dil ve build | C++20, CMake, Ninja; Windows'ta CLion ile gelen araç zinciriyle de çalışacak şekilde yapılandırma |
| Modüler yapı | `modules/` altında bağımsız kütüphaneler; CMake alias'ları `Stratium::` ad alanında |
| Core ve entity modeli | Core sahipliğinde `World`, header-only `Stratium::ECS`, generation-checked entity handle'ları |
| Grafik | SDL3 `SDL_GPU`; 2D/3D pipeline'lar, backend açıkça Vulkan olarak seçilir. Şu an özel Vulkan renderer yazılmıyor |
| 3D fizik | Jolt Physics |
| 2D fizik | Box2D |
| Ses ve girdi | miniaudio ve SDL3 |
| Scripting | sol2 binding katmanı; LuaJIT ve Lua 5.4 backend seçenekleri |
| Asset yönetimi | Engine sahipliğinde, asset root'u altında dosya yükleyen başlangıç modülü |
| Editör | Gelecek aşama; Dear ImGui planlanıyor |

Modüllerin CMake hedefleri `Stratium::Core`, `Stratium::ECS`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::Assets` ve `Stratium::Scripting` şeklindedir.

### Geliştirme aşamaları

#### 1. Modüler temel ve Core sadeleştirmesi

Proje CMake modüllerine ayrıldı. Önceki sürümden kalan Core tekrarları ve gereksiz bileşenler temizlenerek Core motor yaşam döngüsü, ortak tipler/yapılandırma, loglama ve modüller arası koordinasyon odağına alındı.

#### 2. ECS, World ve Transform

- Header-only ECS; generation-checked entity'ler, sparse-set component havuzları, sorgu/iterasyon ve testlerle eklendi.
- `World`, ECS Registry sahipliğini ve entity yaşam döngüsünü üstlendi.
- `Transform`, local position/rotation/scale, parent-child hiyerarşisi ve cache'lenen world matrix ile eklendi.
- Parent döngüleri reddedilir. Parent silinince çocuklar parent olmadan kalıp local Transform değerlerini korur.
- `Registry::Each` sırasında yapısal değişiklik `std::logic_error` ile reddedilir. Deferred command buffer henüz yoktur.

#### 3. Zamanlama ve Engine döngüsü

- `FixedStepClock`, frame delta sınırı, fixed step sınırı, atılan süre ve interpolation alpha hesabını sağlar.
- `Engine::Tick()` gerçek SDL performans sayacını kullanabilir veya test/harici saat için elapsed time alabilir.
- Fixed callback ve fizik adımları variable update'ten önce; Transform world matrix güncellemesi update sonrasında yapılır.
- Render interpolation alpha hesaplanır/raporlanır ama renderer'da henüz kullanılmaz.

#### 4. SDL3 input ve SDL_GPU grafik temeli

- SDL3 event/input yönetimi; klavye, mouse, frame başına geçici input durumu ve quit isteği eklendi.
- SDL_GPU `Renderer`, SDL GPU aygıtını `"vulkan"` backend'iyle oluşturur ve seçilen backend'in gerçekten Vulkan olduğunu doğrular.
- İlk 3D pipeline triangle-list `Vertex3D` (position/color) verisini, MVP matrisiyle ve derinlik testi/yazımı açık olarak çizer.
- `MeshRender` ECS component'i non-owning `MeshHandle` ve visibility tutar. `Engine::BeginFrame()` Transform + `MeshRender` entity'lerini otomatik çizer.
- Perspektif kamera ve viewport temeli vardır. Material, texture, lighting/normals, indexed geometry ve culling/batching henüz yoktur. Kamera matrisini uygulama oluşturur.

#### 5. Jolt 3D fizik senkronizasyonu

- Jolt body'leri için static/kinematic/dynamic tipler, box/sphere şekilleri, durum okuma ve kuvvet/hız işlemleri eklendi.
- Core `RigidBody`, World ve Jolt body handle/settings yaşam döngüsünü bağlar.
- Dynamic body pozisyon/dönüşü fizik adımından sonra Transform'a yazılır. Static/kinematic Transform, adım öncesinde fiziğe aktarılır.
- Physics body entity'leri Transform hiyerarşisinde root olmalıdır. Entity silinmesi body'yi temizler.
- World fizik dünyasını detach/reattach edebilir ve body'leri yeniden oluşturabilir.

#### 6. Audio ve modül bağımlılıkları

- miniaudio üzerinden ses yükleme/oynatma, streaming seçeneği, ses ve aygıt lifecycle'ı eklendi.
- SDL3, GLM, Jolt ve miniaudio CMake FetchContent ile sabitlenmiş sürümlerden alınır; sistem SDK'sı kurma gereksinimi azaltıldı.
- Vulkan SDK build için zorunlu değildir. `glslc` bulunursa GLSL shader'lar derlenir, yoksa depodaki SPIR-V kullanılır.

#### 7. Lua scripting

- `Stratium::Scripting`, sol2 ile Lua runtime'ını bağlar ve Engine `World`/Transform için başlangıç API'si sunar.
- `STRATIUM_LUA_BACKEND=AUTO|LUAJIT|LUA54` seçimi kullanılır. AUTO, ortam uygun olduğunda LuaJIT; değilse Lua 5.4 seçer.
- LuaJIT kaynak kodu sabit commit'e, sol2 `v3.5.0`, standart Lua `v5.4.8` sürümüne sabitlendi.
- LuaJIT MinGW derlemesinde upstream Makefile'ın `uname` ve POSIX shell varsayımlarından kaynaklanan hata görüldü. CMake'e Git for Windows POSIX shell keşfi, `SHELL`, `OS=Windows` ve `HOST_MSYS=mingw` ayarları eklendi. Açık LuaJIT seçimi için gereken araçlar yoksa configure hata verir.
- Windows testlerinin çalışması için gereken MinGW runtime DLL'leri test hedeflerinin yanına kopyalanır.
- Lua'nın kendi garbage collector'ı korunur; Lua heap'ini elle yönetme varsayılan yaklaşım değildir. İleride bellek ölçümü/limitleri Lua allocator callback'iyle ele alınabilir.
- `io`, `os`, `debug`, `package`, `dofile` ve `loadfile` gibi erişimler varsayılan script ortamına açılmaz; bu sınırlama güvenlik sandbox'ı değildir.
- Aynı script API'sinin LuaJIT/Lua 5.4 üzerinde uyumu ayrıca gözetilmelidir; sol2 dil/runtime farklarını ortadan kaldırmaz.

#### 8. Asset yönetimi

- `Stratium::Assets` asset root altında metin/binary dosyaları tamamen belleğe yükler.
- Normalize edilmiş path cache'i, referans sayımı ve generation-checked handle'lar vardır.
- Mutlak path, `..` traversal ve root dışına çıkan symlink reddedilir.
- Engine bir AssetManager örneğinin sahibidir; proje asset root'u açıkça initialize edilmelidir. GPU/Audio importer, streaming ve async loading sonraki geliştirmelerdir.

#### 9. 2D grafik ve Box2D

- SDL_GPU Vulkan renderer'a 2D triangle-list pipeline eklendi. `Vertex2D`, RGBA vertex rengi içerir; pipeline alpha blend yapar ve depth test/write kullanmaz.
- `CreateMesh2D` ve `DrawMesh2D` 2D mesh API'leridir; projection matrisini çağıran taraf sağlar.
- GLSL shader'ları `glslc` ile derlenebilir; Vulkan SDK'sız fallback için precompiled SPIR-V depoda tutulur.
- Box2D `v2.4.1` ayrı bir `Physics2DWorld` olarak eklendi; fixed-step, box/circle fixture, static/kinematic/dynamic body ve generation-checked handle içerir.
- Core `RigidBody2D` ve `World::AddRigidBody2D()` physics ile ECS/Transform'u bağlar. 2D koordinatları Transform'un XY'si, düzlem dışı Z konumu korunur; rotation quaternion'ından Z açısı alınır.
- Dynamic body XY/rotation fizik adımından sonra Transform'a döner; static/kinematic Transform adım öncesi Box2D'ye gider. Body'ler root entity olmalı ve aynı entity'de 3D `RigidBody` ile birlikte kullanılamaz.
- `OrthographicCamera` viewport'a göre view-projection üretir. `MeshRender2D` ve `Engine::BeginFrame2D()` World/Transform tabanlı çizim sağlar; renderable'lar layer artan sırada çizilir.
- Texture/sprite, batching ve texture importer henüz yoktur.

#### 10. Gerçek Vulkan penceresinde 2D/3D kalite kontrolü

- `StratiumEngine.2D.Demo`, Box2D zemin ve dinamik kutuyu SDL_GPU Vulkan penceresinde çizer. `--frames=120` ile otomatik smoke run yapıp physics state ile Transform senkronizasyonunu doğrular.
- `StratiumEngine.3D.Demo`, perspektif kamera matrislerini uygulama tarafında oluşturur; dönen renkli küpü `DrawMesh()` ile, ECS üçgenini `MeshRender` otomatik yolu ile çizer.
- `StratiumEngine.2D.Renderer.Demo`, renkli şekilleri artık `MeshRender2D`, orthographic camera ve ECS layer sırasıyla çizer.
- Bu demolar yalnızca headless derleme değildir: çalışma sırasında `SDL_GPU driver: vulkan` yazdırır ve swapchain frame'lerini sunar.
- Son doğrulamada 3D demo `--frames=120` ile `Presented 120 Vulkan frames with perspective 3D and ECS MeshRender.` çıktısını verdi. 2D demo 120 Vulkan frame ve dinamik body/Transform senkronizasyonunu doğruladı.
- Her iki örnekte piksel bazlı görüntü/screenshot karşılaştırması yoktur; doğrulama Vulkan backend seçimi, render çağrıları, frame sunumu ve 2D physics Transform değerlerini kapsar.

#### 11. Editör runtime sözleşmeleri ve Scene v2

- 2D renderer `OrthographicCamera`, `MeshRender2D` ve `Engine::BeginFrame2D()` ile viewport-aware World/Transform çizimi sağlar; çizim layer artan sırada yapılır.
- SceneSerializer v2, entity adı/Transform/hiyerarşisine ek olarak 2D/3D renderable asset ID'lerini, görünürlük ve 2D layer değerlerini saklar. GPU handle'ları saklanmaz; editör yüklemeden sonra asset ID'lerini çözümleyip handle'ları tekrar bağlamalıdır. v1 Transform-only dosyaları okunur.
- Deserialize yeni Registry'yi staging World'de kurup doğrular, sonra mevcut World'u değiştirir. Physics ve özel component havuzları açıkça reddedilir.
- Opsiyonel `StratiumEngine.Editor.Backend.Demo`, Dear ImGui v1.92.5'in SDL3/SDL_GPU backend'lerini gerçek Vulkan render pass'inde doğrular. Backend buffer hazırlığı render pass başlamadan önce pre-render callback ile yapılır.
- Backend demo yalnızca entegrasyon/smoke örneğidir; hierarchy, inspector, asset çözümleyici veya tam editör değildir.

### Build ve test geçmişi

- Windows Debug ve Release yapılandırmalarında, modül ilerlemeleri sırasında build ve CTest tekrar tekrar çalıştırıldı.
- LuaJIT ve Lua 5.4 backend'leri önceki geliştirme sırasında derlenip scripting testleriyle doğrulandı.
- Vulkan SDK ortamdan kaldırılarak shader fallback yolu ayrıca configure/build edildi.
- Güncel doğrulamada Debug ve Release build başarılı; her yapılandırmada CTest **11/11** geçti. 2D renderer, 2D Physics, 3D renderer ve 3D Physics demoları 120 Vulkan frame çalıştı. Opsiyonel Dear ImGui backend hedefi de derlendi ve 120 Vulkan frame çizdi.
- `git diff --check` ve dokümantasyon içi yerel Markdown link kontrolü son değişikliklerde temiz geçti.
- Render penceresi smoke test komutları [Derleme ve test](BUILDING.md) içinde; API örnekleri [Kullanım kılavuzu](USER_GUIDE.md) içinde bulunur.

### Şu anki durum ve önemli ayrım

Bu belge, proje prototiplerinin ve geçmiş kararların bağlamıdır; tüm modüllerin stable/production-ready olduğu iddiası değildir. Hem 2D hem 3D temelleri ve ImGui backend bağlantısı testlidir; editör arayüzü, asset çözümleme iş akışı, tam Physics scene persistence ve içerik üretim araçları tamamlanmamıştır.

Son geliştirme bağlamında 2D/3D Vulkan demo hedefleri, 2D body-Transform senkronizasyonu, ilgili testler ve iki dilli docs güncellemeleri çalışma ağacında olabilir. Yeni bir sohbette devam etmeden önce `git status --short` kontrol edilmeli; değişiklikler commit edilmiş varsayılmamalı ve mevcut kullanıcı değişiklikleri korunmalıdır.

### Önerilen bir sonraki aşama: Dear ImGui Editör MVP

Tüm modülleri editörden önce bitirmek yerine editörün doğrudan tüketeceği sözleşmeleri önce sağlamlaştırıp editör geliştirmeye erken başlanması kararlaştırıldı:

1. Editör MVP kapsamını ve kabul ölçütlerini belirle: Vulkan viewport, entity hierarchy, Transform inspector, Play/Pause, sürümlü scene save/load, hata/çıktı paneli.
2. Bu kapsamın gerekli asgari arayüzlerini belirle: kamera/projection; Engine/World lifecycle; AssetManager ve GPU kaynak sahipliği/serbest bırakma; scene serialization ve açık hata yönetimi.
3. 2D/3D viewport, hierarchy, Transform inspector, Play/Pause, asset-ID çözümleme ve scene save/load akışlarını Dear ImGui uygulamasına bağla.
4. Gerçek editör kullanımı sırasında ortaya çıkan ihtiyaçları regresyon testleriyle yinelemeli çöz.

“Kararlı” burada tüm modül özelliklerinin bitmesi değil; editörün kullandığı arayüzlerin davranışının açık, test edilebilir ve kaynak yaşam döngüsünün güvenilir olması demektir. Texture/sprite/batching, Lua hot reload, ileri asset pipeline ve Linux/macOS hedefleri bu ilk editör MVP'sinin önkoşulu değildir.

### Önemli dosya yolları

- `CMakeLists.txt`, `CMakePresets.json` — platform, FetchContent bağımlılıkları, build preset'leri.
- `modules/core/` — Engine, World, Transform, 3D/2D rigid-body ECS bağlantısı ve testler.
- `modules/ecs/` — header-only ECS.
- `modules/graphics/` — SDL_GPU renderer, 2D/3D shader'lar ve precompiled SPIR-V.
- `modules/physics/` — Jolt 3D ve Box2D 2D physics.
- `modules/scripting/` — sol2 ve Lua runtime seçimi.
- `modules/assets/` — root-restricted file assets.
- `examples/2DPhysicsDemo.cpp`, `examples/3DRendererDemo.cpp` — gerçek Vulkan pencere smoke test'leri.
- `docs/BUILDING.md`, `docs/USER_GUIDE.md`, `docs/ROADMAP.md`, `docs/CONTRIBUTING.md` — mevcut rehberler ve yön.

## English

### Project purpose and scope

Stratium Engine is a modular, open-source C++20 game engine targeting both 2D and 3D game development, focused on strategy and real-time strategy games. It is distributed under the MIT license and is in early development. Windows is the primary development and validation target. Mobile is not an initial target; consoles, Web, DirectX, and Metal are outside current scope.

Subsystems are being built first as working prototypes/foundational APIs. A completed foundation in the roadmap does not mean every production workflow for that subsystem is complete.

### Architecture and technology decisions

| Area | Decision |
|---|---|
| Language/build | C++20, CMake, Ninja; configured to work with the CLion-bundled toolchain on Windows |
| Modular structure | Independent libraries under `modules/`, CMake aliases in the `Stratium::` namespace |
| Core/entity model | Core-owned `World`, header-only `Stratium::ECS`, generation-checked entity handles |
| Graphics | 2D/3D pipelines on SDL3 `SDL_GPU`, explicitly using the Vulkan backend; no custom Vulkan renderer is being written currently |
| 3D physics | Jolt Physics |
| 2D physics | Box2D |
| Audio/input | miniaudio and SDL3 |
| Scripting | sol2 bindings with LuaJIT and Lua 5.4 backend options |
| Asset management | Engine-owned initial file-loading module rooted at a configured asset directory |
| Editor | Future phase; Dear ImGui is planned |

Module targets are `Stratium::Core`, `Stratium::ECS`, `Stratium::Graphics`, `Stratium::Input`, `Stratium::Physics`, `Stratium::Audio`, `Stratium::Assets`, and `Stratium::Scripting`.

### Development milestones

#### 1. Modular foundation and Core cleanup

The project was split into CMake modules. Legacy Core duplication and unnecessary components were removed, keeping Core focused on engine lifecycle, common types/configuration, logging, and cross-module coordination.

#### 2. ECS, World, and Transform

- A header-only ECS was added with generation-checked entities, sparse-set component pools, queries/iteration, and tests.
- `World` owns the ECS Registry and entity lifecycle.
- `Transform` provides local position/rotation/scale, parent-child hierarchy, and cached world matrices.
- Parent cycles are rejected. When a parent is destroyed, children become roots and keep their local Transform values.
- Structural changes during `Registry::Each` throw `std::logic_error`. A deferred command buffer is not available yet.

#### 3. Timing and the Engine loop

- `FixedStepClock` provides frame-delta clamping, fixed-step limits, dropped-time reporting, and interpolation alpha.
- `Engine::Tick()` can use SDL's performance counter or accept elapsed time for tests/external clocks.
- Fixed callbacks and physics steps run before variable update; Transform world matrices are updated afterward.
- Render interpolation alpha is calculated/reported but is not consumed by the renderer yet.

#### 4. SDL3 input and SDL_GPU graphics foundation

- SDL3 input/event management includes keyboard, mouse, per-frame transient state, and quit requests.
- The SDL_GPU `Renderer` creates its device using the `"vulkan"` backend and verifies that the selected backend is Vulkan.
- The initial 3D pipeline draws triangle-list `Vertex3D` (position/color) data with an MVP matrix and depth test/write enabled.
- The `MeshRender` ECS component stores a non-owning `MeshHandle` and visibility. `Engine::BeginFrame()` automatically draws entities with Transform + `MeshRender`.
- Perspective camera and viewport foundations are available. Materials, textures, lighting/normals, indexed geometry, and culling/batching are not available yet. The application builds camera matrices.

#### 5. Jolt 3D physics synchronization

- Jolt bodies support static/kinematic/dynamic motion, box/sphere shapes, state queries, and velocity/force operations.
- Core `RigidBody` and `World` connect ECS lifecycle/settings to Jolt body handles.
- Dynamic body position/rotation are written to Transform after a physics step. Static/kinematic Transforms are copied to physics before stepping.
- Physics body entities must be roots in the Transform hierarchy. Destroying an entity releases its body.
- World can detach/reattach its physics world and recreate bodies.

#### 6. Audio and module dependencies

- miniaudio sound loading/playback, streaming option, and device/resource lifecycle were added.
- SDL3, GLM, Jolt, and miniaudio are fetched at pinned versions through CMake FetchContent, reducing system SDK prerequisites.
- The Vulkan SDK is not required to build. If `glslc` is available GLSL shaders are compiled; otherwise checked-in SPIR-V is used.

#### 7. Lua scripting

- `Stratium::Scripting` uses sol2 to bind the Lua runtime and exposes an initial Engine `World`/Transform API.
- `STRATIUM_LUA_BACKEND=AUTO|LUAJIT|LUA54` selects the backend. AUTO uses LuaJIT when the environment supports it and otherwise selects Lua 5.4.
- LuaJIT source is pinned to a commit, sol2 to `v3.5.0`, and standard Lua to `v5.4.8`.
- MinGW LuaJIT builds exposed upstream Makefile assumptions about `uname` and a POSIX shell. CMake now discovers a Git for Windows POSIX shell and passes `SHELL`, `OS=Windows`, and `HOST_MSYS=mingw`. Explicit LuaJIT selection fails configuration if required tools are missing.
- Required MinGW runtime DLLs are copied beside Windows test executables.
- Lua's own garbage collector is retained; manually managing the Lua heap is not the default approach. Memory accounting/limits can later use Lua's allocator callback.
- `io`, `os`, `debug`, `package`, `dofile`, and `loadfile` are not exposed by default; this restriction is not a security sandbox.
- LuaJIT/Lua 5.4 script API compatibility must be considered; sol2 does not erase language/runtime differences.

#### 8. Asset management

- `Stratium::Assets` loads text/binary files completely into memory under a configured asset root.
- It provides normalized-path caching, reference counts, and generation-checked handles.
- Absolute paths, `..` traversal, and symlinks escaping the asset root are rejected.
- Engine owns an AssetManager instance; the project asset root must be initialized explicitly. GPU/Audio importers, streaming, and asynchronous loading remain future work.

#### 9. 2D graphics and Box2D

- A 2D triangle-list pipeline was added to the SDL_GPU Vulkan renderer. `Vertex2D` carries RGBA vertex color; the pipeline alpha blends and disables depth test/write.
- `CreateMesh2D` and `DrawMesh2D` provide the 2D mesh API; the caller provides the projection matrix.
- GLSL shaders can be compiled with `glslc`; precompiled SPIR-V files support builds without the Vulkan SDK.
- Box2D `v2.4.1` was added as a separate `Physics2DWorld` with fixed stepping, box/circle fixtures, static/kinematic/dynamic bodies, and generation-checked handles.
- Core `RigidBody2D` and `World::AddRigidBody2D()` connect physics with ECS/Transform. 2D uses Transform XY, preserves out-of-plane Z, and derives its angle from the Z-axis quaternion rotation.
- Dynamic body XY/rotation are written back after physics steps; static/kinematic Transforms are sent to Box2D before the step. Bodies must be root entities and cannot share an entity with a 3D `RigidBody`.
- `OrthographicCamera`, `MeshRender2D`, and `Engine::BeginFrame2D()` provide viewport-aware World/Transform rendering, ordered by layer.
- Textures/sprites, batching, and texture import are not available yet.

#### 10. 2D/3D quality checks in real Vulkan windows

- `StratiumEngine.2D.Demo` renders a Box2D ground and dynamic box in an SDL_GPU Vulkan window. `--frames=120` enables a bounded smoke run and verifies physics-state/Transform synchronization.
- `StratiumEngine.3D.Demo` creates perspective camera matrices in the application, draws a rotating colored cube via `DrawMesh()`, and an ECS triangle through the automatic `MeshRender` path.
- These are not headless compile checks: they print `SDL_GPU driver: vulkan` and present swapchain frames.
- In the latest validation, the 3D demo ran with `--frames=120` and printed `Presented 120 Vulkan frames with perspective 3D and ECS MeshRender.` The 2D demo presented 120 Vulkan frames and verified dynamic body/Transform synchronization.
- Neither demo performs pixel-based screenshot/image comparison. Validation covers Vulkan backend selection, draw calls, frame presentation, and 2D physics/Transform values.

#### 11. Editor runtime contracts and Scene v2

- The 2D renderer now provides viewport-aware World/Transform drawing through `OrthographicCamera`, `MeshRender2D`, and `Engine::BeginFrame2D()`; draw order follows ascending layer values.
- SceneSerializer v2 stores 2D/3D renderable asset IDs, visibility, and 2D layers in addition to names/Transforms/hierarchy. GPU handles are not serialized; the editor must resolve asset IDs after loading and rebind handles. Transform-only v1 files remain readable.
- Deserialization builds and validates a new Registry in a staging World before replacing the current World. Physics and custom component pools are explicitly rejected.
- The optional `StratiumEngine.Editor.Backend.Demo` validates Dear ImGui v1.92.5 SDL3/SDL_GPU backends on a real Vulkan render pass. Backend buffer preparation runs through a pre-render callback before the pass begins.
- The backend demo validates integration/smoke behavior only; it is not the full editor and has no hierarchy, inspector, or asset resolver.

### Build and test history

- Windows Debug and Release builds/CTest were run repeatedly as modules were implemented.
- Both LuaJIT and Lua 5.4 backends were built and exercised with scripting tests during earlier development.
- The shader fallback path was separately configured/built with the Vulkan SDK removed from the environment.
- Latest validation: Debug and Release builds passed, CTest passed **11/11** in both configurations, and 2D renderer, 2D physics, 3D renderer, and 3D physics demos each completed 120 Vulkan frames. The optional Dear ImGui backend target also built and rendered 120 Vulkan frames.
- `git diff --check` and local Markdown-link checks were clean for the latest changes.
- See [Building and testing](BUILDING.md) for render smoke-test commands and [Learning and user guide](USER_GUIDE.md) for API examples.

### Current status and important distinction

This document preserves project context; it does not claim that every module is stable or production-ready. Both 2D and 3D foundations exist and are tested, but editor UI, asset resolution in the editor, full Physics scene persistence, and content-authoring workflows remain incomplete.

The latest 2D/3D Vulkan demo targets, 2D body-Transform synchronization, related tests, and bilingual documentation changes may exist in the working tree. Before continuing in a new session, inspect `git status --short`; do not assume these changes are committed, and preserve existing user changes.

### Recommended next phase: Dear ImGui Editor MVP

The decision is to stabilize only the contracts the editor directly consumes, start the editor early, and avoid waiting for every module to be “finished”:

1. Connect the 2D/3D viewport, entity hierarchy, Transform inspector, Play/Pause, asset-ID resolution, and scene save/load to the Dear ImGui application.
2. Validate the complete editor workflows with smoke tests and regression coverage.
3. Use actual editor use to identify and fix additional module requirements iteratively.

“Stable” here means editor-consumed APIs have explicit, testable behavior and reliable resource lifetimes—not that every possible feature of every module is complete. Textures/sprites/batching, Lua hot reload, an advanced asset pipeline, and Linux/macOS support are not prerequisites for the initial editor MVP.

### Key file paths

- `CMakeLists.txt`, `CMakePresets.json` — platform, FetchContent dependencies, and build presets.
- `modules/core/` — Engine, World, Transform, 3D/2D rigid-body ECS integration, and tests.
- `modules/ecs/` — header-only ECS.
- `modules/graphics/` — SDL_GPU renderer, 2D/3D shaders, and precompiled SPIR-V.
- `modules/physics/` — Jolt 3D and Box2D 2D physics.
- `modules/scripting/` — sol2 and Lua runtime selection.
- `modules/assets/` — root-restricted file assets.
- `examples/2DPhysicsDemo.cpp`, `examples/3DRendererDemo.cpp` — real Vulkan-window smoke tests.
- `docs/BUILDING.md`, `docs/USER_GUIDE.md`, `docs/ROADMAP.md`, `docs/CONTRIBUTING.md` — current guides and direction.
