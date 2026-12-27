# Katkı ve işbirliği rehberi (Türkçe)

Stratium Engine açık kaynaklıdır ve katkılara açıktır. Hata bildirimi, fikir veya kod katkısı yaparken bu rehber; proje kapsamını, teknik standartları ve ortak çalışma biçimini tanımlar.

## Proje kapsamı ve gereksinimler

- Proje C++20 ile geliştirilir.
- Şu an resmi geliştirme ve doğrulama hedefi Windows'tur. Linux/macOS için destek tamamlanmış kabul edilmemelidir.
- Motor ve DSL yalnızca Clang ailesi derleyicilerini kullanır: Windows'ta Clang-cl, Linux'ta Clang, macOS'te Apple Clang; DSL araç zinciri hedefleri iOS'te Apple Clang ve Android'de Android NDK Clang'i de içerir. MSVC ve GCC kullanılmaz. Bu seçimler henüz desteklenmeyen platformların desteklendiği anlamına gelmez; DSL compiler Motor'un seçili Clang derleyicisini devralırken LuaJIT build entegrasyonu hâlâ MinGW'ye özeldir ve uçtan uca DSL/LuaJIT akışı henüz doğrulanmamıştır.
- CLion CMake profilleri veya CMake 3.21+ ve Ninja ile çalışılabilir.
- Dış bağımlılıklar mümkün olduğunda CMake FetchContent ile sabitlenmiş revision/tag üzerinden yönetilir.
- SDL3/SDL_GPU grafik ve girdi, Jolt 3D fizik, miniaudio ses, Lua C API üzerinden Lua scripting tercih edilen mevcut altyapıdır.
- Projenin MIT lisansı ve bağımlılıkların kendi lisansları gözetilmelidir.
- Konsol/Web, DirectX ve Metal şu an proje hedefi değildir.

## Kod ve mimari standartları

- Modülleri `modules/<module>/` altında tutun; public başlıkları `include/StratiumEngine/<Module>/`, uygulamayı `src/`, ilgili testleri `tests/` altında düzenleyin.
- Yeni modül için CMake alias'ını `Stratium::<Module>` ad alanında tanımlayın ve bağımlılıklarını açıkça belirtin.
- Var olan kod biçimini izleyin: dört boşlukla girinti, açılış süslü parantezini yeni satırda kullanma ve açıklayıcı isimlendirme.
- Public API'lerde mevcut sahiplik ve yaşam döngüsü kurallarını koruyun. Kaynak handle'larının kime ait olduğunu ve nasıl serbest bırakılacağını açıkça belirtin.
- Hataları sessizce yutmayın. İlgili modülün mevcut hata raporlama yaklaşımını kullanın; belirsiz veya geçersiz girdi için açık hata sonucu sağlayın.
- ECS `Each` callback'i içinde yapısal değişiklik yapmayın. `DeferredCommands`, `Registry&` alan kopyalanabilir komutları kuyruğa alır. `Flush`, Registry iterasyonu sırasında veya iç içe çağrıldığında hata verir ve yalnızca çağrı başında kuyrukta olan komutları çalıştırır; flush sırasında eklenenler sonraki flush'a kalır, boş komutlar reddedilir.
- Yeni bağımlılık veya genel amaçlı soyutlama eklemeden önce mevcut modülleri ve tekrar kullanılabilir yardımcıları inceleyin.
- Gereksiz yorum, ilgisiz refactor ve mevcut davranışı kapsamsız değiştiren düzenlemelerden kaçının.

## Katkı akışı

1. Hata veya özellik isteğinde beklenen davranışı, tekrar üretme adımlarını ve ilgili yapılandırmayı açıklayan bir issue açın. Küçük ve açık değişikliklerde doğrudan pull request gönderebilirsiniz.
2. Değişikliği tek bir amaç etrafında tutun; modülün API'si veya kullanıcı davranışı değişiyorsa dokümantasyonu da güncelleyin.
3. Uygun testleri ekleyin veya güncelleyin. Platforma bağlı olmayan mantığı mümkün olduğunca deterministik test edin.
4. Pull request açıklamasında neyin değiştiğini, neden gerektiğini ve doğrulamak için hangi komutların çalıştırıldığını belirtin.
5. Değişikliği incelemeye hazır, küçük ve anlaşılır tutun; inceleme geri bildirimlerini teknik gerekçelerle ele alın.

## Derleme ve doğrulama

Önce `` adımlarını izleyerek değişikliğinizi derleyin. Windows Debug testlerini çalıştırmak için:

```powershell
cmake --build --preset windows-debug
cmake --build --preset windows-debug --target test
```

Release yapılandırmasında da build veya davranış etkileniyorsa karşılık gelen `windows-release` preset'ini doğrulayın. Değişiklik Lua/CMake backend'ine özgüyse, mümkün olduğunda hem LuaJIT hem Lua 5.4 yapılandırmalarını test edin. Yerel ortam nedeniyle bir doğrulama yapılamadıysa bunu pull request'te açıkça belirtin.

Göndermeden önce `git diff --check` çalıştırın ve değişiklik kapsamını gözden geçirin. Bu proje için ayrı bir otomatik formatter/linter zorunluluğu tanımlanmamıştır; mevcut dosya biçimine uyun.

## İletişim ve davranış

- Teknik tartışmalarda saygılı, konuya odaklı ve yapıcı olun.
- Hata raporlarında mümkünse işletim sistemi, derleyici, CMake preset'i ve ilgili hata çıktısını ekleyin; kişisel yolları, token'ları veya gizli bilgileri paylaşmayın.
- Büyük tasarım değişikliklerini uygulamadan önce issue veya tartışma üzerinden kapsamı netleştirin.
- Katkılar MIT lisanslı projeye uygun olmalı; üçüncü taraf kod ve içeriklerin lisans koşulları korunmalıdır.
