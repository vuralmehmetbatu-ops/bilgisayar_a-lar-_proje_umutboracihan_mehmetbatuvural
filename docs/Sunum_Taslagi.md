# BIL314 — Proje Sunumu (En fazla 10 slayt)

**Konu:** Web Tabanlı Dosya Paylaşım Uygulaması  
Sunuma aktarırken her slayt = 1 yansı. İsim ve numaraları **[ ]** alanlarından doldurun.

---

## Slayt 1 — Başlık

- **Web Tabanlı Dosya Paylaşım Uygulaması**
- BIL314 — Bilgisayar Ağları
- **[Öğrenci 1 Ad Soyad — No]** | **[Öğrenci 2 Ad Soyad — No]**
- Dr. Cemal GEMCİ | **[Tarih]**

---

## Slayt 2 — Konu ve amaç

- Tarayıcı üzerinden dosya **yükleme, listeleme, indirme, silme**
- **Kayıt / giriş / çıkış** ve rol ile **yetkilendirme** (`user`, `admin`)
- Sunucu: **C++17**, **POSIX socket**, gömülü **HTTP**
- İstenirse **FTP** ile ortak dosya havuzu (farklı ağlarda aynı içerik)

---

## Slayt 3 — Hoca isterleri ile uyum

- Menülü **kullanıcı tanımlama ve yetkilendirme**
- Proje dili: **C/C++** (sunucu tamamen C++)
- **Online:** `http://IP:port` ile erişilebilir servis
- Kaynak kod: **GitHub** (LMS ile link teslimi)

---

## Slayt 4 — Mimari (diyagram)

```
Tarayıcı  --HTTP-->  fileshare_web_server (web_server.cpp)
                              |
                              v
                     FileCatalog (file_catalog.hpp)
                      /                    \
               Yerel web_data/          FTP (libcurl)
               storage + metadata       ortak havuz
```

- Kullanıcı hesapları: **`web_data/users.db`** (FTP kullanılsa bile lokal)

---

## Slayt 5 — Ağ ve protokoller

| Katman | Projede |
|--------|---------|
| Uygulama | HTTP (GET/POST/DELETE), çerez ile oturum |
| Taşıma | TCP (HTTP), FTP veri kanalı |
| Sunucu | `bind` / `listen` / `accept`, istemci işleme |

**Not:** Üretimde **HTTPS** için reverse proxy önerilir.

---

## Slayt 6 — API (özet)

| Metot | Uç | İş |
|--------|-----|-----|
| POST | `/api/register`, `/api/login`, `/api/logout` | Hesap / oturum |
| GET | `/api/files` | Liste |
| POST | `/api/upload?name=` | Yükle |
| GET | `/api/download?name=` | İndir |
| DELETE | `/api/files?name=` | Sil |

---

## Slayt 7 — Çalıştırma ve FTP

**Derleme:** `cmake -S . -B build && cmake --build build`  
**Çalıştırma:** `./build/fileshare_web_server 8080 web_data`

**FTP örneği:**
```bash
export FILESHARE_FTP_URL="ftp://HOST/YOL"
export FILESHARE_FTP_USER="..."
export FILESHARE_FTP_PASS="..."
./startup.sh --build -p 8080
```

---

## Slayt 8 — Demo senaryosu

1. Tarayıcıdan **`http://SUNUCU:8080`**
2. Giriş veya kayıt → dosya yükle → listede gör
3. (İsteğe bağlı) İkinci cihazdan aynı FTP ile **aynı dosya** görünsün
4. İndirme / silme (rol kurallarına göre)

---

## Slayt 9 — Zorluklar ve kazanımlar

**Zorluklar:** HTTP ayrıştırma, FTP uyumluluğu, oturum modeli  
**Çözüm:** Modüler yapı, `FileCatalog` soyutlaması, metadata ile FTP soft-delete

**Kazanım:** Soket + HTTP + isteğe bağlı FTP; grup çalışması ve dokümantasyon

---

## Slayt 10 — Sonuç ve teslim

- Çalışan web tabanlı dosya paylaşım servisi; minimum isterler karşılandı
- **GitHub:** **[tam URL’yi yazın]**
- **LMS:** tanımlama (≤8 sayfalık PDF), dokümantasyon + link, sunum (≤10 slayt) — **10 Mayıs 2026, 24:00**

**Teşekkürler — Sorular?**

---

*Toplam: 10 slayt.*
