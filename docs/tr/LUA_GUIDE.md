# Stratium Engine Lua Runtime/Framework rehberi

**Dil:** Türkçe · [English](../LUA_GUIDE.md)

Alpha kullanım yolu Lua ana girişli Runtime/Framework'tür: `StratiumEngine.Runtime`, proje `main.lua` dosyasını çalıştırır ve allowlist içindeki `stratium.*` API'sini sunar. Lua güvenilir oyun mantığı için tasarlanmıştır; güvenlik sandbox'ı değildir. Entity'ye eklenen script'ler ayrı bir iş akışıdır ve Runtime projeleri için gerekli değildir.

Framework, eşit özellik paritesi vaat etmeden 2D ve 3D için ayrı Runtime kullanım senaryolarını hedefler. [`../../examples/lua-2d` örneği](../../examples/lua-2d) 2D input, entity transform ve quad çizimini gösterir. Ayrı [`examples/lua-3d` örneği](../../examples/lua-3d) 3D scene mode'u ve perspektif kamerayı seçer, gömülü glTF küpünü `stratium.assets` ile yükler ve `stratium.graphics` üzerinden model instance'ı oluşturur; CPU import/kamera yolu Vulkan çiziminden ayrı test edilir. Güncel Runtime sınırları için [asset biçimleri](ASSET_FORMATS.md), ayrı olgunluk kapıları için [yol haritası](ROADMAP.md) belgesine bakın.

## Framework projesini çalıştırma

Bir proje `main.lua` içeren, isteğe bağlı olarak da `assets/` dizini barındıran bir klasördür. CLion/CMake, [`../../examples/lua-2d`](../../examples/lua-2d) için `StratiumEngine.Runtime.App`, [`../../examples/lua-3d`](../../examples/lua-3d) için `StratiumEngine.Runtime.App.Lua3D` hedeflerini sunar. Her hedef kendi örnek kaynak dizinini varsayılan proje kökü olarak kullanır ve `main.lua` dosyasını çalıştırma anında doğrudan oradan okur; script değişiklikleri Runtime'ı yeniden derlemeyi gerektirmez. Runtime asset erişimini proje kökündeki `assets/` ile sınırlar. Windows kurulumu ve çalıştırma komutları için [Derleme ve test](BUILDING.md) belgesine bakın.

## Deneysel DSL projeleri

Ayrı `.dsl` akışı Clang araç zinciri ailesini kullanır: Windows'ta Clang-cl, macOS/iOS'te Apple Clang, Linux'ta Clang ve Android'de Android NDK Clang. Mevcut DSL compiler, Motor CMake derleyicisini devralırken LuaJIT entegrasyonu hâlâ MinGW'ye özel bir build yoluna sahiptir; bu nedenle benimsenen Clang tabanlı DSL/LuaJIT akışı henüz uygulanmamış veya desteklenmiyor. Eski MinGW preset'i ve CI işi kaldırılmıştır. Standart Clang-cl/Lua 5.4 Framework Runtime PUC Lua'ya geçmek yerine DSL projelerini reddeder. Güncel araç zinciri durumu için [Derleme ve test](BUILDING.md) belgesine bakın.

Runtime, Engine başlatılmadan önce `.dsl` kaynağını derler ve üretilen Lua 5.1'i LuaJIT JIT'i veya interpreter'ı üzerinden çalıştırır. Bağımsız `stratium-dsl check` ve `stratium-dsl compile` komutları da kullanılabilir; derleme `.dslmap` kaynak haritası üretir. Mevcut capability'ler lifecycle, math, temel entity işlemleri, klavye sorguları ve Transform ile sınırlıdır; henüz ECS koleksiyon/query API'si yoktur, bu nedenle planlanan 10.000 entity performans taban çizgisi ertelenmiştir. Ayrıntılar için [DSL tasarımına](DSL_DESIGN.md) ve [izole build talimatlarına](BUILDING.md#izole-luajit-dsl-doğrulaması) bakın.

## Lua ana girişli uygulama yaşam döngüsü

Oyuna özel bir C++ host yazmadan proje çalıştırmak için `StratiumEngine.Runtime.App` hedefini derleyip `StratiumEngine.Runtime.exe <proje-kökü>` komutunu kullanın. Runtime, `<proje-kökü>/main.lua` dosyasını yükler, AssetManager kökünü `<proje-kökü>/assets` ile sınırlar, input/update callback'lerinden önce SDL olaylarını işler ve draw callback'inden sonra World'ü render eder. Bu akış LÖVE2D'den ilham alır ancak LÖVE API uyumluluğu sağlamaz.

Ana Lua dosyası uygulama VM'inde çalışır ve aşağıdaki global callback'leri isteğe bağlı tanımlayabilir:

```lua
local Stratium = require("stratium")

function init()
    local player = Stratium.Entity.create("Player")
    local ok, err = Stratium.Graphics.create_quad(
        player, Stratium.Math.vec4(0.25, 0.7, 1, 1), 0)
    assert(ok, err)
end

function update(dt)
    if Stratium.Input.was_key_pressed("SPACE") then
        local ok, err = Stratium.Runtime.quit()
        assert(ok, err)
    end
end

function draw()
    -- World render bileşenleri bu callback'ten sonra çizilir.
end

function quit()
    -- Uygulamanın sahip olduğu Lua durumunu bırakın.
end
```

