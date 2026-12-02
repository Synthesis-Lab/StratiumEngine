# Stratium Engine

<p align="center">
  <img src="assets/StratiumLogo.svg" alt="Stratium Engine logo" width="800">
</p>

<p align="center">
  <strong>Strateji oyunları için modüler bir 3D oyun motoru.</strong><br>
  <em>A modular 3D game engine for strategy games.</em>
</p>

<p align="center">
  <a href="CMakeLists.txt"><img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white" alt="C++20"></a>
  <a href="docs/BUILDING.md"><img src="https://img.shields.io/badge/platform-Windows-0078D4?logo=windows&logoColor=white" alt="Windows"></a>
  <a href="LICENSE.txt"><img src="https://img.shields.io/badge/license-MIT-7C3AED" alt="MIT License"></a>
</p>

<p align="center">
  <a href="#türkçe">Türkçe</a> · <a href="#english">English</a> ·
  <a href="docs/README.md">Dokümantasyon / Documentation</a>
</p>

---

## Fizik demoları · Physics demos

<p align="center">
  <img src="assets/Stratium3DPhysics.gif" alt="Stratium Engine 3D physics demo" width="49%">
  <img src="assets/Stratium2DPhysics.gif" alt="Stratium Engine 2D physics demo" width="49%">
</p>

## Türkçe

Stratium Engine, C++20 ile geliştirilen; strateji ve gerçek zamanlı strateji oyunlarına odaklanan açık kaynaklı, modüler bir 3D oyun motorudur. Proje MIT lisansı altında sunulur ve şu anda Windows üzerinde geliştirilmektedir.

> **Geliştirme aşamasında:** Motorun sistemleri aktif olarak geliştiriliyor. Aşağıdaki teknoloji temeli, tamamlanmış bir ürün veya tüm yol haritası hedeflerinin karşılandığı anlamına gelmez.

### Teknoloji temeli

| Alan | Mevcut temel |
| --- | --- |
| **Core ve World** | ECS tabanlı temel sistemler |
| **Grafik** | SDL_GPU ile 2D/3D pipeline'ları; Vulkan backend'i |
| **Girdi** | SDL3 |
| **Fizik** | 3D için Jolt Physics, 2D için Box2D |
| **Ses** | miniaudio |
| **Asset'ler ve scripting** | Dosya tabanlı asset yönetimi, sol2 üzerinden Lua |

### Başlangıç

Windows geliştirme ortamını hazırlamak, motoru derlemek ve testleri çalıştırmak için **[Derleme ve test kılavuzuna](docs/BUILDING.md)** göz atın. CMake preset'leri, araç gereksinimleri ve Lua backend seçenekleri kılavuzda açıklanmıştır.

### Proje rehberi

- [Dokümantasyon dizini](docs/README.md)
- [Öğrenme rehberi ve kullanım kılavuzu](docs/USER_GUIDE.md)
- [Yol haritası](docs/ROADMAP.md)
- [Katkı ve işbirliği rehberi](docs/CONTRIBUTING.md)
- [MIT lisansı](LICENSE.txt)

## English

Stratium Engine is an open-source, modular 3D game engine written in C++20, focused on strategy and real-time strategy games. It is available under the MIT license and is currently developed for Windows.

> **Under active development:** The engine's systems are still evolving. The technology foundation below does not imply a finished product or completion of every roadmap item.

### Technology foundation

| Area | Current foundation |
| --- | --- |
| **Core and World** | ECS-based foundational systems |
| **Graphics** | 2D/3D pipelines with SDL_GPU; Vulkan backend |
| **Input** | SDL3 |
| **Physics** | Jolt Physics for 3D, Box2D for 2D |
| **Audio** | miniaudio |
| **Assets and scripting** | File-based asset management, Lua through sol2 |

### Getting started

For Windows setup, build instructions, and tests, see the **[Building and testing guide](docs/en/BUILDING.md)**. It covers CMake presets, required tools, and Lua backend options.

### Project guides

- [Documentation index](docs/README.md)
- [Learning and user guide](docs/en/USER_GUIDE.md)
- [Roadmap](docs/en/ROADMAP.md)
- [Contributing and collaboration guide](docs/en/CONTRIBUTING.md)
- [MIT license](LICENSE.txt)
