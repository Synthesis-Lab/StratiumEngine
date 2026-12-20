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

> **Durum:** Motor çalıştırılabilir 2D ve 3D grafik/fizik temelleri, asset iş akışları ve Lua scripting sunar; henüz üretime hazır değildir. Editor özellik geliştirmesi dondurulmuştur; hedef build/test edilebilir bakım durumunda kalır ve yalnızca Core/runtime ilerlemesini engelleyen düzeltmeler sürer. Öncelik Windows Debug/Release CI ve kayıtlı CTest kapılarıyla Core/runtime güvenilirliğidir; GPU gerektiren Editor doğrulamaları ayrıdır. Windows export ve platform genişletmeleri kapı sonrası kararlardır; Linux/macOS desteği taahhüt edilmez.

### 2D ve 3D temelleri

| Alan | Mevcut durum |
| --- | --- |
| **2D grafik** | SDL_GPU/Vulkan textured mesh çizimi, PNG/JPEG/KTX2 temel kapsamı, UV, tint/alpha, orthographic camera ve ECS Transform/layer üzerinden 2D sprite çizimi |
| **2D fizik** | Box2D rigid body'leri ve World/Transform senkronizasyonu |
| **3D grafik** | SDL_GPU/Vulkan mesh pipeline'ı, temel GLB materyal/normal/PBR akışı, perspektif kamera ve ECS `MeshRender` çizimi |
| **3D fizik** | Jolt Physics ve World/Transform senkronizasyonu |
| **Ortak sistemler** | C++20 Core, ECS, çapraz platform FileSystem, SDL3 Input, miniaudio, dosya tabanlı Assets ve sol2 tabanlı Lua scripting |

JPEG/JPG ve KTX2 yükleme kapsamı sınırlıdır; GLB desteklenen materyal/normal/PBR altkümesini işler, ancak tam glTF özelliklerini, animasyon/skinning'i, batching'i ve üretime hazır Editor iş akışlarını kapsamaz. Yeni Camera/Light bileşenleri sahnede saklanır; Light henüz renderer aydınlatmasını kontrol etmez. Ayrıntılar ve sınırlar [Editor rehberinde](docs/EDITOR_GUIDE.md), [Lua rehberinde](docs/LUA_GUIDE.md), [kullanım rehberinde](docs/USER_GUIDE.md) ve [yol haritasında](docs/ROADMAP.md) açıklanır.

### Başlangıç ve proje rehberi

Windows geliştirme ortamını hazırlamak, motoru derlemek ve 2D/3D demoları çalıştırmak için **[Derleme ve test kılavuzuna](docs/BUILDING.md)** göz atın.

- [Dokümantasyon dizini](docs/README.md)
- [Öğrenme rehberi ve kullanım kılavuzu](docs/USER_GUIDE.md)
- [Editor kullanım rehberi](docs/EDITOR_GUIDE.md)
- [Lua rehberi](docs/LUA_GUIDE.md)
- [Yol haritası](docs/ROADMAP.md)
- [Editör hazırlık durumu](docs/EDITOR_PREPARATION.md)
- [Katkı ve işbirliği rehberi](docs/CONTRIBUTING.md)
- [MIT lisansı](LICENSE.txt)

## English

Stratium Engine is an open-source C++20 game engine **targeting both 2D and 3D game development**, with a focus on strategy and real-time strategy games. It is MIT-licensed and currently in early development for Windows.

> **Status:** The engine provides runnable 2D/3D rendering and physics foundations, asset workflows, and Lua scripting, but is not production-ready. New Editor feature development is paused; the target remains buildable/testable in maintenance mode, with fixes limited to those blocking Core/runtime work. Core/runtime reliability is the priority, gated by Windows Debug/Release CI and registered CTest; GPU-required Editor validation is separate. Windows export and platform expansion are post-gate decisions; Linux/macOS support is not promised.

### 2D and 3D foundations

| Area | Current status |
| --- | --- |
| **2D graphics** | SDL_GPU/Vulkan textured-mesh rendering, limited PNG/JPEG/KTX2 support, UVs, tint/alpha, orthographic camera, and ECS Transform/layer-driven 2D sprites |
| **2D physics** | Box2D rigid bodies with World/Transform synchronization |
| **3D graphics** | SDL_GPU/Vulkan mesh pipeline, basic GLB material/normal/PBR path, perspective camera, and ECS `MeshRender` drawing |
| **3D physics** | Jolt Physics with World/Transform synchronization |
| **Shared systems** | C++20 Core, ECS, cross-platform FileSystem, SDL3 Input, miniaudio, file-based Assets, and Lua scripting through sol2 |

JPEG/JPG and KTX2 support is limited; GLB supports a defined subset of material/normal/PBR features, not all glTF features, animation/skinning, batching, or production-ready Editor workflows. Camera/Light components are persisted, but Light components do not yet drive renderer lighting. See the [Editor guide](docs/en/EDITOR_GUIDE.md), [Lua guide](docs/en/LUA_GUIDE.md), [user guide](docs/en/USER_GUIDE.md), and [roadmap](docs/en/ROADMAP.md) for current capabilities and limitations.

### Getting started and project guides

For Windows setup, build instructions, and runnable 2D/3D demos, see the **[Building and testing guide](docs/en/BUILDING.md)**.

- [Documentation index](docs/README.md)
- [Learning and user guide](docs/en/USER_GUIDE.md)
- [Editor guide](docs/en/EDITOR_GUIDE.md)
- [Lua guide](docs/en/LUA_GUIDE.md)
- [Roadmap](docs/en/ROADMAP.md)
- [Editor preparation status](docs/en/EDITOR_PREPARATION.md)
- [Contributing and collaboration guide](docs/en/CONTRIBUTING.md)
- [MIT license](LICENSE.txt)
