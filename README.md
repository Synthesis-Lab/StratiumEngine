# Stratium Engine

<p align="center">
  <img src="resources/StratiumReadme.png" alt="Stratium Engine logo" width="800">
</p>

<p align="center">
  <strong>An early-stage modular C++20 game engine for 2D and 3D strategy games.</strong><br>
  <em>2D ve 3D strateji oyunları için erken geliştirme aşamasındaki modüler C++20 oyun motoru.</em>
</p>

<p align="center">
  <a href="CMakeLists.txt"><img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white" alt="C++20"></a>
  <a href="docs/BUILDING.md"><img src="https://img.shields.io/badge/platform-Windows-0078D4?logo=windows" alt="Windows"></a>
  <a href="LICENSE.txt"><img src="https://img.shields.io/badge/license-MIT-7C3AED" alt="MIT License"></a>
</p>

<p align="center">
  <a href="#english">English</a> · <a href="#türkçe">Türkçe</a> ·
  <a href="docs/README.md">Documentation</a> · <a href="docs/tr/README.md">Türkçe dokümantasyon</a>
</p>

---

## Physics demos · Fizik demoları

<p align="center">
  <img src="docs/media/Stratium3DPhysics.gif" alt="Stratium Engine 3D physics demo" width="49%">
  <img src="docs/media/Stratium2DPhysics.gif" alt="Stratium Engine 2D physics demo" width="49%">
</p>

## English

Stratium Engine is an open-source C++20 engine and Lua-first Runtime/Framework for 2D and 3D development, focused on strategy and real-time strategy games. It is MIT-licensed and in early development, with Windows as the official development and validation target.

> **Status:** Alpha is used through the Lua-first Runtime/Framework: `StratiumEngine.Runtime.exe` starts a project `main.lua` without a game-specific C++ host or Editor UI. The engine provides runnable 2D/3D rendering and physics foundations, asset workflows, and Lua APIs, but is not production-ready. Editor source and build targets are kept on the `editor-dev` branch and remain frozen until Beta; they are not part of `main`. Core/runtime reliability is the priority, gated by Windows Debug/Release builds and registered CTest; Windows export and platform expansion are post-gate decisions, and Linux/macOS support is not promised.

### 2D and 3D foundations

| Area | Current status |
| --- | --- |
| **2D graphics** | SDL_GPU/Vulkan textured-mesh rendering, limited PNG/JPEG/KTX2 support, UVs, tint/alpha, orthographic camera, and ECS Transform/layer-driven 2D sprites |
| **2D physics** | Box2D rigid bodies with World/Transform synchronization |
| **3D graphics** | SDL_GPU/Vulkan mesh pipeline, basic GLB material/normal/PBR path, perspective camera, and ECS `MeshRender` drawing |
| **3D physics** | Jolt Physics with World/Transform synchronization |
| **Shared systems** | C++20 Core, ECS, cross-platform FileSystem, SDL3 Input, miniaudio, file-based Assets, and Lua scripting through the Lua C API |

JPEG/JPG and KTX2 support is limited. The Assets CPU importer handles glTF 2.0 core scene, material, animation, skinning, and morph data; the Lua Runtime uploads triangle meshes and currently samples base-color textures, with other PBR texture slots retained as CPU data. The Editor remains frozen on its existing static workflow until Beta. See the [asset format matrix](docs/ASSET_FORMATS.md), [Lua guide](docs/LUA_GUIDE.md), and [roadmap](docs/ROADMAP.md) for current capabilities and limitations.

Alpha validates separate Lua Runtime use cases for 2D and 3D; this does not promise equal feature parity. [`examples/lua-2d`](examples/lua-2d) demonstrates a 2D input/entity/quad flow, while [`examples/lua-3d`](examples/lua-3d) selects a perspective camera and instantiates an embedded glTF cube through Lua. The existing renderer demos are C++ and do not replace the Lua 3D sample. Lua is dynamically typed and is not a security sandbox, so run trusted project code only. A future DSL is only a roadmap direction: it aims for static typing, performance, and ECS-centered scripting through explicitly exposed engine capabilities, without ambient OS or arbitrary filesystem access; any filesystem capability must be individually approved and project-root bounded. This is not a security guarantee for untrusted mods.

### Alpha Runtime/Framework quick start

An Alpha game project is a directory with a `main.lua` entry point and an optional `assets/` directory. The host calls `init`, `update(dt)`, `draw`, and `quit`; no per-game C++ host or Editor project is required. Build and run the 2D and 3D samples on Windows:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target StratiumEngine.Runtime.App StratiumEngine.Runtime.App.Lua3D
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

Add `--frames=120` for a bounded smoke run. Read the [Lua Runtime/Framework guide](docs/LUA_GUIDE.md) for the lifecycle and `stratium.*` API, or the [Building and testing guide](docs/BUILDING.md) for setup and validation details.

- [Documentation index](docs/README.md)
- [Lua Runtime/Framework guide](docs/LUA_GUIDE.md)
- [Learning and C++ API guide](docs/USER_GUIDE.md)
- [Roadmap](docs/ROADMAP.md)
- [Asset formats](docs/ASSET_FORMATS.md)
- [Building and testing](docs/BUILDING.md)
- [Contributing guide](docs/CONTRIBUTING.md)
- [MIT license](LICENSE.txt)

#### Editor (Beta / separate branch)

The Editor is not the Alpha usage path. Its code is preserved on the `editor-dev` branch and frozen until Beta; see the [Editor guide](docs/EDITOR_GUIDE.md) and [Editor integration notes](docs/EDITOR_PREPARATION.md) for historical context.

## Türkçe

