# Stratium Engine yol haritası (Türkçe)

Stratium Engine, 2D ve 3D oyun geliştirmeyi hedefleyen, strateji ve gerçek zamanlı strateji oyunlarına odaklı modüler bir C++20 oyun motorudur. Bu yol haritası mevcut temelleri ve sonraki geliştirme hedeflerini özetler; tamamlanmış bir ürün iddiası değildir.

## Tamamlanan temel çalışmalar

- **Core ve World:** Engine yaşam döngüsü, ECS Registry sahipliği ve entity yönetimi.
- **Transform:** Local/world transform'lar, parent-child hiyerarşisi ve world matrix güncellemesi.
- **Zamanlama:** Sabit zaman adımı, frame delta sınırı, fixed/update callback'leri ve Physics adımlaması.
- **3D Graphics:** SDL_GPU/Vulkan mesh çizimi, perspektif kamera/viewport ve World içindeki `MeshRender` bileşenlerinin senkronizasyonu.
- **Physics:** Jolt entegrasyonu; statik, dinamik ve kinematik body'lerin Transform ile senkronizasyonu.
- **2D Graphics:** SDL_GPU/Vulkan renkli mesh pipeline'ı, alpha blending, orthographic camera ve ECS `MeshRender2D`/Transform/layer çizimi.
- **2D Physics:** Box2D tabanlı sabit-adım dünya ve body-Transform senkronizasyonu.
- **Audio ve Input:** miniaudio ile ses oynatma; SDL3 ile klavye, fare ve olay işleme.
- **Assets başlangıç altyapısı:** Asset kök dizininden güvenli dosya yükleme, bellek içi cache ve generation-checked handle'lar.
- **Lua ana girişli Runtime host'u:** `StratiumEngine.Runtime.exe`, Core'u Scripting'e bağımlı kılmadan Core ile ScriptEngine'i bağlayıp proje `main.lua` dosyasının `init`, `update(dt)`, `draw` ve `quit` callback'lerini çalıştırır.
- **CPU asset pipeline'ı:** typed model verisi, OBJ/MTL import'u ve sparse accessor, scene, core PBR metadata, image, animation, skin ve morph hedeflerini kapsayan glTF 2.0 core CPU importer Assets içindedir. CPU import GPU handle'ı sahiplenmez; Runtime/Renderer sınırları için [asset biçimleri](ASSET_FORMATS.md) belgesine bakın.
- **Scripting başlangıç altyapısı:** sol2 ile LuaJIT/Lua 5.4 runtime seçimi, temel World/Transform bağlamaları ve kontrollü standart kütüphane erişimi.
- **Editör runtime temeli:** isimli entity'ler, sürümlü Transform/hiyerarşi ve kararlı mesh asset ID'leri, Engine Play/Pause, 2D/3D viewport çizimi, SDL_GPU overlay entegrasyon noktası ve Engine-owned AssetManager yaşam döngüsü.
- **Editör ilk dikey dilimi:** ayrı `modules/editor` Dear ImGui hedefi; dockable paneller, koyu/açık tema, ECS hierarchy/Transform düzenleme, etkileşimli 2D/3D scene view, scene load/save, Play/Pause ve Lua konsolu.
- **Editör çalışma akışı:** sistem temasını izleyen cihaz teması seçimi ve Play/Stop sırasında edit sahnesini geri yükleyen snapshot/restore.
- **Editör içerik akışları:** sahne/asset kalıcılığı, kaydedilmemiş değişiklik koruması, PNG Asset Inspector ve 2D sprite sürükle-bırak; VS Code harici editör bağlantısı.
- **Editör sadeleştirmesi ve sahne türleri:** File System, Asset Inspector, Audio ve Debugger panelleri ayrıldı; Scene ve Game panelleri bağımsız hale getirildi. Yeni projeler Camera/Light/Quad içeren 2D sahneyle, yeni 3D sahneler Camera/Light/Cube ile başlar; 2D ve 3D renderable'lar aynı sahneye karıştırılamaz. SceneSerializer v7 scene type, Camera, Light ve Sprite Sheet metadata/oynatma durumunu saklar; 1–6 sürümleri okunabilir.
- **Dondurulmuş eski Editor akışı:** Mevcut Editor GPU yolu statik mesh odaklı kalır; Beta öncesinde Editor kaynak kodu, özellik veya hata düzeltme çalışması yapılmayacaktır. Alpha Lua Runtime yolu değildir ve ortak Assets importer değişikliklerinden bağımsızdır.
- **Sahne/Physics kalıcılığı:** SceneSerializer v5, Lua Script asset referansları dahil sprite ve 2D/3D Physics ayarlarını saklar; v1-v4 dosyaları okunur. Physics runtime hızları ve GPU handle'ları kalıcı değildir.

