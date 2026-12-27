# Dubsar oyun programlama DSL'i tasarım özeti (Stratium Engine)

**Dil:** Türkçe · [English](../DSL_DESIGN.md)

**Durum:** Dilin adı **Dubsar** (`.dbs`) olarak belirlenmiştir. Mevcut v1 CPU compiler/type checker (şu an `.dsl`), Lua 5.1 kaynak üretimi ve sınırlı LuaJIT Runtime dilimi uygulanmış olup `windows-debug` ve `windows-release` altında Clang-cl + LuaJIT 2.1 ile yerelde 25/25 CTest geçmiştir (JIT ve interpreter DSL Runtime testleri dahil). `.github/workflows/windows.yml`, `STRATIUM_LUA_BACKEND=LUAJIT` ile yapılandırılmıştır (uzak CI koşusu henüz doğrulanmadı). Aşağıda kaydedilen Dubsar kararları (`f32` varsayılan ondalık literal, derleme zamanı `import stratium` / `import stratium.<module>`, derleyici tarafından üretilen kapalı LuaJIT FFI katmanıyla sandbox yürütüm ve C ABI + Lua C API üzerinden aşamalı `sol2` çıkışı) onaylanmış tasarım kararlarıdır ve henüz kodda uygulanmamıştır. Bu sonuç Windows dışı platform desteği veya ECS query/component API'lerinin tamamlandığı anlamına gelmez. Alpha ve Beta birincil akış olarak mevcut Lua Runtime/Framework'ünü kullanmaya devam eder.

## Ürün hedefi

Dil (**Dubsar**, dosya uzantısı `.dbs`), Stratium Engine'de oyun mantığı yazmak içindir; öncelikli optimizasyon alanı strateji ve gerçek zamanlı strateji (RTS) iş yükleridir. C++ veya Lua'nın genel amaçlı alternatifi olması hedeflenmez. Dil, ECS sistemlerini ve veri odaklı oyun kodunu doğal biçimde ifade etmeli; Runtime motor işlevlerini açık bir capability API'si üzerinden sunmaya devam etmelidir.

Dubsar, dinamik tipe geçmeden tip bildirimi kirliliğini azaltmak için yerel başlangıç ifadesinden tip çıkarımı (`let`/`var`) kullanan statik tipli bir dildir. Luau, C#, GDScript ve Verse yalnızca sözdizimi ve ergonomi esin kaynaklarıdır; sözdizimi uyumluluğu veya kod yeniden kullanımı taahhüt edilmez ve Verse'ün spekülatif backtracking / failable-expression semantiği kapsam dışıdır.

## İlk sürüm dil sözleşmesi

Compiler üst düzey fonksiyon ve component bildirimi, tipli fonksiyon imzaları/component alanları, yerel bildirimler, atamalar, çağrılar, koşullar, döngüler ve dönüşleri kabul eder. İlk gramer:

```text
program          ::= { component_decl | function_decl }
component_decl   ::= "component" IDENT "{" { field_decl } "}"
field_decl       ::= IDENT ":" type ";"
function_decl    ::= "fn" IDENT "(" [parameters] ")" "->" type block
parameters       ::= parameter { "," parameter }
parameter        ::= IDENT ":" type
type             ::= "bool" | "i32" | "u32" | "f32" | "f64" | "string"
                   | "Entity" | "Vec2" | "Vec3" | "Vec4" | "Quat" | "void"
block            ::= "{" { statement } "}"
statement        ::= local_decl ";" | assignment ";" | expression ";"
                   | "return" [expression] ";" | if_stmt | while_stmt
local_decl       ::= ("let" | "var") IDENT [":" type] "=" expression
assignment       ::= lvalue "=" expression
if_stmt          ::= "if" expression block ["else" block]
while_stmt       ::= "while" expression block
```

Bu dilim içindeki ifadeler literal'ler, yerel adlar, vector/quaternion değer alanları, statik olarak çözümlenen fonksiyon çağrıları, parantezler, tekli `!`/`-`, `+ - * / %` aritmetiği, karşılaştırmalar, eşitlik, boolean `&&`/`||` işlemleri ve açık sayısal `as` cast'leridir. Fonksiyonlar statik çağrılır; ilk dilimde fonksiyon değeri, closure, varargs, generic, kullanıcı tanımlı operator overload, dinamik dispatch, table/map, reflection, macro veya async yapı yoktur. Component bildirimleri tipli şemalar tanımlar; bildirilen component'leri runtime'da oluşturma/erişme bu compiler frontend diliminin dışındadır. Component alanı yukarıdaki tablodan `void` dışı bir tip kullanmalı ve alan adları bildirim içinde benzersiz olmalıdır.

