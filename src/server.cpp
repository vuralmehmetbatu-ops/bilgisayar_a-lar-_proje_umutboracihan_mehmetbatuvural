#include "net_utils.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

struct User
{
    std::string username;
    std::string passwordHash;
    std::string role; // admin or user
};

struct Session
{
    bool authenticated = false;
    std::string username;
    std::string role;
};

class AuthStore
{
public:
    explicit AuthStore(const fs::path &dbPath) : dbPath_(dbPath)
    {
        load();
    }

    bool registerUser(const std::string &username, const std::string &password, const std::string &role)
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (users_.count(username))
        {
            return false;
        }
        User u{username, hashPassword(password), role};
        users_[username] = u;
        persist();
        return true;
    }

    bool login(const std::string &username, const std::string &password, Session &session)
    {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = users_.find(username);
        if (it == users_.end())
        {
            return false;
        }
        if (it->second.passwordHash != hashPassword(password))
        {
            return false;
        }
        session.authenticated = true;
        session.username = username;
        session.role = it->second.role;
        return true;
    }

    bool exists(const std::string &username)
    {
        std::lock_guard<std::mutex> lock(mu_);
        return users_.count(username) > 0;
    }

private:
    std::string hashPassword(const std::string &password)
    {
        return std::to_string(std::hash<std::string>{}(password));
    }

    void load()
    {
        std::lock_guard<std::mutex> lock(mu_);
        users_.clear();

        if (!fs::exists(dbPath_))
        {
            users_["admin"] = User{"admin", hashPassword("admin123"), "admin"};
            users_["demo"] = User{"demo", hashPassword("demo123"), "user"};
            persist();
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
            std::string username, passHash, role;
            if (std::getline(iss, username, ':') && std::getline(iss, passHash, ':') && std::getline(iss, role))
            {
                users_[username] = User{username, passHash, role};
            }
        }

        if (!users_.count("admin"))
        {
            users_["admin"] = User{"admin", hashPassword("admin123"), "admin"};
            persist();
        }
    }

    void persist()
    {
        std::ofstream out(dbPath_, std::ios::trunc);
        for (const auto &[username, user] : users_)
        {
            out << username << ":" << user.passwordHash << ":" << user.role << "\n";
        }
    }

    fs::path dbPath_;
    std::unordered_map<std::string, User> users_;
    std::mutex mu_;
};

struct FileMeta
{
    std::string owner;
    uint64_t size = 0;
};

class FileCatalog
{
public:
    FileCatalog(const fs::path &storageDir, const fs::path &metaPath) : storageDir_(storageDir), metaPath_(metaPath)
    {
        fs::create_directories(storageDir_);
        load();
    }

    std::string uniquePathFor(const std::string &filename)
    {
        fs::path p = storageDir_ / filename;
        if (!fs::exists(p))
        {
            return p.string();
        }
        int i = 1;
        while (true)
        {
            fs::path candidate = storageDir_ / (std::to_string(i) + "_" + filename);
            if (!fs::exists(candidate))
            {
                return candidate.string();
            }
            ++i;
        }
    }

    void add(const std::string &filename, const std::string &owner, uint64_t size)
    {
        std::lock_guard<std::mutex> lock(mu_);
        files_[filename] = FileMeta{owner, size};
        persist();
    }

    bool has(const std::string &filename)
    {
        std::lock_guard<std::mutex> lock(mu_);
        return files_.count(filename) > 0;
    }

    std::vector<std::string> listLines()
    {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<std::string> lines;
        for (const auto &[name, meta] : files_)
        {
            std::ostringstream oss;
            oss << name << " | owner=" << meta.owner << " | size=" << meta.size;
            lines.push_back(oss.str());
        }
        return lines;
    }

