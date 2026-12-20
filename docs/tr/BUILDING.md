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

Runtime çalıştırıcısı Alpha Framework giriş noktasıdır. `main.lua` içeren projeyi, oyuna özel C++ host veya Editor arayüzü gerektirmeden başlatır. Örnek proje 2D quad çizer ve Space'e basılınca kapanır. Çalıştırmak için Vulkan destekli grafik sürücüsü gerekir:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.Runtime.App
& .\out\build\windows-debug\modules\runtime\StratiumEngine.Runtime.exe examples\lua --frames=120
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

Editor standart Alpha `windows-debug` ve `windows-release` yapılandırmalarında bulunmaz; Editor ürün geliştirmesi Beta'ya ertelenmiştir. Ayrı `windows-editor-maintenance` preset'i kendi build dizinini kullanır ve bakım/regresyon kontrolleri için Editor'ı etkinleştirir. Derleyip çalıştırmak için:

```powershell
& $cmake --preset windows-editor-maintenance -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-editor-maintenance --target StratiumEngine.Editor
& .\out\build\windows-editor-maintenance\modules\editor\StratiumEngine.Editor.exe
```

Mevcut bakım build'i Hierarchy/Inspector, 2D/3D Scene, Content Browser, scene load/save, Play/Pause/Stop, undo/redo ve Lua konsolunu içerir. PNG sprite'lar 2D, statik GLB modelleri 3D viewport'a bırakılabilir; bu mevcut iş akışları Alpha ürün kapsamı değildir. Destek ve sınırlamalar için [Editor hazırlık notlarına](EDITOR_PREPARATION.md) bakın. Gerçek Vulkan pencere smoke testi:

```powershell
& .\out\build\windows-editor-maintenance\modules\editor\StratiumEngine.Editor.exe --frames=120
```

Dear ImGui backend smoke uygulaması ayrıca şu şekilde etkinleştirilebilir:

Scene görünümünde 2D pan için orta fare tuşuyla sürükleyin ve tekerlekle yakınlaştırın; 3D orbit için sağ fare tuşuyla sürükleyip tekerlekle yakınlaştırın/uzaklaştırın.

```powershell
& $cmake --preset windows-debug -DSTRATIUM_BUILD_EDITOR_BACKEND_DEMO=ON -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug --target StratiumEngine.Editor.Backend.Demo
& .\out\build\windows-debug\examples\StratiumEngine.Editor.Backend.Demo.exe --frames=120
```

Her iki uygulama Dear ImGui v1.92.5'in SDL3 platform ve SDL_GPU renderer backend'lerini gerçek Vulkan render pass'inde kullanır.

## Lua backend seçimi

`STRATIUM_LUA_BACKEND` aşağıdaki değerleri alır:

- `AUTO` (varsayılan): MinGW, `mingw32-make` ve POSIX shell bulunduğunda LuaJIT 2.1; aksi halde Lua 5.4.8 seçilir.
- `LUAJIT`: LuaJIT'i açıkça seçer. Şu an MinGW ve POSIX shell gerektirir; Git for Windows shell'i otomatik aranır.
- `LUA54`: standart Lua 5.4.8'i seçer.

Örneğin Lua 5.4'ü seçmek için CMake yapılandırmasına `-DSTRATIUM_LUA_BACKEND=LUA54` ekleyin. LuaJIT'in `lua51.dll` dosyası uygulamanın çalıştırılabilir dosyasıyla birlikte dağıtılmalıdır.

`STRATIUM_RECOMPILE_SHADERS=OFF`, Vulkan SDK kurulu olsa bile shader derlemesini kapatır. İsteğe bağlı `STRATIUM_VULKAN_SDK_ROOT` veya `VULKAN_SDK` değişkenleri `glslc` aracını bulmak için kullanılabilir.

## QC testlerini çalıştırma

Standart Alpha preset'i derlendikten sonra CTest, Assets, Audio, ECS, Input, Core, Physics2D ve Scripting modüllerinin kayıtlı testlerini çalıştırır. Editor CPU testleri yalnızca opt-in bakım preset'inde kayıtlıdır. Core scene testleri JSON serialization, legacy scene migration, schema validation ve scene loading davranışını da kapsar:

```powershell
& $cmake --build --preset windows-debug --target test
```

Ya da build dizininde doğrudan:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

Editor CPU regresyon testlerini ayrı çalıştırmak için:

```powershell
& $cmake --build --preset windows-editor-maintenance
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-editor-maintenance --output-on-failure
```

Audio testleri cihazsız kipte WAV/OGG decode ve oynatmayı, ses düzeyi/durdurma davranışını ve bozuk OGG hatasını doğrular. Gerçek aygıtta ses çıkışı ayrıca manuel doğrulama gerektirir.

Varsayılan Windows ses aygıtında kısa bir test tonu çalmak için:

```powershell
& .\out\build\windows-debug\modules\audio\StratiumEngine.Audio.Tests.exe --device-playback
```

Bakım preset'indeki Editor CTest hedefleri GLB ayrıştırma ve CPU mesh üretimini, undo/redo geçmişini, viewport ray/hit-test/yerleştirme matematiğini, sRGB tema renk kontrastını ve deterministik yol tabanlı asset katalog metadata/değişiklik takibini doğrular. GPU gerektiren WAV/OGG preview play/stop, GLB upload/rollback, `BLEND` kaynaklarının yeniden bağlanması, gerçek `TrafficCone.glb` import'u, scene reopen, alpha-blended frame çizimi, desteklenen MSAA seviyelerinde frame submit, New/Load Scene kaydetme-atma-iptal kararları ve Play/Stop snapshot geri yüklemesi CTest'e kaydedilmemiş ayrı entegrasyon hedefindedir; Vulkan destekli makinede bakım preset'iyle derleyip çalıştırın:

```powershell
& $cmake --build --preset windows-editor-maintenance --target StratiumEngine.Editor.Gltf.GPU.Tests
& .\out\build\windows-editor-maintenance\modules\editor\StratiumEngine.Editor.Gltf.GPU.Tests.exe
```

Runtime Release kontrolleri için `windows-release` kullanın; Editor bakım preset'i ayrı Debug build'idir. Dialog kararları ve Play/Stop motor geçişleri otomatik test edilir; gerçek fare/klavye UI akışları ayrıca manuel doğrulama gerektirir.

MinGW test hedefleri gerekli runtime DLL'lerini kendi çıktı dizinlerine kopyalar; test çalıştırmak için derleyici DLL dizinini sistem `PATH`'ine eklemek gerekmez.

## Bağımlılıkların sürümleri

Sürümler proje kökündeki CMake yapılandırmasında sabitlenir. Runtime yapı SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, Ogg `v1.3.6`, Vorbis `v1.3.7`, miniaudio `0.11.26`, nlohmann/json `v3.12.0`, cgltf `v1.14`, sol2 `v3.5.0`, Lua `v5.4.8` ve LuaJIT'in sabitlenmiş bir kaynak revision'ını kullanır. Editor bakım preset'i ek olarak Dear ImGui `v1.92.5-docking` ve toml++ `v3.4.0` indirir; isteğe bağlı Dear ImGui backend demo'su da Dear ImGui'yi indirir.

Linux ve macOS için CMake preset'leri veya desteklenen yapılandırmalar henüz sunulmamaktadır.
