# Stratium Engine

Stratium Engine, C++20 ile geliştirilen, strateji ve gerçek zamanlı strateji oyunlarına odaklı, modüler bir 3D oyun motorudur. Proje MIT lisanslı, açık kaynak kodlu ve ücretsizdir. MIT lisans koşulları için `LICENSE.txt` dosyasına bakın.

İlk geliştirme aşamasında Windows hedeflenmektedir. Linux ve macOS desteği sonraki geliştirme aşamalarında ele alınacaktır. Core, Graphics renderer'ını başlatıp kare döngüsünü yönetir.

## Mimari hedefler

- **Core:** Yalnızca motor yaşam döngüsünü ve Input, Graphics, Physics, Audio modüllerinin koordinasyonunu içerir; strateji oyunu sistemleri ayrı modüllerde geliştirilir.
- **Input:** SDL3 event kuyruğundan klavye tuş durumu/kenar olayları, fare düğmeleri ve hareketi, tekerlek, metin ve modifier durumları alınır. `Engine::PollEvents()` her frame başında geçici giriş durumlarını temizleyip SDL olaylarını işler; pencere kapatma/quit durumuna `IsQuitRequested()` ile erişilir.
- **Graphics:** SDL_GPU Vulkan renderer ve ilk 3D triangle-list pipeline'ı eklendi. Renkli vertex'ler, MVP matrisi, depth test ve GPU vertex-buffer upload desteklenir. 2D daha sonra aynı Graphics motorunda ayrı bir pipeline olarak eklenecek; ayrı grafik motoru yapılmayacaktır. İleride kendi Vulkan grafik altyapısına geçiş planlanmaktadır.
- **Physics:** Jolt Physics ile 3D statik/dinamik/kinematik kutu ve küre gövdeleri, sabit zaman adımlı simülasyon ve temel hız/impuls/sorgu API'si. 2D düzlem fiziği için ileride Box2D kullanılabilir; özel fizik motoru hedeflenmemektedir.
- **Audio:** miniaudio ile WAV/FLAC/MP3 ses yükleme, akış olarak çalma, oynat/durdur ve ses seviyesi kontrolü.
- **Scripting:** Lua; isteğe bağlı C/C++ oyun kodu. DSL daha sonraki sürümlerde değerlendirilecektir.
- **Editor:** Dear ImGui.
- **Platformlar:** Şu an yalnızca Windows üzerinde geliştirme ve doğrulama. Linux/macOS daha sonraki geliştirme aşamalarında ele alınacak; mobil destek ileride planlanmaktadır. Konsol ve Web hedeflenmemektedir. DirectX ve Metal kullanılmayacaktır.

## Girdi kullanımı

Her oyun döngüsünde `PollEvents()` çağrısı SDL3 olaylarını toplar ve o frame'e ait giriş kenarlarını günceller. Basılı tuş durumu frame'ler arasında korunur; `WasKeyPressed` ve `WasKeyReleased` yalnızca ilgili frame için true olur.

```cpp
engine.PollEvents();
if (engine.IsQuitRequested()) {
    // Oyun döngüsünden çık.
}

const auto& input = engine.GetInput();
if (input.WasKeyPressed(SDL_SCANCODE_ESCAPE)) {
    // Escape bu frame'de basıldı.
}
if (input.IsMouseButtonDown(SDL_BUTTON_LEFT)) {
    // Sol fare düğmesi basılı.
}
```

## İlk 3D çizim

`Stratium::Engine` Graphics renderer'ını başlatır. Üçgen-list mesh'leri vertex başına konum/renk ile oluşturabilir, her karede bir model-view-projection matrisiyle çizebilirsiniz. Vertex ve fragment shader'ları CMake derlemesinde Vulkan SDK içindeki `glslc` ile SPIR-V'e çevrilir.

```cpp
#include "StratiumEngine/Core/Core.hpp"

Stratium::Engine engine;
Stratium::Graphics::RendererConfig config;
if (!engine.Initialize(config)) {
    // engine.GetLastError() hata ayrıntısını verir.
}

const Stratium::Graphics::Vertex3D triangle[] = {
    {{-0.7f, -0.6f, 0.5f}, {1.0f, 0.1f, 0.1f}},
    {{ 0.7f, -0.6f, 0.5f}, {0.1f, 1.0f, 0.1f}},
    {{ 0.0f,  0.7f, 0.5f}, {0.1f, 0.1f, 1.0f}},
};
auto mesh = engine.GetRenderer().CreateMesh(triangle);
if (engine.BeginFrame() == Stratium::Graphics::FrameResult::Ready) {
    engine.GetRenderer().DrawMesh(mesh, glm::mat4(1.0f));
    engine.EndFrame();
}
engine.GetRenderer().DestroyMesh(mesh);
engine.Shutdown();
```