Servisler başladıktan sonra `init` bir kez çalışır; her karede olaylar işlenir, fixed/entity update'leri ve `update(dt)` çağrılır, ardından `draw()` çalışıp World render edilir. `stratium.runtime.quit()` ana döngünün sonlanmasını ister; host pencere kapatılırken de shutdown sırasında `quit()` callback'ini bir kez çağırır. Callback hataları host'u durdurur ve callback adıyla stderr'e raporlanır. Input sorguları `stratium.input` üzerinden yapılabilir; `stratium.runtime` modülüne `require("stratium.runtime")` ile de erişilir.

## Editor yönetimli entity script'leri (ayrı iş akışı)

Bu akış proje `main.lua` dosyasından ayrıdır; mevcut ve dondurulmuş Editor entegrasyonu için belgelenmiştir, Alpha Runtime/Framework kullanımı için gerekli değildir. Inspector'da bir entity'ye `.lua` asset'i ekleyip Play'e basın. Her entity script'i kendi ortamında çalışır ve şu callback'leri tanımlayabilir:

```lua
local Stratium = require("stratium")

function on_start(self)
    -- Örnek durumunu başlat.
end

function on_tick(self, dt)
    -- Sabit adımlı simülasyon işlemleri.
end

function on_update(self, dt)
    -- Her karede yapılacak işlemler.
end

function on_destroy(self)
    -- Script'e ait durumu serbest bırak.
end
```

`on_tick` sabit simülasyon adımlarında, `on_update` her karede çalışır. Callback'in ilk argümanı `self`, Lua durum tablosu değil entity handle'ıdır (`Entity` userdata). Script'e özgü Lua durumunu ortam düzeyindeki yerel değişkenlerde tutun. Play sırasında component devre dışı bırakılır, değiştirilir veya yok edilirse yeni örnek başlamadan önce mevcut örnek durdurulur. Play'i durdurmak düzenleme sahnesinin anlık görüntüsünü geri yükler.

Hot reload sırasında durumu taşımak için `on_save(self)` bir Lua tablosu döndürebilir; yeniden yüklenen script `on_reload(self, state)` callback'ini tanımlayabilir. `on_reload` yoksa yeni örnek `on_start` kullanır.

## Kullanılabilir modüller

`require("stratium")` kök API tablosunu döndürür. Desteklenen modüller:

- `stratium.core`: Play durumu ve entity sayısı.
- `stratium.entity`: entity oluşturma/silme ve yaşam süresini denetleme.
- `stratium.ecs`: entity adları, arama, Transform denetimleri ve parent işlemleri (`get_parent`, `set_parent`, `clear_parent`).
- `stratium.transform`: yerel konum, dönüş ve ölçeği alma/ayarlama; `translate` ve `rotate` yerel değişiklik uygular.
- `stratium.math`: `vec2`, `vec3`, `vec4`, `quat`, dot/cross/length/distance/normalize işlemleri ve vektör `lerp`'i.
- `stratium.input`: klavye, fare, metin ve modifier sorguları.
- `stratium.audio`: projedeki WAV/OGG dosyalarını çalma ve ses düzeyini denetleme. Başarısız işlemler `(false, error)` döndürür.
- `stratium.physics`: body durumu ve 2D/3D raycast sorguları ile çarpışma başlangıç/bitiş olayları. Lua, Physics body oluşturamaz veya değiştiremez.
- `stratium.assets.read_text(asset_id)`: `assets/` altındaki `.json`, `.toml`, `.txt` veya `.csv` dosyalarını 1 MiB sınırına kadar okur. `stratium.assets.load_model(asset_id)`, `.gltf`/`.glb` dosyasını CPU model resource'una import eder ve `{handle, source, primitive_count, texture_count, animations}` ya da `(nil, error)` döndürür; yol AssetManager kökü içinde kalır.
- `stratium.graphics`: 2D quad veya sprite oluşturma; var olan çizim bileşenlerinde görünürlük, 2D çizim katmanı ve sprite tonunu denetleme. Başlatılmış 3D Runtime'da `create_model(root_entity, model.handle)` seçili glTF scene'ini mevcut root altına oluşturur; Renderer frame'i açılmadan çalışan `init`, `update` veya `draw` callback'inden çağrılabilir. `play_animation(entity, index, loop)` 1 tabanlı animation indeksleri kullanır; `pause_animation`, `stop_animation` ve `animation_state` oynatımı kontrol eder/sorgular. `create_model`, `(success, error)` döndürür. Sprite asset'leri `assets/` altında PNG, JPEG veya desteklenen KTX2 biçiminde olmalıdır; sprite oluşturmak için Renderer ve AssetManager başlatılmış olmalıdır. Model texture'ları instance oluşturulurken yüklenir ve ScriptEngine kapanırken bırakılır. Editor API'si ve düşük seviyeli GPU handle'ları dışarı açılmaz. Importer ve Renderer sınırları için [asset biçimleri](ASSET_FORMATS.md) belgesine bakın.
- `stratium.scene`: hiçbir entity oluşturulmadan önce `set_mode("2d"|"3d")` ile proje sahne türünü seçme; sonucu `is_2d()`/`is_3d()` ile sorgulama. Camera ve Light bileşenlerini ekleme, inceleme, güncelleme ve kaldırma. Camera projection'ı ve Light türü/renk/yoğunluk/etkin durumu Game renderer'ına aktarılır. Geçersiz mod veya geç yapılan tür değişikliği `(false, error)` döndürür.
- `stratium.physics`, bağlı Rigidbody için `set_linear_velocity_2d/3d` ve `apply_impulse_2d/3d` işlemlerini de sunar. Geçersiz entity, etkin olmayan servis veya sonlu olmayan değerler `false` döndürür.
- `stratium.graphics` Sprite Sheet kontrolleri `sprite_play(entity, loop)`, `sprite_pause(entity)`, `sprite_set_frame(entity, frame)` ve `sprite_state(entity)` işlemleridir. Doğrulanmış Sprite Sheet bileşeni üzerinde çalışırlar; bu bileşen çoğunlukla mevcut Editor akışında oluşturulur.
- `stratium.runtime.quit()`: Lua ana döngüsünden çıkış ister; host servisi yoksa `(success, error)` döndürür.

