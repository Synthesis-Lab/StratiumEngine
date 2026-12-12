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

- Undo/redo, klavye kısayolları ve içerik/sahne işlemleri için net hata/geri alma davranışı eklemek.
- Viewport seçimini merkez-nokta yaklaşımının ötesine taşımak; 3D raycast/hit-test ile sahne yerleştirmeyi geliştirmek.
- Asset metadata/GUID kataloğu, import pipeline ve hot reload gereksinimlerini tanımlayıp ölçerek uygulamak.
- Tamamlandı: Vulkan Editor entegrasyon testleri Yeni Sahne ve Sahne Yükle için kaydet/at/iptal kararlarını; Play/Stop için edit sahnesi, dirty durumu ve 2D/3D scene mode snapshot geri yüklemesini doğrular. Gerçek GUI fare/klavye otomasyonu manuel doğrulama gerektirir.
- Editor Scene için `1x (Kapalı)`, `2x`, `4x` ve `8x (Max)` MSAA tamamlandı; GPU örnek sayısı desteği kontrol ediliyor, Scene rengi swapchain'e resolve ediliyor ve UI overlay tek örnekli pass'te çiziliyor.
- DPI/resize, GPU kaynak sahipliği ve scene save/load hata yolları için kalan regresyon/otomasyon testlerini genişletmek.

### 3. 2D çizim ve performans

- Sprite batching, sprite sheet/animasyon ve ihtiyaç duyulan ilave image importer'larını eklemek.
- Frame interpolation, görünürlük/culling ve yüksek entity sayılı strateji sahnelerindeki darboğazları ölçmek.

### 4. Lua scripting'i oyun geliştirmeye hazırlama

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
- Kalan: allocator tabanlı bellek kotasını değerlendirmek. Yeni modül API'leri LuaJIT ve Lua 5.4 backend'lerinde test edilmiştir; instruction sınırı tek başına güvenlik sandbox'ı değildir.

### 5. ECS kalıcılığı ve motor/platform kapsamı

- Özel ECS component'leri için açık reflection/metadata ve scene serialization sözleşmesi belirlemek.
- Modüller arası API'leri, yaşam döngüsü kurallarını ve örnekleri olgunlaştırmak.
- Debug/Release yapılandırmaları ve otomatik testleri sürdürmek.
- Windows dışındaki platform desteğini ayrı bir uyumluluk ve doğrulama aşaması olarak planlamak.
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
- Linux ve macOS desteği; macOS grafik yolu için Vulkan/MoltenVK araştırması.
- Gereksinim ve kullanım senaryosu oluştuğunda mobil desteği.

Konsol, Web, DirectX ve Metal şu anki hedef kapsamına dahil değildir. 3D fizik için Jolt Physics, 2D fizik için Box2D kullanılacaktır; özel fizik motoru yazılması planlanmamaktadır. 2D/3D pipeline'ların bulunması, özelliklerinin veya üretim olgunluğunun eşit olduğu anlamına gelmez.

## Yol haritası notları

- Yol haritası garanti edilmiş teslim tarihleri içermez.
- Yeni hedefler, tamamlanan prototiplerden ve ölçülen ihtiyaçlardan edinilen deneyime göre sıralanır.
- Tamamlanmış bir temel modül, o modülün bütün üretim özelliklerinin hazır olduğu anlamına gelmez.
