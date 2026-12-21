# Stratium oyun programlama DSL'i tasarım özeti

**Dil:** Türkçe · [English](../DSL_DESIGN.md)

**Durum:** Yalnızca tasarım önerisidir. DSL sözdizimi, compiler, runtime backend'i veya özel garbage collector uygulanmış değildir. Alpha ve Beta mevcut Lua Runtime/Framework'ünü kullanmaya devam eder.

## Ürün hedefi

Önerilen dil, Stratium Engine'de oyun mantığı yazmak içindir; öncelikli optimizasyon alanı strateji ve gerçek zamanlı strateji (RTS) iş yükleridir. C++ veya Lua'nın genel amaçlı alternatifi olması hedeflenmez. Dil, ECS sistemlerini ve veri odaklı oyun kodunu doğal biçimde ifade etmeli; Runtime motor işlevlerini açık bir capability API'si üzerinden sunmaya devam etmelidir.

Dil için zorunlu statik tip bildirimi ve Luau tasarımından esinlenen modern bir sözdizimi hedeflenir. Bu esinlenme Luau sözdizimi, uyumluluğu veya kodunun yeniden kullanılacağı taahhüdü değildir. Kesin gramer, tip kuralları ve hata davranışı tasarım çalışmasıdır.

## Önerilen tip sistemi

Her değişken, fonksiyon parametresi ve dönüş değeri ile tanımlı component alanı açık bir tipe sahip olmalıdır. Gelecekteki type checker oyun kodu çalışmadan önce tip hatalarını reddetmelidir; motor/API sınırlarında runtime doğrulaması yine gereklidir. Kesin dönüşüm, type inference ve generic kuralları açık kararlardır.

Aşağıdakiler aday tiplerdir; kesinleşmiş bir dil ABI'si değildir:

| Kategori | Aday tipler | Açık sorular |
| --- | --- | --- |
| Tamsayı | `i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, `u64` | `int` gibi tanıdık alias'ların olup olmayacağı; taşma ve tamsayı bölme kuralları |
| Kayan nokta | `f32`, `f64` | `float`/`double` alias'ları; dönüşüm ve deterministiklik gereksinimleri |
| Skaler değerler | `bool`, `char`, `string` | Karakter kodlaması/genişliği; string kodlaması ve sahipliği |
| Motor değerleri | `vec2`, `vec3`, `vec4`, `quat`, `Entity` | Kanonik adlar, serialization ve script'e açılacak ECS component tipleri |

Dil sayısal değerleri tek bir dinamik tipli `number` türünde birleştirmemelidir. Sabit genişlikli adayların amacı depolama ve API sınırlarını açık kılmaktır; uygulama öncesi taşma, dönüşüm ve serialization davranışları yine belirlenmelidir.

## Yürütme ve Runtime sınırı

DSL'in yürütme altyapısı LuaJIT 2.1 olmalı ve özellikle kısıtlanmış Lua 5.1 uyumlu bir biçimi hedeflemelidir. Hedef davranış, desteklenen platformlarda LuaJIT JIT yürütmesi; JIT kullanılamadığında veya kapatıldığında LuaJIT interpreter'ıdır. DSL projeleri için PUC Lua fallback'i olmayacaktır. Prototip kabul edilmeden önce kesin platform destek matrisi ve LuaJIT dağıtım ayrıntıları doğrulanmalıdır.

Bu gereksinim yalnızca gelecekteki DSL'e uygulanır. Şu anda LuaJIT ve Lua 5.4'ü destekleyen mevcut Lua Framework backend yapılandırmasını değiştirmez; ayrı bir karar alınmadıkça Lua projeleri bugünkü akışta kalır.

Daha önce seçilen Runtime mimarisi dil-bağımsız backend sözleşmesidir: Runtime backend seçer, Core scripting uygulamalarından bağımsız kalır ve her iki dil backend'i açık Engine Capability API'sini kullanır. İlk compiler deneyi DSL kaynağını tip denetleyip küçük bir alt kümeyi LuaJIT'in kabul ettiği koda indirebilir. Bu bir prototip seçeneğidir; kaynak-koda dönüştürmeyi nihai çözüm olarak veya ortak backend sınırının alternatifi olarak karara bağlamaz.

```mermaid
graph LR
Host[Runtime Host] --> Contract[Backend Sozlesmesi]
Contract --> Lua[Mevcut Lua Backend'i]
Contract --> DSL[Gelecekteki DSL Backend'i]
DSL --> Frontend[Parser Ve Type Checker]
Frontend --> Target[Kisitli LuaJIT Hedefi]
Target --> LuaJIT[LuaJIT 2.1]
Lua --> API[Engine Capability API]
LuaJIT --> API
API --> Modules[Onayli Motor Modulleri]
```

## ECS ve strateji/RTS iş yükü hedefleri

- VM/native sınırını tekrar tekrar geçen entity başına callback'ler yerine tipli component verilerini, sistemleri ve sorgu/toplu işlem API'lerini tercih et.
- Büyük ölçekli simülasyon işlerini eşdeğer C++ ECS iş yüklerine göre ölçülebilir tut; JIT'in kullanılabilir olması tek başına RTS kare süresi hedefinin karşılandığını kanıtlamaz.
- Iterasyon sırasında yapısal ECS değişiklikleri ertelenmiş komut yolunu kullanmalı ve iterasyon dışında uygulanmalıdır; bu, motorun mevcut ECS değişiklik kurallarıyla uyumludur.
- Dil motora özgü matematik ve entity tipleri sunabilir; kesin query sözdizimi, zamanlama modeli, erişim kuralları ve paralel yürütme semantiği açık tasarım kararlarıdır.

İlk performans protokolü roadmap taban çizgisini kullanmalıdır: Windows Release, yalnızca CPU, 10.000 entity, 1.000 kare, üç koşu; Lua script süresi ve allocation medyan/p95 değerlerini eşdeğer C++ ECS işiyle karşılaştır. Lua'yı mevcut performans kapısında yetersiz saymak için üç koşunun tamamında p95 değerinin C++ sonucunun iki katını aşması gerekir. Donanım, compiler, backend ve iş yükü ayrıntılarını kaydet; GPU süresini dahil etme. GC duraklaması için geçer/kalır eşiğini ayrı olarak ve ölçümden önce belirle.

## Bellek yönetimi ve garbage collection

ECS/RTS için optimize edilmiş özel garbage collector uzun vadeli tasarım isteğidir; ilk prototip gereksinimi değildir. LuaJIT'in mevcut collector'ıyla değerlendirmeye başla; temsilî iş yüklerinde allocation oranını, tepe script heap'ini, GC duraklama dağılımını ve kare süresine etkisini ölç. Özel collector, LuaJIT fork'u veya alternatif runtime ancak tekrarlanabilir ölçümler taban çizgisinin üzerinde anlaşılmış gereksinimleri karşılayamadığını ve daha basit allocation/API değişikliklerinin yetersiz kaldığını gösterirse değerlendirilmelidir.

LuaJIT GC'si VM'ine entegredir; onu değiştirmek yüksek maliyetli ayrı bir mimari karardır. LuaJIT'e özel allocator vermek tek başına collector'ını değiştirmez. Bu belgede özel GC davranışı veya performans sonucu iddia edilmemektedir.

## Capability sınırı ve tehdit modeli

DSL kodu örtük işletim sistemi veya keyfî dosya erişimine sahip olmamalıdır. Yalnızca tek tek onaylanmış motor capability'lerini çağırmalıdır. Dosya sistemi işlemi gerekiyorsa sadece seçilmiş işlemleri sun ve yolları proje köküyle sınırla; `FileSystem` API'sinin tamamını otomatik olarak devretme. `io`, `os`, `debug`, package/dinamik yükleme ve LuaJIT FFI gibi tehlikeli standart/runtime olanakları oyun script'lerine açılmamalıdır.

Bu, güvenilir proje oyun kodu için API capability sınırıdır; OS düzeyinde izolasyon değildir. Kötü niyetli veya ele geçirilmiş projelere, güvenilmeyen modlara ya da motor/LuaJIT içindeki native-code açıklarına karşı güvenlik sözü vermez. Güvenilmeyen içerik için güçlü izolasyon ayrıca kapsamlandırılmış süreç/OS güvenlik tasarımı gerektirir.

## Uygulamadan önce karara bağlanacaklar

- İlkel tip adları ve genişlikleri; taşma, cast, tamsayı bölme, kayan nokta ve serialization semantiği.
- `char` ve `string` anlamı/kodlaması; VM sınırında sahiplik ve yaşam süresi.
- Kesin gramer ve Luau'dan esinlenen hangi yapıların alınacağı; Luau uyumluluğu varsayılmaz.
- ECS query sözdizimi, component erişim garantileri, ertelenmiş komut API'si, zamanlama ve iş parçacığı modeli.
- İlk compiler prototipinin koda dönüştürme stratejisi ve ortak Runtime backend sözleşmesine nasıl uyacağı.
- Desteklenecek LuaJIT platformları, interpreter fallback doğrulaması ve dağıtım/güncelleme politikası.
- Temsilî ölçümlerden önce GC duraklaması, heap ve allocation bütçeleri; LuaJIT collector'ının yetersiz olup olmadığı bu değerlere göre kararlaştırılmalı.
- Onaylanmış capability envanteri ve dar kapsamlı dosya sistemi işlemlerine ihtiyaç olup olmadığı.

## Bu belgenin kapsamı

Bu belge hedefleri, sınırları ve açık tasarım sorularını kaydeder. DSL compiler/VM uygulamasını başlatmaz; mevcut Lua davranışını veya backend seçimini değiştirmez, CMake hedeflerini değiştirmez ve Editor çalışmasına izin vermez. DSL, gelecekte kanıt kapısına bağlı bir hedef olmaya devam eder; bkz. [yol haritası](ROADMAP.md).