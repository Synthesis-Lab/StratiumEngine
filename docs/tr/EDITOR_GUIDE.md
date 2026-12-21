# Stratium Engine Editor rehberi

**Dil:** Türkçe · [English](../EDITOR_GUIDE.md)

Bu rehber Editor'ı tarihsel başvuru amacıyla açıklar. Kaynak kodu ve build hedefleri `editor-dev` dalında korunur, `main` içinde bulunmaz ve Beta'ya kadar dondurulmuştur. Editor Alpha kullanım yolu değildir: projeyi Editor arayüzü veya oyuna özel C++ host olmadan oluşturup çalıştırmak için Lua ana girişli [Runtime/Framework'ü](LUA_GUIDE.md) kullanın.

## Proje oluşturma

Editor açıldığında otomatik sahne yerine proje merkezi gösterilir. Yeni proje oluşturabilir veya `.stratium/project.toml` içeren mevcut proje klasörünü içe aktarabilirsiniz (eski `project.ini` biçimi de tanınır). Bir projeyi merkezden kaldırmak yalnızca kütüphane kaydını siler; proje dosyaları korunur.

Yeni projeler **Camera**, **Light** ve **Quad** entity'lerini içeren bir 2D sahneyle başlar. **File > New Scene** veya araç çubuğundaki **New Scene** düğmesini kullanıp sahneyi oluşturmadan önce 2D ya da 3D seçin. 3D şablonu **Camera**, **Light** ve **Cube** içerir. Sahne türü dosyada saklanır; aynı sahnede 2D ve 3D çizilebilir bileşenler birlikte kullanılamaz.

## Çalışma alanı panelleri

| Panel | Amaç |
| --- | --- |
| **Scene** | Seçili 2D veya 3D sahneyi düzenleyin, entity seçin, desteklenen asset'leri yerleştirin ve transform araçlarını kullanın. |
| **Game** | Play sırasında runtime sahnesini birincil kamerasından görüntüler. Birincil kamera gereklidir. |
| **Hierarchy** | Entity ve sahne türüyle uyumlu temel nesneler oluşturun; entity'leri seçin, çoğaltın veya silin. |
| **Inspector** | Entity adını, Transform, çizim bileşenlerini, Camera, Light ve Lua Script ayarlarını düzenleyin. |
| **File System** | Proje kökündeki dosyaları yönetin ve desteklenen asset'leri inceleyin. Proje dışındaki yollar reddedilir. |
| **Audio** | Desteklenen WAV ve OGG dosyalarını dinleyin. |
| **Debugger** | Runtime tanılarını ve script hatalarını inceleyin. |

Scene düzenleme ve Game önizlemesi ayrı panellerdir. Play runtime dünyasını çalıştırır; Stop, kaydedilmiş düzenleme sahnesi anlık görüntüsünü geri yükler. Kaydetme düzenleme modunda kullanılabilir. Physics body'leri veya desteklenmeyen serileştirilmiş bileşenleri olan sahnelerde geri al/yinele devre dışıdır.

## File System işlemleri

File System panelinde **New > File**, **New > Folder** ve **New > New Script** seçeneklerinin yanı sıra **Edit > Cut/Copy/Paste/Rename/Delete** işlemleri bulunur. Yeni script, isteğe bağlı 2D/3D Rigidbody hareketi içerir ve Physics body eklenmeden önce hata vermez. Dosya ve klasörler kesilip kopyalanabilir; dolu bir ada yapıştırma numaralı kopya oluşturur. Silme işlemi onay ister ve klasör içeriğini kaldırır. Kısayollar: `Ctrl+Shift+N` (yeni dosya), `Ctrl+X`, `Ctrl+C`, `Ctrl+V`, `F2` ve `Delete`. Klasörlere çift tıklayarak gezinin; `.stratium` sahnesini yüklemek için çift tıklayın. Diğer dosyalar harici düzenleyicide açılmadan inceleme için seçilir.

File System API proje dışındaki yolları reddeder. Sembolik bağlantılar listelenmez; klasör kopyalama da bunları izlemek yerine reddeder.

## PNG Sprite Sheet'leri

PNG'nin yanına `<image>.sprites.json` adında bir yan dosya koyun; örneğin `sprites/player.png.sprites.json`:

```json
{
  "format": "stratium.sprite_sheet",
  "version": 1,
  "columns": 6,
  "rows": 2,
  "frame_count": 10,
  "start_frame": 0,
  "frames_per_second": 12,
  "autoplay": true,
  "loop": true,
  "ping_pong": false
}
```

Bu PNG'den sprite oluşturulduğunda yan dosyadaki bilgiler içe aktarılır. Inspector; kare, FPS, Playing, Loop ve Ping-pong kontrollerini sunar. Oynatma mevcut GPU texture'ını yeniden kullanır ve 2D shader'da kare UV'lerini seçer. Metadata ve oynatma durumu sahne serializer'ının 7. sürümünde kaydedilir.

## Sahne ve bileşen davranışı

- 2D sahneler Scene görünümünde orthographic kamera ve 2D çizilebilirler; 3D sahneler perspektif kamera ve 3D çizilebilirler kullanır.
- Yeni sahne şablonları birincil kamera oluşturur. Game paneli, Editor yörünge kamerası yerine bu kameranın Transform ve projection ayarlarını kullanır.
- Camera ayarları ve Light bileşeni verileri sahneyle birlikte kaydedilir. Yönlü ve noktasal ışık değerleri Game ve Scene görünümlerindeki 3D çizime etki eder; şu an yalnızca ilk etkin Light uygulanır.
- Asset ID'leri projeye göreli yollardır; sahne açıldığında GPU handle'ları yeniden oluşturulur.
- Sahne dosyaları JSON şema v1 ve dahili serializer v7 biçimindedir. Eski 1–6 sürümleri okunabilir. Sprite Sheet metadata ve oynatma durumu v7'de saklanır.

## Tercihler

**View** menüsünden **Stratium Dark** veya **Stratium Light** temasını seçin; arayüz ölçeğini **View > UI Scale** üzerinden ayarlayın. Ölçek değiştirilirken önce temel ImGui stili yeniden kurulur, böylece tekrarlı ölçekleme boyutların sıfıra düşmesine neden olmaz. Arayüz metinlerinde Inter, konsol metinlerinde JetBrains Mono, bazı kontrollerde Lucide simgeleri kullanılır.

## Mevcut sınırlamalar

Editor erken geliştirme aşamasındaki bir MVP'dir; üretime hazır IDE değildir. Asset içe aktarma kapsamı biçime göre değişir. 3D çizimde şu an yalnızca ilk etkin Light kullanılır; oyun dışa aktarımı ile Linux Engine/Editor ve macOS desteği sunulmaz. Platformların güncel durumu için [yol haritasına](ROADMAP.md) ve [derleme rehberine](BUILDING.md) bakın.
