# Stratium Engine yol haritası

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
- **Scripting başlangıç altyapısı:** sol2 ile LuaJIT/Lua 5.4 runtime seçimi, temel World/Transform bağlamaları ve kontrollü standart kütüphane erişimi.
- **Editör runtime temeli:** isimli entity'ler, sürümlü Transform/hiyerarşi ve kararlı mesh asset ID'leri, Engine Play/Pause, 2D/3D viewport çizimi, SDL_GPU overlay entegrasyon noktası ve Engine-owned AssetManager yaşam döngüsü.
- **Editör ilk dikey dilimi:** ayrı `modules/editor` Dear ImGui hedefi; dockable paneller, koyu/açık tema, ECS hierarchy/Transform düzenleme, etkileşimli 2D/3D scene view, scene load/save, Play/Pause ve Lua konsolu.
- **Editör çalışma akışı:** sistem temasını izleyen cihaz teması seçimi ve Play/Stop sırasında edit sahnesini geri yükleyen snapshot/restore.
- **Editör içerik akışları:** sahne/asset kalıcılığı, kaydedilmemiş değişiklik koruması, PNG Asset Inspector ve 2D sprite sürükle-bırak; VS Code harici editör bağlantısı.
- **İlk glTF 2.0 akışı:** `.glb` statik üçgen mesh import'u, node dönüşümleri, base-color faktörü ve gömülü PNG base-color texture/`MASK` alpha; 3D viewport'a bırakma ve sahne tekrar açıldığında asset ID ile GPU kaynak çözümleme. Transparan materyaller opaklardan sonra, mesh origin derinliğine göre geriden öne çizilir. Tam glTF materyal/animasyon desteği değildir.
- **Sahne/Physics kalıcılığı:** SceneSerializer v5, Lua Script asset referansları dahil sprite ve 2D/3D Physics ayarlarını saklar; v1-v4 dosyaları okunur. Physics runtime hızları ve GPU handle'ları kalıcı değildir.

Bu maddeler erken aşamadaki 2D/3D yapı taşlarını ifade eder; tam özellikli bir oyun/editör iş akışı veya üretime hazır motor anlamına gelmez.

## Sıradaki geliştirme hedefleri

### 1. GLB ve 3D görsel iş akışını derinleştirme

- GLB importer'ını gerçek varlıklar, hatalı/güvenilmeyen dosyalar, kaynak temizliği ve sahne tekrar açma senaryolarıyla otomatik test etmek.
- Tamamlandı: GLB gömülü PNG base-color texture, UV0, `MASK`/temel `BLEND`, normal okuma ve eksik normallerin üçgenlerden üretilmesi; metallic/roughness faktörleri ve sabit yönlü ışıkla temel GGX/Cook-Torrance shading. Normal-map ve metallic-roughness texture'ları henüz desteklenmez ve açık hata verir. GPU import rollback'i, gerçek `TrafficCone.glb` import'u, scene reopen ve materyal çizimi için Vulkan entegrasyon testi vardır.
- Skinning/animasyon, indeksli geometri ve harici URI buffer'ları için gereksinim ve kaynak yaşam döngüsü tasarlamak; sınırları kullanıcıya açıkça raporlamak.

### 2. Editör iş akışlarını olgunlaştırma

- **Tamamlandı:** Undo/redo, klavye kısayolları ve sahne düzenleme işlemlerinin geri alınabilir davranışı.
- **Tamamlandı:** 2D/3D viewport seçimi ve ray tabanlı yerleştirme; GUI'den bağımsız koordinat/hit-test regresyonları.
- **Tamamlandı (ilk dilim):** Dosya yolu tabanlı asset kataloğu, deterministik tarama ve import doğrulaması. GUID geçişi, import ayarları ve hot reload ayrı kapsamdır.
- Tamamlandı: Vulkan Editor entegrasyon testleri Yeni Sahne ve Sahne Yükle için kaydet/at/iptal kararlarını; Play/Stop için edit sahnesi, dirty durumu ve 2D/3D scene mode snapshot geri yüklemesini doğrular. Gerçek GUI fare/klavye otomasyonu manuel doğrulama gerektirir.
- **Tamamlandı:** Editor Scene için `1x (Kapalı)`, `2x`, `4x` ve `8x (Max)` MSAA; GPU desteği kontrol edilir, Scene rengi swapchain'e resolve edilir ve UI overlay tek örnekli pass'te çizilir.
- DPI/resize, GPU kaynak sahipliği ve scene save/load hata yolları için kalan regresyon/otomasyon testlerini genişletmek.

