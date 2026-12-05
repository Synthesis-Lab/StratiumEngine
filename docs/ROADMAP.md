# Stratium Engine yol haritası

Stratium Engine, C++20 ile geliştirilen, strateji ve gerçek zamanlı strateji oyunlarına odaklı modüler bir 3D oyun motorudur. Bu yol haritası projenin mevcut temelini ve sonraki geliştirme hedeflerini özetler. Sıralama geliştirme önceliğini gösterir; kapsam ve öncelikler ihtiyaçlara göre güncellenebilir.

## Tamamlanan temel çalışmalar

- **Core ve World:** Engine yaşam döngüsü, ECS Registry sahipliği ve entity yönetimi.
- **Transform:** Local/world transform'lar, parent-child hiyerarşisi ve world matrix güncellemesi.
- **Zamanlama:** Sabit zaman adımı, frame delta sınırı, fixed/update callback'leri ve Physics adımlaması.
- **Graphics:** SDL_GPU tabanlı ilk 3D mesh çizimi ve World içindeki `MeshRender` bileşenlerinin senkronizasyonu.
- **Physics:** Jolt entegrasyonu; statik, dinamik ve kinematik body'lerin Transform ile senkronizasyonu.
- **İlk 2D altyapısı:** SDL_GPU Vulkan renderer için renk/alfa destekli 2D mesh pipeline'ı, Box2D tabanlı sabit-adım 2D fizik dünyası ve dinamik body-Transform senkronizasyonu.
- **Audio ve Input:** miniaudio ile ses oynatma; SDL3 ile klavye, fare ve olay işleme.
- **Assets başlangıç altyapısı:** Asset kök dizininden güvenli dosya yükleme, bellek içi cache ve generation-checked handle'lar.
- **Scripting başlangıç altyapısı:** sol2 ile LuaJIT/Lua 5.4 runtime seçimi, temel World/Transform bağlamaları ve kontrollü standart kütüphane erişimi.
- **Editör runtime hazırlığı:** isimli entity'ler, sürümlü Transform/hiyerarşi sahne formatı, Engine Play/Pause, viewport-aware kamera/mesh çizimi, SDL_GPU overlay entegrasyon noktası ve Engine-owned AssetManager yaşam döngüsü.

Bu maddeler motorun ilk uygulanabilir yapı taşlarını ifade eder; tam özellikli bir oyun/editör iş akışı veya üretim için tamamlanmış bir motor anlamına gelmez.

## Sıradaki geliştirme hedefleri

### 1. Asset yönetimini motor iş akışına bağlama

- Asset Manager'ı Engine/uygulama yaşam döngüsünden erişilebilir hale getirmek.
- Asset kimliği, türü ve yaşam döngüsü kurallarını netleştirmek; hata raporlamasını ve test kapsamını genişletmek.
- Graphics için texture, shader ve mesh kaynaklarının yüklenmesi ve serbest bırakılmasını tanımlamak.
- Audio varlıklarını asset yönetimiyle ilişkilendirmek.
- İçerik boyutu ve kullanım senaryolarına göre streaming ve asenkron yükleme ihtiyacını değerlendirmek.

### 2. Görsel iş akışını geliştirme

- Kamera ve view/projection matrislerini eklemek.
- Mesh verisini, materyalleri ve texture'ları renderer kaynaklarıyla ilişkilendirmek.
- Asset ve renderer kaynaklarının sahiplik/temizleme kurallarını belirlemek.
- Frame interpolation ve görünürlük/culling ihtiyaçlarını değerlendirmek.
- 2D texture/sprite, batch renderer ve kamera desteğini mevcut pipeline üzerine eklemek.

### 3. Lua scripting'i oyun geliştirmeye hazırlama

- Script bileşeni/instance yaşam döngüsü ve World ile kontrollü entegrasyon.
- `OnCreate`, `OnUpdate` ve `OnDestroy` benzeri oyun callback'leri.
- Script kaynaklı ECS yapısal değişiklikleri için güvenli/deferred işlem yaklaşımı.
- LuaJIT ve Lua 5.4 arasında desteklenen ortak script API'sini tanımlamak ve test etmek.
- Bellek kullanımı, hata raporlama ve script çalışma bütçesi ihtiyaçlarını ölçerek ele almak.

### 4. Editör ve içerik üretim araçları

- Dear ImGui tabanlı editör iskeleti.
- World/entity hiyerarşisi ve Transform düzenleme.
- Scene v1 kapsamı dışında kalan renderable asset referansları ve Physics ayarları için scene formatını genişletme.
- Asset'leri inceleme ve sahne içeriğine yerleştirme.
- Oyun çalıştırma, duraklatma ve temel hata/çıktı görüntüleme iş akışı.

### 5. Motor altyapısı ve platform kapsamı

- Modüller arası API'leri, yaşam döngüsü kurallarını ve örnekleri olgunlaştırmak.
- Debug/Release yapılandırmaları ve otomatik testleri sürdürmek.
- Windows dışındaki platform desteğini ayrı bir uyumluluk ve doğrulama aşaması olarak planlamak.
- Performans ölçümlerine göre bellek, yükleme ve render darboğazlarını iyileştirmek.

## Uzun vadeli değerlendirme alanları

- Lua script hot reload ve editör hata ayıklama araçları.
- Daha kapsamlı asset import/build pipeline'ı ve proje biçimi.
- Strateji oyunları için yüksek entity sayılarında sistem ve render performansı.
- Linux ve macOS desteği; macOS grafik yolu için Vulkan/MoltenVK araştırması.
- Gereksinim ve kullanım senaryosu oluştuğunda mobil desteği.

Konsol, Web, DirectX ve Metal şu anki hedef kapsamına dahil değildir. 3D fizik için Jolt Physics, 2D fizik için Box2D kullanılacaktır; özel fizik motoru yazılması planlanmamaktadır.

## Yol haritası notları

- Yol haritası garanti edilmiş teslim tarihleri içermez.
- Yeni hedefler, tamamlanan prototiplerden ve ölçülen ihtiyaçlardan edinilen deneyime göre sıralanır.
- Tamamlanmış bir temel modül, o modülün bütün üretim özelliklerinin hazır olduğu anlamına gelmez.
