# PROJE TANIMLAMA DOKUMANI (Maks. 8 Sayfa)

## 1. Proje Kimlik Bilgileri

- Proje adi: C++ Soket Tabanli Dosya Paylasim Uygulamasi
- Ders: BIL314 Bilgisayar Aglari
- Donem: 2025-2026 Bahar

## 2. Proje Ekibi

- Ogrenci 1: Ad Soyad - Ogrenci No
- Ogrenci 2: Ad Soyad - Ogrenci No

## 3. Proje Konusu

Bu proje, internet/yerel ag uzerinde calisabilen istemci-sunucu mimarisinde bir dosya paylasim sisteminin C++ ile gelistirilmesini amaclar. Sistem; kullanici kaydi, giris, yetkilendirme, dosya yukleme/indirme/silme ozelliklerini icerir.

## 4. Proje Hedefleri

- Online ortamda (TCP/IP) calisan bir servis gelistirmek
- C/C++ ile socket programlama becerisi kazanmak
- Kimlik dogrulama ve yetkilendirme mekanizmasi eklemek
- Dosya transfer protokolu tasarlamak ve uygulamak
- Hata yonetimi ve temel guvenlik kontrolleri yapmak

## 5. Kullanilan Yontem ve Metodolojiler

### 5.1 Mimari Yaklasim

- Istemci-sunucu mimarisi
- TCP tabanli baglanti
- Metin tabanli komut protokolu (`REGISTER`, `LOGIN`, `LIST`, `UPLOAD`, `DOWNLOAD`, `DELETE`)

### 5.2 Gelistirme Metodolojisi

- Artimsal gelistirme (MVP -> yetki -> dosya transferi -> test)
- Moduler kod yapisi (ag yardimcilari, istemci, sunucu)
- Git/Github ile surum kontrolu

### 5.3 Test Yaklasimi

- Pozitif senaryolar: basarili kayit/giris/yukleme/indirme
- Negatif senaryolar: yanlis sifre, yetkisiz silme, bulunamayan dosya
- Eszamanli baglanti: birden fazla istemci baglantisi

## 6. Sonuclar, Yorumlar ve Kazanimlar

### 6.1 Proje Sonucu

Uygulama, hedeflenen temel fonksiyonlari saglayan calisir bir dosya paylasim sistemi olarak tamamlanmistir.

### 6.2 Neler Ogrenildi?

- TCP soket yasam dongusu (socket-bind-listen-accept-connect)
- Uygulama seviyesi protokol tasarimi
- Kimlik dogrulama ve rol bazli yetkilendirme
- Dosya I/O ve ag uzerinden byte aktarimi

### 6.3 Kaynaklar

- Ders notlari
- Beej's Guide to Network Programming
- C++ standard kutuphane dokumantasyonu
- Github reposu

### 6.4 Zorluklar ve Cozumler

- Zorluk: Mesaj sinirlari ve parcali iletim
  - Cozum: Satir tabanli komutlar + dosya boyutu bilgisi ile kontrollu okuma/yazma
- Zorluk: Yetki kontrolu
  - Cozum: Kullanici rolu ve dosya sahibi alanlarina gore kontrol
- Zorluk: Eszamanli istemciler
  - Cozum: Her istemci icin ayri thread

## 7. Gelistirme Ortami

- Dil: C++17
- Derleme: CMake
- Isletim Sistemi: macOS/Linux
- Surum kontrol: Git + Github

## 8. Gelecek Iyilestirmeler

- TLS destegi
- Guvenli parola hash algoritmasi
- Daha gelismis dosya yetkilendirme modeli
- Web tabanli istemci arayuzu

## 9. Ekler

- Github repo baglantisi: [buraya eklenecek]
- Ekran goruntuleri: [buraya eklenecek]