    bool remove(const std::string &filename, const Session &session)
    {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = files_.find(filename);
        if (it == files_.end())
        {
            return false;
        }
        if (session.role != "admin" && session.username != it->second.owner)
        {
            return false;
        }
        fs::path p = storageDir_ / filename;
        if (fs::exists(p))
        {
            fs::remove(p);
        }
        files_.erase(it);
        persist();
        return true;
    }

private:
    void load()
    {
        std::lock_guard<std::mutex> lock(mu_);
        files_.clear();
        if (!fs::exists(metaPath_))
        {
            return;
        }

        std::ifstream in(metaPath_);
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

    void persist()
    {
        std::ofstream out(metaPath_, std::ios::trunc);
        for (const auto &[filename, meta] : files_)
        {
            out << filename << ":" << meta.owner << ":" << meta.size << "\n";
        }
    }

    fs::path storageDir_;
    fs::path metaPath_;
    std::unordered_map<std::string, FileMeta> files_;
    std::mutex mu_;
};

class ServerApp
{
public:
    ServerApp(int port, fs::path baseDir)
        : port_(port), baseDir_(std::move(baseDir)),
          auth_(baseDir_ / "users.db"), catalog_(baseDir_ / "storage", baseDir_ / "files.db")
    {
        fs::create_directories(baseDir_);
    }

    void run()
    {
        int listenSock = socket(AF_INET, SOCK_STREAM, 0);
        if (listenSock < 0)
        {
            throw std::runtime_error("socket olusturulamadi");
        }

        int opt = 1;
        setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(static_cast<uint16_t>(port_));

        if (bind(listenSock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
        {
            close(listenSock);
            throw std::runtime_error("bind basarisiz");
        }

        if (listen(listenSock, 10) < 0)
        {
            close(listenSock);
            throw std::runtime_error("listen basarisiz");
        }

        std::cout << "[SERVER] Port " << port_ << " dinleniyor...\n";

        while (true)
        {
            sockaddr_in clientAddr{};
            socklen_t len = sizeof(clientAddr);
            int clientSock = accept(listenSock, reinterpret_cast<sockaddr *>(&clientAddr), &len);
            if (clientSock < 0)
            {
                continue;
            }

            std::thread(&ServerApp::handleClient, this, clientSock).detach();
        }
    }

private:
    bool requireAuth(int sock, const Session &session)
    {
        if (!session.authenticated)
        {
            sendLine(sock, "ERR Once LOGIN olmalisiniz");
            return false;
        }
        return true;
    }

    void handleUpload(int sock, const Session &session, const std::vector<std::string> &parts)
    {
        if (!requireAuth(sock, session))
        {
            return;
        }
        if (parts.size() != 3)
        {
            sendLine(sock, "ERR Kullanim: UPLOAD <dosya_adi> <boyut>");
            return;
        }

        std::string filename = parts[1];
        uint64_t size = 0;
        try
        {
            size = static_cast<uint64_t>(std::stoull(parts[2]));
        }
        catch (...)
        {
            sendLine(sock, "ERR Boyut gecersiz");
            return;
        }

        fs::path target = fs::path(baseDir_ / "storage") / filename;
        sendLine(sock, "OK READY");

        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            sendLine(sock, "ERR Sunucuda dosya acilamadi");
            return;
        }

        std::vector<char> buffer(4096);
        uint64_t remaining = size;
        while (remaining > 0)
        {
            size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, buffer.size()));
            if (!recvAll(sock, buffer.data(), chunk))
            {
                out.close();
                fs::remove(target);
                return;
            }
            out.write(buffer.data(), static_cast<std::streamsize>(chunk));
            remaining -= chunk;
        }
        out.close();

        catalog_.add(filename, session.username, size);
        sendLine(sock, "OK Upload tamamlandi");
    }

    void handleDownload(int sock, const Session &session, const std::vector<std::string> &parts)
    {
        if (!requireAuth(sock, session))
        {
            return;
        }
        if (parts.size() != 2)
        {
            sendLine(sock, "ERR Kullanim: DOWNLOAD <dosya_adi>");
            return;
        }

        std::string filename = parts[1];
        fs::path source = fs::path(baseDir_ / "storage") / filename;

        if (!fs::exists(source))
        {
            sendLine(sock, "ERR Dosya bulunamadi");
            return;
        }

        uint64_t size = fs::file_size(source);
        sendLine(sock, "OK " + std::to_string(size));

        std::ifstream in(source, std::ios::binary);
        std::vector<char> buffer(4096);
        while (in)
        {
            in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            std::streamsize n = in.gcount();
            if (n > 0)
            {
                if (!sendAll(sock, buffer.data(), static_cast<size_t>(n)))
                {
                    return;
                }
            }
        }
    }

