# Stratium oyun programlama DSL'i tasarım özeti

**Dil:** Türkçe · [English](../DSL_DESIGN.md)

**Durum:** Seçilen v1 sözleşmesi, CPU compiler/type checker, Lua 5.1 kaynak üretimi ve sınırlı LuaJIT Runtime dilimi uygulanmıştır. Windows x64 MinGW Release yapılandırması ve JIT/interpreter testleri geçmişte yerelde geçmiştir; ancak MinGW artık onaylı proje araç zinciri değildir ve preset/CI işi kaldırılmıştır. DSL compiler Motor'un seçili Clang derleyicisini devralır; LuaJIT CMake entegrasyonu ise hâlâ MinGW'ye özeldir ve uçtan uca Clang tabanlı DSL/LuaJIT akışı henüz uygulanmamış veya doğrulanmamıştır. Bu sonuç genel platform desteği veya ECS query/component API'lerinin tamamlandığı anlamına gelmez. Alpha ve Beta birincil akış olarak mevcut Lua Runtime/Framework'ünü kullanmaya devam eder.

## Ürün hedefi

Dil, Stratium Engine'de oyun mantığı yazmak içindir; öncelikli optimizasyon alanı strateji ve gerçek zamanlı strateji (RTS) iş yükleridir. C++ veya Lua'nın genel amaçlı alternatifi olması hedeflenmez. Dil, ECS sistemlerini ve veri odaklı oyun kodunu doğal biçimde ifade etmeli; Runtime motor işlevlerini açık bir capability API'si üzerinden sunmaya devam etmelidir.

Dil zorunlu statik tipler ve küçük, açıkça tanımlanmış bir ilk sürüm grameri kullanır. Luau yalnızca sözdizimi esin kaynağıdır; Luau sözdizimi uyumluluğu veya kodunun yeniden kullanılacağı taahhüt edilmez.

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

Her fonksiyon parametresi/dönüş tipi ve component alanı açık tip taşır. `let` (değişmez) ve `var` (değişebilir) yerel değişkenlerinin ikisi de başlangıç ifadesi gerektirir. Başlangıç ifadesinin tek bir statik tipi varsa yerel değişken tip bildirimi atlanabilir; çıkarılan tip değişkenin ömrü boyunca sabittir. `any`, tipsiz `nil`, örtük dinamik dönüşüm veya public fonksiyon/component arayüzlerinde çıkarım yoktur. Sayısal literal, temsil edilebildiği açıkça beklenen tipi alabilir; bağlamı olmayan tam sayı literal'i `i32`, ondalık/üs gösterimli literal `f64` olur.

İlk sürüm değer tipleri `bool`, `i32`, `u32`, `f32`, `f64`, UTF-8 `string`, opak `Entity` ve değer tipleri `Vec2`, `Vec3`, `Vec4`, `Quat`'tır. `i64`, `u64`, `char` ve dinamik koleksiyonlar bu dilimin dışındadır; LuaJIT sayı gösterimine sessizce güvenmek yerine 64-bit tamsayı gösterimi ve saklama kuralları ayrıca tasarlanmalıdır.

Sayısal işlemlerde operandlar aynı tipte olmalıdır. Tamsayı aritmetiği denetlenir: taşma, unsigned underflow, sıfıra bölme/kalan ve signed minimum değerin `-1`'e bölünmesi sarılmak yerine kaynak konumlu runtime hatası üretir. Tamsayı bölmesi sıfıra doğru keser. Sayısal dönüşüm açık `as` cast'i gerektirir: tamsayı daraltma aralık denetimlidir; float'tan tamsayıya dönüşüm sonlu, kesir içermeyen ve aralık içinde değer ister; tamsayı/float dönüşümü açıktır; `f32` IEEE-754 binary32'ye, `f64` binary64'e yuvarlanır. `f32` işlemleri binary32 hassasiyetine yuvarlanır; diğer float işlemleri IEEE-754 kurallarını izler. Transform gibi motor capability'leri sonlu değer gerektirdikleri API sınırlarında doğrulama yapar.

String'ler DSL VM'inin sahip olduğu değişmez UTF-8 değerleridir. Host capability'ye aktarılırken string o çağrı için kopyalanır veya tüketilir; C++ binding Lua tarafından yönetilen string belleğine işaretçi saklamaz. Entity ve vector değerleri opak/değer-semantikli API tipleridir, native pointer değildir. Bu kurallar LuaJIT garbage collector'ından bağımsızdır ve FFI erişimi vermez.

Bağımsız `stratium-dsl` compiler `.dsl` kaynağını tip denetledikten sonra Lua 5.1 uyumlu kaynak ve deterministik `.dslmap` yan dosyası üretir. Üretilen her Lua kaynak aralığı özgün DSL dosyası, satır ve sütunla eşleşir; compiler ve Runtime tanıları özgün kaynak konumunu gösterir. Mevcut v1 gramerinde import bildirimi yoktur ve her seferinde tek kaynak dosyası derlenir; üretilen programlar runtime `require` veya keyfî modül yükleme kullanmaz.

## Compiler frontend CLI

