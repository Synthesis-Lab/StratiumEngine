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

Stratium Engine is an open-source C++20 game engine for 2D and 3D development, focused on strategy and real-time strategy games. It is MIT-licensed and in early development, with Windows as the official development and validation target.

> **Status:** The engine provides runnable 2D/3D rendering and physics foundations, asset workflows, and Lua scripting, but is not production-ready. The Editor is excluded from standard Alpha builds and its source/features are frozen until Beta; `windows-editor-maintenance` is regression-only and does not authorize Editor code changes. Core/runtime reliability is the priority, gated by Windows Debug/Release builds and registered CTest; GPU-required Editor validation is separate. Windows export and platform expansion are post-gate decisions; Linux/macOS support is not promised.

### 2D and 3D foundations

| Area | Current status |
| --- | --- |
| **2D graphics** | SDL_GPU/Vulkan textured-mesh rendering, limited PNG/JPEG/KTX2 support, UVs, tint/alpha, orthographic camera, and ECS Transform/layer-driven 2D sprites |
| **2D physics** | Box2D rigid bodies with World/Transform synchronization |
| **3D graphics** | SDL_GPU/Vulkan mesh pipeline, basic GLB material/normal/PBR path, perspective camera, and ECS `MeshRender` drawing |
| **3D physics** | Jolt Physics with World/Transform synchronization |
| **Shared systems** | C++20 Core, ECS, cross-platform FileSystem, SDL3 Input, miniaudio, file-based Assets, and Lua scripting through sol2 |

JPEG/JPG and KTX2 support is limited. The Assets CPU importer handles glTF 2.0 core scene, material, animation, skinning, and morph data; the Lua Runtime uploads triangle meshes and currently samples base-color textures, with other PBR texture slots retained as CPU data. The Editor remains frozen on its existing static workflow until Beta. See the [asset format matrix](docs/ASSET_FORMATS.md), [Lua guide](docs/LUA_GUIDE.md), and [roadmap](docs/ROADMAP.md) for current capabilities and limitations.

### Getting started and project guides

For Windows setup, build instructions, and runnable 2D/3D demos, see the **[Building and testing guide](docs/BUILDING.md)**.

- [Documentation index](docs/README.md)
- [Learning and user guide](docs/USER_GUIDE.md)
- [Editor guide](docs/EDITOR_GUIDE.md)
- [Lua guide](docs/LUA_GUIDE.md)
- [Roadmap](docs/ROADMAP.md)
- [Editor integration and current status](docs/EDITOR_PREPARATION.md)
- [Contributing guide](docs/CONTRIBUTING.md)
- [MIT license](LICENSE.txt)

## Türkçe

Stratium Engine, strateji ve gerçek zamanlı strateji oyunlarına odaklanan, 2D ve 3D geliştirme temelleri sunan açık kaynaklı bir C++20 oyun motorudur. MIT lisanslıdır ve resmi geliştirme/doğrulama hedefi Windows olan erken geliştirme aşamasındadır.

> **Durum:** Motor çalıştırılabilir 2D/3D grafik ve fizik temelleri, asset iş akışları ve Lua scripting sunar; ancak üretime hazır değildir. Editor standart Alpha build'lerine dahil edilmez; kaynak kodu/özellikleri Beta'ya kadar dondurulmuştur. `windows-editor-maintenance` yalnızca regresyon doğrulaması içindir, Editor kod değişikliğine izin vermez. Öncelik Windows Debug/Release build'leri ve kayıtlı CTest kapılarıyla Core/runtime güvenilirliğidir; GPU gerektiren doğrulamalar ayrıdır. Windows export ve platform genişletmeleri kapı sonrası kararlardır; Linux/macOS desteği taahhüt edilmez.

### 2D ve 3D temelleri

| Alan | Mevcut durum |
| --- | --- |
| **2D grafik** | SDL_GPU/Vulkan textured-mesh çizimi, sınırlı PNG/JPEG/KTX2 desteği, UV, tint/alpha, orthographic camera ve ECS Transform/layer üzerinden 2D sprite çizimi |
| **2D fizik** | Box2D rigid body'leri ve World/Transform senkronizasyonu |
| **3D grafik** | SDL_GPU/Vulkan mesh pipeline'ı, temel GLB materyal/normal/PBR akışı, perspektif kamera ve ECS `MeshRender` çizimi |
| **3D fizik** | Jolt Physics ve World/Transform senkronizasyonu |
| **Ortak sistemler** | C++20 Core, ECS, çapraz platform FileSystem, SDL3 Input, miniaudio, dosya tabanlı Assets ve sol2 üzerinden Lua scripting |

JPEG/JPG ve KTX2 desteği sınırlıdır. Assets CPU importer glTF 2.0 core scene, material, animation, skinning ve morph verisini işler; Lua Runtime triangle mesh yükler ve şu an base-color texture kullanır, diğer PBR texture slotları CPU verisinde korunur. Editor Beta'ya kadar mevcut statik iş akışında dondurulmuştur. Güncel yetenek ve sınırlar için [asset biçimleri](docs/tr/ASSET_FORMATS.md), [Lua rehberi](docs/tr/LUA_GUIDE.md) ve [yol haritasına](docs/tr/ROADMAP.md) bakın.

### Başlangıç ve proje rehberi

Windows geliştirme ortamı, derleme adımları ve çalıştırılabilir 2D/3D demoları için **[Derleme ve test rehberine](docs/tr/BUILDING.md)** bakın.

- [Türkçe dokümantasyon dizini](docs/tr/README.md)
- [Öğrenme ve kullanım rehberi](docs/tr/USER_GUIDE.md)
- [Editor rehberi](docs/tr/EDITOR_GUIDE.md)
- [Lua rehberi](docs/tr/LUA_GUIDE.md)
- [Yol haritası](docs/tr/ROADMAP.md)
- [Editor entegrasyonu ve mevcut durum](docs/tr/EDITOR_PREPARATION.md)
- [Katkı rehberi](docs/tr/CONTRIBUTING.md)
- [MIT lisansı](LICENSE.txt)