Her fonksiyon parametresi/dönüş tipi ve component alanı açık tip taşır. `let` (değişmez) ve `var` (değişebilir) yerel değişkenlerinin ikisi de başlangıç ifadesi gerektirir. Başlangıç ifadesinin tek bir statik tipi varsa yerel değişken tip bildirimi atlanabilir; çıkarılan tip değişkenin ömrü boyunca sabittir. `any`, tipsiz `nil`, örtük dinamik dönüşüm veya public fonksiyon/component arayüzlerinde çıkarım yoktur. Sayısal literal, temsil edilebildiği açıkça beklenen tipi alabilir; Dubsar sözleşmesinde bağlamı olmayan tam sayı literal'i `i32`, ondalık/üs gösterimli literal `f32` olur (not: mevcut v1 derleyicisi güncellenene kadar bağlamsız ondalık literal'leri hâlâ `f64` üretir).

## Modül içe aktarma (`Dubsar` sözleşmesi — planlanan)

Dubsar, çalışma zamanı `require` yerine derleme zamanında çözülen `import` kullanır:

- `import stratium` kök motor namespace'ini bağlar; erişim nitelikli kalır (ör. `stratium.input.is_key_down(...)`).
- `import stratium.input` yalnızca seçilen alt modülü doğrudan bağlar (ör. `input.is_key_down(...)`).
- Kullanıcı modülü `import`'ları proje kökü içinde deterministik çözülür; döngüsel bağımlılık ve dinamik modül yükleme yasaktır.
- Motor modülünü içe aktarmak host capability onayını asla aşamaz.

İlk sürüm değer tipleri `bool`, `i32`, `u32`, `f32`, `f64`, UTF-8 `string`, opak `Entity` ve değer tipleri `Vec2`, `Vec3`, `Vec4`, `Quat`'tır. `i64`, `u64`, `char` ve dinamik koleksiyonlar bu dilimin dışındadır; LuaJIT sayı gösterimine sessizce güvenmek yerine 64-bit tamsayı gösterimi ve saklama kuralları ayrıca tasarlanmalıdır.

Sayısal işlemlerde operandlar aynı tipte olmalıdır. Tamsayı aritmetiği denetlenir: taşma, unsigned underflow, sıfıra bölme/kalan ve signed minimum değerin `-1`'e bölünmesi sarılmak yerine kaynak konumlu runtime hatası üretir. Tamsayı bölmesi sıfıra doğru keser. Sayısal dönüşüm açık `as` cast'i gerektirir: tamsayı daraltma aralık denetimlidir; float'tan tamsayıya dönüşüm sonlu, kesir içermeyen ve aralık içinde değer ister; tamsayı/float dönüşümü açıktır; `f32` IEEE-754 binary32'ye, `f64` binary64'e yuvarlanır. `f32` işlemleri binary32 hassasiyetine yuvarlanır; diğer float işlemleri IEEE-754 kurallarını izler. Transform gibi motor capability'leri sonlu değer gerektirdikleri API sınırlarında doğrulama yapar.

String'ler DSL VM'inin sahip olduğu değişmez UTF-8 değerleridir. Host capability'ye aktarılırken string o çağrı için kopyalanır veya tüketilir; C++ binding Lua tarafından yönetilen string belleğine işaretçi saklamaz. Entity ve vector değerleri opak/değer-semantikli API tipleridir, native pointer değildir. Bu kurallar LuaJIT garbage collector'ından bağımsızdır ve FFI erişimi vermez.

Bağımsız `stratium-dsl` compiler `.dsl` kaynağını tip denetledikten sonra Lua 5.1 uyumlu kaynak ve deterministik `.dslmap` yan dosyası üretir. Üretilen her Lua kaynak aralığı özgün DSL dosyası, satır ve sütunla eşleşir; compiler ve Runtime tanıları özgün kaynak konumunu gösterir. Mevcut v1 gramerinde import bildirimi yoktur ve her seferinde tek kaynak dosyası derlenir; üretilen programlar runtime `require` veya keyfî modül yükleme kullanmaz.

## Compiler frontend CLI

CPU CLI, kararlı dosya/satır/sütun tanılarıyla kaynağı lex/parse/tip denetiminden geçiren `stratium-dsl check <source.dsl>` ve okunabilir Lua 5.1 uyumlu kaynakla deterministik `.dslmap` yan dosyası üreten `stratium-dsl compile <source.dsl> [output.lua]` komutlarını sunar. `output.lua` verilmezse giriş uzantısı `.lua` ve `.dslmap` olarak değiştirilir.