### 3. 2D çizim ve performans

- Sprite batching, sprite sheet/animasyon ve ihtiyaç duyulan ilave image importer'larını eklemek.
- Frame interpolation, görünürlük/culling ve yüksek entity sayılı strateji sahnelerindeki darboğazları ölçmek.

### 4. Lua scripting'i oyun geliştirmeye hazırlama

Bu bölüm iki faza ayrılmıştır. **Phase 1 tamamlandı**: lifecycle ve allowlist tabanlı alt sistem bağlantıları LuaJIT ile Lua 5.4 üzerinde doğrulandı.

- **Tamamlandı:** SceneSerializer v5 `LuaScriptComponent` asset ID'si ve enabled durumunu kaydeder; v1-v4 sahneleri geriye uyumludur.
- **Tamamlandı:** Her entity için ayrı Lua environment; `on_start(self)`, sabit adım `on_tick(self, dt)`, kare başına `on_update(self, dt)` ve kapanış `on_destroy(self)` callback'leri.
- **Tamamlandı:** `require("stratium")` yalnızca Entity, Transform ve Math alt modüllerini sunar. LuaJIT FFI ve dosya/sistem/debug erişimleri açılmaz; vektörler `glm::vec3` userdata ile taşınır.
- **Tamamlandı:** Inspector'dan script ekleme/etkinleştirme ve Play sırasında dosya değişimi hot reload; `on_save`/`on_reload` ile isteğe bağlı state migration.
- **Tamamlandı:** Script yükleme ve her callback için 200.000 instruction bütçesi; hata alan instance devre dışı kalır ve diğer entity script'leri çalışmayı sürdürür. Script asset'leri 1 MiB ile sınırlıdır.
- **Tamamlandı:** LuaJIT ve Lua 5.4 backend'lerinde lifecycle, hot reload ve callback sırasında entity silinmesi test edildi.
- **Tamamlandı:** Play sırasında eklenen, etkinleştirilen veya asset'i değiştirilen Lua Script component'ları senkronize edilir; eski instance `on_destroy` ile kapanır ve yenisi `on_start` ile başlar. Başlatma, tick, update ve durdurma callback sırası entity index'ine göre deterministiktir.
- **Tamamlandı:** Core/ECS, Input, Audio, Physics, Assets ve Graphics için allowlist tabanlı Lua modülleri eklendi. Physics yalnızca body-state/raycast sorguları ve bounded begin/end collision event'leri sunar; Assets metin okuma ile sınırlıdır, Graphics yalnızca kullanılabilirlik sorgular, Editor Lua'ya açılmaz.
- **Tamamlandı:** Lua `on_collision(self, event)` callback'i 2D/3D contact begin/end olaylarını entity bazında ve deterministik sırada iletir; event kuyruğu taşması açık hata olarak raporlanır.
- `DeferredCommands`, Registry iterasyonu dışına yapısal işlemleri taşıyan batch tabanlı kuyruk olarak eklendi; script API şu an callback'leri Registry iterasyonu dışında çalıştırdığı için doğrudan World işlemlerini kullanır. Daha geniş yapısal API'ler eklenirken deferred komut kullanımı ve rollback davranışı ayrıca tasarlanmalı.

#### Phase 2 — Lua runtime kaynak sınırları ve hata gözlemlenebilirliği (tamamlandı)

