# Stratium Engine

<p align="center">
  <img src="resources/StratiumReadme.png" alt="Stratium Engine logo" width="800">
</p>

<p align="center">
  <strong>2D ve 3D strateji oyunları için modüler bir oyun motoru.</strong><br>
  <em>An early-stage modular 2D and 3D game engine for strategy games.</em>
</p>

<p align="center">
  <a href="CMakeLists.txt"><img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white" alt="C++20"></a>
  <a href="docs/BUILDING.md"><img src="https://img.shields.io/badge/platform-Windows-0078D4?logo=windows" alt="Windows"></a>
  <a href="LICENSE.txt"><img src="https://img.shields.io/badge/license-MIT-7C3AED" alt="MIT License"></a>
</p>

<p align="center">
  <a href="#türkçe">Türkçe</a> · <a href="#english">English</a> ·
  <a href="docs/README.md">Dokümantasyon / Documentation</a>
</p>

---

## Fizik demoları · Physics demos

<p align="center">
  <img src="docs/media/Stratium3DPhysics.gif" alt="Stratium Engine 3D physics demo" width="49%">
  <img src="docs/media/Stratium2DPhysics.gif" alt="Stratium Engine 2D physics demo" width="49%">
</p>

## Türkçe

Stratium Engine, C++20 ile geliştirilen; **2D ve 3D oyun geliştirmeyi hedefleyen**, strateji ve gerçek zamanlı strateji oyunlarına odaklı açık kaynaklı bir oyun motorudur. MIT lisanslıdır ve şu anda Windows üzerinde erken geliştirme aşamasındadır.

> **Durum:** Motor çalıştırılabilir 2D ve 3D grafik/fizik temellerine ve örneklerine sahiptir; henüz tamamlanmış veya üretime hazır bir oyun motoru değildir. Dear ImGui editörü erken geliştirme aşamasındadır; 2D/3D, asset ve scripting iş akışları gelişmeye devam ediyor.

### 2D ve 3D temelleri

| Alan | Mevcut durum |
| --- | --- |
| **2D grafik** | SDL_GPU/Vulkan textured mesh çizimi, PNG/RGBA8 texture'lar, UV, tint/alpha, orthographic camera ve ECS Transform/layer üzerinden 2D sprite çizimi |
| **2D fizik** | Box2D rigid body'leri ve World/Transform senkronizasyonu |
| **3D grafik** | SDL_GPU/Vulkan mesh pipeline'ı, perspektif kamera ve ECS `MeshRender` çizimi |
| **3D fizik** | Jolt Physics ve World/Transform senkronizasyonu |
| **Ortak sistemler** | C++20 Core, ECS, SDL3 Input, miniaudio, dosya tabanlı Assets ve sol2 tabanlı Lua scripting |

Temel PNG sprite yükleme, statik geometri için sınırlı glTF 2.0 `.glb` import'u, ECS çizimi ve sahne kalıcılığı vardır; GLB materyal texture'ları/animasyonu, batching, sprite sheet/animasyon, geniş formatlı asset import ve tam üretim editör iş akışları henüz yoktur. Ayrıntılar ve sınırlamalar [kullanım rehberinde](docs/USER_GUIDE.md) ve [yol haritasında](docs/ROADMAP.md) açıklanır.

### Başlangıç ve proje rehberi

Windows geliştirme ortamını hazırlamak, motoru derlemek ve 2D/3D demoları çalıştırmak için **[Derleme ve test kılavuzuna](docs/BUILDING.md)** göz atın.

- [Dokümantasyon dizini](docs/README.md)
- [Öğrenme rehberi ve kullanım kılavuzu](docs/USER_GUIDE.md)
- [Yol haritası](docs/ROADMAP.md)
- [Editör hazırlık durumu](docs/EDITOR_PREPARATION.md)
- [Katkı ve işbirliği rehberi](docs/CONTRIBUTING.md)
- [MIT lisansı](LICENSE.txt)

## English

Stratium Engine is an open-source C++20 game engine **targeting both 2D and 3D game development**, with a focus on strategy and real-time strategy games. It is MIT-licensed and currently in early development for Windows.

> **Status:** The engine has runnable 2D and 3D rendering/physics foundations and demos; it is not a finished or production-ready game engine. The Dear ImGui editor is in early development, and the 2D/3D, asset, and scripting workflows are still evolving.

### 2D and 3D foundations

| Area | Current status |
| --- | --- |
| **2D graphics** | SDL_GPU/Vulkan textured-mesh rendering, PNG/RGBA8 textures, UVs, tint/alpha, orthographic camera, and ECS Transform/layer-driven 2D sprites |
| **2D physics** | Box2D rigid bodies with World/Transform synchronization |
| **3D graphics** | SDL_GPU/Vulkan mesh pipeline, perspective camera, and ECS `MeshRender` drawing |
| **3D physics** | Jolt Physics with World/Transform synchronization |
| **Shared systems** | C++20 Core, ECS, SDL3 Input, miniaudio, file-based Assets, and Lua scripting through sol2 |

Basic PNG sprite loading, limited static-geometry glTF 2.0 `.glb` import, ECS rendering, and scene persistence are available; GLB material textures/animation, batching, sprite sheets/animation, broad asset import, and production-complete editor workflows are not. See the [user guide](docs/en/USER_GUIDE.md) and [roadmap](docs/en/ROADMAP.md) for current capabilities and limitations.

### Getting started and project guides

For Windows setup, build instructions, and runnable 2D/3D demos, see the **[Building and testing guide](docs/en/BUILDING.md)**.

- [Documentation index](docs/README.md)
- [Learning and user guide](docs/en/USER_GUIDE.md)
- [Roadmap](docs/en/ROADMAP.md)
- [Editor preparation status](docs/en/EDITOR_PREPARATION.md)
- [Contributing and collaboration guide](docs/en/CONTRIBUTING.md)
- [MIT license](LICENSE.txt)