## Yürütme ve Runtime sınırı

İlk compiler-to-Runtime dilimi uygulanmıştır: bağımsız CLI okunabilir Lua 5.1 kaynak ve kaynak haritası üretir; `.dsl` projeleri yalnızca LuaJIT 2.1 üzerinde çalışır. JIT etkinse LuaJIT JIT'i kullanılır; kapalı veya bulunmuyorsa aynı VM interpreter olarak çalışır. Runtime testleri iki modu da çalıştırır. PUC Lua 5.4 hiçbir zaman DSL backend'i veya fallback'i değildir.

Bu DSL akışı mevcut Lua Framework backend yapılandırmasını değiştirmez; Lua projeleri LuaJIT ve Lua 5.4'ü destekleyen bugünkü akışta kalır.

## C++ / LuaJIT sınırı ve aşamalı `sol2` çıkışı

Host'tan Dubsar'a yaşam döngüsü girişleri (`init`, `update`, `draw`, `quit`) **Lua C API** üzerinden çağrılır (kırılgan FFI→Lua reentrant callback'lerinden kaçınılır). Dubsar'dan motora sıcak capability çağrıları (math, entity, input, transform ve gelecekteki ECS batch/query işlemleri) ise yalnızca derleyicinin ürettiği kapalı wrapper kodu içinde düz `extern "C"` ABI'sine karşı **LuaJIT FFI** üzerinden çalışır.

Dubsar kısıtlı bir capability sandbox'ında çalışır: kullanıcı `.dbs` kodu `ffi`, `jit`, `io`, `os`, `debug`, `package`, `require`, `dofile`, `loadfile`, dinamik `load`/`loadstring`, ham pointer, keyfî paylaşımlı kütüphane veya OS API'lerine **erişemez**. C ABI sınırından C++ istisnası geçirilmez; UTF-8 string'ler Lua GC pointer'ı saklanmadan `(const char* ptr, uint32_t len)` ile kopyalanır.

`sol2`'den çıkış aşamalıdır:
1. `sol2`'suz Dubsar C ABI + LuaJIT FFI dikey dilimi kurulur (Lua C API ile yaşam döngüsü ve `runtime`, `math`, `entity`, `input`, `transform` capability'leri).
2. Mevcut Lua Framework binding'leri (`Assets`, `Audio`, `Graphics`, `Physics`, `System`, `World`) modül modül ince bir C++20 Lua C API sarmalayıcısına taşınır.
3. Tüm modüller ve testler geçtiğinde `sol2` FetchContent bağımlılığı kaldırılır.

*Mevcut uygulama notu:* Bu aşamalı geçiş tamamlanana kadar `modules/scripting` içindeki mevcut binding'ler `sol2` kullanmaya devam eder.

`RuntimeHost`, dar bir uygulama-backend sınırıyla Lua veya DSL'i seçer; ikisi de mevcutta sahip olunan `ScriptEngine`'i kullanırken Core scripting uygulamalarından bağımsız kalır. DSL compiler Core'a veya mevcut Lua Framework backend'ine gömülmez.

```mermaid
graph LR
Host[Runtime Host] --> Contract[Backend Sozlesmesi]
Contract --> Lua[Mevcut Lua Backend'i]
Contract --> DSL[DSL Backend'i]
DSL --> Compiler[Bagimsiz DSL Compiler]
Compiler --> Target[Uretilen Lua 5.1 Ve Kaynak Haritasi]
Target --> LuaJIT[LuaJIT 2.1 JIT Veya Interpreter]
Lua --> API[Engine Capability API]
LuaJIT --> API
API --> Modules[Onayli Motor Modulleri]
```

## ECS ve strateji/RTS iş yükü hedefleri

- VM/native sınırını tekrar tekrar geçen entity başına callback'ler yerine tipli component verilerini, sistemleri ve sorgu/toplu işlem API'lerini tercih et.
- Büyük ölçekli simülasyon işlerini eşdeğer C++ ECS iş yüklerine göre ölçülebilir tut; JIT'in kullanılabilir olması tek başına RTS kare süresi hedefinin karşılandığını kanıtlamaz.
- Iterasyon sırasında yapısal ECS değişiklikleri ertelenmiş komut yolunu kullanmalı ve iterasyon dışında uygulanmalıdır; bu, motorun mevcut ECS değişiklik kurallarıyla uyumludur.
- Dil motora özgü matematik ve entity tipleri sunabilir; kesin query sözdizimi, zamanlama modeli, erişim kuralları ve paralel yürütme semantiği açık tasarım kararlarıdır.

