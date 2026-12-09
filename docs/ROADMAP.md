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
- **Sahne/Physics kalıcılığı:** SceneSerializer v4, sprite ve 2D/3D Physics ayarlarını saklar; v1-v3 dosyaları okunur. Physics runtime hızları ve GPU handle'ları kalıcı değildir.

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
- Editor Scene için `1x (Kapalı)`, `2x`, `4x` ve `8x (Max)` MSAA tamamlandı; GPU örnek sayısı desteği kontrol ediliyor, Scene rengi swapchain'e resolve ediliyor ve UI overlay tek örnekli pass'te çiziliyor.
- DPI/resize, GPU kaynak sahipliği ve scene save/load için regresyon/otomasyon testlerini genişletmek.

### 3. 2D çizim ve performans

- Sprite batching, sprite sheet/animasyon ve ihtiyaç duyulan ilave image importer'larını eklemek.
- Frame interpolation, görünürlük/culling ve yüksek entity sayılı strateji sahnelerindeki darboğazları ölçmek.

### 4. Lua scripting'i oyun geliştirmeye hazırlama

- Script bileşeni/instance yaşam döngüsü ve World ile kontrollü entegrasyon.
- `OnCreate`, `OnUpdate` ve `OnDestroy` benzeri oyun callback'leri.
- Script kaynaklı ECS yapısal değişiklikleri için güvenli/deferred işlem yaklaşımı.
- LuaJIT ve Lua 5.4 arasında desteklenen ortak script API'sini tanımlamak ve test etmek.
- Bellek kullanımı, hata raporlama ve script çalışma bütçesi ihtiyaçlarını ölçerek ele almak.

### 5. ECS kalıcılığı ve motor/platform kapsamı

- Özel ECS component'leri için açık reflection/metadata ve scene serialization sözleşmesi belirlemek.
- Modüller arası API'leri, yaşam döngüsü kurallarını ve örnekleri olgunlaştırmak.
- Debug/Release yapılandırmaları ve otomatik testleri sürdürmek.
- Windows dışındaki platform desteğini ayrı bir uyumluluk ve doğrulama aşaması olarak planlamak.
- Performans ölçümlerine göre bellek, yükleme ve render darboğazlarını iyileştirmek.

## Alpha sürüm için Editor ve içerik hedefleri

Bu hedefler mevcut GLB/PBR ve Editor iş akışı aşamalarının ardından alpha sürüm kapsamına eklendi; mevcut özellikler değildir. İçerik formatları güvenli, deterministik, hata mesajları açık ve proje dosyaları sürümlenebilir olmalıdır.

- **Ses:** Editor'dan Audio modülü entegrasyonu; WAV ve OGG Vorbis asset'lerini tanıma, önizleme/çalma ve durdurma. Asset yaşam döngüsü, kanal/volume kontrolü ve hatalı/bozuk dosya davranışı test edilmeli.
- **JSON verisi:** Sahne, oyun verisi ve asset metadata'sı için JSON formatı. Şema sürümü, doğrulama, hata konumu/mesajı ve mevcut scene dosyaları için geriye uyumlu okuma veya açık migration kararı belirlenmeli.
- **TOML konfigürasyonu:** Proje ve Editor konfigürasyonlarını JSON verisinden ayrı TOML dosyalarında sakla; varsayılanlar, hatalı dosya davranışı ve atomic save doğrulanmalı.
- **TrueType font:** TTF font yükleme ve Editor UI'da kullanma; font kaynağı hataları, yeniden yükleme/temizleme ve DPI ölçeklemesi doğrulanmalı.
- **3D model:** Mevcut glTF 2.0/GLB'ye ek OBJ import'u. İlk kapsam statik mesh'tir; desteklenen geometri, normals/UV, OBJ/MTL materyal sınırları ve hatalı dosya davranışı ayrıca tanımlanmalı.
- **2D görsel/texture:** Mevcut PNG'ye JPEG/JPG ve KTX2 ekle. KTX2 için desteklenen GPU formatları ve transcode/fallback politikası, bellek/kaynak temizliği ve Content Browser önizlemesi doğrulanmalı.

**Alpha kabul kapısı:** Her format Content Browser'da doğru tanınır; geçerli örnek yüklenir/önizlenir veya sahnede kullanılır; hatalı ve desteklenmeyen içerik açık hata üretir; proje/sahne verisi sürüm ve migration testlerinden geçer.

## Uzun vadeli değerlendirme alanları

- Lua script hot reload ve editör hata ayıklama araçları.
- Daha kapsamlı asset import/build pipeline'ı ve proje biçimi.
- Strateji oyunları için yüksek entity sayılarında sistem ve render performansı.
- Linux ve macOS desteği; macOS grafik yolu için Vulkan/MoltenVK araştırması.
- Gereksinim ve kullanım senaryosu oluştuğunda mobil desteği.

Konsol, Web, DirectX ve Metal şu anki hedef kapsamına dahil değildir. 3D fizik için Jolt Physics, 2D fizik için Box2D kullanılacaktır; özel fizik motoru yazılması planlanmamaktadır. 2D/3D pipeline'ların bulunması, özelliklerinin veya üretim olgunluğunun eşit olduğu anlamına gelmez.

## Yol haritası notları

- Yol haritası garanti edilmiş teslim tarihleri içermez.
- Yeni hedefler, tamamlanan prototiplerden ve ölçülen ihtiyaçlardan edinilen deneyime göre sıralanır.
- Tamamlanmış bir temel modül, o modülün bütün üretim özelliklerinin hazır olduğu anlamına gelmez.
