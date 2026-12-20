# Stratium Engine Lua rehberi

**Dil:** Türkçe · [English](../LUA_GUIDE.md)

Lua script'leri `ScriptEngine` üzerinden çalışır ve güvenilir oyun mantığı için tasarlanmıştır. Lua güvenlik sandbox'ı değildir. Editor, dahili API'sini script'lere açmaz.

## Entity script yaşam döngüsü

Inspector'da bir entity'ye `.lua` asset'i ekleyip Play'e basın. Her entity script'i kendi ortamında çalışır ve şu callback'leri tanımlayabilir:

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
- `stratium.assets.read_text(asset_id)`: `assets/` altındaki `.json`, `.toml`, `.txt` veya `.csv` dosyalarını, 1 MiB sınırına kadar okur.
- `stratium.graphics`: 2D quad veya sprite oluşturma; var olan çizim bileşenlerinde görünürlük, 2D çizim katmanı ve sprite tonunu denetleme. Sprite asset'leri `assets/` altında PNG, JPEG veya desteklenen KTX2 biçiminde olmalıdır. `create_quad` ve `create_sprite`, `(success, error)` döndürür; sprite oluşturmak için Renderer ve AssetManager başlatılmış olmalıdır. Editor API'si ve düşük seviyeli GPU handle'ları dışarı açılmaz.
- `stratium.scene`: 2D/3D modunu sorgulama; Camera ve Light bileşenlerini ekleme, inceleme, güncelleme ve kaldırma. Camera projection'ı ve Light türü/renk/yoğunluk/etkin durumu Game renderer'ına aktarılır. Geçersiz sayısal değerlerde `false` döner.
- `stratium.physics`, bağlı Rigidbody için `set_linear_velocity_2d/3d` ve `apply_impulse_2d/3d` işlemlerini de sunar. Geçersiz entity, etkin olmayan servis veya sonlu olmayan değerler `false` döndürür.
- `stratium.graphics` Sprite Sheet kontrolleri `sprite_play(entity, loop)`, `sprite_pause(entity)`, `sprite_set_frame(entity, frame)` ve `sprite_state(entity)` işlemleridir. Editor'ın eklediği doğrulanmış Sprite Sheet bileşeni üzerinde çalışırlar.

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

Editor API'si, keyfi dosya sistemi erişimi ve listelenmeyen modüller kullanılamaz.

## Runtime sınırları ve tanılama

Script dosyaları 1 MiB ile sınırlıdır. Yükleme ve her callback için 200.000 komut sınırı vardır. Her `ScriptEngine` VM'sinde entity script'lerinin paylaştığı 64 MiB Lua heap kotası bulunur; yerel C++ ayırmaları bu kotaya dahil değildir. `io`, `os`, `debug`, `package`, LuaJIT FFI, `dofile`, `loadfile` ve dinamik `load` kullanılamaz. Bu kısıtlamalar kaynak sınırlarıdır, sandbox değildir; yalnızca güvenilir script'leri çalıştırın.

Yükleme, callback ve hot-reload hatalarında script asset'i, entity ve callback bilgileri Editor Output ve Inspector'da gösterilir. Yinelenen tanı mesajları bastırılır; hata veren bir script diğer entity script'lerini durdurmaz. Bağlanan `World`, `ScriptEngine`'den daha uzun süre yaşamalıdır.

C++ scripting kurulumu için [kullanım rehberine](USER_GUIDE.md), LuaJIT veya Lua 5.4 seçimi için [derleme rehberine](BUILDING.md) bakın.
