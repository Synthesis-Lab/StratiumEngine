# Derleme ve test (Windows)

Bu belge, Stratium Engine'i Windows üzerinde yapılandırmak, derlemek ve test etmek için gereken araçları ve komutları açıklar.

## Gereksinimler

- Windows
- CMake 3.21 veya üzeri; CLion ile gelen CMake de kullanılabilir
- Windows C frontend'li Clang-cl; Visual Studio C++ Build Tools yalnızca Windows SDK ve linker/runtime kitaplıkları için gerekir, C/C++ derleyicisi olarak MSVC kullanılmaz
- Ninja
- İlk yapılandırmada FetchContent bağımlılıklarını indirmek için internet erişimi
- Depodaki LuaJIT CMake entegrasyonu hâlâ MinGW'ye özel bir build yolu kullanır; ancak MinGW proje araç zinciri politikasından çıkarılmıştır. Bu depoda henüz desteklenen Clang tabanlı LuaJIT/DSL build yolu yoktur.

SDL3, GLM, Jolt Physics, Box2D, miniaudio, sol2 ve seçilen Lua runtime'ı CMake tarafından sabitlenmiş sürümlerden alınır; SDL3 ve GLM'in önceden sisteme kurulması gerekmez.

## Derleyici politikası ve GitHub Actions araç zinciri

Motor ve DSL yalnızca Clang ailesi derleyicilerini kullanır: Windows'ta Clang-cl, Linux'ta Clang, macOS'te Apple Clang; DSL araç zinciri hedefleri iOS'te Apple Clang ve Android'de Android NDK Clang'i de içerir. MSVC ve GCC kullanılmaz. Linux/macOS/Android/iOS araç zinciri seçimleri, Windows odaklı bu dalın diğer platformları desteklediği anlamına gelmez. Mevcut DSL compiler hedefi yapılandırılan motor CMake derleyicisini devralır ve LuaJIT build entegrasyonu hâlâ MinGW'ye özeldir; benimsenen Clang tabanlı DSL/LuaJIT yolu henüz uygulanmamış veya doğrulanmamıştır.

`windows-debug` ve `windows-release` GitHub Actions işleri LLVM/Clang 19.1'i kurar ve Visual Studio ortamını Windows SDK ile linker/runtime kitaplıkları için başlatır. CMake preset'leri C ve C++ için `clang-cl` seçer; CI, Clang-cl ve Lua 5.4 ile doğrulama yapar. Bu tercih aşağıda açıklanan yerel Lua backend'i seçeneklerini değiştirmez.

SDL_GPU renderer Vulkan backend'ini kullanır. Vulkan SDK yapılandırma ve derleme için zorunlu değildir; kuruluysa GLSL shader'larını `glslc` ile yeniden derleyebilir. SDK olmadan depodaki önceden derlenmiş SPIR-V shader'ları kullanılır. Çalışma zamanında Vulkan destekleyen grafik sürücüsü gerekir.

## CLion ile

CLion'da `windows-debug` veya `windows-release` CMake preset'ini seçin. IDE'nin CMake ve Ninja araçları kullanılabilir.

## PowerShell ile

CLion'un araçlarını kullanarak Debug yapılandırmasını hazırlayın ve derleyin:

```powershell
$cmake = "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe"
$ninja = "$env:LOCALAPPDATA\Programs\CLion\bin\ninja\win\x64\ninja.exe"
& $cmake --preset windows-debug -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug
```

Release için `windows-debug` yerine `windows-release` kullanın.

## Lua Runtime/Framework örneği

Runtime çalıştırıcısı Alpha Framework giriş noktasıdır. `main.lua` içeren projeyi, oyuna özel C++ host veya Editor arayüzü gerektirmeden başlatır. CMake, 2D örneği için `StratiumEngine.Runtime.App`, ayrı 3D örneği için `StratiumEngine.Runtime.App.Lua3D` hedefini sunar; ikisi de `main.lua` dosyasını doğrudan kaynak proje dizininden okur, böylece Lua değişiklikleri yeniden linkleme olmadan sonraki çalıştırmada görünür. İlgili örneği çalıştırmak için CLion'da bu executable hedefini seçin. 2D örneği quad çizer ve Space ile kapanır; 3D örneği perspektif kamera seçip gömülü glTF küpünden model instance'ı oluşturur. İki örneği çalıştırmak için Vulkan destekli grafik sürücüsü gerekir:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.Runtime.App StratiumEngine.Runtime.App.Lua3D
& .\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
& .\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

## Vulkan demos

