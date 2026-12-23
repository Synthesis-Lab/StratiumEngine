# Derleme ve test (Windows)

Bu belge, Stratium Engine'i Windows üzerinde yapılandırmak, derlemek ve test etmek için gereken araçları ve komutları açıklar.

## Gereksinimler

- Windows
- CMake 3.21 veya üzeri; CLion ile gelen CMake de kullanılabilir
- C++20 destekleyen bir derleyici
- Ninja
- İlk yapılandırmada FetchContent bağımlılıklarını indirmek için internet erişimi
- LuaJIT backend'i seçildiğinde MinGW, `mingw32-make` ve POSIX shell araçları (ör. Git for Windows)

SDL3, GLM, Jolt Physics, Box2D, miniaudio, sol2 ve seçilen Lua runtime'ı CMake tarafından sabitlenmiş sürümlerden alınır; SDL3 ve GLM'in önceden sisteme kurulması gerekmez.

## GitHub Actions derleme araç zinciri

`windows-debug` ve `windows-release` GitHub Actions işleri MSVC Developer ortamını başlatır ve Ninja'yı `CMAKE_C_COMPILER=cl`, `CMAKE_CXX_COMPILER=cl` ve `STRATIUM_LUA_BACKEND=LUA54` ile yapılandırır. CI kapıları MSVC ve Lua 5.4 kullanır; bu tercih aşağıda açıklanan yerel Lua backend'i seçeneklerini değiştirmez.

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
& .\out\build\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
& .\out\build\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

## Vulkan demos