- Lua entity'leri ayrı environment kullansa da aynı `lua_State`'i paylaşır. Bu nedenle ilk heap kotası entity başına değil, `ScriptEngine` Lua VM'i başına uygulanır; per-entity kota bu mimari değişmedikçe kapsam dışıdır.
- Ölçülen boş VM/kütüphane taban çizgisi Lua 5.4'te 5.199/12.100 bayt, LuaJIT'te 12.916/25.012 bayttır. Başlatılmış bir script environment'i yaklaşık 52.645–64.754 bayt, dört environment 138.894–139.142 bayt kullanmıştır. Bu ölçümlere dayanarak her `ScriptEngine` VM'i için custom allocator ile 64 MiB üst sınır uygulanır. Lua heap'i dışındaki C++/Audio/Assets bellekleri bu kotaya dahil değildir.
- Allocation/reallocation/free ve kota aşımı sayılır; yükleme, callback ve hot-reload hataları script asset'i, entity ve callback bağlamıyla Editor Output/Inspector'da gösterilir. Tekrarlanan hata tanıları deduplicate edilir.
- Allocator sınırları/büyüme/küçülme/free, yükleme/callback/hot-reload hataları, instance izolasyonu, toparlanma ve temizleme testleri eklendi. 200.000 instruction budget korunur; ne o ne de heap kotası güvenlik sandbox'ı değildir.
- **Phase 2 kabul kapısı geçti:** LuaJIT Debug/Release ve Lua 5.4 Debug tam build/CTest matrislerinin her biri **22/22** geçti.
- Kapsam dışı: Lua API yüzeyini genişletmek, per-entity heap kotası, native debugger ve güvenilmeyen Lua için güvenlik sandbox'ı. Debugger ayrı bir sonraki faz olarak değerlendirilebilir.

## Lua Phase 2 sonrasındaki ürün aşamaları

Aşağıdaki sıra, Lua Phase 2 kabul kapısı geçtikten sonraki hedefleri tanımlar. Bunlar planlanmıştır; henüz uygulanmış özellikler değildir.

### 1. Windows için oyun export'u

- Editor'dan proje yapılandırması, başlangıç sahnesi ve gerekli asset/runtime bağımlılıklarını doğrulayarak taşınabilir bir Windows oyun çıktısı üret.
- Export pipeline'ını Editor UI'dan ayrıştır; hata durumunda hangi proje/asset/ayarın sorun çıkardığını bildir ve eksik ya da bozuk çıktıyı başarılı gibi bırakma.
- Temiz bir dizine export, bağımlılık toplama, tekrar üretilebilir build ve export edilen oyunun Editor'dan bağımsız açılışını doğrula.

**Kabul kapısı:** Windows'ta export edilen örnek proje temiz bir hedef dizinde başlar, başlangıç sahnesini ve gerekli asset'leri yükler; bozuk proje/asset girdileri açık hata verir.

### 2. Linux Engine ve Editor desteği

- CMake ve bağımlılıkları, SDL3 pencere/olay akışını, SDL_GPU/Vulkan renderer'ını, dosya yollarını, input/audio/physics ve Editor kaynaklarını Linux'ta derlenip çalışacak hale getir.
- Linux doğrulamasını WSL üzerinden yap. Otomatik testler ve build WSL'de çalışmalı; grafik smoke testleri yalnızca WSLg/Vulkan ortamı uygunsa çalıştırılmalı ve bu kısıt açıkça raporlanmalı.
- Windows build/test/export davranışını regresyona karşı koru; platforma özel farkları ortak kodda gizli varsayımlara dönüştürme.

**Kabul kapısı:** Engine ve Editor Linux hedefleri WSL'de configure/build/test edilir; örnek runtime ve Editor açılışı doğrulanır. WSL grafik desteği yoksa GPU doğrulaması atlandı olarak kaydedilir, başarılı sayılmaz.

### 3. Linux için oyun export'u

- Ortak export pipeline'ına Linux executable, gerekli runtime bağımlılıkları ve proje asset'lerinin paketlenmesini ekle.
- Dosya izinleri, büyük/küçük harfe duyarlı yollar, temiz hedef dizin ve çalıştırma yönergelerini doğrula.

**Kabul kapısı:** Linux export çıktısı WSL'de çalışır, başlangıç sahnesini ve varlıklarını yükler; Windows export regresyon testleri de geçer.

### 4. Editor başlangıç ekranı ve arayüz yenilemesi

