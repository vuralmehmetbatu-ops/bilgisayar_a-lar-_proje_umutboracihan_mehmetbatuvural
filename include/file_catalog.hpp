#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <curl/curl.h>

#include "transfer_protocol.hpp"

namespace fs = std::filesystem;

struct FileMeta
{
    std::string owner;
    uint64_t size = 0;
};

struct SessionInfo
{
    std::string username;
    std::string role;
};

// Dosyalari lokal diskte veya FTP backend'de yoneten katman.
class FileCatalog
{
public:
    // Ortam degiskenlerine gore lokal/FTP depolama modunu secerek baslatir.
    FileCatalog(const fs::path &storageDir, const fs::path &dbPath)
        : storageDir_(storageDir), dbPath_(dbPath)
    {
        const char *ftpEnv = std::getenv(transfer_protocol::ftp_env::kUrl);
        if (ftpEnv &&
            std::string(ftpEnv).rfind(std::string(transfer_protocol::ftp::kUrlSchemePrefix), 0) == 0)
        {
            ftpMode_ = true;
            ftpBaseUrl_ = trimTrailingSlash(ftpEnv);
            const char *userEnv = std::getenv(transfer_protocol::ftp_env::kUser);
            const char *passEnv = std::getenv(transfer_protocol::ftp_env::kPass);
            if (userEnv)
            {
                ftpUser_ = userEnv;
            }
            if (passEnv)
            {
                ftpPass_ = passEnv;
            }
            catalogLog("depolama_modu=FTP taban_url=" + ftpBaseUrl_ +
                       " kullanici=" + (ftpUser_.empty() ? std::string("(anon)") : ftpUser_));
            ftpLoadMetadata();
            return;
        }

        fs::create_directories(storageDir_);
        catalogLog("depolama_modu=LOKAL storage_dir=" + fs::absolute(storageDir_).string() +
                   " metadata_db=" + fs::absolute(dbPath_).string());
        load();
    }

    // UI'de gosterilecek dosya listesini owner/size bilgisiyle dondurur.
    std::vector<std::pair<std::string, FileMeta>> list()
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (ftpMode_)
        {
            ftpLoadMetadata();
            std::vector<std::pair<std::string, FileMeta>> out;
            std::string namesText;
            if (!ftpListFiles(namesText))
            {
                return out;
            }
            std::istringstream iss(namesText);
            std::string name;
            while (std::getline(iss, name))
            {
                name = trimAscii(name);
                if (name.empty() || !safeFilename(name))
                {
                    continue;
                }
                if (name == transfer_protocol::ftp::kMetaDbRemoteFilename)
                {
                    continue;
                }
                auto it = ftpMeta_.find(name);
                if (it != ftpMeta_.end())
                {
                    if (it->second.owner == kDeletedMarkerOwner)
                    {
                        continue;
                    }
                    out.push_back({name, it->second});
                    continue;
                }
                uint64_t size = ftpFileSize(name);
                out.push_back({name, FileMeta{"unknown", size}});
            }
            return out;
        }