Varsayılan olarak 2D renderer, 2D fizik, perspektifli 3D renderer ve 3D fizik örnekleri derlenir. Hepsi gerçek SDL_GPU Vulkan penceresi açar:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Renderer.Demo StratiumEngine.2D.Demo StratiumEngine.3D.Demo StratiumEngine.3D.Physics.Demo
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Demo.exe
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe
```

2D renderer örneği alfa karışımlı renkli şekilleri, Transform matrislerini ve çizim sırasını gösterir. 2D fizik örneği Box2D ile hareket eden bir kutuyu; 3D renderer örneği perspektifli, dönen bir küpü ve ECS `MeshRender` üçgenini çizer. 3D fizik örneği Jolt ile statik zeminde çarpışan kutuları ve bir küreyi simüle edip ECS Transform'larından render eder. Otomatik smoke run için sınırlı frame sayısı verin; 3D fizik örneği ayrıca simülasyon ilerlemesini ve Transform senkronizasyonunu doğrular:

```powershell
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe --frames=120
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
& .\out\build\clang-cl\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe --frames=120
```

Örnekleri derlememek için CMake yapılandırmasına `-DSTRATIUM_BUILD_EXAMPLES=OFF` ekleyin.

Editor kaynak kodu ve build hedefleri `editor-dev` dalında tutulur ve Beta'ya kadar dondurulmuştur. Bu dalda bilerek bulunmaz; mimari ve tarihsel özellik özeti için [Editor hazırlık notlarına](EDITOR_PREPARATION.md) bakın.

## Lua backend seçimi

`STRATIUM_LUA_BACKEND` aşağıdaki değerleri alır:

- `AUTO` (varsayılan): mevcut uygulama MinGW, `mingw32-make` ve POSIX shell bulunduğunda LuaJIT 2.1; aksi halde Lua 5.4.8 seçer. MinGW artık onaylı proje araç zinciri değildir; bu eski otomatik seçim desteklenen bir DSL yapılandırması sayılmaz.
- `LUAJIT`: LuaJIT'i açıkça seçer. Mevcut uygulama MinGW ve POSIX shell gerektirir; bu, benimsenen Clang tabanlı DSL politikasıyla çelişir. Henüz desteklenen Clang tabanlı LuaJIT/DSL build yolu yoktur. Desteklenen Windows Motor iş akışında `LUA54` kullanın.
- `LUA54`: standart Lua 5.4.8'i seçer.

Örneğin Lua 5.4'ü seçmek için CMake yapılandırmasına `-DSTRATIUM_LUA_BACKEND=LUA54` ekleyin. LuaJIT'in `lua51.dll` dosyası uygulamanın çalıştırılabilir dosyasıyla birlikte dağıtılmalıdır.

`STRATIUM_RECOMPILE_SHADERS=OFF`, Vulkan SDK kurulu olsa bile shader derlemesini kapatır. İsteğe bağlı `STRATIUM_VULKAN_SDK_ROOT` veya `VULKAN_SDK` değişkenleri `glslc` aracını bulmak için kullanılabilir.

## QC testlerini çalıştırma

Standart Alpha preset'i derlendikten sonra CTest, Assets, Audio, ECS, Input, Core, Physics2D ve Scripting modüllerinin kayıtlı testlerini çalıştırır. Editor testleri ayrı `editor-dev` dalında kalır ve bu dalın CTest hedeflerine dahil değildir. Core scene testleri JSON serialization, legacy scene migration, schema validation ve scene loading davranışını da kapsar:

```powershell
& $cmake --build --preset windows-debug --target test
```

Ya da build dizininde doğrudan:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\clang-cl\windows-debug --output-on-failure
```

Audio testleri cihazsız kipte WAV/OGG decode ve oynatmayı, ses düzeyi/durdurma davranışını ve bozuk OGG hatasını doğrular. Gerçek aygıtta ses çıkışı ayrıca manuel doğrulama gerektirir.

Varsayılan Windows ses aygıtında kısa bir test tonu çalmak için:

```powershell
& .\out\build\clang-cl\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

Runtime Release kontrolleri için `windows-release` kullanın. Editor CPU ve Vulkan entegrasyon hedefleri ayrı `editor-dev` dalına aittir ve `main` tarafından yapılandırılmaz.

Önceki yerel MinGW/LuaJIT test hedefleri gerekli runtime DLL'lerini kendi çıktı dizinlerine kopyalıyordu; bu bilgi tarihsel dağıtım notudur ve desteklenen araç zinciri önerisi değildir.

## Bağımlılıkların sürümleri

Sürümler proje kökündeki CMake yapılandırmasında sabitlenir. Runtime yapı SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, cgltf `v1.14`, sol2 `v3.5.0`, Lua `v5.4.8` ve LuaJIT'in sabitlenmiş bir kaynak revision'ını kullanır. Yalnızca Editor'a gereken bağımlılıklar `editor-dev` dalında tanımlıdır.

Linux ve macOS için CMake preset'leri veya desteklenen yapılandırmalar henüz sunulmamaktadır.
