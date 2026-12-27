# Stratium Engine — ortak ajan talimatları

Bu dosya, depodaki tüm yapay zekâ ajanları için tek ve kanonik talimat/yapılandırma kaynağıdır. Ajanlar için sağlayıcıya özel ayrı dosya veya klasör oluşturmayın; proje kurallarını burada tutun. Kod değişikliğine başlamadan önce bu dosyayla birlikte [`docs/CONTRIBUTING.md`](docs/CONTRIBUTING.md) ve [`docs/BUILDING.md`](docs/BUILDING.md) belgelerini okuyun.

## İletişim dili

- Kullanıcıyla yapılan tüm sohbet, durum güncellemesi, soru, açıklama ve sonuç raporlarını yalnızca Türkçe yazın.
- Kod tanımlayıcılarını, API adlarını, komutları ve dosya yollarını değiştirmeyin veya çevirmeyin. Kaynak kodu ve belgelerde mevcut dil/stil kurallarını koruyun; kullanıcı farklı bir dilde özellikle içerik istemedikçe sohbet Türkçe kalır.

## Projenin genel bilgisi

- Stratium Engine; 2D ve 3D strateji oyunlarına odaklanan, erken geliştirme aşamasındaki modüler C++20 oyun motoru ve Lua ana girişli Runtime/Framework projesidir. Üretime hazır olduğunu veya Editor'ın mevcut Alpha kullanım yolu olduğunu iddia etmeyin.
- CMake 3.21+, Ninja ve C++20 kullanılır. Bağımlılıklar mümkün olduğunda CMake `FetchContent` ile sabitlenmiş sürüm/tag'lerden alınır; bağımlılık lisanslarını koruyun.
- Resmî geliştirme ve doğrulama hedefi şu anda Windows'tur. CMake kök yapılandırması Windows dışı platformlarda derlemeyi reddeder ve Linux/macOS için hazır preset bulunmaz; bu platformlarda mevcut destek varmış gibi sunmayın.
- Motor derleyici politikası: Windows'ta Clang-cl, Linux'ta Clang ve macOS'te Apple Clang kullanılır; MSVC (`cl.exe`) ve GCC kullanılmaz. Linux/macOS motor desteği henüz mevcut değildir.
- DSL compiler araç zinciri politikası: Windows'ta Clang-cl, macOS/iOS'te Apple Clang, Linux'ta Clang ve Android'de Android NDK Clang kullanılır. MSVC kullanılmaz; bu derleyici tercihleri ilgili platformların mevcut Stratium desteği olduğu anlamına gelmez.
- `windows-luajit-dsl` MinGW preset'i ve ona bağlı CI işi kaldırılmıştır; yeniden eklemeyin. Windows'ta scripting CMake entegrasyonu LuaJIT 2.1'i doğrudan `clang-cl` ile derler (`STRATIUM_LUA_BACKEND=AUTO` Clang-cl'de `LUAJIT` seçer; `LUA54` isteğe bağlı olarak seçilebilir) ve DSL compiler aynı CMake araç zincirini kullanır. DSL yalnızca LuaJIT kullanır (PUC Lua kullanılmaz); `.github/workflows/windows.yml` Clang-cl + `STRATIUM_LUA_BACKEND=LUAJIT` ile yapılandırılmıştır. Kullanıcı açıkça istemedikçe `.github/workflows` dosyalarını değiştirmeyin.
- Modüller `modules/<module>/` altında tutulur: genel başlıklar `include/StratiumEngine/<Module>/`, uygulamalar `src/`, ilgili testler `tests/` altındadır. Yeni CMake modül alias'ları `Stratium::<Module>` ad alanını kullanmalı ve bağımlılıklarını açıkça belirtmelidir.
- Editor Beta'ya kadar dondurulmuştur; kaynak kodu ve hedefleri ayrı `editor-dev` dalındadır. İsteğe bağlı bakım preset'i yalnızca geriye dönük regresyon doğrulaması içindir, Editor kaynak kodunda değişiklik yetkisi vermez.

## Kod ve mimari kuralları