        std::vector<std::pair<std::string, FileMeta>> out;
        out.reserve(files_.size());
        for (const auto &item : files_)
        {
            out.push_back(item);
        }
        return out;
    }

    // Yuklenen dosyayi secili backend'e (lokal veya FTP) kaydeder.
    bool saveFile(const std::string &filename, const std::vector<char> &bytes, const std::string &owner)
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!safeFilename(filename))
        {
            return false;
        }

        if (ftpMode_)
        {
            catalogLog("saveFile: kaynak=HTTP_istegi(bellek) rota=FileCatalog::saveFile -> "
                       "ftpUploadFile(cURL CURLOPT_UPLOAD) hedef=FTP taban+dosya owner=" +
                       owner + " ad=" + filename + " boyut=" + std::to_string(bytes.size()));
            if (!ftpUploadFile(filename, bytes))
            {
                catalogLog("saveFile: FTP yukleme BASARISIZ ad=" + filename);
                return false;
            }
            ftpMeta_[filename] = FileMeta{owner, static_cast<uint64_t>(bytes.size())};
            if (!ftpPersistMetadata())
            {
                catalogLog("saveFile: FTP metadata yazimi BASARISIZ (.fileshare_meta.db)");
                return false;
            }
            catalogLog("saveFile: tamamlandi rota=... -> ftpUploadFile -> FTP + "
                       "ftpPersistMetadata(.fileshare_meta.db) ad=" + filename);
            return true;
        }

        fs::path target = storageDir_ / filename;
        const std::string absTarget = fs::absolute(target).string();
        catalogLog("saveFile: kaynak=HTTP_istegi(bellek) rota=FileCatalog::saveFile -> "
                   "ofstream hedef=lokal_disk path=" + absTarget + " owner=" + owner +
                   " boyut=" + std::to_string(bytes.size()));
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            catalogLog("saveFile: lokal yazma BASARISIZ path=" + absTarget);
            return false;
        }
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();

        files_[filename] = FileMeta{owner, static_cast<uint64_t>(bytes.size())};
        persist();
        catalogLog("saveFile: tamamlandi rota=... -> disk + persist(metadata) path=" + absTarget);
        return true;
    }

    // Dosyayi backend'den okuyup indirme cevabina hazirlar.
    bool loadFile(const std::string &filename, std::vector<char> &bytes)
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!safeFilename(filename))
        {
            return false;
        }

        if (ftpMode_)
        {
            catalogLog("loadFile: kaynak=FTP rota=ftpDownloadFile(cURL GET) -> bellek(HTTP_yaniti) ad=" +
                       filename);
            const bool ok = ftpDownloadFile(filename, bytes);
            if (!ok)
            {
                catalogLog("loadFile: FTP indirme BASARISIZ ad=" + filename);
            }
            else
            {
                catalogLog("loadFile: tamamlandi FTP -> bellek byte=" + std::to_string(bytes.size()) +
                           " ad=" + filename);
            }
            return ok;
        }

        fs::path target = storageDir_ / filename;
        if (!fs::exists(target))
        {
            catalogLog("loadFile: dosya yok path=" + fs::absolute(target).string());
            return false;
        }

        std::ifstream in(target, std::ios::binary);
        if (!in)
        {
            return false;
        }

        in.seekg(0, std::ios::end);
        std::streamsize size = in.tellg();
        in.seekg(0, std::ios::beg);

        if (size < 0)
        {
            return false;
        }

        bytes.resize(static_cast<size_t>(size));
        if (size > 0)
        {
            in.read(bytes.data(), size);
        }
        catalogLog("loadFile: kaynak=lokal_disk path=" + fs::absolute(target).string() +
                   " rota=ifstream -> bellek(HTTP_yaniti) byte=" + std::to_string(bytes.size()) +
                   " ad=" + filename);
        return true;
    }

    // Yetki kontrolu yaparak dosyayi siler ve metadata'yi gunceller.
    bool removeFile(const std::string &filename, const SessionInfo &session)
    {
        (void)session;
        std::lock_guard<std::mutex> lock(mu_);
        if (!safeFilename(filename))
        {
            lastError_ = "gecersiz dosya adi";
            return false;
        }

        if (ftpMode_)
        {
            catalogLog("removeFile: mod=FTP rota=ftpLoadMetadata -> ftpMeta silinmis_isaretle -> "
                       "ftpPersistMetadata; FTP_uzerindeki_dosya_fiziksel_silinmez ad=" + filename);
            ftpLoadMetadata();
            // Soft-delete: FTP'de fiziksel dosyayi tutup yalnizca arayuzden gizliyoruz.
            ftpMeta_[filename] = FileMeta{kDeletedMarkerOwner, 0};
            if (!ftpPersistMetadata())
            {
                if (lastError_.empty())
                {
                    lastError_ = "FTP metadata guncellenemedi";
                }
                catalogLog("removeFile: FTP metadata BASARISIZ ad=" + filename);
                return false;
            }
            lastError_.clear();
            catalogLog("removeFile: tamamlandi (FTP soft-delete) ad=" + filename);
            return true;
        }

        auto it = files_.find(filename);
        if (it == files_.end())
        {
            lastError_ = "dosya bulunamadi";
            catalogLog("removeFile: dosya listesinde yok ad=" + filename);
            return false;
        }

        fs::path target = storageDir_ / filename;
        const std::string absTarget = fs::absolute(target).string();
        catalogLog("removeFile: mod=LOKAL rota=fs::remove + persist path=" + absTarget);
        if (fs::exists(target))
        {
            fs::remove(target);
        }
        files_.erase(it);
        persist();
        lastError_.clear();
        catalogLog("removeFile: tamamlandi path=" + absTarget);
        return true;
    }

    // Son basarisiz islemdeki hata metnini dondurur.
    std::string lastError()
    {
        std::lock_guard<std::mutex> lock(mu_);
        return lastError_;
    }