Editor'da proje açıldığında `.luarc.json`, VS Code eklenti önerileri ve `.stratium/lua/stratium.meta.lua` API bildirimleri oluşturulur veya yenilenir. `.lua` dosyasına çift tıklamak ya da bağlam menüsünden **Open in Visual Studio Code** seçmek proje çalışma alanını ve dosyayı VS Code'da açar. Var olan `.luarc.json` ayarları korunur; hatalı yapılandırma Editor Output'ta bildirilir.

Örnek: Space tuşuna basıldığında dokusuz bir quad oluşturup entity'yi klavyeyle hareket ettirin:

```lua
local Stratium = require("stratium")
local projectiles = {}

function on_update(self, dt)
    if Stratium.Input.was_key_pressed("SPACE") then
        local projectile = Stratium.Entity.create("Projectile")
        Stratium.Transform.set_position(
            projectile, Stratium.Transform.get_position(self))
        local ok, err = Stratium.Graphics.create_quad(
            projectile, Stratium.Math.vec4(1, 0.3, 0.1, 1), 1)
        assert(ok, err)
        projectiles[#projectiles + 1] = projectile
    end

    local direction = 0
    if Stratium.Input.is_key_down("A") then direction = direction - 1 end
    if Stratium.Input.is_key_down("D") then direction = direction + 1 end
    if direction ~= 0 then
        Stratium.Transform.translate(
            self, Stratium.Math.vec3(direction * 200 * dt, 0, 0))
    end
end
```

Editor dahili API'leri, keyfi dosya sistemi erişimi ve listelenmeyen modüller kullanılamaz.

## Runtime sınırları ve tanılama

Script dosyaları 1 MiB ile sınırlıdır. Yükleme ve her callback için 200.000 komut sınırı vardır. Her `ScriptEngine` VM'sinde entity script'lerinin paylaştığı 64 MiB Lua heap kotası bulunur; yerel C++ ayırmaları bu kotaya dahil değildir. `io`, `os`, `debug`, `package`, LuaJIT FFI, `dofile`, `loadfile` ve dinamik `load` kullanılamaz. Bu kısıtlamalar kaynak sınırlarıdır, sandbox değildir; yalnızca güvenilir script'leri çalıştırın.

Gelecekteki DSL ayrı ve henüz uygulanmamış bir hedeftir. Amaç; statik tipli, yüksek performanslı, ECS merkezli bir dil ve script'lerin yalnızca açıkça sunulan motor capability'lerine erişmesidir; örtük OS veya keyfî dosya erişimi olmaz. Filesystem capability'si özellikle verilmeli ve proje köküyle sınırlandırılmalıdır. Tehdit modeli proje oyun kodunu güvenilir kabul eder; OS düzeyinde izolasyon veya güvenilmeyen modlara karşı güvenlik sözü vermez. Bu hedefler mevcut Lua davranışını değiştirmez.

Lua ana girişli uygulamada başlatma ve callback hataları host'u durdurur ve callback bilgisiyle stderr'e yazılır. Editor yönetimli entity script'lerinde yükleme, callback ve hot-reload hataları asset/entity/callback bilgisiyle Editor Output ve Inspector'da gösterilir; hata veren bir entity script'i diğerlerini durdurmaz. Bağlanan `World`, `ScriptEngine`'den daha uzun süre yaşamalıdır.

Yalnızca `ScriptEngine`'i doğrudan C++ içine gömecekseniz [C++ API rehberine](USER_GUIDE.md), LuaJIT veya Lua 5.4 seçimi için [derleme rehberine](BUILDING.md) bakın.