Planlanan performans protokolü Windows Release, yalnız CPU, 10.000 entity, 1.000 kare, üç koşu ve eşdeğer C++ ECS işine göre Lua script süresi/allocation medyan-p95 karşılaştırmasıdır. Bu benchmark, DSL tipli ECS query/iterasyon semantiği tasarlanana kadar ertelenmiştir: mevcut dilim koleksiyon, component runtime erişimi veya entity query sunmadığından hedef iş yükünü ifade edemez. Sayısal döngü proxy'si kullanılmamalı ve performans iddiası raporlanmamalıdır. API hazır olduğunda donanım, compiler, backend ve iş yükü kaydedilmeli, GPU süresi hariç tutulmalı; GC duraklama eşiği de geçer/kalır kriterinden önce belirlenmelidir.

## Bellek yönetimi ve garbage collection

ECS/RTS için optimize edilmiş özel garbage collector uzun vadeli tasarım isteğidir; ilk prototip gereksinimi değildir. LuaJIT'in mevcut collector'ıyla değerlendirmeye başla; temsilî iş yüklerinde allocation oranını, tepe script heap'ini, GC duraklama dağılımını ve kare süresine etkisini ölç. Özel collector, LuaJIT fork'u veya alternatif runtime ancak tekrarlanabilir ölçümler taban çizgisinin üzerinde anlaşılmış gereksinimleri karşılayamadığını ve daha basit allocation/API değişikliklerinin yetersiz kaldığını gösterirse değerlendirilmelidir.

LuaJIT GC'si VM'ine entegredir; onu değiştirmek yüksek maliyetli ayrı bir mimari karardır. LuaJIT'e özel allocator vermek tek başına collector'ını değiştirmez. Bu belgede özel GC davranışı veya performans sonucu iddia edilmemektedir.

## Capability sınırı ve tehdit modeli

Mevcut DSL Engine capability allowlist'i Lua Framework API'sinden bilerek daha dardır ve bütün Lua tablolarını aktarmak yerine işlemleri tek tek verir:

- Runtime yaşam döngüsü `init`, `update(dt)`, `draw`, `quit` callback'leri ve açık `runtime.quit` isteği.
- Skaler/vektör/kuaterniyon değerleri için saf, tipli matematik kurucuları ve işlemleri.
- Entity oluşturma/silme/yaşam kontrolü.
- Salt okunur klavye down/pressed sorguları.
- Transform position get/set ve translate işlemleri.

Tipli math kurucuları/işlemleri ve Runtime yaşam döngüsü callback'leri de uygulanmıştır. Runtime/compiler testleri onaylanmamış facility'leri reddeder. Scene/camera/light, component erişimi, entity query/iterasyon, asset, graphics, audio, physics ve filesystem capability'leri sonraki işlerdir; mevcut Lua modülünün DSL'e eklenmesi fonksiyonlarını otomatik açmaz. Runtime ortamı `io`, `os`, `debug`, `package`, `require`, `dofile`, `loadfile`, dinamik `load`/`loadstring`, LuaJIT `ffi`/`jit` ve keyfî filesystem/module erişimini dışarıda bırakır.

Bu, güvenilir proje oyun kodu için API capability sınırıdır; OS düzeyinde izolasyon değildir. Kötü niyetli veya ele geçirilmiş projelere, güvenilmeyen modlara ya da motor/LuaJIT içindeki native-code açıklarına karşı güvenlik sözü vermez. Güvenilmeyen içerik için güçlü izolasyon ayrıca kapsamlandırılmış süreç/OS güvenlik tasarımı gerektirir.

## LuaJIT destek ve doğrulama matrisi