Bu maddeler erken aşamadaki 2D/3D yapı taşlarını ifade eder; tam özellikli bir oyun/editör iş akışı veya üretime hazır motor anlamına gelmez.

## Core-first öncelikler

### 1. Runtime güvenilirlik tabanı (mevcut öncelik)

- İlk kapı, yalnızca Runtime'ı içeren `windows-debug` ve `windows-release` yapılandırma, build ve CTest adımlarının `.github/workflows/windows.yml` içinde geçmesidir. Editor kaynak kodu ve build/test hedefleri `editor-dev` dalında ayrılmıştır ve `main` CI kapsamına girmez.
- Kapı, kayıtlı CPU tabanlı Runtime CTest testlerini kapsar; Editor CPU ve SDL_GPU/Vulkan entegrasyon testleri `editor-dev` dalında kalır ve Alpha `main` doğrulama akışının dışındadır.
- Güvenilirlik işleri, mevcut test ve hata verisinin gösterdiği ECS/Core yaşam döngüsü, scene serialization/migration, hata davranışı ve kaynak sahipliği regresyonlarından başlar.

### 2. Editor Beta'ya ertelendi

- Standart Alpha CMake yapılandırması Editor'ı ve yalnızca UI için gereken bağımlılıkları eklemez. Kaynak kodu ve build yapılandırması `editor-dev` dalında korunur; Editor Beta'ya kadar dondurulmuştur.
- Editor modülü Beta'ya kadar tamamen dondurulmuştur: Alpha'da özellik, bakım veya hata düzeltme değişikliği yapılmaz. Core/runtime ve Lua host'u Editor'dan bağımsızdır.

### 3. Diğer ürün kapsamı ertelendi

Windows export ve platform genişletmesi runtime güvenilirlik çalışmaları tamamlanıp yeniden değerlendirilene kadar başlatılmaz. Editor ürün geliştirmesi Beta'ya ertelenmiştir. Aşağıdaki ürün hedefleri bu sırada ertelenmiş kapsamı gösterir; mevcut uygulama önceliği değildir.

### Alpha Framework hedefi — Lua öncelikli 2D ve 3D

Alpha, hem 2D hem 3D oyun projelerinin Editor olmadan Lua `main.lua` Runtime üzerinden başlatılmasını hedefler. Bunlar ayrı olgunluk ve kabul kapılarına sahip kullanım senaryolarıdır; ortak Framework hedefi modüller arasında eşit özellik paritesi vaat etmez.

