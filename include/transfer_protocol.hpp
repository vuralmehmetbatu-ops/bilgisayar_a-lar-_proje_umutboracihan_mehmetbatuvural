#pragma once

#include <string_view>

// =============================================================================
// Dosya islemleri + sunucu dinleme: tek sabit kaynagi (uygulama protokolu ozeti).
//
// SUNUCU (TCP):
//   bind(INADDR_ANY = tum arabirimler), dinlenen port argv[1] veya kDefaultPort,
//   listen(kListenBacklog), accept -> her istemci ayri thread.
//
// DOSYA HTTP API:
//   LISTE   GET    /api/files              -> catalog.list()
//   YUKLE   POST   /api/upload?name=       govde = ham bayt -> saveFile
//   INDIR   GET    /api/download?name=     &token= (tarayici) -> loadFile
//   SIL     DELETE /api/files?name=         -> removeFile
//
// UZAK DEPOLAMA (FTP, istege bagli):
//   Ortam: ftp_env::*  |  kUrlSchemePrefix ile mod acilir  |  kMetaDbRemoteFilename
// =============================================================================

namespace transfer_protocol {

// ----------------------------------------------------------------------------- Sunucu soketi
namespace server
{
    /** main(argc): argv[1] yoksa kullanilan TCP port. */
    inline constexpr int kDefaultPort = 8080;

    /** main(argc): argv[2] yoksa veri dizini (users.db, storage, files.db). */
    inline constexpr const char kDefaultDataDir[] = "web_data";

    /** bind() adresi metin olarak (INADDR_ANY ile uyumlu tum IPv4 arabirimleri). */
    inline constexpr const char kBindAllIpv4[] = "0.0.0.0";

    /** listen() bekleyen baglanti kuyrugu. */
    inline constexpr int kListenBacklog = 64;

    /** Statik dosya URL oneki (GET /static/...). */
    inline constexpr std::string_view kStaticPathPrefix = "/static/";
}

// ----------------------------------------------------------------------------- Ortak sorgu parametreleri
namespace query
{
    /** Dosya adi: upload, download, delete ortak anahtar. */
    inline constexpr std::string_view kName = "name";

    /** Indirme: oturum yerine URL ile tasinan token (tarayici window.open). */
    inline constexpr std::string_view kToken = "token";
}

// ----------------------------------------------------------------------------- GET /api/files — liste
namespace http_file_list
{
    inline constexpr std::string_view kMethod = "GET";
    inline constexpr std::string_view kPath = "/api/files";
}

// ----------------------------------------------------------------------------- DELETE /api/files?name= — silme
namespace http_file_delete
{
    inline constexpr std::string_view kMethod = "DELETE";
    /** Path, liste ile ayni; metot DELETE ile ayirt edilir. */
    inline constexpr std::string_view kPath = "/api/files";
}

// ----------------------------------------------------------------------------- POST /api/upload?name= — yukleme (gonderme)
namespace http_upload
{
    inline constexpr std::string_view kMethod = "POST";
    inline constexpr std::string_view kPath = "/api/upload";
}

// ----------------------------------------------------------------------------- GET /api/download?name=&token= — indirme
namespace http_download
{
    inline constexpr std::string_view kMethod = "GET";
    inline constexpr std::string_view kPath = "/api/download";
}

// ----------------------------------------------------------------------------- FTP ortam degiskenleri (FileCatalog)
namespace ftp_env
{
    inline constexpr const char kUrl[] = "FILESHARE_FTP_URL";
    inline constexpr const char kUser[] = "FILESHARE_FTP_USER";
    inline constexpr const char kPass[] = "FILESHARE_FTP_PASS";
}

namespace ftp
{
    inline constexpr std::string_view kUrlSchemePrefix = "ftp://";

    /** Uzak FTP metadata dosyasi (yukleme/silme sonrasi senkron). */
    inline constexpr const char kMetaDbRemoteFilename[] = ".fileshare_meta.db";
}

} // namespace transfer_protocol