    void handleClient(int sock)
    {
        Session session;
        sendLine(sock, "OK BIL314 FileShare Sunucusuna hos geldiniz");

        std::string line;
        while (recvLine(sock, line))
        {
            std::istringstream iss(line);
            std::vector<std::string> parts;
            std::string token;
            while (iss >> token)
            {
                parts.push_back(token);
            }

            if (parts.empty())
            {
                sendLine(sock, "ERR Bos komut");
                continue;
            }

            const std::string &cmd = parts[0];

            if (cmd == "REGISTER")
            {
                if (parts.size() != 4)
                {
                    sendLine(sock, "ERR Kullanim: REGISTER <kullanici> <sifre> <role:user|admin>");
                    continue;
                }
                std::string role = parts[3];
                if (role != "user" && role != "admin")
                {
                    sendLine(sock, "ERR Role user veya admin olmali");
                    continue;
                }
                if (auth_.registerUser(parts[1], parts[2], role))
                {
                    sendLine(sock, "OK Kullanici olusturuldu");
                }
                else
                {
                    sendLine(sock, "ERR Kullanici zaten var");
                }
            }
            else if (cmd == "LOGIN")
            {
                if (parts.size() != 3)
                {
                    sendLine(sock, "ERR Kullanim: LOGIN <kullanici> <sifre>");
                    continue;
                }
                if (auth_.login(parts[1], parts[2], session))
                {
                    sendLine(sock, "OK Giris basarili role=" + session.role);
                }
                else
                {
                    sendLine(sock, "ERR Giris basarisiz");
                }
            }
            else if (cmd == "LIST")
            {
                if (!requireAuth(sock, session))
                {
                    continue;
                }
                auto lines = catalog_.listLines();
                sendLine(sock, "OK " + std::to_string(lines.size()));
                for (const auto &l : lines)
                {
                    sendLine(sock, l);
                }
            }
            else if (cmd == "UPLOAD")
            {
                handleUpload(sock, session, parts);
            }
            else if (cmd == "DOWNLOAD")
            {
                handleDownload(sock, session, parts);
            }
            else if (cmd == "DELETE")
            {
                if (!requireAuth(sock, session))
                {
                    continue;
                }
                if (parts.size() != 2)
                {
                    sendLine(sock, "ERR Kullanim: DELETE <dosya_adi>");
                    continue;
                }
                if (catalog_.remove(parts[1], session))
                {
                    sendLine(sock, "OK Dosya silindi");
                }
                else
                {
                    sendLine(sock, "ERR Dosya silinemedi (yetki veya dosya yok)");
                }
            }
            else if (cmd == "LOGOUT")
            {
                session = Session{};
                sendLine(sock, "OK Cikis yapildi");
            }
            else if (cmd == "QUIT")
            {
                sendLine(sock, "OK Baglanti kapatiliyor");
                break;
            }
            else if (cmd == "HELP")
            {
                sendLine(sock, "OK KOMUTLAR: REGISTER LOGIN LIST UPLOAD DOWNLOAD DELETE LOGOUT QUIT HELP");
            }
            else
            {
                sendLine(sock, "ERR Bilinmeyen komut");
            }
        }

        close(sock);
    }

    int port_;
    fs::path baseDir_;
    AuthStore auth_;
    FileCatalog catalog_;
};

int main(int argc, char *argv[])
{
    int port = 9090;
    fs::path dataDir = "data";

    if (argc >= 2)
    {
        port = std::stoi(argv[1]);
    }
    if (argc >= 3)
    {
        dataDir = argv[2];
    }

    try
    {
        ServerApp app(port, dataDir);
        app.run();
    }
    catch (const std::exception &ex)
    {
        std::cerr << "Hata: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
