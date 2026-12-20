# Stratium Engine development history

This document records the project's development decisions, implementation milestones, validation history, and current direction. It is intended to give future contributors and AI coding sessions enough context to continue work without treating prototypes as finished production features.

**Languages:** [English](#english) | [Türkçe](#türkçe)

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
| Editör | Ayrı Dear ImGui SDL3/SDL_GPU uygulaması; runtime modüllerinden ayrıdır |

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
- İlk 3D pipeline triangle-list `Vertex3D` (position/color/UV/alpha) verisini, MVP matrisiyle, base-color texture örneklemesi ve derinlik testi/yazımı açık olarak çizer.
- `MeshRender` ECS component'i non-owning `MeshHandle`, opsiyonel `TextureHandle` ve visibility tutar. `Engine::BeginFrame()` Transform + `MeshRender` entity'lerini otomatik çizer.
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

#### 12. Dear ImGui editörü ve içerik üretim iş akışları

- `StratiumEngine.Editor`, CLion/CMake içinde bağımsız build target olarak eklendi. Dear ImGui dockspace; Hierarchy, Inspector, Scene, Content Browser, Lua ve Output panelleri sunar. Koyu/açık/cihaz temaları, SDL3 olayları ve SDL_GPU render overlay entegrasyonu kullanılır; runtime Dear ImGui'ye bağımlı değildir.
- ECS entity oluşturma, silme, kopyalama, hiyerarşi/Transform ve desteklenen render bileşenlerini düzenleme; 2D/3D kamera, seçim, W/E/R transform gizmo'ları, snap, pan/zoom/orbit, Play/Pause/Stop ve Stop'ta edit sahnesini geri yükleme eklendi.
- SceneSerializer v4, entity adı, Transform/parent ilişkisi, 2D/3D asset ID'leri, sprite ayarları ve 2D/3D Physics collider/body ayarlarını saklar. Eski v1-v3 dosyaları okunur; Physics runtime handle/hızları ve GPU handle'ları kaydedilmez. Scene load staging World'de doğrulanır; kaydedilmemiş değişiklikler için koruma akışı vardır.
- Proje `AssetManager`'ı `assets` köküne bağlanır. PNG sprite'ları AssetManager üzerinden yüklenip 2D viewport'a bırakılabilir; Asset Inspector tür, boyut ve PNG çözünürlüğünü gösterir. Asset dosyaları için root kısıtlaması korunur.
- cgltf v1.14 `.glb` importer'ı triangle/strip/fan, node world dönüşümleri, base-color faktörü ve gömülü PNG base-color texture (`TEXCOORD_0`) desteği sunar. `MASK` alpha cutoff ve temel `BLEND` alpha blending uygulanır; transparan mesh'ler opaklardan sonra kamera derinliğinde mesh origin'e göre sıralanır. JPEG/harici görseller, texture transform ve sampler override'ları açık hata ile reddedilir. GPU mesh/texture handle'ları scene'e yazılmaz; stable asset ID'leriyle tekrar yüklenir. Başarısız import GPU kaynaklarını geri alır; 256 MiB sınırı uygulanır.
- GLB importer'ı glTF normallerini node dönüşümleriyle dönüştürür, eksik normalleri üçgen geometrisinden üretir ve metallic/roughness faktörlerini saklar. Renderer normal matrisi, kamera verisi ve sabit yönlü ışıkla temel Cook-Torrance/GGX shading uygular. Normal-map ve metallic-roughness texture'ları açık hata verir; skinning/animasyon ve dış URI buffer'ları desteklenmez. cgltf lisansı `docs/THIRD_PARTY_NOTICES.md` içinde kayıtlıdır.
- Content Browser proje sahnelerini ve asset'leri listeler, Lua dosyası oluşturup çalıştırır ve harici VS Code entegrasyonu sağlar; gömülü kod editörü yoktur. Windows Editor ikon/markalama varlıkları ayrıca yapılandırılmıştır.

#### 13. Lua Script component yaşam döngüsü

- Core `LuaScriptComponent`, `assets/.../*.lua` asset ID'si ve enabled durumunu taşır. SceneSerializer v5 bu veriyi saklar; v1-v4 uyumluluğu korunur ve hatalı/path-traversal referansları mevcut World değiştirilmeden reddedilir.
- Scripting runtime entity başına ayrı Lua environment kurar. `require("stratium")` Entity, Transform ve Math alt modüllerini allowlist ile verir; `Vec3` GLM userdata olarak aktarılır. LuaJIT FFI, `io`, `os`, `debug`, `package`, `load` ve dosya yükleyiciler kapalıdır.
- `on_start(self)`, fixed-step `on_tick(self, dt)`, frame `on_update(self, dt)` ve `on_destroy(self)` callback'leri Play/Stop'a bağlandı. `on_save`/`on_reload` dosya değişiminde isteğe bağlı state migration sağlar; dosyalar 250 ms aralıkla timestamp/boyut kontrolüyle izlenir.
- Her yükleme/callback 200.000 Lua instruction ile sınırlıdır; hata alan instance devre dışı kalırken diğer script'ler sürer. Lua asset boyutu en fazla 1 MiB'dir. Bu sınırlar güvenilmeyen Lua için güvenlik sandbox'ı değildir ve heap bellek kotası uygulanmamıştır.
- Inspector seçili Lua asset'ini entity'ye ekleyip etkinleştirebilir ve Play sırasında instance hata durumunu gösterir. Editor Engine fixed/update callback'leri script lifecycle'a bağlanır.
- LuaJIT ve Lua 5.4 testleri entity environment izolasyonu, callback sırası, state taşıyan hot reload, `on_destroy`, API allowlist'i ve sonsuz döngü instruction bütçesini doğrular.
- `on_save`, `on_reload` ve reload sonrası `on_start` callback'leri sırasında entity'nin kendisini silmesi ertelenir; callback tamamlanınca güvenli biçimde uygulanır. Bu yollar LuaJIT ve Lua 5.4 testlerine eklendi.
- Play sırasında yeni/etkinleştirilen/değiştirilen Lua Script component'ları runtime ile senkronize edilir; önceki instance `on_destroy`, yeni instance `on_start` alır. Başlatma, tick, update ve stop sırası entity index'ine göre deterministiktir; Debug/Release lifecycle testleri eklendi.

#### 14. JSON sahne ve asset metadata'sı

- SceneSerializer artık `stratium.scene` JSON şema v1 yazıyor; JSON syntax/alan doğrulaması hata konumlarıyla raporlanıyor ve başarısız yükleme mevcut World'ü koruyor. Eski `STRATIUM_SCENE` text v1-v5 dosyaları okunmaya devam ediyor.
- `.stratium/asset_catalog.v1` sürümlü `stratium.asset_catalog` JSON biçiminde yazılıyor; eski metin kataloğu ilk başarılı taramada JSON'a taşınıyor. `.json` uzantılı proje asset'leri Content Browser'da JSON data olarak tanınıyor.
- `JsonDataSerializer`, serbest biçimli oyun verisini `stratium.data` v1 envelope'ı içinde taşıyan genel API'yi sağlar. JSON syntax/format/sürüm/payload doğrulaması yapılır; başarısız parse mevcut hedef veriyi korur.
- Scene, genel data ve Asset Catalog testleri JSON round-trip/validation, legacy migration, deterministik metadata ve hatalı giriş davranışlarını kapsar. Yeni API ile Debug ve Release tam build/CTest doğrulaması **17/17** geçti.

#### 15. TOML proje ve Editor ayarları

- Proje başlangıç sahnesi `.stratium/project.toml` içinde, kullanıcı tema/MSAA tercihleri `editor.toml` içinde sürümlü `stratium.project` ve `stratium.editor` belgeleri olarak saklanır. Eksik ayarlarda varsayılanlar kullanılır; hatalı TOML, format, sürüm veya alanlar açıkça reddedilir ve mevcut ayar nesnesi kısmen değiştirilmez.
- Eski `.stratium/project.ini`, `theme.ini` ve `msaa.ini` dosyaları okunabilir; eski Editor tercihleri tek TOML dosyasına taşınır. Yeni dosya yazımları aynı dizindeki geçici dosya ve atomik replace kullanır; Dear ImGui yerleşim dosyası `layout.ini` olarak kalır.
- TOML desteği için toml++ v3.4.0 sabitlendi. Varsayılan, round-trip, eski ayar migration'ı, unsupported version, bozuk TOML, geçersiz değer ve başarısız save davranışları Editor Config testlerine eklendi. Debug/Release tam build ve CTest **18/18** geçti.

#### 16. Editor TrueType font desteği

- Content Browser `.ttf` dosyalarını font asset'i olarak tanır; Asset Inspector seçme, yeniden yükleme ve yerleşik varsayılana dönme akışları sunar. Proje seçimi `.stratium/project.toml` içinde `assets/` köküne göreli saklanır.
- Font yolu proje asset kökü dışına çıkamaz; dosya boyutu 32 MiB ile sınırlıdır. Font verisi Dear ImGui atlasına eklenmeden önce TrueType tablo sınırları ve kullanılan rasterizer ile doğrulanır; bozuk dosya mevcut fontu değiştirmeden açık hata verir.
- Font verisi atlas kaynağı kaldırılana kadar bellekte tutulur. Seçim/yenileme/sıfırlama atlas kilitli frame dışında uygulanır; ImGui DPI font ölçeklemesi etkinleştirilir.
- Hatalı/kesik font girdileri için testler eklendi. Debug/Release CTest **19/19** geçti; Windows Arial TTF dosyası ayrıca validator ile doğrulandı.

#### 17. Lua motor alt sistem bağları

- ScriptEngine, Editor tarafından sağlanan Input, Audio, Physics 2D/3D, AssetManager ve Renderer servisleriyle başlatılır; `stratium.core`, `stratium.ecs`, `stratium.input`, `stratium.audio`, `stratium.physics`, `stratium.assets` ve `stratium.graphics` allowlist'e eklendi. `stratium.editor` ve diğer modüller Lua'ya açılmaz.
- Input klavye/mouse/metin/modifier sorguları; Audio güvenli `assets/` altındaki WAV/OGG playback ve volume kontrolleri; Assets sadece sınırlı JSON/TOML/TXT/CSV metin okuma; Graphics yalnızca kullanılabilirlik sorgusu sağlar. Ses kaynakları Play/Stop ve runtime kapanışında temizlenir.
- Physics API'si body state ve 2D/3D raycast sorgularıyla sınırlıdır. Jolt ve Box2D contact begin/end olayları iki ilgili Lua entity'sine `on_collision(self, event)` üzerinden iletilir. Kuyruklar 4096 olaya sınırlıdır; taşma açık hata üretir ve Editor Output'a aktarılır.
- Lua testleri modül allowlist'i, asset path/uzantı/boyut sınırları, WAV playback, 2D/3D raycast ve 2D/3D contact begin/end callback'lerini doğrular. LuaJIT Debug/Release ve Lua 5.4 Debug tam build/CTest yapılandırmalarının her birinde **22/22** test geçti.

#### 18. Lua Phase 1 ve Phase 2 tamamlandı

- Phase 1, yaşam döngüsü ve alt sistem bağlantılarıyla tamamlandı; LuaJIT Debug/Release ve Lua 5.4 Debug yapılandırmalarının her birinde tam build ve CTest **22/22** geçti.
- Phase 2 ölçümleri: boş VM/kütüphane taban çizgisi Lua 5.4'te 5.199/12.100 bayt, LuaJIT'te 12.916/25.012 bayt; bir script environment'i yaklaşık 52.645–64.754 bayt, dört environment 138.894–139.142 bayt kullandı. Ölçüme dayalı varsayılan, `ScriptEngine` VM'i başına 64 MiB custom allocator kotasıdır.
- Entity'ler ayrı environment kullansa da aynı `lua_State`'i paylaşır. Native C++/Audio/Assets allocations Lua heap kotasına dahil değildir; entity başına kota kapsam dışıdır.
- Load, callback, hot-reload ve kota hataları script asset'i, entity ve callback bağlamıyla Editor Output/Inspector'da gösterilir; tekrar eden hata tanıları deduplicate edilir. Allocation büyüme/küçülme/free, sınır, yükleme/callback/hot-reload failure, instance izolasyonu, toparlanma ve temizleme testleri eklendi.
- Instruction budget korunur ancak güvenlik sandbox'ı değildir. Phase 2 kabul kapısı LuaJIT Debug/Release ve Lua 5.4 tam build/CTest matrisinde, her yapılandırmada **22/22** ile geçti. API genişletme, entity başına heap kotası, native debugger ve güvenilmeyen Lua sandbox'ı kapsam dışıdır.

#### 19. Editor-first proje merkezi ve arayüz yenilemesi tamamlandı

- Editor açılışı proje merkezine taşındı; sahne yalnızca proje açılınca yüklenir. Proje oluşturma, doğrulanmış import, görünen ad düzenleme, favori, sıralama, arama, seçilmiş klasörde yüzeysel tarama ve dosyaları silmeden listeden kaldırma eklendi.
- Kullanıcı dizinindeki proje kütüphanesi sürümlü JSON ve atomik yazım kullanır. Import proje TOML'ını ve proje kökü içindeki startup sahnesini doğrular; tarama recursive değildir.
- Çalışma alanının varsayılan dock düzeni yenilendi; başlık proje yokken `Stratium Engine`, açık projede `<sahne> - <proje> - Stratium Engine` biçimindedir.
- Cihaz teması kaldırıldı; yalnızca `Stratium Dark`/`Stratium Light`, kalıcı UI ölçeği ve eski sistem teması tercihini Dark'a taşıyan editor.toml v1→v2 migration'ı vardır. Inter, JetBrains Mono ve Lucide fontları resmi upstream dağıtım/lisanslarıyla executable yanına kopyalanır.
- Yeni identifier'lar `snake_case` kullanır. İlgisiz engine kodu topluca yeniden adlandırılmadı; mevcut scene/project formatları ve API'ler korunur. Proje, tercih migration'ı ve başlık/açılış davranışı için odaklı testler eklendi.
- Sonraki öncelikler Windows oyun export'u, Linux Engine/Editor desteği ve Linux export'udur. Bu çalışmada bu platform/export işlerine başlanmadı. macOS Beta sürümü için planlanır.

### Build ve test geçmişi

- Windows Debug ve Release yapılandırmalarında, modül ilerlemeleri sırasında build ve CTest tekrar tekrar çalıştırıldı.
- LuaJIT ve Lua 5.4 backend'leri önceki geliştirme sırasında derlenip scripting testleriyle doğrulandı.
- Vulkan SDK ortamdan kaldırılarak shader fallback yolu ayrıca configure/build edildi.
- Güncel doğrulamada Debug ve Release build başarılı; her yapılandırmada CTest **11/11** geçti. 2D renderer, 2D Physics, 3D renderer ve 3D Physics demoları 120 Vulkan frame çalıştı. Opsiyonel Dear ImGui backend hedefi de derlendi ve 120 Vulkan frame çizdi.
- GLB GPU yaşam döngüsü entegrasyon hedefi Debug ve Release'te derlenip Vulkan üzerinde çalıştırıldı. Test, kısmi GPU import hatasında mesh/texture rollback ve AssetManager referansının bırakılmasını, gerçek `TrafficCone.glb` import'unu, scene serialize/deserialize sonrası kaynakların yeniden kurulmasını ve textured mesh frame submit'ini doğrular. Test pencere/GPU gerektirdiği için CTest'e dahil değildir; `tr/BUILDING.md` içinde manuel komutları belgelenmiştir. Her iki yapılandırmada CTest **16/16** geçti.
- GLB `BLEND` dilimi: importer alpha modunu ve base alpha değerini korur; 3D renderer ayrı alpha blend/depth-write kapalı pipeline kullanır; Engine opak çizimleri önce, transparan mesh'leri kamera clip derinliğine göre geriden öne gönderir. GPU entegrasyon testi blend modunun scene reopen sonrasında korunmasını ve desteklenen 1x/2x/4x/8x örnek seviyelerinde frame sunumunu doğrular. Debug/Release CTest **16/16**, GPU integration testleri ve 120-frame Editor Vulkan smoke testleri geçti. Üçgen/mesh-içi transparency sorting sınırlı kalır.
- GLB normal/PBR dilimi: importer glTF normallerini okur veya geometriden üretir, metallic/roughness faktörlerini korur; Renderer normal matrisi ve kamera bilgisini shader'a aktarır; temel sabit yönlü GGX/Cook-Torrance shading uygulanır. Normal-map ve metallic-roughness texture'ları açıkça reddedilir. Debug/Release parser ve GPU integration testleri, Editor Vulkan smoke testleri ve checked-in SPIR-V fallback doğrulandı.
- Editor entegrasyon regresyonu dilimi: Vulkan test hedefi yeni sahne ve sahne yükleme için kaydet/at/iptal kararlarını; Play/Stop sırasında edit World snapshot'ı, dirty durumu ve scene mode geri yüklemesini doğrular. Debug/Release entegrasyon testi ve CTest **16/16** geçti. Fare/klavye ile gerçek ImGui etkileşimi otomatikleştirilmedi.
- ECS deferred işlemleri: `DeferredCommands` iterasyon sırasında güvenli biçimde komut kuyruğa alır ve Registry iterasyonu bittikten sonra batch olarak uygular. Flush sırasında eklenen komutlar sonraki batch'te kalır; iteration sırasında Flush ve reentrant Flush reddedilir. Komut hataları yukarı taşınır ve kalan komutlar kuyrukta korunur; daha önce uygulanmış işlemler rollback edilmez. ECS testleri bu davranışları kapsar.
- Lua component lifecycle aşaması tamamlandı: Debug/Release LuaJIT ve Debug Lua 5.4 yapılandırmalarında build ve CTest **16/16** geçti. İki Lua backend'inde script'in kendi entity'sini `on_save` veya `on_reload` içinde silmesi güvenli biçimde sınanıyor; Debug Vulkan GLB entegrasyon hedefi ve 120-frame Editor smoke testi de geçti.
- OBJ alpha dilimi tamamlandı: `.obj`/`.mtl` katalog türleri, CPU parser/Inspector doğrulaması, Content Browser drag-drop, statik mesh GPU import/cache ve scene reopen çözümlemesi eklendi. Polygon yüzler triangulate edilir; pozitif/negatif indeksler, UV/normals ve MTL `Kd`/`d`/`Tr` desteklenir; MTL texture map'leri reddedilir. Sınırlar: OBJ 128 MiB, MTL 16 MiB, satır 1 MiB, 5 milyon element. Debug/Release tam CTest **20/20**, Editor/parser/katalog hedefleri ve iki yapılandırmada Vulkan GLB/OBJ import/scene workflow entegrasyonu geçti; JPEG/JPG sıradaki, KTX2 ondan sonra.
- JPEG/JPG dilimi tamamlandı: `.jpg`/`.jpeg` Asset Catalog, Inspector, Content Browser drag-drop ve sprite oluşturma akışlarına eklendi. SDL_image/STB decode'u RGBA8'e dönüştürür; encoded/decoded boyut sınırları ve bozuk JPEG için açık hata vardır. Debug decoder/katalog testleri ve Vulkan GPU upload/Editor sprite texture entegrasyonu geçti.
- KTX2 dilimi tamamlandı (ilk kapsam): 2D single-layer RGBA8 UNORM/SRGB, DFD/mip/index/size doğrulaması ve base mip GPU upload eklendi; sRGB GPU texture formatı korunur. 128 MiB dosya, 16384 kenar ve 64 milyon piksel sınırları uygulanır. Basis/supercompression, blok-compressed formats, array/cubemap/3D içerikler transcode edilmez ve açık hatayla reddedilir; mip level tablosu doğrulanır ancak yalnızca base mip kullanılır.
- Alpha Audio, JSON, TOML, TTF, temel OBJ, JPEG/JPG ve KTX2 hedefleri tamamlandı. KTX2'nin daha geniş GPU-compressed/Basis transcode kapsamı sonraki import pipeline çalışmasıdır.
- `git diff --check` ve dokümantasyon içi yerel Markdown link kontrolü son değişikliklerde temiz geçti.
- Render penceresi smoke test komutları [Derleme ve test](tr/BUILDING.md) içinde; API örnekleri [Kullanım kılavuzu](tr/USER_GUIDE.md) içinde bulunur.

### Şu anki durum ve sonraki yön

Editör MVP'si proje merkezinden açılır; workspace'te Scene/Game, Hierarchy, Inspector, File System, Audio ve Debugger panelleri bulunur. Yeni proje Camera/Light/Quad içeren 2D sahneyle başlar; yeni sahneler 2D veya 3D şablon seçer. SceneSerializer v7 scene type, Camera, Light ve Sprite Sheet metadata/oynatma durumunu saklar; 1–6 sürümleri okunabilir ve Game paneli birincil Camera'yı kullanır. İlk etkin Light şu anda 3D çizimi etkiler. Ayrıntılar [Editor rehberinde](tr/EDITOR_GUIDE.md), [Lua rehberinde](tr/LUA_GUIDE.md) ve [Editor entegrasyon durumunda](tr/EDITOR_PREPARATION.md) yer alır.

Lua Phase 2 ve Editor-first proje merkezi/arayüz yenilemesi tamamlandı. Scene/Game ayrımı, File System ve ayrı Audio/Debugger panelleri ile 2D/3D Camera/Light sahne bileşenlerinin ilk dilimi eklendi. Güncel öncelik Core/runtime güvenilirliği ile Windows Debug/Release ve CTest kapılarıdır; Windows export ve platform genişletmesi kapı sonrasında yeniden değerlendirilir. Linux/macOS desteği ve takvimi taahhüt edilmemiştir. Mevcut çalışma ağacının Git'e commit veya GitHub'a push edildiği varsayılmamalıdır; her oturumda `git status --short` ile kontrol edin.

### Önemli dosya yolları

- `CMakeLists.txt`, `CMakePresets.json` — platform, FetchContent bağımlılıkları, build preset'leri.
- `modules/core/` — Engine, World, Transform, 3D/2D rigid-body ECS bağlantısı ve testler.
- `modules/ecs/` — header-only ECS.
- `modules/graphics/` — SDL_GPU renderer, 2D/3D shader'lar ve precompiled SPIR-V.
- `modules/physics/` — Jolt 3D ve Box2D 2D physics.
- `modules/scripting/` — sol2 ve Lua runtime seçimi.
- `modules/assets/` — root-restricted file assets.
- `modules/editor/` — Dear ImGui uygulaması, ECS editör panelleri ve GLB importer.
- `examples/2DPhysicsDemo.cpp`, `examples/3DRendererDemo.cpp` — gerçek Vulkan pencere smoke test'leri.
- `docs/EDITOR_PREPARATION.md`, `docs/THIRD_PARTY_NOTICES.md` — editör kabiliyet/sınırları ve importer lisans bildirimi.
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
| Editor | Separate Dear ImGui SDL3/SDL_GPU application, isolated from runtime modules |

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
- The 3D pipeline draws triangle-list `Vertex3D` (position/color/UV/alpha) data with an MVP matrix, base-color texture sampling, and depth test/write enabled.
- The `MeshRender` ECS component stores non-owning `MeshHandle`, optional `TextureHandle`, and visibility. `Engine::BeginFrame()` automatically draws entities with Transform + `MeshRender`.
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

#### 12. Dear ImGui editor and content-authoring workflows

- `StratiumEngine.Editor` is a standalone CMake target visible to CLion. Its Dear ImGui dockspace provides Hierarchy, Inspector, Scene, Content Browser, Lua, and Output panels. Dark/light/device themes, SDL3 events, and the SDL_GPU overlay integration are used without adding Dear ImGui to runtime modules.
- ECS entity creation, deletion, duplication, hierarchy/Transform and supported render-component editing; 2D/3D cameras, selection, W/E/R transform gizmos, snapping, pan/zoom/orbit, Play/Pause/Stop, and restoration of the edit scene on Stop were added.
- SceneSerializer v4 persists entity names, Transforms/parents, 2D/3D asset IDs, sprite settings, and 2D/3D Physics body/collider settings. v1-v3 files remain readable; runtime Physics handles/velocities and GPU handles are not persisted. Scene loading validates in a staging World, and unsaved edits are guarded.
- The project `AssetManager` is rooted at `assets`. PNG sprites load through AssetManager and can be dropped into the 2D viewport; the Asset Inspector shows type, size, and PNG resolution. Asset-root restrictions remain in effect.
- The cgltf v1.14 `.glb` importer supports triangle/strip/fan geometry, node world transforms, base-color factors, and embedded PNG base-color textures (`TEXCOORD_0`). `MASK` alpha cutoff and basic `BLEND` alpha blending are applied; transparent meshes are drawn after opaque geometry and sorted back-to-front by mesh-origin clip depth. JPEG/external images, texture transforms, and sampler overrides are rejected with explicit errors. GPU mesh/texture handles are rebuilt from stable asset IDs when reopening a scene; failed imports roll back GPU resources, and the importer enforces a 256 MiB file limit.
- The importer reads transformed glTF normals or generates geometric normals, and preserves metallic/roughness factors. The Renderer passes a normal matrix and camera position to a basic Cook-Torrance/GGX shader with a fixed directional light. Normal-map and metallic-roughness textures are explicitly rejected; skinning/animation and external URI buffers are unsupported. cgltf licensing is recorded in `docs/THIRD_PARTY_NOTICES.md`.
- The Content Browser lists project scenes/assets, creates and runs Lua files, and integrates with external VS Code; there is no embedded code editor. Windows Editor icon/branding assets are also configured.

#### 13. Lua Script component lifecycle

- Core `LuaScriptComponent` stores an `assets/.../*.lua` asset ID and enabled state. SceneSerializer v5 persists it, keeps v1-v4 compatibility, and rejects invalid/traversal paths without replacing the active World.
- The Scripting runtime creates a separate Lua environment per entity. `require("stratium")` exposes allowlisted Entity, Transform, and Math modules; `Vec3` is passed as GLM userdata. LuaJIT FFI, `io`, `os`, `debug`, `package`, `load`, and file loaders are disabled.
- `on_start(self)`, fixed-step `on_tick(self, dt)`, per-frame `on_update(self, dt)`, and `on_destroy(self)` are integrated with Play/Stop. Optional `on_save`/`on_reload` migrate state during hot reload; script timestamps/sizes are polled every 250 ms.
- Each script load/callback has a 200,000-instruction budget; a failing instance is disabled without stopping other scripts. Lua assets are limited to 1 MiB. These limits are not a security sandbox for untrusted scripts, and no Lua heap quota is enforced.
- The Inspector attaches the selected Lua asset, edits its enabled state, and displays runtime errors during Play. Editor Engine fixed/update callbacks drive the script lifecycle.
- LuaJIT and Lua 5.4 tests cover per-entity environment isolation, callback order, state-preserving hot reload, `on_destroy`, the module allowlist, and runaway-loop instruction limits.
- Deletion of an entity from its own `on_save`, `on_reload`, or reload-time `on_start` callback is deferred until that callback returns. Tests cover self-destruction during `on_save` and `on_reload` on both Lua backends.
- Lua Script components added, enabled, or reassigned during Play are synchronized with runtime instances; the old instance receives `on_destroy` before the replacement receives `on_start`. Start, tick, update, and stop ordering is deterministic by entity index, with Debug/Release lifecycle tests.

#### 14. TrueType Editor fonts

- The Content Browser recognizes `.ttf` assets, and the Asset Inspector can select/reload an Editor font or restore the built-in default. The project choice is stored relative to `assets/` in `.stratium/project.toml`.
- Font paths are confined to the project asset root and files are limited to 32 MiB. TrueType table bounds and the active rasterizer are checked before adding the font to Dear ImGui; invalid files report an error without replacing the current font.
- Font bytes remain alive until the atlas source is removed. Selection/reload/reset runs outside locked ImGui frames, and ImGui DPI font scaling is enabled.
- Tests cover malformed/truncated font inputs. Debug/Release CTest passed **19/19**; the installed Windows Arial TTF also passed the validator.

#### 17. Lua engine subsystem bindings

- `ScriptEngine` is initialized with the Input, Audio, 2D/3D Physics, AssetManager, and Renderer services supplied by Editor. Allowlisted modules include `stratium.core`, `stratium.ecs`, `stratium.input`, `stratium.audio`, `stratium.physics`, `stratium.assets`, and `stratium.graphics`; `stratium.editor` and other modules are not exposed.
- Input provides keyboard/mouse/text/modifier queries; Audio provides WAV/OGG playback and volume controls for safe project `assets/` paths; Assets only reads bounded JSON/TOML/TXT/CSV text; Graphics only reports availability. Audio resources are released on Play/Stop and runtime shutdown.
- Physics is limited to body-state and 2D/3D raycast queries. Jolt and Box2D contact begin/end events are delivered to both affected Lua entities through `on_collision(self, event)`. Queues are capped at 4096 events; overflow raises an explicit error and is forwarded to Editor Output.
- Scripting tests cover module allowlisting, asset path/extension/size limits, WAV playback, 2D/3D raycasts, and 2D/3D contact begin/end callbacks. LuaJIT Debug/Release and Lua 5.4 Debug full builds/CTest each passed **22/22**.

#### 18. Lua Phase 1 and Phase 2 complete

- Phase 1 completed the lifecycle and subsystem bindings. Full builds and CTest passed **22/22** on LuaJIT Debug/Release and Lua 5.4 Debug.
- Phase 2 measurements: empty VM/library baselines were 5,199/12,100 bytes on Lua 5.4 and 12,916/25,012 bytes on LuaJIT; one script environment used about 52,645–64,754 bytes and four used 138,894–139,142 bytes. The measured default is a 64 MiB custom allocator quota per `ScriptEngine` VM.
- Entity scripts share one `lua_State` despite separate environments. Native C++/Audio/Assets allocations are outside the Lua heap quota; per-entity quotas are out of scope.
- Load, callback, hot-reload, and quota failures report script asset, entity, and callback context to Editor Output/Inspector with repeated diagnostics deduplicated. Tests cover allocator growth/shrink/free and boundaries, load/callback/hot-reload failures, instance isolation, recovery, and cleanup.
- The instruction budget is preserved but is not a security sandbox. Phase 2 passed full build/CTest on LuaJIT Debug/Release and Lua 5.4 Debug, with **22/22** tests in each configuration. API expansion, per-entity quotas, a native debugger, and a sandbox for untrusted Lua are out of scope.

#### 19. Editor-first project hub and interface redesign complete

- The Editor now opens to a project hub without loading a scene. Creation, validated import, display-name editing, favorites, sorting, search, shallow scanning of a selected folder, and removal from the list without deleting files are implemented.
- The per-user project library uses versioned JSON and atomic writes. Import validates project TOML and a startup scene contained within the project; scanning is non-recursive.
- The default workspace dock layout is refreshed. The window title is exactly `Stratium Engine` without a project and `<scene> - <project> - Stratium Engine` with one.
- Device theme behavior was removed. Only `Stratium Dark`/`Stratium Light`, persistent UI scale, and editor.toml v1-to-v2 migration from system theme to Dark remain. Inter, JetBrains Mono, and Lucide fonts are deployed beside the executable with upstream licenses.
- New identifiers use `snake_case`; unrelated engine code was not mass-renamed and existing scene/project formats and APIs remain compatible. Focused project, preference-migration, and startup/title tests were added.
- Next priorities are Windows game export, Linux Engine/Editor support, and Linux export. None of those platform/export tasks were started in this increment. macOS remains a Beta goal.

### Build and test history

- Windows Debug and Release builds/CTest were run repeatedly as modules were implemented.
- Both LuaJIT and Lua 5.4 backends were built and exercised with scripting tests during earlier development.
- The shader fallback path was separately configured/built with the Vulkan SDK removed from the environment.
- Latest validation: Debug and Release builds passed, CTest passed **11/11** in both configurations, and 2D renderer, 2D physics, 3D renderer, and 3D physics demos each completed 120 Vulkan frames. The optional Dear ImGui backend target also built and rendered 120 Vulkan frames.
- The GLB GPU lifecycle integration target built and ran on Vulkan in Debug and Release. It verifies rollback of partial mesh/texture uploads and release of the AssetManager reference after import failure, imports the real `TrafficCone.glb`, rebuilds GPU resources after scene serialization/deserialization, and submits a textured mesh frame. The window/GPU-dependent target is intentionally not registered with CTest; manual commands are documented in `BUILDING.md`. CTest passed **16/16** in both configurations.
- The GLB `BLEND` slice preserves alpha mode/factor through import and scene reopen, uses a dedicated alpha-blended 3D pipeline with depth writes disabled, and sorts transparent meshes back-to-front after opaque draws. Vulkan integration tests submit the blended scene at every supported 1x/2x/4x/8x sample count. Debug/Release CTest passed **16/16** and the 120-frame Editor Vulkan smoke passed; per-triangle sorting remains limited.
- The GLB normal/PBR slice reads glTF normals or generates them geometrically, preserves metallic/roughness factors, and adds a basic fixed-directional-light Cook-Torrance/GGX shader using normal-matrix and camera uniforms. Normal-map and metallic-roughness textures fail explicitly. Debug/Release parser and GPU integration tests, Editor Vulkan smoke tests, and the checked-in SPIR-V fallback were verified.
- Editor workflow integration regressions cover New/Load Scene save/discard/cancel decisions and restoration of the edit World snapshot, dirty state, and scene mode on Play/Stop. Debug/Release integration tests and CTest **16/16** passed. Real ImGui mouse/keyboard automation remains manual.
- ECS deferred operations now queue structural work during Registry iteration and flush it in stable batches afterward. Commands added during flush remain for the next batch; flush during iteration and reentrant flush are rejected. Exceptions propagate and preserve later commands, but already executed operations are not rolled back; ECS unit tests cover these semantics.
- The Lua component lifecycle increment is complete: Debug/Release LuaJIT and Debug Lua 5.4 builds passed, with CTest **16/16** in all three configurations. Both Lua backends cover self-destruction during `on_save`/`on_reload`; the Debug Vulkan GLB integration target and 120-frame Editor smoke test also passed.
- The OBJ alpha slice adds `.obj`/`.mtl` catalog types, CPU parser/Inspector validation, Content Browser drag-and-drop, static mesh GPU import/cache, and scene-reopen resolution. Polygon faces are triangulated; positive/negative indices, UVs/normals, and MTL `Kd`/`d`/`Tr` are supported, while MTL texture maps are rejected. Limits are 128 MiB per OBJ, 16 MiB per MTL, 1 MiB per line, and 5 million elements. Debug/Release CTest passed **20/20**, and the Vulkan GLB/OBJ import and scene workflow integration passed in both configurations. JPEG/JPG is next, followed by KTX2.
- JPEG/JPG support adds case-insensitive `.jpg`/`.jpeg` catalog, Inspector, drag-and-drop, and sprite creation paths. SDL_image/STB decodes to RGBA8; encoded/decoded dimensions are bounded and malformed JPEGs report explicit errors. Debug decoder/catalog tests and Vulkan GPU upload/Editor sprite texture integration passed.
- Initial KTX2 support validates 2D single-layer RGBA8 UNORM/SRGB DFD, mip/index/size metadata and uploads the base mip while preserving sRGB GPU format. It enforces 128 MiB file, 16384 edge, and 64-million-pixel limits. Basis/supercompression, block-compressed formats, arrays, cubemaps, and 3D content are not transcoded and fail explicitly; mip tables are validated but only the base mip is used.
- Audio, JSON, TOML, TTF, basic OBJ, JPEG/JPG, and initial KTX2 alpha content goals are complete. Broader GPU-compressed/Basis KTX2 transcoding remains future import-pipeline work.
- `git diff --check` and local Markdown-link checks were clean for the latest changes.
- See [Building and testing](BUILDING.md) for render smoke-test commands and [Learning and user guide](USER_GUIDE.md) for API examples.

### Current status and next direction

The Editor MVP starts at a project hub and has separate Scene/Game, Hierarchy, Inspector, File System, Audio, and Debugger panels. New projects start with a 2D Camera/Light/Quad scene, and new scenes offer 2D or 3D templates. SceneSerializer v7 stores scene type, Camera, Light, and Sprite Sheet metadata/playback state; legacy versions 1–6 remain readable, and the Game panel uses the primary Camera. The first enabled Light currently affects 3D rendering. See the [Editor guide](EDITOR_GUIDE.md), [Lua guide](LUA_GUIDE.md), and [Editor integration status](EDITOR_PREPARATION.md).

Lua Phase 2 and the Editor-first project hub/interface redesign are complete. The Scene/Game split, File System, separate Audio/Debugger panels, and initial 2D/3D Camera/Light scene components are now included. The current priority is Core/runtime reliability and its Windows Debug/Release and CTest gates; Windows export and platform expansion require a post-gate decision. Linux/macOS support and timelines are not promised. Do not assume working-tree changes have been committed or pushed to GitHub; inspect `git status --short` each session.

### Key file paths

- `CMakeLists.txt`, `CMakePresets.json` — platform, FetchContent dependencies, and build presets.
- `modules/core/` — Engine, World, Transform, 3D/2D rigid-body ECS integration, and tests.
- `modules/ecs/` — header-only ECS.
- `modules/graphics/` — SDL_GPU renderer, 2D/3D shaders, and precompiled SPIR-V.
- `modules/physics/` — Jolt 3D and Box2D 2D physics.
- `modules/scripting/` — sol2 and Lua runtime selection.
- `modules/assets/` — root-restricted file assets.
- `modules/editor/` — Dear ImGui application, ECS editor panels, and GLB importer.
- `examples/2DPhysicsDemo.cpp`, `examples/3DRendererDemo.cpp` — real Vulkan-window smoke tests.
- `docs/EDITOR_PREPARATION.md`, `docs/THIRD_PARTY_NOTICES.md` — editor capabilities/limits and importer license notice.
- `docs/BUILDING.md`, `docs/USER_GUIDE.md`, `docs/ROADMAP.md`, `docs/CONTRIBUTING.md` — current guides and direction.