- Editor açılışında sahne yerine proje merkezi göster; proje açılana kadar oyun sahnesi yükleme. Proje merkezinden oluşturma, mevcut projeyi içe aktarma, adlandırma, düzenleme, sıralama, favorileme, arama/tarama ve listeden kaldırma akışlarını sağla. Listeden kaldırma varsayılan olarak proje dosyalarını silmemelidir.
- Proje açılınca çalışma alanına geç; pencere başlığı proje ve açık sahneyi göstermeli. Proje yokken başlık `Stratium Engine`, proje açıkken `Stratium Engine — <proje> — <sahne>` biçiminde olmalı; `Editor` ibaresi kullanılmamalı.
- Unreal, Unity ve Godot'un keşfedilebilirlik ve iş akışı örüntülerinden yararlan; markalama veya arayüzlerini kopyalamadan mevcut karmaşayı azaltan, hiyerarşi/Inspector/viewport ilişkisi net bir düzen kur.
- Yalnızca iki yerleşik tema sun: `Stratium Dark` ve `Stratium Light`; cihaz temasını kaldır. UI ölçeklendirme tercihi kalıcı olmalı ve DPI/yeniden boyutlandırmada okunabilirliği korumalı.
- Genel UI için Inter, konsol/kod alanları için JetBrains Mono, ikonlar için Lucide Icons fontunu kullan. Font kaynağı, lisans ve glyph kapsamını doğrula; ikon fontu tedarikinde belirsizlik varsa onaylı ve sürdürülebilir bir paketleme yöntemi seç.
- Alpha boyunca dil İngilizce olarak sabit kalır; dil seçimi/yerelleştirme ayarı bu faza eklenmez. Motor ve Editor isimlendirme standardı `snake_case` olur; mevcut semboller envanterlenip kademeli taşınır. Public API için gerekirse uyumluluk alias/deprecation, kayıtlı veriler için sürümlü migrasyon kullanılır.

**Kabul kapısı:** İlk açılış proje merkezine gelir ve sahne yüklemez; proje işlemleri güvenli ve kalıcıdır; tema, UI ölçeği ve pencere başlığı doğru çalışır; fontlar DPI'da okunaklıdır; İngilizce dışı dil seçimi görünmez.

### Sürekli ECS kalıcılığı ve motor/platform kapsamı

- Özel ECS component'leri için açık reflection/metadata ve scene serialization sözleşmesi belirlemek.
- Modüller arası API'leri, yaşam döngüsü kurallarını ve örnekleri olgunlaştırmak.
- Debug/Release yapılandırmaları ve otomatik testleri sürdürmek.
- Linux desteğini yukarıdaki Engine/Editor/export kapılarıyla doğrulamak; macOS desteğini Alpha kapsamına almamak ve Beta sürümü için planlamak.
- Performans ölçümlerine göre bellek, yükleme ve render darboğazlarını iyileştirmek.

## Alpha sürüm için Editor ve içerik hedefleri

Bu hedefler mevcut GLB/PBR ve Editor iş akışı aşamalarının ardından alpha sürüm kapsamına eklendi. Audio, JSON, TOML, TTF, temel OBJ, JPEG/JPG ve başlangıç kapsamındaki KTX2 entegrasyonları tamamlandı. İçerik formatları güvenli, deterministik, hata mesajları açık ve proje dosyaları sürümlenebilir olmalıdır.

