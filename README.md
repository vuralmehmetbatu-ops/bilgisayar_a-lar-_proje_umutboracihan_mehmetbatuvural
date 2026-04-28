# BIL314 - C++ Dosya Paylasim Uygulamasi

Bu proje, Bilgisayar Aglari dersi icin soket programlama ile gelistirilmis istemci/sunucu tabanli dosya paylasim uygulamasidir.

## Ozellikler

- TCP tabanli online calisma
- Kullanici kaydi ve giris: `REGISTER`, `LOGIN`
- Yetkilendirme:
  - `user`: kendi yukledigi dosyalari silebilir
  - `admin`: tum dosyalari silebilir
- Dosya islemleri: `LIST`, `UPLOAD`, `DOWNLOAD`, `DELETE
- C++17 ve POSIX socket API ile gelistirme

## Proje Yapisi

- `src/server.cpp`: Sunucu kodu
- `src/client.cpp`: Istemci kodu
- `include/net_utils.hpp`: Ortak ag yardimcilari
- `docs/Proje_Tanimlama_Dokumani.md`: 8 sayfayi asmayan rapor iskeleti
- `docs/Proje_Dokumantasyonu.md`: Teknik dokumantasyon
- `docs/Sunum_Taslagi.md`: 10 yansilik sunum taslagi

## Derleme

```bash
cmake -S . -B build
cmake --build build
```

Olusan calistirilabilir dosyalar:

- `build/fileshare_server`
- `build/fileshare_client`
- `build/fileshare_menu_client` (menulu interaktif arayuz)
- `build/fileshare_web_server` (browser tabanli web arayuz)

## Calistirma

1. Sunucuyu baslatin:

```bash
./build/fileshare_server 9090 data
```

2. Ayrica bir terminalde istemciyi baslatin:

```bash
./build/fileshare_client 127.0.0.1 9090
```

3. Komut yazmadan menulu istemci kullanmak isterseniz:

```bash
./build/fileshare_menu_client 127.0.0.1 9090
```

Bu istemcide yon tuslari veya `j/k` ile menu secilir, `Enter` ile calistirilir.

4. Browser tabanli kullanim (onerilen demo):

```bash
./build/fileshare_web_server 8080 web_data
```

Sonra ayni cihazdan veya ayni agdaki diger cihazdan browser ile acin:

```text
http://SUNUCU_IP:8080
```

Web arayuzde login, listeleme, upload, download, delete islemleri bulunur.

## 2 Cihazda Online Calisma

### Ayni Agda (LAN)

1. Sunucu cihazinda yerel IP'yi ogrenin (ornek: `192.168.1.50`).
2. Sunucuyu baslatin (TCP istemci sunucusu):

```bash
./build/fileshare_server 9090 data
```

veya web sunucusu ile:

```bash
./build/fileshare_web_server 8080 web_data
```

3. Istemci cihazinda baglanin:

```bash
./build/fileshare_client 192.168.1.50 9090
```

veya menulu istemci:

```bash
./build/fileshare_menu_client 192.168.1.50 9090
```

veya browser ile:

```text
http://192.168.1.50:8080
```

### Farkli Aglarda (Internet)

1. Sunucu cihazinda router uzerinden `9090/TCP` port yonlendirme yapin.
2. Sunucu cihazinin firewall ayarlarinda `9090/TCP` icin izin verin.
3. Sunucuyu baslatin:

```bash
./build/fileshare_server 9090 data
```

4. Istemci tarafinda sunucunun public IP'si ile baglanin:

```bash
./build/fileshare_client <PUBLIC_IP> 9090
```

Not: CGNAT olan internet baglantilarinda dogrudan port acma calismayabilir. Bu durumda VPS uzerinde sunucu calistirma veya tunnel/VPN (Tailscale, ZeroTier) kullanimi gerekir.

## Ornek Komut Akişi

Istemci tarafinda:

```text
REGISTER ogrenci1 sifre123 user
LOGIN ogrenci1 sifre123
LIST
UPLOAD ornek.txt
DOWNLOAD ornek.txt indirilen.txt
DELETE ornek.txt
LOGOUT
QUIT
```

## Varsayilan Hesaplar

Sunucu ilk acilista otomatik olusturur:

- admin / admin123 (admin)
- demo / demo123 (user)

## Github ve Teslim

- Kaynak kodu Github reposuna yuklenebilir.
- LMS tesliminde:
  - Proje tanimlama dokumani
  - Proje dokumantasyonu (Github linki ile)
  - En fazla 10 yansilik sunum

## Not

Bu calisma egitsel amacli tasarlanmistir. Uretim ortami icin sifreleme, guvenli parola saklama (salt+adaptive hash), dosya adi dogrulama ve TLS gibi ek guvenlik katmanlari gereklidir.