- **2D kabul yolu:** Lua projesi `StratiumEngine.Runtime.exe` ile çalışır; uygulama callback'lerini, input'u, entity transform'larını ve orthographic quad veya sprite çizimini kullanır. `../../examples/lua-2d` mevcut 2D örneğidir. CPU/runtime akışını deterministik testler ve frame limitli Runtime smoke çalıştırmasıyla doğrula; SDL_GPU/Vulkan çizim doğrulamasını ayrı raporla.
- **3D kabul yolu:** Ayrı bir Lua Runtime örneği 3D scene mode'u, perspective camera'yı ve belgelenmiş Runtime sınırları içindeki bir modelin instance/render akışını gösterir. Mevcut 3D renderer demoları C++ örnekleridir ve tek başına Lua Framework kabulünü kanıtlamaz. CPU asset/API davranışını deterministik testlerle doğrula; çizilen çıktıyı Vulkan mevcutsa ayrı doğrula.
- Her yolu kendi kanıtına göre değerlendir. 3D Runtime şu anda triangle tabanlı model çizimini, base-color texture örneklemeyi ve CPU skin/morph güncellemelerini destekler; desteklenmeyen içerikler ve kalan renderer sınırları [Runtime çizim kapsamı](#1-cpu-importer-sonrasinda-runtime-gorsel-kapsami) bölümünde belgelenmiştir.

### DSL prototip durumu ve kalan kapılar

Lua Alpha/Beta'nın birincil dili olarak kalır. Ayrı statik DSL compiler Lua 5.1 kaynak ve `.dslmap` üretir; deneysel Runtime akışı DSL'i yalnız LuaJIT 2.1 üzerinde çalıştırır ve PUC Lua fallback'i yoktur. Mevcut capability dilimi lifecycle, math, temel entity işlemleri, klavye sorguları ve Transform ile sınırlıdır; tamamlanmış ECS/oyun API'si veya platform desteği vaadi değildir.

- **Tip denetimi:** En az 20 geçerli ve 20 kasıtlı olarak geçersiz script/API örneğinden oluşan sabit bir corpus kullan. Geçersiz örneklerin çalıştırma öncesi reddedilenlerini ve geçerli örneklerin kabulünü kaydet; Lua dinamik tipli olduğundan statik tip reddi başlangıç değeri `0`'dır, runtime doğrulaması ayrı ölçülür.
- **ECS yazım ergonomisi:** Prototipi genişletmeden önce tipli ECS query/iterasyon ve component runtime erişimini belirle. Mevcut gramerde koleksiyon veya entity query API'si yoktur; planlanan iş yükü ifade edilemiyorsa bunu dil/API tasarım boşluğu olarak kaydet.
- **Performans:** CPU-only Windows Release 10.000 entity/1.000 kare karşılaştırmasını ECS query/iterasyon semantiği tanımlanana kadar ertele. Sayısal döngü proxy'si kullanma veya ölçülmemiş script/C++ süresi, allocation ya da GC sonucu bildirme. API hazır olduğunda üç koşuda median/p95'i donanım/compiler/backend bilgisiyle kaydet; GPU süresini hariç tut.
- **Capability kapsamı:** Dışa açılan her `stratium.*` işlemini envantere al ve yüzde 100'ünü belgelenmiş, açıkça onaylanmış capability'lere eşle. Lua'daki `io`, `os`, `debug`, package yükleme ve keyfî dosya erişimi kısıtlamaları OS güvenlik sandbox'ı değildir; gelecekte filesystem işlemi gerekirse ayrı ayrı onaylanmalı ve proje köküyle sınırlandırılmalıdır.
- **Bakım/entegrasyon maliyeti:** Aynı temsilî API değişikliğinde dokunulan kaynak dosya/hedef sayılarını ve Windows Debug/Release temiz-artımlı build sürelerinin üç koşudaki medyanını kaydet. Core hiçbir scripting backend'ine bağımlı olmamalı; geçiş onayından önce compiler/VM hedeflerini ve yinelenen API bakımını karşılaştır.

Runtime'da Lua/DSL uygulama-backend sınırı vardır ve Core backend'den bağımsız kalır. LuaJIT 2.1 artık Windows'ta doğrudan CMake üzerinden `clang-cl` ile derlenir (MinGW gerekmez) ve JIT/interpreter DSL Runtime testleri dahil hem `windows-debug` hem `windows-release` altında yerelde 25/25 CTest geçmiştir. Eski MinGW preset'i ve CI işi kaldırılmış durumdadır; `.github/workflows/windows.yml` artık Clang-cl + `STRATIUM_LUA_BACKEND=LUAJIT` ile yapılandırılmıştır (uzak CI koşusu henüz doğrulanmadı). DSL hedefi statik tip ve ECS merkezli yazımdır; örtük OS/keyfî dosya erişimi yoktur. Proje oyun kodu güvenilir kabul edilir, güvenilmeyen modlara karşı güvenlik garantisi verilmez.

Detaylı [DSL tasarım özeti](DSL_DESIGN.md) uygulanmış compiler/Runtime dilimini, capability sınırlarını, LuaJIT doğrulama kanıtını ve ertelenmiş ECS benchmark/tasarım kapılarını kaydeder. Özel GC veya ölçülmüş DSL performans sonucu iddia edilmez.

### Alpha teslim fazları — planlama tahminleri

İlk beş fazın tahmini toplamı **15–20 iş haftasıdır**. **4–6 takvim ayı** tahmini entegrasyon, yeniden çalışma ve risk payını kapsar; taahhüt edilmiş teslim tarihi değildir. Faz 6 Beta hazırlığıdır ve Alpha tahminine dahil değildir.

#### Faz 1 — Core ve Runtime güvenilirliği (3–4 hafta)

- ECS entity/component yaşam döngüsü, Registry iterasyonu ve `DeferredCommands`, scene serialization/hata/migration, Physics–Transform senkronizasyonu, asset handle temizliği ve Runtime yaşam döngüsündeki deterministik regresyon boşluklarını kapat.
- API ve doğrulama beyanlarını mevcut uygulamayla karşılaştır; temiz Windows `windows-debug` ve `windows-release` configure/build/CTest kapılarını kur.
- CPU CTest, frame limitli Runtime smoke, Vulkan/GPU ve gerçek audio-device doğrulamalarını ayrı sonuçlar olarak raporla.

**Çıkış koşulu:** Temiz Windows Debug/Release CPU kapıları geçer ve belirlenen güvenilirlik boşluklarının deterministik testleri vardır; GPU ve aygıt kontrolleri ayrıca raporlanır.

#### Faz 2 — Modüllerin sağlamlaştırılması (3–4 hafta)

- Graphics kaynak/frame/resize yaşam döngüsünü, Audio/Input hata yollarını, Assets importer regresyonlarını ve modüller arası API sözleşmelerini tekrarlanabilir testlerle doğrula.
- LuaJIT ve Lua 5.4'ü desteklenen ayrı build/toolchain yapılandırmalarında doğrula; bir backend'in sonucunu diğerinden çıkarma.
- CPU testlerini Vulkan/GPU ve gerçek aygıt doğrulamalarından ayrı tut; ek refaktörü yalnızca build veya regresyon kanıtı destekliyorsa önceliklendir.

**Çıkış koşulu:** Kritik modül kabul testleri geçer, her Lua backend'inin sonucu açıkça belirtilir ve GPU/aygıt sınırlamaları ayrı kaydedilir.

#### Faz 3 — Uçtan uca oyun geliştirme testi (3–4 hafta)

- `../../examples/lua-2d` dosyasını 2D kabul yolu olarak koru: frame limitli Runtime çalışması lifecycle, input, entity transform ve orthographic quad/sprite çizimini kapsasın; CPU davranışını deterministik doğrula ve Vulkan çizimini ayrı raporla.
- 3D scene seçen, perspektif kamera kuran, paketlenmiş glTF modelini yükleyen ve oyun başına C++ host veya Editor olmadan Runtime model instance'ı oluşturan ayrı `examples/lua-3d/main.lua` akışı sağla.
- ScriptEngine ve AssetManager üzerinden gerçek 3D örneğini yükleyerek scene mode, kamera ayarı ve model importunu denetleyen deterministik CPU kapsamı ekle; frame limitli Vulkan çalışması görünür çizimi ayrıca doğrulasın.
- Input, ses, fizik ve Runtime API'lerini entegre et; her iki örneği de temiz proje dizininde, oyun başına C++ host veya Editor olmadan çalıştırmayı doğrula.
- Kaydetme/yükleme sınırlarını açıkla: `SceneSerializer` sahne verisini, `JsonDataSerializer` genel oyun payload'ını işler; custom ECS component kalıcılığı ayrı bir sözleşme ve karardır.
- Deterministik CPU kontrollerini, frame limitli Runtime smoke'u, Vulkan çizim doğrulamasını ve gerçek ses aygıtı kontrolünü ayrı raporla.

**Çıkış koşulu:** Tekrarlanabilir Lua 2D/3D örnek akışları, her akış için deterministik CPU kabulü, ayrı Runtime/Vulkan/aygıt kanıtları ve belgelenmiş save/load kapsamı. İki hat birbirinden bağımsız değerlendirilir ve özellik paritesi vaadi değildir.

#### Faz 4 — Strateji oyunu altyapısı (4–5 hafta)

- Grid/hex, spatial partitioning, pathfinding, selection/picking, sprite batching/culling ve büyük sahne benchmark'ını ayrı prototip ve ölçüm dilimleri olarak ele al.
- Optimizasyon seçmeden önce temsilî Windows Release iş yükleri kur; entity sayısını, frame/update p50/p95'i, bellek/allocation verisini ve ilgili build/backend bilgisini kaydet.
- Yalnızca ölçülmüş oyun ihtiyacının önceliklendirdiği prototipleri ilerlet; bu sistemlerin tümü Alpha çıkış şartı değildir.

**Çıkış koşulu:** Tekrarlanabilir büyük-sahne ölçümleri ve seçilen prototiplerin açık sonuçları; kanıt olmadan mimari yeniden yazımı veya optimizasyon taahhüt edilmez.

#### Faz 5 — Alpha ürün değerlendirmesi (2–3 hafta)

- Kullanıcı dokümantasyonunu, API açıklığını, Runtime hata raporlamasını, örnek projeleri ve kabul testlerini gerçek davranışla karşılaştır.
- Yeni geliştiricinin rehberi izleyerek temiz dizinde Lua projesi oluşturup çalıştırabildiğini doğrula; 2D ve 3D kabulünü ayrı değerlendir, özellik paritesi iddia etme.
- Açık riskleri gözden geçirip Windows CPU, backend, Runtime smoke, GPU ve aygıt sonuçlarını ayrı tutan Alpha kontrol listesiyle belgeli Beta go/no-go kararı ver.

**Çıkış koşulu:** Yeni geliştirici rehberden örnek proje oluşturup çalıştırabilir; Alpha kontrol listesi ve Beta go/no-go kararı belgelenmiştir.

#### Faz 6 — Beta hazırlığı (sonraki aşama; Alpha tahminine dahil değil)

- Yalnızca Faz 5 Beta kararı ve ayrıca açık kapsam yetkisi sonrası başlat. Editor geliştirmesini yeniden değerlendirme, Editor/Runtime entegrasyonu, asset workflow'u, UX/debug araçları ve Windows export'u ayrı kapılarla ele al.
- Alpha boyunca Editor kaynak, özellik ve hata düzeltme çalışmaları dondurulmuş kalır. Windows export Linux/macOS desteği taahhüdü oluşturmaz.

**Çıkış koşulu:** Beta kapsamı ve Editor'ın yeniden açılması açıkça onaylanmıştır; onaylanan her işin kabul ve doğrulama kapısı vardır.

## Ertelenen ürün özellikleri

### 1. CPU importer sonrasında Runtime görsel kapsamı

- CPU CTest artık `.gltf`/`.glb` core import'u, dense/sparse accessor'ları, scene'leri, PBR/image metadata'sını, animation sampling'i, skin palette'lerini ve morph deformation'ı kapsar; Lua Runtime model yükleme/instance/animation kontrolü sunar.
- Runtime şu anda triangle tabanlı mesh, base-color texture ve scalar material değerlerini yükler; diğer PBR texture slotları CPU verisinde korunur ancak Renderer shader'ı tarafından örneklenmez. Shear/perspective node matrix'leri ve point/line topolojileri Runtime instance kurulumunda açıkça reddedilir.
- Editor GPU akışı Alpha boyunca dondurulmuş ve değişmeden kalır. Optional glTF extension'lar açıkça reddedilir; importer ve Runtime sınırları için [asset biçimleri](ASSET_FORMATS.md) belgesine bakın.

### 2. Editör iş akışlarını olgunlaştırma

- **Tamamlandı:** Undo/redo, klavye kısayolları ve sahne düzenleme işlemlerinin geri alınabilir davranışı.
- **Tamamlandı:** 2D/3D viewport seçimi ve ray tabanlı yerleştirme; GUI'den bağımsız koordinat/hit-test regresyonları.
- **Tamamlandı (ilk dilim):** Dosya yolu tabanlı asset kataloğu, deterministik tarama ve import doğrulaması. GUID geçişi, import ayarları ve hot reload ayrı kapsamdır.
- Tamamlandı: Vulkan Editor entegrasyon testleri Yeni Sahne ve Sahne Yükle için kaydet/at/iptal kararlarını; Play/Stop için edit sahnesi, dirty durumu ve 2D/3D scene mode snapshot geri yüklemesini doğrular. Gerçek GUI fare/klavye otomasyonu manuel doğrulama gerektirir.
- **Tamamlandı:** Editor Scene için `1x (Kapalı)`, `2x`, `4x` ve `8x (Max)` MSAA; GPU desteği kontrol edilir, Scene rengi swapchain'e resolve edilir ve UI overlay tek örnekli pass'te çizilir.
- **Tamamlandı (ilk dilim):** Camera bileşeninin 2D orthographic/3D perspective ayarları Game panelinde kullanılır; Light bileşeni Inspector ve scene serialization'a bağlıdır. İlk etkin scene Light şu anda 3D çizimi etkiler.
- DPI/resize, GPU kaynak sahipliği ve scene save/load hata yolları için kalan regresyon/otomasyon testlerini genişletmek.

### 3. 2D çizim ve performans

- **Tamamlandı (ilk dilim):** PNG Sprite Sheet `.png.sprites.json` grid metadata'sı; frame/FPS/loop/ping-pong playback, Inspector kontrolleri, Lua play/pause/set-frame API'si, scene persistence ve tek GPU texture üzerinden UV frame seçimi. Named region/padding/spacing ve metadata hot reload sonraki dilimdedir.
- Sprite batching, culling ve ihtiyaç duyulan ilave image importer'larını eklemek.
- Frame interpolation, görünürlük/culling ve yüksek entity sayılı strateji sahnelerindeki darboğazları ölçmek.

### 4. Lua scripting'i oyun geliştirmeye hazırlama

Lua ana girişli Runtime host'u, lifecycle callback'leri ve allowlist tabanlı alt sistem bağlantıları uygulanmıştır; model yükleme ve animation kontrolü Assets/Graphics Lua modüllerinden kullanılabilir.

Lua API'si LÖVE2D uyumluluk katmanı olmayı hedeflemez. Yeni API genişletmeleri ayrı kapsamdır; Runtime lifecycle ve hata/kaynak sınırı regresyonları güvenilirlik çalışmasının parçasıdır.

- **Tamamlandı:** SceneSerializer v5 `LuaScriptComponent` asset ID'si ve enabled durumunu kaydeder; v1-v4 sahneleri geriye uyumludur.
- **Tamamlandı:** Her entity için ayrı Lua environment; `on_start(self)`, sabit adım `on_tick(self, dt)`, kare başına `on_update(self, dt)` ve kapanış `on_destroy(self)` callback'leri.
- **Tamamlandı:** `require("stratium")` yalnızca Entity, Transform ve Math alt modüllerini sunar. LuaJIT FFI ve dosya/sistem/debug erişimleri açılmaz; vektörler `glm::vec3` userdata ile taşınır.
- **Tamamlandı:** Inspector'dan script ekleme/etkinleştirme ve Play sırasında dosya değişimi hot reload; `on_save`/`on_reload` ile isteğe bağlı state migration.
- **Tamamlandı:** Script yükleme ve her callback için 200.000 instruction bütçesi; hata alan instance devre dışı kalır ve diğer entity script'leri çalışmayı sürdürür. Script asset'leri 1 MiB ile sınırlıdır.
- **Tamamlandı:** LuaJIT ve Lua 5.4 backend'lerinde lifecycle, hot reload ve callback sırasında entity silinmesi test edildi.
- **Tamamlandı:** Play sırasında eklenen, etkinleştirilen veya asset'i değiştirilen Lua Script component'ları senkronize edilir; eski instance `on_destroy` ile kapanır ve yenisi `on_start` ile başlar. Başlatma, tick, update ve durdurma callback sırası entity index'ine göre deterministiktir.
- **Tamamlandı:** Core/ECS, Input, Audio, Physics, Assets ve Graphics için allowlist tabanlı Lua modülleri bulunur. Assets metin okur ve CPU `.gltf`/`.glb` model resource'ları import eder; Graphics Runtime model instance'ı kurup animation oynatımını kontrol eder. Editor Lua'ya açılmaz.
- **Tamamlandı:** Lua `on_collision(self, event)` callback'i 2D/3D contact begin/end olaylarını entity bazında ve deterministik sırada iletir; event kuyruğu taşması açık hata olarak raporlanır.
- `DeferredCommands`, Registry iterasyonu dışına yapısal işlemleri taşıyan batch tabanlı kuyruk olarak eklendi; Runtime model creation Registry iterasyonu sırasında reddedilir ve kısmi entity/mesh kurulumunu geri alır. Yeni yapısal API'ler aynı sınırları korumalıdır.

#### Phase 2 — Lua runtime kaynak sınırları ve hata gözlemlenebilirliği (tamamlandı)

- Lua entity'leri ayrı environment kullansa da aynı `lua_State`'i paylaşır. Bu nedenle ilk heap kotası entity başına değil, `ScriptEngine` Lua VM'i başına uygulanır; per-entity kota bu mimari değişmedikçe kapsam dışıdır.
- Ölçülen boş VM/kütüphane taban çizgisi Lua 5.4'te 5.199/12.100 bayt, LuaJIT'te 12.916/25.012 bayttır. Başlatılmış bir script environment'i yaklaşık 52.645–64.754 bayt, dört environment 138.894–139.142 bayt kullanmıştır. Bu ölçümlere dayanarak her `ScriptEngine` VM'i için custom allocator ile 64 MiB üst sınır uygulanır. Lua heap'i dışındaki C++/Audio/Assets bellekleri bu kotaya dahil değildir.
- Allocation/reallocation/free ve kota aşımı sayılır; yükleme, callback ve hot-reload hataları script asset'i, entity ve callback bağlamıyla Editor Output/Inspector'da gösterilir. Tekrarlanan hata tanıları deduplicate edilir.
- Allocator sınırları/büyüme/küçülme/free, yükleme/callback/hot-reload hataları, instance izolasyonu, toparlanma ve temizleme testleri eklendi. 200.000 instruction budget korunur; ne o ne de heap kotası güvenlik sandbox'ı değildir.
- **Phase 2 kabul kapısı geçti:** LuaJIT Debug/Release ve Lua 5.4 Debug tam build/CTest matrislerinin her biri **22/22** geçti.
- Kapsam dışı: per-entity heap kotası, native debugger ve güvenilmeyen Lua için güvenlik sandbox'ı. Debugger ayrı bir sonraki faz olarak değerlendirilebilir.

## Ertelenen ürün aşamaları

Editor proje merkezi çalışmaları mevcut Editor temelini tanımlar; Alpha Lua Runtime yolu değildir ve Editor Beta'ya kadar dondurulmuştur. Windows export yalnızca Faz 5 Beta go/no-go kararı ve ayrı kapsam yetkisinden sonra değerlendirilir. Linux/macOS desteği vaat edilmez.

### 1. Editor-first proje merkezi ve calisma alani yenilemesi — tamamlandi

- Editor sahne yuklemeden proje merkezinde acilir. Proje olusturma/ice aktarma, gorunen adi duzenleme, favori, siralama, arama, secilen klasorde sinirli tarama ve dosyalari silmeden listeden kaldirma bulunur.
- Kullanici dizinindeki proje kutuphanesi surumludur ve atomik yazilir. Import proje ayarlarini ve baslangic sahnesini dogrular; tarama yalnizca secilen klasor ve dogrudan alt klasorlerini inceler.
- Proje acilinca ayarli baslangic sahnesi yuklenir ve mevcut Play/Stop calisma alanina gecilir. Pencere basligi `Stratium Engine` veya `<sahne> - <proje> - Stratium Engine` bicimindedir; `Editor` icermez.
- Yalnizca `Stratium Dark` ve `Stratium Light` sunulur. Tema ve UI olcegi saklanir; eski sistem temasi tercihi Dark'a tasinir. Alpha arayuzu Ingilizcedir ve dil secicisi yoktur.
- Inter, JetBrains Mono ve Lucide icon fontu, upstream lisanslariyla Editor executable'inin yanina dagitilir. Yeni identifier'lar `snake_case` kullanir; ilgisiz engine kodu ve mevcut API/kayit bicimleri topluca degistirilmemistir.
- Proje kutuphanesi, ayar migration'i ve acilis/baslik davranisi icin odakli otomatik testler eklendi.

**Kabul kapisi:** Proje, tercih ve baslik/acilis testleri gecer. GUI klasor secici ve GPU cizimi manuel smoke test gerektirir.

### 2. Windows oyun export'u — güvenilirlik kapısı sonrası karar adayı

Windows export'u yalnızca Faz 5 Beta go/no-go kararı sonrasında ayrıca onaylanırsa başlatılır; aşağıdaki maddeler onay durumunda geçerli kabul koşullarıdır.

- Editor'dan proje yapilandirmasi, baslangic sahnesi ve gerekli asset/runtime bagimliliklarini dogrulayarak tasinabilir bir Windows oyun ciktisi uret.
- Export pipeline'ini Editor UI'dan ayristir; hata durumunda hangi proje/asset/ayar sorun cikardi raporla ve eksik ciktiyi basarili gibi birakma.
- Temiz dizine export, bagimlilik toplama, tekrar uretilebilir build ve Editor'dan bagimsiz acilisi dogrula.

### 3. Linux Engine/Editor desteği — planlanmadı

Linux şu an resmi geliştirme/doğrulama hedefi değildir ve destek sözü verilmez. Ancak ayrı bir kapsam kararıyla değerlendirilirse CMake/bağımlılıklar, SDL3/SDL_GPU/Vulkan, dosya yolları ve CI/test ortamı incelenmeli; GPU doğrulaması yalnızca uygun donanım/ortamda raporlanmalıdır.

### 4. Linux oyun export'u — planlanmadı

Linux export'u, Linux Engine desteği ayrıca onaylanmadan ele alınmaz. Onaylanması halinde runtime bağımlılıkları, asset paketleme, dosya izinleri, büyük/küçük harfe duyarlı yollar, temiz çıktı dizini ve launch doğrulaması için ayrı kabul koşulları tanımlanmalıdır.

### Sürekli ECS kalıcılığı ve motor/platform kapsamı

- Özel ECS component'leri için açık reflection/metadata ve scene serialization sözleşmesi belirlemek.
- Modüller arası API'leri, yaşam döngüsü kurallarını ve örnekleri olgunlaştırmak.
- Debug/Release yapılandırmaları ve otomatik testleri sürdürmek.
- Windows resmi geliştirme/doğrulama hedefi olarak kalır. Linux/macOS desteği veya bunlar için export taahhüdü yoktur; her genişleme ayrı karar gerektirir.
- Performans ölçümlerine göre bellek, yükleme ve render darboğazlarını iyileştirmek.

## Alpha içerik kapsamı — mevcut durum

Audio, JSON, TOML, TTF, OBJ/MTL, glTF 2.0 core CPU import'u, PNG/JPEG decode ve başlangıç kapsamındaki KTX2 entegrasyonları belgelenen kapsamlarında uygulanmıştır. Bu durum Editor özelliği önceliği oluşturmaz; Editor Beta'ya kadar dondurulmuştur. İçerik formatları güvenli, deterministik, hata mesajları açık ve proje dosyaları sürümlenebilir olmalıdır.

- **Ses — tamamlandı:** Editor WAV ve OGG Vorbis asset'lerini tanır; Asset Inspector'dan önizleme başlatma/durdurma ve volume ayarı sunar. Audio testleri WAV/OGG decode ve oynatmayı, volume, durdurmayı ve bozuk OGG hatasını kapsar; Editor GPU entegrasyon testi preview/stop akışını doğrular.
- **JSON verisi — tamamlandı:** SceneSerializer ve Asset Catalog sürümlü JSON kullanır; eski sahne ve catalog biçimleri uyumluluk/migration kapsamında korunur. Genel oyun verisi için `JsonDataSerializer`, `stratium.data` v1 envelope'ı içinde serbest biçimli JSON payload'larını serialize/deserialize eder; bilinmeyen sürüm ve bozuk/eksik alanları reddeder, hata durumunda hedef veriyi değiştirmez.
- **TOML konfigürasyonu — tamamlandı:** Proje başlangıç sahnesi `.stratium/project.toml` içinde, Editor tema/MSAA tercihleri kullanıcı dizinindeki `editor.toml` içinde saklanır. Her iki dosya da format/sürüm alanları taşır; eksik dosyalarda varsayılanlar kullanılır, bozuk/uyumsuz dosyalar açık hatayla reddedilir. `.ini` ayarları okunur, Editor tercihleri TOML'a taşınır ve yeni yazımlar atomiktir. Dear ImGui yerleşim dosyası `layout.ini` olarak kalır.
- **TrueType font — tamamlandı:** File System `.ttf` asset'lerini tanır; Asset Inspector'dan Editor fontu olarak seçme/yenileme ve varsayılan fonta dönme sunulur. Font yolu proje `assets/` köküyle sınırlandırılır, kaynak yüklemeden önce doğrulanır, 32 MiB ile sınırlıdır; atlas güncellemeleri ImGui frame'i dışında uygulanır, kaynak yaşam döngüsü ve DPI ölçeklemesi korunur.
- **3D model — CPU import ve Lua Runtime ilk dilimi:** OBJ/MTL belgelenen statik geometri/material alt kümesini destekler. Assets glTF 2.0 core scene, mesh attribute, PBR/image, animation, skin ve morph verisini import eder; Lua Runtime model yükleyip instance oluşturabilir. Runtime triangle rendering, base-color texture sampling ve CPU skin/morph update yapar; Editor scene yerleştirme bu Alpha yolunun parçası değildir ve dondurulmuştur.
- **2D görsel/texture — JPEG/JPG tamamlandı:** `.jpg`/`.jpeg` uzantıları büyük/küçük harf duyarsız tanınır; SDL_image/STB ile JPEG RGBA8'e decode edilip Asset Inspector'da doğrulanır, sprite olarak viewport'a bırakılabilir ve GPU'ya yüklenir. Kodlanmış görsel 128 MiB, boyutlar 16384/kenar ve toplamda 64 milyon piksel sınırına tabidir; bozuk dosya açık hata verir.
- **2D görsel/texture — KTX2 tamamlandı (ilk kapsam):** 2D tek katmanlı `R8G8B8A8_UNORM`/`SRGB` KTX2 ve tanımlayıcı doğrulaması desteklenir; base mip RGBA8 olarak yüklenir, sRGB formatı GPU'da korunur. 128 MiB dosya, 16384 piksel kenar ve 64 milyon piksel sınırları uygulanır. Basis/ETC1S/UASTC ve diğer supercompression yöntemleri, GPU blok-compressed formatlar, array/cubemap/3D içerikler için transcode/fallback uygulanmaz; bunlar tanılayıcı hata ile reddedilir. Mipmap tablosu doğrulanır ancak yalnızca base mip kullanılır.

**Alpha kabul kapısı:** Her format File System'de doğru tanınır; geçerli örnek yüklenir/önizlenir veya sahnede kullanılır; hatalı ve desteklenmeyen içerik açık hata üretir; proje/sahne verisi sürüm ve migration testlerinden geçer.

## Uzun vadeli değerlendirme alanları

- Breakpoint/debugger entegrasyonu ve script runtime bellek ölçümü/kotası.
- Daha kapsamlı asset import/build pipeline'ı ve proje biçimi.
- Strateji oyunları için yüksek entity sayılarında sistem ve render performansı.
- macOS desteği taahhüt edilmemiştir; ihtiyaç doğarsa ayrı bir platform kararı ve teknik değerlendirme gerekir.
- Gereksinim ve kullanım senaryosu oluştuğunda mobil desteği.

Konsol, Web, DirectX ve Metal şu anki hedef kapsamına dahil değildir. 3D fizik için Jolt Physics, 2D fizik için Box2D kullanılacaktır; özel fizik motoru yazılması planlanmamaktadır. 2D/3D pipeline'ların bulunması, özelliklerinin veya üretim olgunluğunun eşit olduğu anlamına gelmez.

## Yol haritası notları

- Yol haritası garanti edilmiş teslim tarihleri içermez.
- Yeni hedefler, tamamlanan prototiplerden ve ölçülen ihtiyaçlardan edinilen deneyime göre sıralanır.
- Tamamlanmış bir temel modül, o modülün bütün üretim özelliklerinin hazır olduğu anlamına gelmez.