- **Ses — tamamlandı:** Editor WAV ve OGG Vorbis asset'lerini tanır; Asset Inspector'dan önizleme başlatma/durdurma ve volume ayarı sunar. Audio testleri WAV/OGG decode ve oynatmayı, volume, durdurmayı ve bozuk OGG hatasını kapsar; Editor GPU entegrasyon testi preview/stop akışını doğrular.
- **JSON verisi — tamamlandı:** SceneSerializer ve Asset Catalog sürümlü JSON kullanır; eski sahne ve catalog biçimleri uyumluluk/migration kapsamında korunur. Genel oyun verisi için `JsonDataSerializer`, `stratium.data` v1 envelope'ı içinde serbest biçimli JSON payload'larını serialize/deserialize eder; bilinmeyen sürüm ve bozuk/eksik alanları reddeder, hata durumunda hedef veriyi değiştirmez.
- **TOML konfigürasyonu — tamamlandı:** Proje başlangıç sahnesi `.stratium/project.toml` içinde, Editor tema/MSAA tercihleri kullanıcı dizinindeki `editor.toml` içinde saklanır. Her iki dosya da format/sürüm alanları taşır; eksik dosyalarda varsayılanlar kullanılır, bozuk/uyumsuz dosyalar açık hatayla reddedilir. `.ini` ayarları okunur, Editor tercihleri TOML'a taşınır ve yeni yazımlar atomiktir. Dear ImGui yerleşim dosyası `layout.ini` olarak kalır.
- **TrueType font — tamamlandı:** Content Browser `.ttf` asset'lerini tanır; Asset Inspector'dan Editor fontu olarak seçme/yenileme ve varsayılan fonta dönme sunulur. Font yolu proje `assets/` köküyle sınırlandırılır, kaynak yüklemeden önce doğrulanır, 32 MiB ile sınırlıdır; atlas güncellemeleri ImGui frame'i dışında uygulanır, kaynak yaşam döngüsü ve DPI ölçeklemesi korunur.
- **3D model — temel OBJ desteği tamamlandı:** Content Browser `.obj`/`.mtl` dosyalarını tanır; statik polygon yüzleri üçgenlere dönüştürülür, pozitif/negatif indeksler, normals/UV ve temel MTL `Kd`, `d`, `Tr` değerleri desteklenir. Asset Inspector CPU import doğrulaması yapar, OBJ sahneye bırakılıp yeniden açılabilir. Import 128 MiB OBJ, 16 MiB MTL, 1 MiB satır ve 5 milyon eleman sınırlarına tabidir; MTL texture map'leri açıkça reddedilir. Object/group ayrımı, animasyon ve gelişmiş materyaller desteklenmez.
- **2D görsel/texture — JPEG/JPG tamamlandı:** `.jpg`/`.jpeg` uzantıları büyük/küçük harf duyarsız tanınır; SDL_image/STB ile JPEG RGBA8'e decode edilip Asset Inspector'da doğrulanır, sprite olarak viewport'a bırakılabilir ve GPU'ya yüklenir. Kodlanmış görsel 128 MiB, boyutlar 16384/kenar ve toplamda 64 milyon piksel sınırına tabidir; bozuk dosya açık hata verir.
- **2D görsel/texture — KTX2 tamamlandı (ilk kapsam):** 2D tek katmanlı `R8G8B8A8_UNORM`/`SRGB` KTX2 ve tanımlayıcı doğrulaması desteklenir; base mip RGBA8 olarak yüklenir, sRGB formatı GPU'da korunur. 128 MiB dosya, 16384 piksel kenar ve 64 milyon piksel sınırları uygulanır. Basis/ETC1S/UASTC ve diğer supercompression yöntemleri, GPU blok-compressed formatlar, array/cubemap/3D içerikler için transcode/fallback uygulanmaz; bunlar tanılayıcı hata ile reddedilir. Mipmap tablosu doğrulanır ancak yalnızca base mip kullanılır.

**Alpha kabul kapısı:** Her format Content Browser'da doğru tanınır; geçerli örnek yüklenir/önizlenir veya sahnede kullanılır; hatalı ve desteklenmeyen içerik açık hata üretir; proje/sahne verisi sürüm ve migration testlerinden geçer.

## Uzun vadeli değerlendirme alanları

- Breakpoint/debugger entegrasyonu ve script runtime bellek ölçümü/kotası.
- Daha kapsamlı asset import/build pipeline'ı ve proje biçimi.
- Strateji oyunları için yüksek entity sayılarında sistem ve render performansı.
- macOS desteği Beta sürümü için planlanır; grafik yolu ve Vulkan/MoltenVK uyumluluğu o aşamada araştırılır.
- Gereksinim ve kullanım senaryosu oluştuğunda mobil desteği.

Konsol, Web, DirectX ve Metal şu anki hedef kapsamına dahil değildir. 3D fizik için Jolt Physics, 2D fizik için Box2D kullanılacaktır; özel fizik motoru yazılması planlanmamaktadır. 2D/3D pipeline'ların bulunması, özelliklerinin veya üretim olgunluğunun eşit olduğu anlamına gelmez.

## Yol haritası notları

- Yol haritası garanti edilmiş teslim tarihleri içermez.
- Yeni hedefler, tamamlanan prototiplerden ve ölçülen ihtiyaçlardan edinilen deneyime göre sıralanır.
- Tamamlanmış bir temel modül, o modülün bütün üretim özelliklerinin hazır olduğu anlamına gelmez.