Bu, ilk 3D pipeline temelidir; kamera/scene yönetimi, materyaller, indeksli geometri ve 2D pipeline henüz eklenmedi. 2D pipeline daha sonra aynı Renderer ve SDL_GPU motorunu kullanacaktır.

## Fizik kullanımı

Physics modülü Jolt Physics v5.3.0'ı CMake `FetchContent` ile indirip derler; ilk yapılandırma sırasında ağ erişimi gerekir. Aşağıdaki örnek, yerçekimi altında bir dinamik kutu oluşturup sabit zaman adımlı fiziği çalıştırır:

```cpp
Stratium::Physics::BodySettings body_settings;
body_settings.shape = Stratium::Physics::ShapeType::Box;
body_settings.motion = Stratium::Physics::BodyMotion::Dynamic;
body_settings.position = {0.0f, 4.0f, 0.0f};
body_settings.half_extents = {0.5f, 0.5f, 0.5f};
const auto body = engine.GetPhysics().CreateBody(body_settings);

engine.StepPhysics(delta_seconds);
if (const auto state = engine.GetPhysics().GetBodyState(body)) {
    const glm::vec3 position = state->position;
}
```

`PhysicsWorld` ayrıca statik zeminler, küreler, gövde kaldırma, doğrusal hız ayarlama ve impuls uygulamayı destekler. `Engine::Initialize()` Physics'i başlatır; `Engine::Shutdown()` kapatır. Simülasyon adımı oyun döngüsünden açıkça `StepPhysics(delta_seconds)` ile çağrılır.

## Ses kullanımı

Audio modülü miniaudio v0.11.26'yı CMake `FetchContent` ile indirip projeye bağlar; miniaudio'yu sisteme kurmak gerekmez. Kısa efektleri belleğe çözmek veya büyük/uzun dosyaları akış olarak çalmak mümkündür:

```cpp
const auto sound = engine.GetAudio().LoadSound("assets/audio/confirmation.wav");
if (sound) {
    engine.GetAudio().SetVolume(sound, 0.8f);
    engine.GetAudio().Play(sound);
}
```

`AudioEngine` ayrıca durdurma, ses kaldırma ve master volume kontrolünü sağlar. `LoadSound(path, true)` dosyayı akış halinde yükler; varsayılan `false` seçeneği dosyayı decode ederek yükler. `Engine::Initialize()` ses aygıtını başlatır, `Engine::Shutdown()` sesleri ve aygıtı temizler.

## Gereksinimler

- CLion ile gelen CMake (veya CMake 3.21+), ilk yapılandırmada Jolt ve miniaudio kaynaklarını indirmek için internet erişimi
- C++20 destekleyen MSVC, GCC veya Clang
- Windows ve Ninja
- SDL3, GLM ve Vulkan SDK geliştirme dosyaları; `glslc` shader derleyicisi

SDL3 ve GLM başlıkları ile SDL3/Vulkan kütüphaneleri Vulkan SDK dizininden bulunur. CMake varsayılan olarak `VULKAN_SDK` ortam değişkenini kullanır. Windows'ta bu değişken ayarlı değilse `C:\VulkanSDK\1.4.363.1` konumunu da kontrol eder. Farklı bir kurulum konumu için `STRATIUM_VULKAN_SDK_ROOT` değerini SDK kök dizinine ayarlayın. SDL3/GLM ayrı kuruluysa `SDL3_DIR`, `STRATIUM_SDL3_INCLUDE_DIR`, `glm_DIR` veya `STRATIUM_GLM_INCLUDE_DIR` CMake değişkenleriyle konumları belirtilebilir.

## Derleme

CLion'da `windows-debug` veya `windows-release` CMake preset'ini seçin; IDE'nin gömülü CMake ve Ninja araçları kullanılabilir. Linux/macOS preset'leri şu an yapılandırılmamıştır.

Windows'ta CLion dışından PowerShell ile:

```powershell
$cmake = "$env:LOCALAPPDATA\Programs\CLion\bin\cmake\win\x64\bin\cmake.exe"
$ninja = "$env:LOCALAPPDATA\Programs\CLion\bin\ninja\win\x64\ninja.exe"
& $cmake --preset windows-debug -DCMAKE_MAKE_PROGRAM="$ninja"
& $cmake --build --preset windows-debug
```

Linux/macOS'ta CLion'un CMake profili veya sisteminizde kurulu Ninja ile karşılık gelen preset'i kullanın.

## Katkı

Öneri ve hata bildirimleri için issue açabilir veya pull request gönderebilirsiniz.