Stratium Engine; strateji ve gerçek zamanlı strateji oyunlarına odaklanan, 2D ve 3D geliştirme temelleri sunan açık kaynaklı bir C++20 motoru ve Lua ana girişli Runtime/Framework'tür. MIT lisanslıdır ve resmi geliştirme/doğrulama hedefi Windows olan erken geliştirme aşamasındadır.

> **Durum:** Alpha, Lua ana girişli Runtime/Framework üzerinden kullanılır: `StratiumEngine.Runtime.exe` proje `main.lua` dosyasını oyuna özel C++ host veya Editor arayüzü gerektirmeden çalıştırır. Motor çalıştırılabilir 2D/3D grafik ve fizik temelleri, asset iş akışları ve Lua API'leri sunar; ancak üretime hazır değildir. Editor kaynak kodu ve build hedefleri `editor-dev` dalında tutulur ve Beta'ya kadar dondurulmuştur; `main` dalında bulunmaz. Öncelik Windows Debug/Release build'leri ve kayıtlı CTest kapılarıyla Core/runtime güvenilirliğidir. Windows export ve platform genişletmeleri kapı sonrası kararlardır; Linux/macOS desteği taahhüt edilmez.

### 2D ve 3D temelleri

| Alan | Mevcut durum |
| --- | --- |
| **2D grafik** | SDL_GPU/Vulkan textured-mesh çizimi, sınırlı PNG/JPEG/KTX2 desteği, UV, tint/alpha, orthographic camera ve ECS Transform/layer üzerinden 2D sprite çizimi |
| **2D fizik** | Box2D rigid body'leri ve World/Transform senkronizasyonu |
| **3D grafik** | SDL_GPU/Vulkan mesh pipeline'ı, temel GLB materyal/normal/PBR akışı, perspektif kamera ve ECS `MeshRender` çizimi |
| **3D fizik** | Jolt Physics ve World/Transform senkronizasyonu |
| **Ortak sistemler** | C++20 Core, ECS, çapraz platform FileSystem, SDL3 Input, miniaudio, dosya tabanlı Assets ve Lua C API üzerinden Lua scripting |

JPEG/JPG ve KTX2 desteği sınırlıdır. Assets CPU importer glTF 2.0 core scene, material, animation, skinning ve morph verisini işler; Lua Runtime triangle mesh yükler ve şu an base-color texture kullanır, diğer PBR texture slotları CPU verisinde korunur. Editor Beta'ya kadar mevcut statik iş akışında dondurulmuştur. Güncel yetenek ve sınırlar için [asset biçimleri](docs/tr/ASSET_FORMATS.md), [Lua rehberi](docs/tr/LUA_GUIDE.md) ve [yol haritasına](docs/tr/ROADMAP.md) bakın.

Alpha, 2D ve 3D için ayrı Lua Runtime kullanım senaryolarını doğrular; bu, eşit özellik paritesi vaadi değildir. [`examples/lua-2d`](examples/lua-2d) 2D input/entity/quad akışını, [`examples/lua-3d`](examples/lua-3d) ise perspektif kamera ve Lua üzerinden gömülü glTF küp instance etmeyi gösterir. Mevcut renderer demoları C++'tır ve Lua 3D örneğinin yerini tutmaz. Lua dinamik tipli bir dildir ve güvenlik sandbox'ı değildir; yalnızca güvenilir proje kodu çalıştırın. Gelecekteki DSL yalnızca yol haritasındaki bir hedeftir: açıkça sunulan motor capability'leri üzerinden statik tip, performans ve ECS merkezli scripting amaçlar; örtük OS veya keyfî dosya erişimi sağlamaz. Filesystem capability'si gerekirse ayrı ayrı onaylanmalı ve proje köküyle sınırlandırılmalıdır. Bu hedef güvenilmeyen modlar için güvenlik garantisi vermez.

### Alpha Runtime/Framework hızlı başlangıç

Alpha oyun projesi `main.lua` giriş dosyası ve isteğe bağlı `assets/` klasörü içeren bir dizindir. Host `init`, `update(dt)`, `draw` ve `quit` callback'lerini çağırır; oyun başına C++ host veya Editor projesi gerekmez. Windows'ta 2D ve 3D örneklerini derleyip çalıştırın:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target StratiumEngine.Runtime.App StratiumEngine.Runtime.App.Lua3D
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.exe --frames=120
.\out\build\clang-cl\windows-debug\modules\runtime\StratiumEngine.Runtime.Lua3D.exe --frames=120
```

Sınırlı smoke run için `--frames=120` ekleyin. Yaşam döngüsü ve `stratium.*` API'si için [Lua Runtime/Framework rehberine](docs/tr/LUA_GUIDE.md), kurulum ve doğrulama için [derleme ve test rehberine](docs/tr/BUILDING.md) bakın.

- [Türkçe dokümantasyon dizini](docs/tr/README.md)
- [Lua Runtime/Framework rehberi](docs/tr/LUA_GUIDE.md)
- [Öğrenme ve C++ API rehberi](docs/tr/USER_GUIDE.md)
- [Yol haritası](docs/tr/ROADMAP.md)
- [Asset biçimleri](docs/tr/ASSET_FORMATS.md)
- [Derleme ve test](docs/tr/BUILDING.md)
- [Katkı rehberi](docs/tr/CONTRIBUTING.md)
- [MIT lisansı](LICENSE.txt)

#### Editor (Beta / ayrı dal)

Editor Alpha kullanım yolu değildir. Kaynak kodu `editor-dev` dalında korunur ve Beta'ya kadar dondurulmuştur; tarihsel bağlam için [Editor rehberine](docs/tr/EDITOR_GUIDE.md) ve [Editor entegrasyon notlarına](docs/tr/EDITOR_PREPARATION.md) bakın.
