# PROJE DOKUMANTASYONU

## 1. Genel Bakis

Bu uygulama C++ ile yazilmis, TCP soketleri kullanan bir dosya paylasim sistemidir. Sistem iki bileşenden olusur:

- Sunucu: Kullanici/rol yonetimi ve dosya islemleri
- Istemci: Komut satiri uzerinden sunucu ile etkilesim

## 2. Komut Protokolu

Komutlar satir tabanlidir.

- `REGISTER <kullanici> <sifre> <role:user|admin>`
- `LOGIN <kullanici> <sifre>`
- `LIST`
- `UPLOAD <dosya_adi> <boyut>` + ham byte akisi
- `DOWNLOAD <dosya_adi>` -> `OK <boyut>` + ham byte akisi
- `DELETE <dosya_adi>`
- `LOGOUT`
- `QUIT`

## 3. Yetkilendirme Kurallari

- Kimligi dogrulanmamis kullanici dosya komutlarini calistiramaz.
- `user` yalnizca kendi yukledigi dosyayi silebilir.
- `admin` tum dosyalari silebilir.

## 4. Veri Saklama

- `data/users.db`: kullanici kayitlari (username:passwordHash:role)
- `data/files.db`: dosya metaverisi (filename:owner:size)
- `data/storage/`: fiziksel dosyalar

## 5. Derleme ve Calistirma

```bash
cmake -S . -B build
cmake --build build
./build/fileshare_server 9090 data
./build/fileshare_client 127.0.0.1 9090
```

## 6. Ornek Test Senaryolari

1. Kayit ve giris
2. Kullanici rolunde dosya yukleme/indirme
3. Yetkisiz silme denemesi
4. Admin ile silme

## 7. Github Linki

- [buraya github linki eklenecek]