LuaJIT upstream Windows x86, x64 ve ARM64 ile birden fazla POSIX işletim sistemi/mimarisini listeler; LuaJIT 2.1 JIT desteği mimariye bağlıdır. Bu upstream bilgisi Stratium platform vaadi değildir. Başvuru kaynakları upstream [durum matrisi](https://luajit.org/status.html), [build talimatları](https://luajit.org/install.html) ve [runtime seçenekleridir](https://luajit.org/running.html); `-joff`, JIT compiler'ı kapatıp LuaJIT interpreter'ını çalıştırır.

Motor ve DSL compiler yalnızca Clang ailesi araç zincirlerini kullanır: Windows'ta Clang-cl, Linux'ta Clang, macOS'te Apple Clang; DSL hedefleri iOS'te Apple Clang ve Android'de Android NDK Clang'i de içerir. MSVC ve GCC kullanılmaz. Bu derleyici kararları mevcut dalın diğer platformları desteklediği anlamına gelmez. Windows'ta hem DSL compiler hedefi hem de LuaJIT 2.1 CMake build yolu yapılandırılan `clang-cl` araç zincirini kullanır.

| Hedef/yapılandırma | Upstream/runtime bilgisi | Stratium durumu |
| --- | --- | --- |
| Windows x64, MinGW (eski yol) | LuaJIT 2.1 upstream build yolu vardır; eski repository yolu MinGW, `mingw32-make` ve POSIX shell araçları gerektiriyordu. | CMake `clang-cl` build yolu ile değiştirildi; preset ve CI işi kaldırılmıştır ve MinGW artık onaylı araç zinciri değildir. |
| Windows x64, Clang-cl | LuaJIT 2.1, `minilua`, `dynasm`, `buildvm` ve `clang-cl` ile doğrudan CMake üzerinden `lua51.dll` ve `lua51.lib` olarak derlenir. | Hem `windows-debug` hem `windows-release` altında yerelde doğrulandı (Clang 22.1.3, JIT ve interpreter DSL Runtime testleri dahil 25/25 CTest). `.github/workflows/windows.yml`, `STRATIUM_LUA_BACKEND=LUAJIT` ile yapılandırıldı (uzak CI koşusu henüz doğrulanmadı). |
| macOS/iOS, Linux, Android | Upstream/runtime desteği platform ve mimariye göre değişir. | DSL compiler araç zinciri hedefi sırasıyla Apple Clang, Clang ve Android NDK Clang'dir; karşılık gelen Stratium build yapılandırması veya doğrulama yoktur. |
| Yalnız LuaJIT interpreter'ı | LuaJIT JIT kapatılıp Lua 5.1 kodu interpreter ile çalıştırılabilir. | `StratiumEngine.Runtime.Tests` altında hem `windows-debug` hem `windows-release` Clang-cl + LuaJIT derlemelerinde doğrulandı. |

Standart Windows CI, Motor ve DSL'i Clang-cl + LuaJIT 2.1 (`STRATIUM_LUA_BACKEND=LUAJIT`) ile doğrulayacak şekilde yapılandırılmıştır; yerelde ise hem `windows-debug` hem `windows-release` Clang-cl + LuaJIT 2.1 ile 25/25 CTest geçmiştir. LuaJIT yoksa DSL başlangıcı açık hata verir ve PUC Lua'ya geçmez.

## Kalan DSL kapıları

- Onaylanan Dubsar compiler güncellemelerini uygulama: `.dbs` uzantısı, `f32` varsayılan bağlamsız ondalık literal, derleme zamanı `import stratium` / `import stratium.<module>` ve daha zengin yerel çıkarım için `TypeTable`/`TypeId`.
- Aşamalı `sol2` çıkışını uygulama: önce `sol2`'suz Dubsar C ABI + gizli LuaJIT FFI dikey dilimi, ardından mevcut Framework binding'lerinin modül modül Lua C API geçişi.
- Tipli ECS query/iterasyon sözdizimi ve component runtime erişimi; 10.000 entity/1.000 kare performans taban çizgisi bu tasarıma bağlıdır.
- Scene, asset, graphics, audio ve physics API'leri dahil kalan Engine capability imzaları ve sürümleme.
- Güncellenen Clang-cl + `LUAJIT` GitHub Actions iş akışını uzak bir koşuda doğrulama; Windows dışı destek iddiasından önce platform yapılandırmalarını tanımlama.
- Temsilî ölçümlerden önce GC duraklaması, heap ve allocation bütçeleri; LuaJIT collector'ının yetersiz olup olmadığı bu değerlere göre kararlaştırılmalı.

## Bu belgenin kapsamı

Bu belge seçilen v1 tasarım sözleşmesini, uygulanmış compiler'ı ve sınırlı DSL Runtime dilimini kaydeder. Windows Clang-cl LuaJIT build entegrasyonu uygulanmış ve Debug/Release olarak yerelde doğrulanmıştır (25/25 CTest); `.github/workflows/windows.yml` Clang-cl + `LUAJIT` için yapılandırılmıştır (uzak CI koşusu henüz doğrulanmadı). Windows dışı destek ve ECS query/performans ölçümü ertelenmiştir. DSL yolu mevcut Lua Framework backend'ini değiştirmez ve Editor çalışmasına izin vermez. Kalan kapılar [yol haritasında](ROADMAP.md) izlenir.