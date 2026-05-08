# BIL314 — Proje Dokümantasyonu (Teknik)

**Web Tabanlı Dosya Paylaşım Uygulaması**

---

## 1. GitHub Kaynak Kodu

| Alan | Değer |
|------|--------|
| **Depo adresi** | **[https://github.com/KULLANICI/REPO_ADI]** |
| **Dal** | `main` (veya kullandığınız ana dal) |
| **Derleme** | CMake, C++17 |
| **Bağımlılık** | libcurl (FTP modu için) |

Hoca veya asistanın erişebildiğinden emin olun (public repo veya davet).

---

## 2. Sistem Mimarisi

```
[ Tarayıcı ] --HTTP--> [ fileshare_web_server : web_server.cpp ]
                              |
                              v
                       [ FileCatalog : file_catalog.hpp ]
                         /                    \
            web_data/storage + files.db    FTP (libcurl)
            web_data/users.db (her zaman)
```

- **İstemci:** HTML/CSS/JavaScript (`static/`). Sunucu statik dosyaları ve `/api/*` uçlarını sunar.
- **Sunucu:** POSIX soketleri üzerinden HTTP; oturum için çerez tabanlı kimlik doğrulama.
- **Depolama:** `FileCatalog` yerel dizin ve düz metin metadata **veya** `FILESHARE_FTP_URL` tanımlıysa FTP üzerinden dosya gövdesi.

---

## 3. Özellikler (Minimum İsterlerle Eşleşme)

| Gereksinim | Karşılık |
|------------|----------|
| Kullanıcı tanımlama ve yetkilendirme menüsü | Kayıt / giriş / çıkış; roller `user`, `admin` |
| C/C++ ile geliştirme | Sunucu C++17 (`src/web_server.cpp`, `include/file_catalog.hpp`) |
| Online ortamda çalışma | `http://SUNUCU_IP:PORT` ile erişim |

---

## 4. HTTP API Özeti

Tüm yol, HTTP metodu, `name` / `token` sorgu anahtarları ve sunucu dinleme varsayılanları kaynak kodda `include/transfer_protocol.hpp` içinde toplanmıştır.


| Metot | Yol | Açıklama |
|--------|-----|----------|
| POST | `/api/register` | Yeni kullanıcı |
| POST | `/api/login` | Oturum aç |
| POST | `/api/logout` | Oturum kapat |
| GET | `/api/files` | Dosya listesi (JSON) |
| POST | `/api/upload?name=dosya` | Dosya yükleme (gövde: ham içerik) |
| GET | `/api/download?name=dosya` | Dosya indirme |
| DELETE | `/api/files?name=dosya` | Silme (kurallar rol ve depolama moduna bağlı) |

Statik içerik: `/`, `styles.css`, `app.js` vb.

---

## 5. Dosya ve Veri Yolları

| Yol | İçerik |
|-----|--------|
| `web_data/users.db` | Kullanıcı kayıtları (şifre hash vb.) |
| `web_data/files.db` | Yerel modda dosya metadata |
| `web_data/storage/` | Yerel modda fiziksel dosyalar |
| FTP modu | `FILESHARE_FTP_URL` altındaki uzak dizin; ek olarak FTP üzerinde `.fileshare_meta.db` metadata |

---

## 6. Ortam Değişkenleri (FTP Modu)

```bash
export FILESHARE_FTP_URL="ftp://HOST/YOL"
export FILESHARE_FTP_USER="kullanici"
export FILESHARE_FTP_PASS="sifre"
```

Kullanıcı verisi yine `web_data/users.db` içinde kalır.

---

## 7. Derleme ve Çalıştırma

```bash
cmake -S . -B build
cmake --build build
./build/fileshare_web_server 8080 web_data
```

Alternatif: `./startup.sh -p 8080 -d ./web_data`

Tarayıcı: `http://localhost:8080` veya sunucunun IP’si.

Üretim ve ters proxy notları: `DEPLOYMENT.md`.

---

## 8. Güvenlik Notları (Kısa)

- Varsayılan demo hesapları üretimde değiştirilmelidir.
- Şifrelerin iletimi düz HTTP ile korunmaz; gerçek ortamda TLS (HTTPS) ve reverse proxy önerilir.
- FTP kimlik bilgileri ortam değişkeninde tutulur; paylaşımda dikkat edilmelidir.

---

## 9. Loglama (İsteğe Bağlı İzleme)

- `[WEB]`: HTTP katmanında özet akış (ör. yükleme isteği → `FileCatalog::saveFile`).
- `[CATALOG]`: Yerel tam yol veya FTP `curl` ile gönderilen/alınan URL özetleri.

---

## 10. Referans Dosyalar

| Dosya | Amaç |
|-------|------|
| `README.md` | Hızlı başlangıç |
| `DEPLOYMENT.md` | Systemd, Docker, nginx |
| `docs/Proje_Tanimlama_Dokumani.md` | Tanımlama (≤8 sayfa) |
| `docs/Sunum_Taslagi.md` | Sunum (≤10 slayt) |

---

*Son güncelleme: teslim öncesi GitHub URL’sini tablonun ilk satırına yazmayı unutmayın.*
