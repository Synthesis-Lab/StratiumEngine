# Asset biçimleri ve import sınırları

**Dil:** Türkçe · [English](../ASSET_FORMATS.md)

`Stratium::Assets::ModelAsset`; CPU tarafında primitive, material, texture referansı, node ve scene verisi taşır. Importer'lar Renderer handle'ı oluşturmaz veya sahiplenmez; görüntü decode ve GPU upload sorumluluğu Graphics modülündedir.

## Wavefront OBJ ve MTL

- `v`, `vt` ve `vn` konum, texture koordinatı ve normal kayıtları desteklenir. `f`, pozitif/negatif 1 tabanlı indeksleri kabul eder ve çokgenleri fan triangulation ile böler; hatalı veya sınır dışı referanslar satır tanısıyla reddedilir.
- `o`/`g` adları ve `usemtl` sınırları ayrı mesh primitive'leri olarak korunur. `mtllib`, OBJ dosyasına göre göreli çözülür ve material kitaplıkları proje AssetManager kökünden yüklenir.
- Eksik texture koordinatları sıfır UV kullanır; eksik normaller yüz başına üretilir. `s` smoothing-group kayıtları kabul edilir ancak üretilen normalleri değiştirmez.
- MTL içinde `newmtl`, `Ka`, `Kd`, `Ks`, `Ke`, `d`, `Tr`, `Tf`, `Ns`, `Ni`, `sharpness` ve `illum` desteklenir. `map_Kd` düz göreli görüntü yolu kabul eder; yaygın görüntü uzantıları PNG, JPEG ve KTX2'dir. Doku yolları MTL dosyasına göre çözülür, AssetManager kökünün dışına çıkamaz ve mevcut bir dosyaya işaret etmelidir.
- Diğer MTL direktifleri, texture-map seçenekleri ve map türleri sessizce atılmak yerine açıkça reddedilir. Yol kaçışı, yinelenen material, hatalı değer, aşırı büyük dosya/satır ve desteklenmeyen texture formatı da açık hata üretir.

## glTF 2.0 core CPU import'u

Ortak Assets importer `.gltf` ve `.glb` dosyalarını; AssetManager köküyle sınırlandırılmış harici kaynaklar, base64 data URI'ları ve GLB binary chunk'ları üzerinden yükler. Dense/sparse accessor'ları decode eder; mesh attribute/index/topology, node transform/hiyerarşisi, scene'ler, core metallic-roughness material'ları, PNG/JPEG image byte'ları ve sampler ayarları, `STEP`/`LINEAR`/`CUBICSPLINE` animation channel'ları, skin/inverse-bind matrix'leri ve morph position/normal/tangent delta'larını korur. CPU vertex sözleşmesi en fazla sekiz `TEXCOORD_n` ve iki `JOINTS_n`/`WEIGHTS_n` seti saklar; daha yüksek setler açıkça reddedilir. `KHR_texture_transform` dahil optional glTF extension'ları yok sayılmaz, isimli hata üretir.

CPU CTest; `.gltf`/`.glb`, dense/sparse accessor, harici image/buffer çözümleme, bozuk sınırlar, desteklenmeyen extension, PBR/sampler alanları, scene hiyerarşisi ve animation→skin/morph örneklemesini kapsar. `Stratium::Assets::ModelAsset` yalnızca CPU verisi sahiplenir; Renderer handle'ı oluşturmaz.

## Lua Runtime model API'si

`stratium.Scene.set_mode("3d")`, entity oluşturmadan önce 3D Runtime sahne türünü seçer. `stratium.Assets.load_model("assets/models/character.glb")`, model resource tablosunu ve animation metadata'sını ya da `nil, error` döndürür. Dosya yolu proje AssetManager köküyle sınırlandırılır. Renderer başlatılmış 3D Runtime içinde `stratium.Graphics.create_model(root_entity, model.handle)`, seçili scene'i var olan root entity altına kurar; `init`, `update` veya `draw` callback'inde çağrılabilir (üçü de Renderer frame'i başlamadan çalışır). Animation indeksleri 1 tabanlıdır: `play_animation(entity, index, loop)`, `pause_animation(entity)`, `stop_animation(entity)` ve `animation_state(entity)` instance'ı kontrol eder. Model resource'ları ScriptEngine kapanırken, root entity silindiğinde ise model entity/mesh'leri temizlenir.

Mevcut Renderer base-color texture'ı ve base-color/metallic/roughness scalar değerlerini kullanır; içe aktarılan diğer PBR texture slotları CPU verisinde korunur ancak shader tarafından henüz örneklenmez. Runtime upload triangle, triangle-strip ve triangle-fan primitive'lerini kabul eder (strip/fan üçgene genişletilir); point/line topolojileri reddedilir. CPU importer node matrix'lerini korur; mevcut Runtime Transform shear/perspective matrix'lerini temsil edemediği için bu dönüşümlerde model oluşturma açık hata verir. Editor Alpha boyunca dondurulmuştur ve Runtime bağımlılık zincirinin parçası değildir.

## Görüntü decode doğrulaması

Graphics şu anda PNG, JPEG ve KTX2 kodlanmış byte'larını CPU RGBA8 görüntülere decode eder. CTest; tam RGBA/alpha doğrulamaları olan üretilmiş gerçek PNG fixture'ı, boyut/opaque-alpha kontrolleri olan JPEG fixture'ı ve bozuk PNG/JPEG giriş reddini kapsar. Bu testler decoder yolunu doğrular; mümkün olan her görüntü kodlama varyasyonunun desteklendiği anlamına gelmez.

CPU testlerini standart Windows preset'iyle çalıştırın:

```powershell
cmake --build --preset windows-debug
ctest --test-dir out\build\clang-cl\windows-debug --output-on-failure
```