Varsayılan olarak 2D renderer, 2D fizik, perspektifli 3D renderer ve 3D fizik örnekleri derlenir. Hepsi gerçek SDL_GPU Vulkan penceresi açar:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Renderer.Demo StratiumEngine.2D.Demo StratiumEngine.3D.Demo StratiumEngine.3D.Physics.Demo
& .\out\build\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe
```

2D renderer örneği alfa karışımlı renkli şekilleri, Transform matrislerini ve çizim sırasını gösterir. 2D fizik örneği Box2D ile hareket eden bir kutuyu; 3D renderer örneği perspektifli, dönen bir küpü ve ECS `MeshRender` üçgenini çizer. 3D fizik örneği Jolt ile statik zeminde çarpışan kutuları ve bir küreyi simüle edip ECS Transform'larından render eder. Otomatik smoke run için sınırlı frame sayısı verin; 3D fizik örneği ayrıca simülasyon ilerlemesini ve Transform senkronizasyonunu doğrular:

```powershell
& .\out\build\windows-debug\examples\StratiumEngine.2D.Renderer.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Physics.Demo.exe --frames=120
```

Örnekleri derlememek için CMake yapılandırmasına `-DSTRATIUM_BUILD_EXAMPLES=OFF` ekleyin.

Editor kaynak kodu ve build hedefleri `editor-dev` dalında tutulur ve Beta'ya kadar dondurulmuştur. Bu dalda bilerek bulunmaz; mimari ve tarihsel özellik özeti için [Editor hazırlık notlarına](EDITOR_PREPARATION.md) bakın.

## Lua backend seçimi

`STRATIUM_LUA_BACKEND` aşağıdaki değerleri alır:

- `AUTO` (varsayılan): MinGW, `mingw32-make` ve POSIX shell bulunduğunda LuaJIT 2.1; aksi halde Lua 5.4.8 seçilir.
- `LUAJIT`: LuaJIT'i açıkça seçer. Şu an MinGW ve POSIX shell gerektirir; Git for Windows shell'i otomatik aranır.
- `LUA54`: standart Lua 5.4.8'i seçer.

Örneğin Lua 5.4'ü seçmek için CMake yapılandırmasına `-DSTRATIUM_LUA_BACKEND=LUA54` ekleyin. LuaJIT'in `lua51.dll` dosyası uygulamanın çalıştırılabilir dosyasıyla birlikte dağıtılmalıdır.

## İzole LuaJIT DSL doğrulaması

Deneysel DSL derlemesi MSVC/Lua 5.4 Framework preset'lerinden ayrıdır. Yerel PowerShell derlemesinde MSYS2 MINGW64 GCC/G++, Ninja, `mingw32-make` ve POSIX shell araçlarını `PATH`'e ekleyin; özel CI işi MSYS2 shell'inde çalışır. Preset ayrı `out\build\windows-luajit-dsl` dizinini kullanır; MSVC veya Lua 5.4 build cache'ini tekrar kullanmayın.

Önce compiler frontend/CLI testlerini, ardından LuaJIT scripting/Runtime entegrasyonunu derleyip test edin:

```powershell
cmake --preset windows-luajit-dsl
cmake --build --preset windows-luajit-dsl --target StratiumEngine.DSLCompiler.CLI StratiumEngine.DSLCompiler.Tests
ctest --test-dir out\build\windows-luajit-dsl --output-on-failure -R '^StratiumEngine\.DSLCompiler\.'
cmake --build --preset windows-luajit-dsl --target StratiumEngine.Runtime.App.Lua2D StratiumEngine.Runtime.App.Lua3D StratiumEngine.Scripting.Tests StratiumEngine.Runtime.Tests
ctest --test-dir out\build\windows-luajit-dsl --output-on-failure -R '^StratiumEngine\.(Scripting|Runtime)\.Tests$'
```

Ayrı `windows-luajit-dsl` GitHub Actions işi MSYS2 kullanır ve standart MSVC/Lua 5.4 matrisini değiştirmez. Runtime testi LuaJIT JIT açık ve interpreter-only kiplerini doğrular; PUC Lua'nın DSL fallback'i olmadığını kontrol eder. Fixture'ı elle derlemek için `& .\out\build\windows-luajit-dsl\modules\dsl\stratium-dsl.exe compile modules\dsl\tests\fixtures\valid.dsl out\build\windows-luajit-dsl\valid.generated.lua` komutunu kullanın; compiler eşleşen `.dslmap` yan dosyasını da yazar. Tipli query/iterasyon semantiği tasarlanana kadar gerçek 10.000 entity ECS benchmark'ı ertelenmiştir; sayısal döngü proxy'si eşdeğer değildir.

`STRATIUM_RECOMPILE_SHADERS=OFF`, Vulkan SDK kurulu olsa bile shader derlemesini kapatır. İsteğe bağlı `STRATIUM_VULKAN_SDK_ROOT` veya `VULKAN_SDK` değişkenleri `glslc` aracını bulmak için kullanılabilir.

## QC testlerini çalıştırma

Standart Alpha preset'i derlendikten sonra CTest, Assets, Audio, ECS, Input, Core, Physics2D ve Scripting modüllerinin kayıtlı testlerini çalıştırır. Editor testleri ayrı `editor-dev` dalında kalır ve bu dalın CTest hedeflerine dahil değildir. Core scene testleri JSON serialization, legacy scene migration, schema validation ve scene loading davranışını da kapsar:

```powershell
& $cmake --build --preset windows-debug --target test
```

Ya da build dizininde doğrudan:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

Audio testleri cihazsız kipte WAV/OGG decode ve oynatmayı, ses düzeyi/durdurma davranışını ve bozuk OGG hatasını doğrular. Gerçek aygıtta ses çıkışı ayrıca manuel doğrulama gerektirir.

Varsayılan Windows ses aygıtında kısa bir test tonu çalmak için:

```powershell
& .\out\build\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

Runtime Release kontrolleri için `windows-release` kullanın. Editor CPU ve Vulkan entegrasyon hedefleri ayrı `editor-dev` dalına aittir ve `main` tarafından yapılandırılmaz.

Yerel MinGW/LuaJIT test hedefleri gerekli runtime DLL'lerini kendi çıktı dizinlerine kopyalar; test çalıştırmak için derleyici DLL dizinini sistem `PATH`'ine eklemek gerekmez. Bu dağıtım notu MSVC/Lua 5.4 kullanan GitHub Actions işleri için geçerli değildir.

## Bağımlılıkların sürümleri

Sürümler proje kökündeki CMake yapılandırmasında sabitlenir. Runtime yapı SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, cgltf `v1.14`, sol2 `v3.5.0`, Lua `v5.4.8` ve LuaJIT'in sabitlenmiş bir kaynak revision'ını kullanır. Yalnızca Editor'a gereken bağımlılıklar `editor-dev` dalında tanımlıdır.

Linux ve macOS için CMake preset'leri veya desteklenen yapılandırmalar henüz sunulmamaktadır.