private:
    // libcurl upload callback'i icin kullanilan okuma durumu.
    struct UploadCtx
    {
        const std::vector<char> *bytes = nullptr;
        size_t offset = 0;
    };

    // FTP LIST cevabini std::string'e yazan callback.
    static size_t writeToString(void *ptr, size_t size, size_t nmemb, void *userdata)
    {
        size_t total = size * nmemb;
        auto *out = static_cast<std::string *>(userdata);
        out->append(static_cast<const char *>(ptr), total);
        return total;
    }

    // FTP download cevabini bayt vektorune yazan callback.
    static size_t writeToVector(void *ptr, size_t size, size_t nmemb, void *userdata)
    {
        size_t total = size * nmemb;
        auto *out = static_cast<std::vector<char> *>(userdata);
        const char *begin = static_cast<const char *>(ptr);
        out->insert(out->end(), begin, begin + total);
        return total;
    }

    // Sunucudan gelen icerigi bilerek yoksaymak icin kullanilir.
    static size_t discardWrite(void *ptr, size_t size, size_t nmemb, void *userdata)
    {
        (void)ptr;
        (void)userdata;
        return size * nmemb;
    }

    // FTP upload sirasinda vektorden parcali veri veren callback.
    static size_t readFromVector(char *buffer, size_t size, size_t nitems, void *userdata)
    {
        auto *ctx = static_cast<UploadCtx *>(userdata);
        size_t capacity = size * nitems;
        size_t remaining = ctx->bytes->size() - ctx->offset;
        size_t toCopy = std::min(capacity, remaining);
        if (toCopy > 0)
        {
            std::memcpy(buffer, ctx->bytes->data() + ctx->offset, toCopy);
            ctx->offset += toCopy;
        }
        return toCopy;
    }

    // FTP taban URL'sindeki sondaki '/' karakterlerini normalize eder.
    static std::string trimTrailingSlash(std::string s)
    {
        while (!s.empty() && s.back() == '/')
        {
            s.pop_back();
        }
        return s;
    }

    // FTP LIST ciktisindaki satirlari kirpar.
    static std::string trimAscii(const std::string &s)
    {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
        {
            ++start;
        }
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
        {
            --end;
        }
        return s.substr(start, end - start);
    }

    // Path traversal gibi tehlikeli dosya adlarini engeller.
    bool safeFilename(const std::string &filename)
    {
        if (filename.empty())
        {
            return false;
        }
        if (filename.find("..") != std::string::npos)
        {
            return false;
        }
        if (filename.find('/') != std::string::npos || filename.find('\\') != std::string::npos)
        {
            return false;
        }
        return true;
    }

    void catalogLog(const std::string &msg) const
    {
        std::clog << "[CATALOG] " << msg << '\n';
    }

    // FTP isteklerinde kullanici/sifre bilgisini cURL handle'ina uygular.
    void configureFtpAuth(CURL *curl)
    {
        curl_easy_setopt(curl, CURLOPT_USERNAME, ftpUser_.c_str());
        curl_easy_setopt(curl, CURLOPT_PASSWORD, ftpPass_.c_str());
    }

    // Dosya adini URL-safe bicime cevirerek tam FTP dosya adresini uretir.
    std::string ftpFileUrl(CURL *curl, const std::string &filename)
    {
        char *escaped = curl_easy_escape(curl, filename.c_str(), static_cast<int>(filename.size()));
        std::string url = ftpBaseUrl_ + "/" + (escaped ? escaped : filename);
        if (escaped)
        {
            curl_free(escaped);
        }
        return url;
    }

    // ftp://host/path yapisindan komutlarda kullanilacak path bolumunu cikarir.
    std::string ftpCommandPathPrefix() const
    {
        const std::string scheme = "ftp://";
        if (ftpBaseUrl_.rfind(scheme, 0) != 0)
        {
            return "";
        }
        size_t hostStart = scheme.size();
        size_t slashPos = ftpBaseUrl_.find('/', hostStart);
        if (slashPos == std::string::npos)
        {
            return "";
        }
        std::string path = ftpBaseUrl_.substr(slashPos);
        while (path.size() > 1 && path.back() == '/')
        {
            path.pop_back();
        }
        return path;
    }

    // FTP dizinindeki dosya adlarini listeler (yalniz isimler).
    bool ftpListFiles(std::string &out)
    {
        CURL *curl = curl_easy_init();
        if (!curl)
        {
            return false;
        }
        out.clear();
        curl_easy_setopt(curl, CURLOPT_URL, (ftpBaseUrl_ + "/").c_str());
        configureFtpAuth(curl);
        curl_easy_setopt(curl, CURLOPT_DIRLISTONLY, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &FileCatalog::writeToString);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
        CURLcode rc = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        return rc == CURLE_OK;
    }

    // FTP uzerindeki tek bir dosyanin byte boyutunu ogrenir.
    uint64_t ftpFileSize(const std::string &filename)
    {
        CURL *curl = curl_easy_init();
        if (!curl)
        {
            return 0;
        }
        std::string url = ftpFileUrl(curl, filename);
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        configureFtpAuth(curl);
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
        CURLcode rc = curl_easy_perform(curl);
        curl_off_t size = -1;
        if (rc == CURLE_OK)
        {
            curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &size);
        }
        curl_easy_cleanup(curl);
        if (rc != CURLE_OK || size < 0)
        {
            return 0;
        }
        return static_cast<uint64_t>(size);
    }

    // FTP uzerinde dosyanin var olup olmadigini dizin listesinden kontrol eder.
    bool ftpFileExists(const std::string &filename)
    {
        std::string namesText;
        if (!ftpListFiles(namesText))
        {
            return false;
        }
        std::istringstream iss(namesText);
        std::string name;
        while (std::getline(iss, name))
        {
            name = trimAscii(name);
            if (name == filename)
            {
                return true;
            }
        }
        return false;
    }

    // Bellekteki dosya icerigini FTP'ye yukler.
    bool ftpUploadFile(const std::string &filename, const std::vector<char> &bytes,
                       bool traceTransfer = true)
    {
        CURL *curl = curl_easy_init();
        if (!curl)
        {
            if (traceTransfer)
            {
                catalogLog("ftpUploadFile: curl_easy_init BASARISIZ ad=" + filename);
            }
            return false;
        }
        std::string url = ftpFileUrl(curl, filename);
        if (traceTransfer)
        {
            catalogLog("ftpUploadFile: cURL CURLOPT_UPLOAD url=" + url + " byte=" +
                       std::to_string(bytes.size()));
        }
        UploadCtx ctx{&bytes, 0};
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        configureFtpAuth(curl);
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, &FileCatalog::readFromVector);
        curl_easy_setopt(curl, CURLOPT_READDATA, &ctx);
        curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(bytes.size()));
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
        CURLcode rc = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        if (traceTransfer)
        {
            if (rc == CURLE_OK)
            {
                catalogLog("ftpUploadFile: cURL tamam OK ad=" + filename);
            }
            else
            {
                catalogLog(std::string("ftpUploadFile: cURL HATA ad=") + filename + " " +
                           curl_easy_strerror(rc));
            }
        }
        return rc == CURLE_OK;
    }

    // FTP'den dosya indirip byte dizisine alir.
    bool ftpDownloadFile(const std::string &filename, std::vector<char> &bytes,
                         bool traceTransfer = true)
    {
        CURL *curl = curl_easy_init();
        if (!curl)
        {
            if (traceTransfer)
            {
                catalogLog("ftpDownloadFile: curl_easy_init BASARISIZ ad=" + filename);
            }
            return false;
        }
        std::string url = ftpFileUrl(curl, filename);
        if (traceTransfer)
        {
            catalogLog("ftpDownloadFile: cURL GET url=" + url);
        }
        bytes.clear();
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        configureFtpAuth(curl);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &FileCatalog::writeToVector);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &bytes);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
        CURLcode rc = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        if (traceTransfer)
        {
            if (rc == CURLE_OK)
            {
                catalogLog("ftpDownloadFile: cURL tamam OK ad=" + filename + " byte=" +
                           std::to_string(bytes.size()));
            }
            else
            {
                catalogLog(std::string("ftpDownloadFile: cURL HATA ad=") + filename + " " +
                           curl_easy_strerror(rc));
            }
        }
        return rc == CURLE_OK;
    }

    // FTP'de DELE komutu ile dosyayi siler.
    bool ftpDeleteFile(const std::string &filename)
    {
        // Farkli FTP sunuculari DELE komutunu farkli bicimde bekleyebildigi icin
        // birden fazla uyumlu silme stratejisini sirayla deniyoruz.
        auto tryDeleteWithCustomRequest = [&](bool useEscapedUrl) -> bool {
            CURL *curl = curl_easy_init();
            if (!curl)
            {
                return false;
            }
            char errbuf[CURL_ERROR_SIZE] = {0};
            std::string url = useEscapedUrl ? ftpFileUrl(curl, filename) : (ftpBaseUrl_ + "/" + filename);
            curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
            configureFtpAuth(curl);
            curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELE");
            curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &FileCatalog::discardWrite);
            curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
            CURLcode rc = curl_easy_perform(curl);
            long responseCode = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &responseCode);
            curl_easy_cleanup(curl);
            if (rc != CURLE_OK)
            {
                lastError_ = std::string("FTP DELE(custom) hata: ") + curl_easy_strerror(rc) +
                             (errbuf[0] ? std::string(" | ") + errbuf : "");
            }
            else if (responseCode >= 400)
            {
                lastError_ = "FTP DELE(custom) response kodu: " + std::to_string(responseCode);
                return false;
            }
            return true;
        };

        auto tryDeleteWithQuote = [&](const std::string &cmd) -> bool {
            CURL *curl = curl_easy_init();
            if (!curl)
            {
                return false;
            }
            char errbuf[CURL_ERROR_SIZE] = {0};
            struct curl_slist *quote = nullptr;
            quote = curl_slist_append(quote, cmd.c_str());
            curl_easy_setopt(curl, CURLOPT_URL, (ftpBaseUrl_ + "/").c_str());
            configureFtpAuth(curl);
            curl_easy_setopt(curl, CURLOPT_QUOTE, quote);
            curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &FileCatalog::discardWrite);
            curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
            CURLcode rc = curl_easy_perform(curl);
            long responseCode = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &responseCode);
            curl_slist_free_all(quote);
            curl_easy_cleanup(curl);
            if (rc != CURLE_OK)
            {
                lastError_ = std::string("FTP DELE(quote) hata: ") + curl_easy_strerror(rc) +
                             (errbuf[0] ? std::string(" | ") + errbuf : "");
            }
            else if (responseCode >= 400)
            {
                lastError_ = "FTP DELE(quote) response kodu: " + std::to_string(responseCode);
                return false;
            }
            return true;
        };

        auto tryDeleteWithPostQuote = [&](const std::string &cmd) -> bool {
            CURL *curl = curl_easy_init();
            if (!curl)
            {
                return false;
            }
            char errbuf[CURL_ERROR_SIZE] = {0};
            struct curl_slist *quote = nullptr;
            quote = curl_slist_append(quote, cmd.c_str());
            curl_easy_setopt(curl, CURLOPT_URL, (ftpBaseUrl_ + "/").c_str());
            configureFtpAuth(curl);
            curl_easy_setopt(curl, CURLOPT_POSTQUOTE, quote);
            curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &FileCatalog::discardWrite);
            curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);
            curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
            CURLcode rc = curl_easy_perform(curl);
            long responseCode = 0;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &responseCode);
            curl_slist_free_all(quote);
            curl_easy_cleanup(curl);
            if (rc != CURLE_OK)
            {
                lastError_ = std::string("FTP DELE(postquote) hata: ") + curl_easy_strerror(rc) +
                             (errbuf[0] ? std::string(" | ") + errbuf : "");
            }
            else if (responseCode >= 400)
            {
                lastError_ = "FTP DELE(postquote) response kodu: " + std::to_string(responseCode);
                return false;
            }
            return true;
        };

        if (tryDeleteWithCustomRequest(true) && !ftpFileExists(filename))
        {
            return true;
        }
        if (tryDeleteWithCustomRequest(false) && !ftpFileExists(filename))
        {
            return true;
        }
        if (tryDeleteWithQuote("DELE " + filename) && !ftpFileExists(filename))
        {
            return true;
        }
        if (tryDeleteWithQuote("DELE ./" + filename) && !ftpFileExists(filename))
        {
            return true;
        }
        // Bazi sunucularda (or. IIS) DELE yalnizca oturumda baska bir islemden sonra kabul edilir.
        if (tryDeleteWithPostQuote("DELE " + filename) && !ftpFileExists(filename))
        {
            return true;
        }
        if (tryDeleteWithPostQuote("DELE ./" + filename) && !ftpFileExists(filename))
        {
            return true;
        }

        // Bazi FTP sunuculari (ozellikle IIS) DELE komutunda mutlak FTP yolu ister.
        const std::string ftpPathPrefix = ftpCommandPathPrefix();
        if (!ftpPathPrefix.empty())
        {
            const std::string absolutePath = ftpPathPrefix + "/" + filename;
            if (tryDeleteWithQuote("DELE " + absolutePath) && !ftpFileExists(filename))
            {
                return true;
            }
            if (tryDeleteWithPostQuote("DELE " + absolutePath) && !ftpFileExists(filename))
            {
                return true;
            }
            if (ftpPathPrefix.front() == '/')
            {
                const std::string noLeadingSlashPath = ftpPathPrefix.substr(1) + "/" + filename;
                if (tryDeleteWithQuote("DELE " + noLeadingSlashPath) && !ftpFileExists(filename))
                {
                    return true;
                }
                if (tryDeleteWithPostQuote("DELE " + noLeadingSlashPath) && !ftpFileExists(filename))
                {
                    return true;
                }
            }
        }
        if (lastError_.empty())
        {
            lastError_ = "FTP silme komutu calisti gorundu ama dosya halen mevcut";
        }
        return false;
    }

    // FTP'de ortak owner/size bilgisini tutan metadata dosyasini yukler.
    bool ftpLoadMetadata()
    {
        std::vector<char> bytes;
        if (!ftpDownloadFile(transfer_protocol::ftp::kMetaDbRemoteFilename, bytes, false))
        {
            ftpMeta_.clear();
            return true;
        }

        ftpMeta_.clear();
        std::string raw(bytes.begin(), bytes.end());
        std::istringstream in(raw);
        std::string line;
        while (std::getline(in, line))
        {
            if (line.empty())
            {
                continue;
            }
            std::istringstream iss(line);
            std::string filename, owner, sizeStr;
            if (std::getline(iss, filename, ':') && std::getline(iss, owner, ':') && std::getline(iss, sizeStr))
            {
                if (!safeFilename(filename))
                {
                    continue;
                }
                uint64_t size = 0;
                try
                {
                    size = static_cast<uint64_t>(std::stoull(sizeStr));
                }
                catch (...)
                {
                    size = 0;
                }
                ftpMeta_[filename] = FileMeta{owner, size};
            }
        }
        return true;
    }

    // Guncel owner/size haritasini FTP metadata dosyasina yazar.
    bool ftpPersistMetadata()
    {
        std::ostringstream out;
        for (const auto &[name, meta] : ftpMeta_)
        {
            out << name << ":" << meta.owner << ":" << meta.size << "\n";
        }
        std::string text = out.str();
        std::vector<char> bytes(text.begin(), text.end());
        return ftpUploadFile(transfer_protocol::ftp::kMetaDbRemoteFilename, bytes, false);
    }

    // Lokal dosya metadata veritabanini diskten yukler.
    void load()
    {
        std::lock_guard<std::mutex> lock(mu_);
        files_.clear();

        if (!fs::exists(dbPath_))
        {
            return;
        }

        std::ifstream in(dbPath_);
        std::string line;
        while (std::getline(in, line))
        {
            if (line.empty())
            {
                continue;
            }
            std::istringstream iss(line);
            std::string filename, owner, sizeStr;
            if (std::getline(iss, filename, ':') && std::getline(iss, owner, ':') && std::getline(iss, sizeStr))
            {
                files_[filename] = FileMeta{owner, static_cast<uint64_t>(std::stoull(sizeStr))};
            }
        }
    }

    // Lokal metadata haritasini files.db dosyasina yazar.
    void persist()
    {
        std::ofstream out(dbPath_, std::ios::trunc);
        for (const auto &[name, meta] : files_)
        {
            out << name << ":" << meta.owner << ":" << meta.size << "\n";
        }
    }

    fs::path storageDir_;
    fs::path dbPath_;
    std::unordered_map<std::string, FileMeta> files_;
    std::mutex mu_;
    bool ftpMode_ = false;
    std::string ftpBaseUrl_;
    std::string ftpUser_;
    std::string ftpPass_;
    std::unordered_map<std::string, FileMeta> ftpMeta_;
    std::string lastError_;
    static constexpr const char *kDeletedMarkerOwner = "__deleted__";
};