- Dört boşluk girinti, açıklayıcı adlar ve yeni bloklarda açılış süslü parantezini yeni satırda kullanın. İlgisiz yeniden düzenleme, gereksiz soyutlama ve gereksiz yorum eklemeyin.
- Genel API'lerde sahiplik, kaynak ömrü ve serbest bırakma sorumluluğunu koruyun. Geçersiz girdileri veya hataları sessizce yutmayın; modülün mevcut hata raporlama yaklaşımını kullanın.
- ECS `Each` callback'i içinden yapısal değişiklik yapmayın. Değişiklikleri `DeferredCommands` ile sıraya alın ve iterasyon dışında `Flush` edin. `Flush`, Registry iterasyonu veya yeniden giriş sırasında başarısız olur; yalnızca çağrı başladığında bekleyen komutları çalıştırır, flush sırasında eklenenler sonraki çağrıya kalır ve boş komutlar reddedilir.
- Yeni bağımlılık veya genel yardımcı eklemeden önce mevcut modülleri ve tekrar kullanılabilir yardımcıları inceleyin. Testleri deterministik tutun; test eklerken değişen davranışın olumlu ve olumsuz yollarını kapsayın.
- Üçüncü taraf lisans bildirimlerini koruyun. Üretilmiş çıktıları, ikilileri, sırları, makineye özel yolları veya yerel oyun varlıklarını depoya eklemeyin.

## Değişiklik ve doğrulama iş akışı

1. Değişiklikten önce ilgili kaynak kodu, testleri ve belgeleri inceleyin; kapsamı küçük ve gözden geçirilebilir tutun.
2. Davranış değişikliğinde ilgili deterministik testleri ekleyin/güncelleyin ve doğrudan etkilenen belgeleri güncelleyin. Yalnızca metin değişikliklerinde build/test çalıştırmak gerekmez.
3. Windows doğrulamasında Clang-cl ile `windows-debug` preset'ini tercih edin. Release davranışı veya yapılandırması etkileniyorsa `windows-release` de doğrulayın. Build cache'lerini derleyici veya toolchain'ler arasında paylaşmayın.
4. Renderer/örnek değişikliklerinde etkilenen demoları derleyin. Vulkan varsa uygun GPU entegrasyonunu ayrıca çalıştırın; GPU doğrulamasını CPU CTest sonucu gibi raporlamayın.
5. Test başarısızlıklarını değişiklik kaynaklı kabul edip inceleyin. Testleri zayıflatmayın, devre dışı bırakmayın veya atlama bayraklarıyla gizlemeyin.
6. Bitirmeden önce `git diff --check` çalıştırın ve kesin doğrulama komutlarını, sonuçları ve çalıştırılamayan doğrulamaların nedenini Türkçe raporlayın.

Standart Windows Debug komutları (Clang-cl ve Windows SDK/linker ortamında):

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
cmake --build --preset windows-debug --target test
```

CTest'i doğrudan çalıştırmak için:

```powershell
ctest --test-dir out\build\clang-cl\windows-debug --output-on-failure
```

CPU testleriyle Vulkan/GPU testlerini ayrı değerlendirin. Runtime/demolar Vulkan destekli grafik sürücüsü isteyebilir. Lua backend veya DSL değişikliklerinde mevcut preset, bağımlılık ve derleyici uyumsuzluklarını kontrol edin; yeni derleyici politikasını ihlal eden bir doğrulamayı başarılıymış gibi raporlamayın.

## Talimat dosyalarının kapsamı

- Bu `AGENTS.md` tüm ajanlar için tek kaynaktır. Ajanlara özel eski talimat dosyalarını yeniden oluşturmayın veya başka bir dosyada bu kuralları çoğaltmayın.
- `.github/workflows` CI iş akışlarıdır; kullanıcı açıkça istemedikçe değiştirmeyin. `.junie/plans` plan belgeleridir; bu talimat dosyasının parçası değildir ve korunmalıdır.
- Genel mühendislik kuralları için `docs/CONTRIBUTING.md`, yapılandırma/build/test ayrıntıları için `docs/BUILDING.md` belgelerine başvurun; bu belgeler ajan yapılandırma dosyaları değildir.