CPU CLI, kararlı dosya/satır/sütun tanılarıyla kaynağı lex/parse/tip denetiminden geçiren `stratium-dsl check <source.dsl>` ve okunabilir Lua 5.1 uyumlu kaynakla deterministik `.dslmap` yan dosyası üreten `stratium-dsl compile <source.dsl> [output.lua]` komutlarını sunar. `output.lua` verilmezse giriş uzantısı `.lua` ve `.dslmap` olarak değiştirilir.

## Yürütme ve Runtime sınırı

İlk compiler-to-Runtime dilimi uygulanmıştır: bağımsız CLI okunabilir Lua 5.1 kaynak ve kaynak haritası üretir; `.dsl` projeleri yalnızca LuaJIT 2.1 üzerinde çalışır. JIT etkinse LuaJIT JIT'i kullanılır; kapalı veya bulunmuyorsa aynı VM interpreter olarak çalışır. Runtime testleri iki modu da çalıştırır. PUC Lua 5.4 hiçbir zaman DSL backend'i veya fallback'i değildir.

Bu DSL akışı mevcut Lua Framework backend yapılandırmasını değiştirmez; Lua projeleri LuaJIT ve Lua 5.4'ü destekleyen bugünkü akışta kalır.

Host tarafındaki C++ capability binding'lerinde sol2 kullanılır. LuaJIT FFI yalnızca gerekli ve ayrıca gözden geçirilmiş compiler/host interop'u için saklanır; DSL ortamına açılmaz ve DSL koduna native pointer, keyfî library çağrısı veya işletim sistemi erişimi vermez.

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

Motor ve DSL compiler yalnızca Clang ailesi araç zincirlerini kullanır: Windows'ta Clang-cl, Linux'ta Clang, macOS'te Apple Clang; DSL hedefleri iOS'te Apple Clang ve Android'de Android NDK Clang'i de içerir. MSVC ve GCC kullanılmaz. Bu derleyici kararları mevcut dalın diğer platformları desteklediği anlamına gelmez. DSL compiler hedefi yapılandırılan Motor CMake derleyicisini devralır ve LuaJIT CMake entegrasyonu hâlâ MinGW gerektirir.

| Hedef/yapılandırma | Upstream/runtime bilgisi | Stratium durumu |
| --- | --- | --- |
| Windows x64, MinGW (eski yol) | LuaJIT 2.1 upstream build yolu vardır; eski repository yolu MinGW, `mingw32-make` ve POSIX shell araçları gerektiriyordu. | Preset ve CI işi kaldırılmıştır; önceki yerel kontroller yalnızca tarihsel bilgidir ve MinGW artık onaylı araç zinciri değildir. |
| Windows, Clang-cl | LuaJIT upstream Windows build script'ini belgeler. | Motorun standart CI'ı Clang-cl + Lua 5.4 kullanır. Mevcut LuaJIT entegrasyonu MinGW dışı araç zincirini reddettiğinden Clang tabanlı DSL/LuaJIT yolu doğrulanmamıştır. |
| macOS/iOS, Linux, Android | Upstream/runtime desteği platform ve mimariye göre değişir. | DSL compiler araç zinciri hedefi sırasıyla Apple Clang, Clang ve Android NDK Clang'dir; karşılık gelen Stratium build yapılandırması veya doğrulama yoktur. |
| Yalnız LuaJIT interpreter'ı | LuaJIT JIT kapatılıp Lua 5.1 kodu interpreter ile çalıştırılabilir. | JIT/interpreter kipleri geçmişte yerel MinGW testlerinde çalıştırılmıştır; bu, mevcut desteklenen iş akışının doğrulaması değildir. |

Benimsenen Clang araç zincirleri için şu anda ayrı DSL compiler/Runtime doğrulama kapısı yoktur. Standart Windows CI artık Motor'u Clang-cl + Lua 5.4 ile doğrular, ancak LuaJIT/DSL entegrasyonunu doğrulamaz; önceki MinGW/LuaJIT yolu yalnızca tarihsel yerel doğrulamadır ve destekleniyor sayılmamalıdır. LuaJIT yoksa DSL başlangıcı açık hata verir ve PUC Lua'ya geçmez.

## Kalan DSL kapıları

- Tipli ECS query/iterasyon sözdizimi ve component runtime erişimi; 10.000 entity/1.000 kare performans taban çizgisi bu tasarıma bağlıdır.
- Scene, asset, graphics, audio ve physics API'leri dahil kalan Engine capability imzaları ve sürümleme.
- LuaJIT build entegrasyonunu Clang'e taşıma; destek iddiasından önce platform yapılandırmalarını ve deterministik DSL doğrulamasını tanımlama.
- Temsilî ölçümlerden önce GC duraklaması, heap ve allocation bütçeleri; LuaJIT collector'ının yetersiz olup olmadığı bu değerlere göre kararlaştırılmalı.

## Bu belgenin kapsamı

Bu belge seçilen v1 tasarım sözleşmesini, uygulanmış compiler'ı ve sınırlı DSL Runtime dilimini kaydeder. Önceki yerel Windows x64 MinGW doğrulaması genel platform desteği sözü değildir; MinGW preset'i ve CI işi kaldırılmış, benimsenen Clang araç zincirlerine geçiş ise tamamlanmamıştır. ECS query/performans ölçümü de ertelenmiştir. DSL yolu mevcut Lua Framework backend'ini değiştirmez ve Editor çalışmasına izin vermez. Kalan kapılar [yol haritasında](ROADMAP.md) izlenir.