# Derleme ve test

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

## Vulkan rendering demos

Varsayılan olarak 2D fizik ve perspektifli 3D renderer örnekleri derlenir. Her ikisi de gerçek SDL_GPU Vulkan penceresi açar:

```powershell
& $cmake --build --preset windows-debug --target StratiumEngine.2D.Demo StratiumEngine.3D.Demo
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe
```

2D örneği Box2D ile hareket eden bir kutuyu; 3D örneği perspektifli, dönen bir küpü ve ECS `MeshRender` üçgenini çizer. Otomatik smoke run için sınırlı frame sayısı verin:

```powershell
& .\out\build\windows-debug\examples\StratiumEngine.2D.Demo.exe --frames=120
& .\out\build\windows-debug\examples\StratiumEngine.3D.Demo.exe --frames=120
```

Örnekleri derlememek için CMake yapılandırmasına `-DSTRATIUM_BUILD_EXAMPLES=OFF` ekleyin.

## Lua backend seçimi

`STRATIUM_LUA_BACKEND` aşağıdaki değerleri alır:

- `AUTO` (varsayılan): MinGW, `mingw32-make` ve POSIX shell bulunduğunda LuaJIT 2.1; aksi halde Lua 5.4.8 seçilir.
- `LUAJIT`: LuaJIT'i açıkça seçer. Şu an MinGW ve POSIX shell gerektirir; Git for Windows shell'i otomatik aranır.
- `LUA54`: standart Lua 5.4.8'i seçer.

Örneğin Lua 5.4'ü seçmek için CMake yapılandırmasına `-DSTRATIUM_LUA_BACKEND=LUA54` ekleyin. LuaJIT'in `lua51.dll` dosyası uygulamanın çalıştırılabilir dosyasıyla birlikte dağıtılmalıdır.

`STRATIUM_RECOMPILE_SHADERS=OFF`, Vulkan SDK kurulu olsa bile shader derlemesini kapatır. İsteğe bağlı `STRATIUM_VULKAN_SDK_ROOT` veya `VULKAN_SDK` değişkenleri `glslc` aracını bulmak için kullanılabilir.

## Testleri çalıştırma

Build tamamlandıktan sonra CTest'i çalıştırın:

```powershell
& $cmake --build --preset windows-debug --target test
```

Ya da build dizininde doğrudan:

```powershell
& "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe" `
    --test-dir out\build\windows-debug --output-on-failure
```

MinGW test hedefleri gerekli runtime DLL'lerini kendi çıktı dizinlerine kopyalar; test çalıştırmak için derleyici DLL dizinini sistem `PATH`'ine eklemek gerekmez.

## Bağımlılıkların sürümleri

Sürümler proje kökündeki CMake yapılandırmasında sabitlenir. Güncel yapı SDL3 `release-3.4.20`, GLM `1.0.3`, Jolt Physics `v5.3.0`, Box2D `v2.4.1`, miniaudio `0.11.26`, sol2 `v3.5.0`, Lua `v5.4.8` ve LuaJIT'in sabitlenmiş bir kaynak revision'ını kullanır.

Linux ve macOS için CMake preset'leri veya desteklenen yapılandırmalar henüz sunulmamaktadır.
