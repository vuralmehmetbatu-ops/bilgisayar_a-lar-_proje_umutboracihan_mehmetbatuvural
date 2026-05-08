# BIL314 - Web Tabanli Dosya Paylasim Uygulamasi

Bu repo yalnizca web arayuzlu dosya paylasim sunucusunu icerir. Eski TCP komut satiri istemci/sunucu kodlari kaldirilmistir.

## Ders teslimi (BIL314 — Dr. Cemal GEMCI)

**Son tarih:** en gec **10 Mayis 2026, saat 24:00** (LMS).

| Dokuman | Dosya |
|---------|--------|
| Proje tanimlama (PDF, max 8 sayfa; Markdown kaynak) | [docs/Proje_Tanimlama_Dokumani.md](docs/Proje_Tanimlama_Dokumani.md) |
| Teknik dokumantasyon + **GitHub linki** | [docs/Proje_Dokumantasyonu.md](docs/Proje_Dokumantasyonu.md) |
| Sunum (max 10 yansı; Markdown taslak) | [docs/Sunum_Taslagi.md](docs/Sunum_Taslagi.md) |
| Teslim kontrol listesi | [docs/LMS_Teslim_Kontrol_Listesi.md](docs/LMS_Teslim_Kontrol_Listesi.md) |
**GitHub deposu (buraya tam URL yazin):** `https://github.com/KULLANICI/REPO`

Grup sorumlusu (Excelde ilk isim) LMSye tum paketi yukler; Markdown dosyalarini Word/PowerPointe aktarip PDF/PPTX olarak teslim edebilirsiniz.

## Ozellikler

- Web arayuz uzerinden kayit, giris, cikis
- Rol tabanli yetki (`user`, `admin`)
- Dosya yukleme, listeleme, indirme, silme
- Tek binary: `fileshare_web_server`
- C++17 ve POSIX socket API

## Proje Yapisi

- `src/web_server.cpp`: HTTP sunucu + API endpoint'leri
- `include/file_catalog.hpp`: Dosya transferi ve FTP/lokal depolama katmani
- `include/transfer_protocol.hpp`: Dosya API (liste/yukle/indir/sil), sorgu anahtarlari, sunucu dinleme (port/varsayilan dizin/bind/backlog), FTP ortam sabitleri — tek referans
- `static/index.html`: Arayuzun HTML iskeleti
- `static/styles.css`: Arayuz stilleri
- `static/app.js`: Arayuzun istemci tarafi JS kodu
- `web_data/`: kullanici, metadata ve dosya depolama dizini
- `startup.sh`: hizli calistirma script'i
- `DEPLOYMENT.md`: uretim ortami dagitim notlari
- `docs/`: ders dokumantasyon dosyalari

## Derleme

```bash
cmake -S . -B build
cmake --build build
```

Olusan calistirilabilir dosya:

- `build/fileshare_web_server`

## Calistirma

### Dogrudan

```bash
./build/fileshare_web_server 8080 web_data
```

### Script ile

```bash
./startup.sh -p 8080 -d ./web_data
```

### Ortak FTP depolama ile calistirma

Farkli aglardaki cihazlarin ayni dosya havuzunu kullanmasi icin FTP backend aktif edilebilir.

```bash
export FILESHARE_FTP_URL="ftp://94.73.170.128/proje_share_files"
export FILESHARE_FTP_USER="test2"
export FILESHARE_FTP_PASS="SIFRENIZ"
./startup.sh --build -p 8080
```

Bu modda uygulama dosyalari FTP uzerinden okur/yazar. Kullanici hesabı bilgileri yine lokal `web_data/users.db` dosyasında tutulur.

### FileZilla ile komple proje yukleme (onerilen)

Projeyi butun klasor yapisiyla sunucuya attiysan, sunucuda proje klasorune girip tek komut calistirman yeterli:

```bash
chmod +x startup.sh
./startup.sh --build -p 8080
```

`startup.sh`, komutu hangi dizinden calistirirsan calistir proje klasorunu otomatik bulur ve binary'yi dogru yerde derleyip baslatir.

Tarayicidan acin:

```text
http://localhost:8080
```

## Iki cihazda ayni anda kullanim (farkli aglarda)

### 1. Cihaz

```bash
export FILESHARE_FTP_URL="ftp://94.73.170.128/proje_share_files"
export FILESHARE_FTP_USER="test2"
export FILESHARE_FTP_PASS="SIFRENIZ"
./startup.sh --build -p 8080
```

Tarayicida ac:

```text
http://CIHAZ1_IP:8080
```

### 2. Cihaz

Ayni adimlari ikinci cihazda da uygula:

```bash
export FILESHARE_FTP_URL="ftp://94.73.170.128/proje_share_files"
export FILESHARE_FTP_USER="test2"
export FILESHARE_FTP_PASS="SIFRENIZ"
./startup.sh --build -p 8080
```

Tarayicida ac:

```text
http://CIHAZ2_IP:8080
```

Iki cihaz da ayni FTP klasorunu kullandigi icin yuklenen dosyalar her iki tarafta da gorunur.

## Varsayilan Hesaplar

Sunucu ilk acilista otomatik olusturur:

- `admin / admin123` (admin)
- `demo / demo123` (user)

## Uretim Dagitimi

Systemd, Docker, reverse proxy ve guvenlik notlari icin:

- [DEPLOYMENT.md](DEPLOYMENT.md)
