# BIL314 Bilgisayar Ağları — Proje Tanımlama Dokümanı

**Not:** Bu metin Word/LibreOffice’e aktarılıp PDF yapıldığında **en fazla 8 sayfa** kalacak şekilde özetlenmiştir; gerekiyorsa punto 11–12 ve normal kenar boşluğu kullanın. Aşağıdaki **[ ]** alanlarını grup bilgilerinizle doldurun.

---

## Kapak Bilgileri

| Alan | İçerik |
|------|--------|
| Ders | BIL314 — Bilgisayar Ağları |
| Proje başlığı | Web Tabanlı Dosya Paylaşım Uygulaması |
| Öğretim üyesi | Dr. Cemal GEMCİ |
| Dönem | 2025–2026 Bahar |
| Öğrenci 1 | **[Ad Soyad — Öğrenci No]** |
| Öğrenci 2 | **[Ad Soyad — Öğrenci No]** |
| Grup sorumlusu (Excel’de ilk isim) | **[Ad Soyad]** |
| Tarih | **[GG.AA.YYYY]** |

---

## 1. Proje Ekibi

Projeyi ortak olarak yürüten öğrenciler:

1. **[Ad Soyad]**, Öğrenci No: **[________]**
2. **[Ad Soyad]**, Öğrenci No: **[________]**

Teslim ve LMS iletişimi grup sorumlusu **[Ad Soyad]** üzerinden yapılacaktır.

---

## 2. Proje Konusu

İnternet veya kampüs/yerel ağ üzerinden erişilebilen, **tarayıcı tabanlı arayüz** ile çalışan bir **dosya paylaşım sisteminin** C++ ile geliştirilmesi hedeflenmiştir. Sunucu tarafında POSIX **soket API** ile **HTTP** istekleri işlenir; kullanıcılar kayıt olup giriş yaptıktan sonra dosya yükleme, listeleme, indirme ve silme işlemlerini web üzerinden yapar. İstenildiğinde dosya içeriği **FTP sunucusunda** ortak bir klasörde tutularak farklı ağlardaki istemcilerin aynı dosya havuzunu kullanması sağlanabilir.

---

## 3. Proje Hedefleri

- **Online çalışma:** Sunucu süreci bir makinede çalıştırıldığında istemciler `http://IP:port` ile uygulamaya erişebilir; böylece TCP/IP üzerinden gerçek bir ağ hizmeti sunulur.
- **Kimlik doğrulama ve yetkilendirme:** Kayıt, giriş, çıkış; roller (`user`, `admin`) ile kontrollü erişim.
- **Dosya yaşam döngüsü:** Yükleme, listeleme, indirme, silme.
- **Ders kapsamıyla uyum:** Uygulama **C/C++ (C++17)** ile geliştirilmiştir; ağ katmanında soket programlama ve HTTP/FTP protokollerinin kullanımı gösterilir.
- **İzlenebilirlik:** İsteğe bağlı log çıktıları ile isteğin HTTP katmanından depolama katmanına akışı izlenebilir.

---

## 4. Kullanılan Yöntem ve Metodolojiler

### 4.1 Mimari

- **İstemci–sunucu:** İstemci web tarayıcısı ve statik HTML/CSS/JS; sunucu tek ikili dosya (`fileshare_web_server`).
- **Uygulama protokolü:** HTTP (metot ve yol ile REST benzeri `/api/...` uçları).
- **Depolama soyutlaması:** `FileCatalog` ile ya yerel disk (`web_data/storage`) ya da ortam değişkeni ile seçilen **FTP** (libcurl).

### 4.2 Geliştirme süreci

- İteratif geliştirme: önce HTTP sunucu ve statik sayfa, sonra oturum ve API, sonra FTP seçeneği.
- **CMake** ile derleme; **Git/GitHub** ile sürüm takibi.
- Manuel ve senaryo tabanlı test (kayıt, rol, yükleme/indirme, iki cihaz + ortak FTP).

### 4.3 Test ve doğrulama

- Pozitif: başarılı kayıt/giriş, dosya yükleme ve diğer uçta görünme (FTP modunda).
- Negatif: oturumsuz API erişimi, hatalı parametreler.
- Gözlem: `[WEB]` ve `[CATALOG]` log satırları ile uçtan uca akış kontrolü.

---

## 5. Teknik Özet (Sonuç Ürün)

| Bileşen | Açıklama |
|---------|----------|
| `web_server.cpp` | Dinleme soketi, HTTP ayrıştırma, oturum çerezi, JSON/binary yanıtlar |
| `file_catalog.hpp` | Yerel veya FTP depolama, metadata |
| `static/` | Kullanıcı arayüzü |
| `web_data/` | Kullanıcı veritabanı, yerel dosyalar (FTP modunda kullanıcılar yine lokal) |

FTP modunda dosya içeriği uzak sunucuya yazılır; kullanıcı hesapları `web_data/users.db` üzerinde yerel kalır.

---

## 6. Sonuç, Yorumlar ve Kazanımlar

### 6.1 Sonuç

Proje, hocanın minimum gereksinimlerini karşılayacak şekilde **web üzerinden kullanıcı yönetimi ve dosya işlemleri** sunan çalışır bir sistem olarak tamamlanmıştır. Sunucu tarafı tamamen C++ ile yazılmıştır; tarayıcı istemci görevi görür.

### 6.2 Öğrenilenler

- TCP soket yaşam dörgüsü ve tek süreçte çoklu istemci kabulü.
- HTTP istek/yanıt yapısı ve durumsuz iletişimde oturumun çerez ile taşınması.
- FTP’nin uygulama katmanında dosya taşımak için kullanımı (libcurl).
- Rol tabanlı yetkilendirme ve güvenli dosya adı kontrolleri.

### 6.3 Faydalanılan kaynaklar

- Ders notları ve laboratuvar materyalleri.
- Beej’s Guide to Network Programming (soket kavramları).
- libcurl ve CMake resmi belgeleri.
- Proje README, `DEPLOYMENT.md` ve `docs/Proje_Dokumantasyonu.md`.

### 6.4 Zorluklar ve aşılış biçimleri

| Zorluk | Yaklaşım |
|--------|----------|
| Ham HTTP ayrıştırma ve hata durumları | Sınırlı ve tutarlı endpoint seti; erken doğrulama |
| FTP sunucu uyumluluğu (silme, yol) | Soft-delete ve metadata dosyası; sunucuya göre esnek komut sırası |
| Oturum güvenliği | Çerez tabanlı oturum; üretim için HTTPS önerisi dokümante |

---

## 7. GitHub ve Teslim

- **GitHub deposu (tam URL):** **[https://github.com/kullanici/repo]**  
  *(Grup sorumlusu hocaya erişim için repo adresini LMS ile birlikte iletmelidir.)*

**LMS teslimi (en geç 10 Mayıs 2026, saat 24:00):**

1. Bu proje tanımlama dokümanı (PDF, **≤8 sayfa**).
2. Proje dokümantasyonu ve kaynak kod (GitHub bağlantısı `docs/Proje_Dokumantasyonu.md` ve README içinde).
3. Sunum (**≤10 slayt**); taslak: `docs/Sunum_Taslagi.md`.

---

*Bu doküman BIL314 proje tanımlama gereksinimlerine uygun olarak hazırlanmıştır.*
