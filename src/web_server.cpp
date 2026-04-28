#include <arpa/inet.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <sys/socket.h>
#include <unistd.h>

namespace fs = std::filesystem;

struct User
{
    std::string username;
    std::string passwordHash;
    std::string role;
};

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
        if (username.empty() || password.empty() || users_.count(username))
        {
            return false;
        }
        users_[username] = User{username, hashPassword(password), role};
        persist();
        return true;
    }

    bool login(const std::string &username, const std::string &password, SessionInfo &out)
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
        out = SessionInfo{it->second.username, it->second.role};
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
            std::string u, p, r;
            if (std::getline(iss, u, ':') && std::getline(iss, p, ':') && std::getline(iss, r))
            {
                users_[u] = User{u, p, r};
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
        for (const auto &[_, user] : users_)
        {
            out << user.username << ":" << user.passwordHash << ":" << user.role << "\n";
        }
    }

    fs::path dbPath_;
    std::unordered_map<std::string, User> users_;
    std::mutex mu_;
};

class FileCatalog
{
public:
    FileCatalog(const fs::path &storageDir, const fs::path &dbPath)
        : storageDir_(storageDir), dbPath_(dbPath)
    {
        fs::create_directories(storageDir_);
        load();
    }

    std::vector<std::pair<std::string, FileMeta>> list()
    {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<std::pair<std::string, FileMeta>> out;
        out.reserve(files_.size());
        for (const auto &item : files_)
        {
            out.push_back(item);
        }
        return out;
    }

    bool saveFile(const std::string &filename, const std::vector<char> &bytes, const std::string &owner)
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!safeFilename(filename))
        {
            return false;
        }
        fs::path target = storageDir_ / filename;
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            return false;
        }
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();

        files_[filename] = FileMeta{owner, static_cast<uint64_t>(bytes.size())};
        persist();
        return true;
    }

    bool loadFile(const std::string &filename, std::vector<char> &bytes)
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!safeFilename(filename))
        {
            return false;
        }

        fs::path target = storageDir_ / filename;
        if (!fs::exists(target))
        {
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
        return true;
    }

    bool removeFile(const std::string &filename, const SessionInfo &session)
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

        fs::path target = storageDir_ / filename;
        if (fs::exists(target))
        {
            fs::remove(target);
        }
        files_.erase(it);
        persist();
        return true;
    }

private:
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
};

struct HttpRequest
{
    std::string method;
    std::string path;
    std::string query;
    std::map<std::string, std::string> headers;
    std::vector<char> body;
};

std::string trim(const std::string &s)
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

std::string toLower(std::string s)
{
    for (char &c : s)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool sendAll(int sock, const char *data, size_t len)
{
    size_t sent = 0;
    while (sent < len)
    {
        ssize_t n = send(sock, data + sent, len - sent, 0);
        if (n <= 0)
        {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::string urlDecode(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size())
        {
            std::string hex = s.substr(i + 1, 2);
            char ch = static_cast<char>(std::stoi(hex, nullptr, 16));
            out.push_back(ch);
            i += 2;
        }
        else if (s[i] == '+')
        {
            out.push_back(' ');
        }
        else
        {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::map<std::string, std::string> parseQuery(const std::string &query)
{
    std::map<std::string, std::string> m;
    std::istringstream iss(query);
    std::string pair;
    while (std::getline(iss, pair, '&'))
    {
        size_t eq = pair.find('=');
        if (eq == std::string::npos)
        {
            continue;
        }
        m[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
    }
    return m;
}

std::string jsonEscape(const std::string &s)
{
    std::string out;
    for (char c : s)
    {
        switch (c)
        {
        case '\\':
            out += "\\\\";
            break;
        case '"':
            out += "\\\"";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            out.push_back(c);
            break;
        }
    }
    return out;
}

std::string jsonField(const std::string &json, const std::string &key)
{
    std::string token = "\"" + key + "\"";
    size_t p = json.find(token);
    if (p == std::string::npos)
    {
        return "";
    }
    p = json.find(':', p + token.size());
    if (p == std::string::npos)
    {
        return "";
    }
    ++p;
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p])))
    {
        ++p;
    }
    if (p >= json.size())
    {
        return "";
    }

    if (json[p] == '"')
    {
        ++p;
        std::string out;
        while (p < json.size() && json[p] != '"')
        {
            if (json[p] == '\\' && p + 1 < json.size())
            {
                ++p;
            }
            out.push_back(json[p]);
            ++p;
        }
        return out;
    }

    size_t end = p;
    while (end < json.size() && json[end] != ',' && json[end] != '}' && !std::isspace(static_cast<unsigned char>(json[end])))
    {
        ++end;
    }
    return json.substr(p, end - p);
}

bool parseRequest(int sock, HttpRequest &req)
{
    std::string raw;
    std::vector<char> buf(4096);
    size_t headerEnd = std::string::npos;

    while (true)
    {
        ssize_t n = recv(sock, buf.data(), buf.size(), 0);
        if (n <= 0)
        {
            return false;
        }
        raw.append(buf.data(), static_cast<size_t>(n));
        headerEnd = raw.find("\r\n\r\n");
        if (headerEnd != std::string::npos)
        {
            break;
        }
        if (raw.size() > 1024 * 1024)
        {
            return false;
        }
    }

    std::string headerPart = raw.substr(0, headerEnd);
    std::istringstream hs(headerPart);
    std::string requestLine;
    if (!std::getline(hs, requestLine))
    {
        return false;
    }
    if (!requestLine.empty() && requestLine.back() == '\r')
    {
        requestLine.pop_back();
    }

    std::istringstream rls(requestLine);
    std::string target;
    std::string version;
    if (!(rls >> req.method >> target >> version))
    {
        return false;
    }

    size_t q = target.find('?');
    if (q == std::string::npos)
    {
        req.path = target;
        req.query.clear();
    }
    else
    {
        req.path = target.substr(0, q);
        req.query = target.substr(q + 1);
    }

    req.headers.clear();
    std::string line;
    while (std::getline(hs, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        size_t c = line.find(':');
        if (c == std::string::npos)
        {
            continue;
        }
        std::string name = toLower(trim(line.substr(0, c)));
        std::string value = trim(line.substr(c + 1));
        req.headers[name] = value;
    }

    size_t contentLength = 0;
    auto it = req.headers.find("content-length");
    if (it != req.headers.end())
    {
        contentLength = static_cast<size_t>(std::stoull(it->second));
    }

    std::string bodyStart = raw.substr(headerEnd + 4);
    req.body.assign(bodyStart.begin(), bodyStart.end());

    while (req.body.size() < contentLength)
    {
        ssize_t n = recv(sock, buf.data(), buf.size(), 0);
        if (n <= 0)
        {
            return false;
        }
        req.body.insert(req.body.end(), buf.begin(), buf.begin() + n);
    }

    if (req.body.size() > contentLength)
    {
        req.body.resize(contentLength);
    }

    return true;
}

bool sendResponse(int sock, int code, const std::string &contentType, const std::string &body, const std::vector<std::string> &extraHeaders = {})
{
    std::string status = "OK";
    if (code == 400)
        status = "Bad Request";
    if (code == 401)
        status = "Unauthorized";
    if (code == 403)
        status = "Forbidden";
    if (code == 409)
        status = "Conflict";
    if (code == 404)
        status = "Not Found";
    if (code == 405)
        status = "Method Not Allowed";
    if (code == 500)
        status = "Internal Server Error";

    std::ostringstream oss;
    oss << "HTTP/1.1 " << code << " " << status << "\r\n";
    oss << "Content-Type: " << contentType << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Connection: close\r\n";
    oss << "Access-Control-Allow-Origin: *\r\n";
    oss << "Access-Control-Allow-Headers: Content-Type, Authorization\r\n";
    oss << "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n";
    for (const auto &h : extraHeaders)
    {
        oss << h << "\r\n";
    }
    oss << "\r\n";

    std::string header = oss.str();
    if (!sendAll(sock, header.data(), header.size()))
    {
        return false;
    }
    if (!body.empty())
    {
        return sendAll(sock, body.data(), body.size());
    }
    return true;
}

bool sendBinaryResponse(int sock, int code, const std::string &contentType, const std::vector<char> &body, const std::vector<std::string> &extraHeaders = {})
{
    std::string status = "OK";
    if (code == 404)
        status = "Not Found";
    if (code == 500)
        status = "Internal Server Error";

    std::ostringstream oss;
    oss << "HTTP/1.1 " << code << " " << status << "\r\n";
    oss << "Content-Type: " << contentType << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Connection: close\r\n";
    for (const auto &h : extraHeaders)
    {
        oss << h << "\r\n";
    }
    oss << "\r\n";

    std::string header = oss.str();
    if (!sendAll(sock, header.data(), header.size()))
    {
        return false;
    }
    if (!body.empty())
    {
        return sendAll(sock, body.data(), body.size());
    }
    return true;
}

std::string makeToken()
{
    static std::mt19937_64 rng(std::random_device{}());
    static std::mutex tokenMu;
    std::lock_guard<std::mutex> lock(tokenMu);

    uint64_t a = rng();
    uint64_t b = rng();
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << a
        << std::setw(16) << std::setfill('0') << b;
    return oss.str();
}

std::string bearerToken(const HttpRequest &req)
{
    auto it = req.headers.find("authorization");
    if (it != req.headers.end())
    {
        const std::string prefix = "Bearer ";
        if (it->second.rfind(prefix, 0) == 0)
        {
            return it->second.substr(prefix.size());
        }
    }

    auto q = parseQuery(req.query);
    auto qt = q.find("token");
    if (qt != q.end())
    {
        return qt->second;
    }
    return "";
}

const char *kIndexHtml = R"HTML(
<!doctype html>
<html lang="tr">
<head>
    <meta charset="utf-8" />
    <meta name="viewport" content="width=device-width, initial-scale=1" />
    <title>File Share</title>
    <style>
        :root {
            --bg: #eef4ff;
            --bg-2: #f7fbff;
            --panel: rgba(255, 255, 255, 0.92);
            --panel-strong: #ffffff;
            --ink: #1b2640;
            --muted: #6f7c91;
            --line: #dce5f4;
            --blue: #5f8fe8;
            --blue-2: #80b6ff;
            --blue-soft: #edf4ff;
            --red: #eb4b4b;
            --green: #2ebd7f;
            --shadow: 0 18px 48px rgba(43, 82, 149, 0.12);
        }

        * { box-sizing: border-box; }

        body {
            margin: 0;
            font-family: "Avenir Next", "Segoe UI", "Helvetica Neue", sans-serif;
            color: var(--ink);
            background:
                radial-gradient(900px 420px at 14% 10%, rgba(95, 143, 232, 0.18), transparent 62%),
                radial-gradient(760px 420px at 90% 8%, rgba(128, 182, 255, 0.17), transparent 58%),
                linear-gradient(180deg, #ffffff 0%, var(--bg) 100%);
            min-height: 100vh;
        }

        .hidden { display: none !important; }

        a { color: inherit; text-decoration: none; }

        .topbar {
            position: sticky;
            top: 0;
            z-index: 20;
            background: rgba(255, 255, 255, 0.84);
            backdrop-filter: blur(18px);
            border-bottom: 1px solid rgba(220, 229, 244, 0.9);
        }

        .topbar-inner {
            width: min(1240px, calc(100vw - 28px));
            margin: 0 auto;
            height: 96px;
            display: flex;
            align-items: center;
            justify-content: space-between;
            gap: 20px;
        }

        .brand {
            display: flex;
            align-items: center;
            gap: 12px;
            min-width: 0;
        }

        .brand-mark {
            width: 46px;
            height: 46px;
            border-radius: 15px;
            background: linear-gradient(145deg, #6fa8ff, #7cc2ff 60%, #c9dbff);
            position: relative;
            box-shadow: 0 12px 26px rgba(95, 143, 232, 0.22);
        }

        .brand-mark::before {
            content: "";
            position: absolute;
            inset: 11px 13px 13px 11px;
            border-left: 4px solid #fff;
            border-bottom: 4px solid #fff;
            border-radius: 2px;
            transform: rotate(45deg);
        }

        .brand-text strong {
            display: block;
            font-size: 28px;
            line-height: 1;
            letter-spacing: -0.05em;
            color: #1f2f51;
        }

        .brand-text strong span {
            color: var(--blue);
        }

        .brand-text span {
            display: block;
            font-size: 12px;
            color: var(--muted);
            margin-top: 3px;
        }

        .nav {
            display: flex;
            align-items: center;
            gap: 26px;
            color: #23314b;
            font-size: 14px;
            font-weight: 600;
            white-space: nowrap;
        }

        .nav a.active {
            color: var(--blue);
        }

        .page-shell {
            width: min(1240px, calc(100vw - 28px));
            margin: 0 auto;
        }

        .hero {
            padding: 44px 0 26px;
            display: grid;
            grid-template-columns: 1.05fr 0.95fr;
            gap: 30px;
            align-items: start;
        }

        .hero-copy {
            padding: 34px 0 0;
        }

        .hero-copy h1 {
            margin: 0;
            font-size: clamp(52px, 5.7vw, 78px);
            line-height: 0.95;
            letter-spacing: -0.06em;
            color: #1c2640;
            text-transform: uppercase;
            font-weight: 900;
        }

        .hero-copy p {
            margin: 16px 0 0;
            font-size: 18px;
            color: #3f4f72;
            max-width: 560px;
            line-height: 1.5;
        }

        .hero-tools {
            margin-top: 26px;
            display: flex;
            gap: 12px;
            flex-wrap: wrap;
        }

        .ghost-btn, .primary-btn, .secondary-btn {
            border: none;
            cursor: pointer;
            font-weight: 800;
            transition: transform .14s ease, filter .14s ease, box-shadow .14s ease;
        }

        .primary-btn {
            height: 56px;
            padding: 0 22px;
            border-radius: 18px;
            color: #fff;
            background: linear-gradient(135deg, #618fe7, #4f79d1);
            box-shadow: 0 16px 30px rgba(95, 143, 232, 0.28);
        }

        .secondary-btn {
            height: 56px;
            padding: 0 22px;
            border-radius: 18px;
            color: #2f4f88;
            background: #fff;
            border: 1px solid var(--line);
            box-shadow: 0 12px 24px rgba(43, 82, 149, 0.08);
        }

        .ghost-btn {
            height: 48px;
            padding: 0 18px;
            border-radius: 16px;
            color: #59729c;
            background: #f4f8ff;
            border: 1px solid #dae5f7;
        }

        .primary-btn:hover, .secondary-btn:hover, .ghost-btn:hover {
            transform: translateY(-1px);
            filter: brightness(1.02);
        }

        .upload-card {
            position: relative;
            background: rgba(255, 255, 255, 0.72);
            border: 1px solid rgba(220, 229, 244, 0.98);
            border-radius: 28px;
            box-shadow: var(--shadow);
            padding: 18px;
            min-height: 468px;
            overflow: hidden;
        }

        .upload-card::before {
            content: "";
            position: absolute;
            inset: 12px;
            border: 3px dashed #6f9fe7;
            border-radius: 24px;
            opacity: 0.8;
            pointer-events: none;
        }

        .upload-card::after {
            content: "";
            position: absolute;
            right: -18px;
            top: 6px;
            width: 180px;
            height: 180px;
            background: radial-gradient(circle at 30% 30%, rgba(104, 157, 236, 0.15), transparent 62%);
            filter: blur(3px);
            pointer-events: none;
        }

        .upload-inner {
            position: relative;
            min-height: 100%;
            display: grid;
            align-content: center;
            justify-items: center;
            text-align: center;
            gap: 12px;
            padding: 54px 20px 20px;
        }

        .upload-inner h2 {
            margin: 0;
            font-size: clamp(28px, 3vw, 38px);
            line-height: 1.02;
            letter-spacing: -0.05em;
            color: #1d2740;
        }

        .upload-inner p {
            margin: 0;
            color: #566889;
            font-size: 18px;
        }

        .drop-zone {
            margin-top: 8px;
            width: min(100%, 600px);
            height: 300px;
            border-radius: 22px;
            border: 2px dashed rgba(111, 159, 231, 0.72);
            background: linear-gradient(180deg, rgba(255, 255, 255, 0.78), rgba(248, 251, 255, 0.88));
            box-shadow: inset 0 0 0 1px rgba(255,255,255,0.65);
            display: grid;
            place-items: center;
            position: relative;
            cursor: pointer;
            overflow: hidden;
        }

        .drop-zone:hover {
            border-color: rgba(95, 143, 232, 0.95);
            box-shadow: 0 0 0 4px rgba(95, 143, 232, 0.08);
        }

        .drop-zone input {
            position: absolute;
            inset: 0;
            width: 100%;
            height: 100%;
            opacity: 0;
            cursor: pointer;
        }

        .drop-copy {
            display: grid;
            gap: 8px;
            justify-items: center;
            color: #1d2740;
            font-size: 15px;
            z-index: 1;
            pointer-events: none;
        }

        .drop-copy strong {
            font-size: 28px;
            line-height: 1.2;
        }

        .floating-file {
            position: absolute;
            width: 64px;
            height: 64px;
            border-radius: 14px;
            box-shadow: 0 14px 28px rgba(61, 105, 181, 0.18);
        }

        .floating-file.pdf {
            top: 26px;
            right: 118px;
            background: linear-gradient(145deg, #ff625f, #ef3f37);
            transform: rotate(-12deg);
        }

        .floating-file.image {
            top: 18px;
            right: 52px;
            background: linear-gradient(145deg, #9fd2ff, #56a3ff);
            transform: rotate(14deg);
        }

        .floating-file.doc {
            bottom: 94px;
            right: 76px;
            background: linear-gradient(145deg, #9cbcfb, #6fa3ff);
            transform: rotate(8deg);
        }

        .hand-illustration {
            position: absolute;
            right: 28px;
            bottom: 22px;
            width: 170px;
            height: 170px;
            border-radius: 50%;
            background: radial-gradient(circle at 40% 35%, rgba(94, 137, 221, 0.18), transparent 44%);
            pointer-events: none;
        }

        .hand-illustration::before {
            content: "";
            position: absolute;
            right: 34px;
            bottom: 34px;
            width: 72px;
            height: 72px;
            border-radius: 50% 50% 42% 42%;
            background: linear-gradient(180deg, #ffc7a8, #f4a987);
            transform: rotate(25deg);
            box-shadow: 0 0 0 8px rgba(255,255,255,0.34);
        }

        .upload-action {
            margin-top: 24px;
            width: min(100%, 300px);
            height: 62px;
            border-radius: 30px;
            border: none;
            cursor: pointer;
            color: #fff;
            font-size: 22px;
            font-weight: 900;
            letter-spacing: 0.06em;
            background: linear-gradient(135deg, #6f9df0, #4d74cf);
            box-shadow: 0 14px 28px rgba(77, 116, 207, 0.32);
        }

        .selected-file {
            margin-top: 14px;
            width: min(100%, 560px);
            padding: 12px 14px;
            border-radius: 14px;
            border: 1px solid #dbe4f2;
            background: #f8fbff;
            color: #5f84d8;
            font-size: 13px;
            font-weight: 800;
            min-height: 18px;
            text-align: center;
        }

        .dashboard {
            display: grid;
            grid-template-columns: 1fr 500px;
            gap: 24px;
            align-items: start;
        }

        .files-panel {
            position: relative;
            background: rgba(255, 255, 255, 0.84);
            border: 1px solid rgba(220, 229, 244, 0.98);
            border-radius: 28px;
            box-shadow: var(--shadow);
            padding: 20px;
            min-height: 468px;
            overflow: hidden;
        }

        .files-panel::before {
            content: "";
            position: absolute;
            top: -2px;
            right: -2px;
            width: 140px;
            height: 140px;
            border-top: 4px solid rgba(95, 143, 232, 0.22);
            border-right: 4px solid rgba(95, 143, 232, 0.22);
            border-radius: 0 24px 0 0;
            pointer-events: none;
        }

        .files-panel h3 {
            margin: 0 0 14px;
            font-size: 26px;
            letter-spacing: -0.04em;
            text-transform: uppercase;
            color: #1d2740;
        }

        .file-list {
            display: grid;
            gap: 14px;
            max-height: 410px;
            overflow: auto;
            padding-right: 4px;
        }

        .file-list::-webkit-scrollbar {
            width: 10px;
        }

        .file-list::-webkit-scrollbar-thumb {
            background: linear-gradient(180deg, #84aef4, #5e88d8);
            border-radius: 999px;
        }

        .file-row {
            display: grid;
            grid-template-columns: auto minmax(0, 1fr) auto;
            gap: 12px;
            align-items: center;
            padding: 14px;
            border-radius: 18px;
            background: #fff;
            border: 1px solid #e6edf8;
            box-shadow: 0 10px 24px rgba(43, 82, 149, 0.06);
        }

        .file-icon {
            width: 52px;
            height: 52px;
            border-radius: 14px;
            background: linear-gradient(145deg, #5f8fe8, #87b2ff);
            color: #fff;
            display: grid;
            place-items: center;
            box-shadow: 0 10px 18px rgba(95, 143, 232, 0.18);
            flex-shrink: 0;
        }

        .file-icon svg {
            width: 28px;
            height: 28px;
            display: block;
        }

        .file-meta strong {
            display: block;
            font-size: 16px;
            color: #1d2740;
            margin-bottom: 4px;
            overflow: hidden;
            text-overflow: ellipsis;
            white-space: nowrap;
        }

        .file-meta span {
            display: block;
            color: var(--muted);
            font-size: 12px;
            line-height: 1.3;
        }

        .file-actions {
            display: flex;
            align-items: center;
            gap: 10px;
            color: var(--blue);
            font-weight: 800;
        }

        .share-btn, .inline-delete-btn {
            height: 36px;
            border: none;
            border-radius: 999px;
            cursor: pointer;
            font-weight: 800;
            padding: 0 14px;
        }

        .share-btn {
            background: #edf4ff;
            color: #5f84d8;
        }

        .share-btn::before {
            content: "";
            display: inline-block;
            width: 14px;
            height: 14px;
            margin-right: 6px;
            vertical-align: -2px;
            background: currentColor;
            -webkit-mask: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='black' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M12 16V4'/%3E%3Cpath d='M8 8l4-4 4 4'/%3E%3Cpath d='M4 20h16'/%3E%3C/svg%3E") center / contain no-repeat;
            mask: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='black' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M12 16V4'/%3E%3Cpath d='M8 8l4-4 4 4'/%3E%3Cpath d='M4 20h16'/%3E%3C/svg%3E") center / contain no-repeat;
        }

        .inline-delete-btn {
            background: #fff0f0;
            color: var(--red);
        }

        .panel-actions {
            margin-top: 16px;
            display: flex;
            gap: 12px;
            flex-wrap: wrap;
        }

        .status {
            margin-top: 12px;
            min-height: 20px;
            font-size: 13px;
            color: #b08328;
        }

        .status.ok { color: var(--green); }
        .status.err { color: var(--red); }

        .auth-shell {
            min-height: calc(100vh - 96px);
            display: grid;
            place-items: center;
            padding: 28px 0 40px;
        }

        .auth-card {
            width: min(460px, 94vw);
            background: rgba(255, 255, 255, 0.9);
            border: 1px solid rgba(220, 229, 244, 0.98);
            border-radius: 30px;
            box-shadow: var(--shadow);
            padding: 28px;
            animation: rise 360ms ease;
        }

        .auth-top {
            display: flex;
            align-items: center;
            gap: 12px;
            margin-bottom: 16px;
        }

        .auth-top .brand-mark {
            width: 38px;
            height: 38px;
        }

        .auth-card h1 {
            margin: 0;
            font-size: 30px;
            letter-spacing: -0.05em;
        }

        .auth-card p {
            margin: 8px 0 18px;
            color: var(--muted);
            line-height: 1.5;
        }

        .field { margin: 10px 0; }

        .field label {
            display: block;
            font-size: 12px;
            color: #7c8aa1;
            font-weight: 800;
            margin-bottom: 6px;
        }

        input, select {
            width: 100%;
            height: 50px;
            border-radius: 14px;
            border: 1px solid #dbe4f2;
            background: #f9fbff;
            color: var(--ink);
            padding: 0 14px;
            outline: none;
            font-size: 14px;
            transition: border-color .16s ease, box-shadow .16s ease, background .16s ease;
        }

        input:focus, select:focus {
            border-color: rgba(95, 143, 232, 0.8);
            box-shadow: 0 0 0 4px rgba(95, 143, 232, 0.14);
            background: #fff;
        }

        .register-toggle {
            margin-top: 14px;
            text-align: center;
            color: var(--muted);
            font-size: 13px;
        }

        .text-link {
            border: none;
            background: transparent;
            color: var(--blue);
            cursor: pointer;
            font: inherit;
            font-weight: 800;
            padding: 0;
            margin-left: 4px;
        }

        .floating-chip {
            position: absolute;
            width: 52px;
            height: 52px;
            border-radius: 16px;
            display: grid;
            place-items: center;
            color: #fff;
            font-weight: 900;
            box-shadow: 0 12px 24px rgba(43, 82, 149, 0.18);
        }

        .chip-pdf { background: linear-gradient(145deg, #ff645f, #e73d38); top: 28px; right: 126px; transform: rotate(-12deg); }
        .chip-img { background: linear-gradient(145deg, #4db17c, #76d39f); top: 18px; right: 52px; transform: rotate(15deg); }
        .chip-doc { background: linear-gradient(145deg, #89aef6, #5f8fe8); bottom: 102px; right: 72px; transform: rotate(8deg); }

        .drop-light {
            position: absolute;
            left: 50%;
            top: 50%;
            transform: translate(-50%, -50%);
            width: 120px;
            height: 120px;
            border-radius: 50%;
            background: radial-gradient(circle, rgba(95, 143, 232, 0.2), transparent 65%);
            pointer-events: none;
        }

        .app-wrap {
            width: min(1240px, calc(100vw - 28px));
            margin: 0 auto;
            padding: 26px 0 34px;
        }

        .app-head {
            display: flex;
            justify-content: space-between;
            align-items: center;
            gap: 16px;
            margin-bottom: 18px;
        }

        .logout-btn {
            border: none;
            height: 42px;
            padding: 0 16px;
            border-radius: 999px;
            cursor: pointer;
            background: #fff;
            color: #5c7398;
            box-shadow: 0 10px 24px rgba(43, 82, 149, 0.08);
            border: 1px solid #dbe4f2;
            font-weight: 800;
        }

        .hero-badge {
            display: inline-flex;
            align-items: center;
            gap: 8px;
            height: 32px;
            padding: 0 14px;
            border-radius: 999px;
            background: #edf4ff;
            border: 1px solid #dce7fb;
            color: #5f84d8;
            font-size: 12px;
            font-weight: 900;
            letter-spacing: 0.04em;
        }

        .stats-row {
            display: grid;
            grid-template-columns: repeat(3, minmax(0, 1fr));
            gap: 14px;
            margin: 14px 0 20px;
        }

        .stat-card {
            background: rgba(255,255,255,0.84);
            border: 1px solid rgba(220,229,244,0.9);
            border-radius: 22px;
            padding: 18px;
            box-shadow: 0 14px 30px rgba(43, 82, 149, 0.08);
        }

        .stat-card strong {
            display: block;
            font-size: 28px;
            letter-spacing: -0.05em;
        }

        .stat-card span {
            display: block;
            margin-top: 4px;
            color: var(--muted);
            font-size: 13px;
        }

        .dashboard {
            display: grid;
            grid-template-columns: 1fr 430px;
            gap: 24px;
        }

        .upload-card, .files-panel {
            min-height: 520px;
        }

        .file-icon.pdf { background: linear-gradient(145deg, #ff6d6d, #e84a4a); }
        .file-icon.jpg { background: linear-gradient(145deg, #66c29b, #3ebd8a); }
        .file-icon.zip { background: linear-gradient(145deg, #ffd16d, #f0ad2c); }

        #log {
            min-height: 110px;
            max-height: 180px;
            overflow: auto;
            padding: 12px;
            border-radius: 14px;
            border: 1px solid #e3ebf6;
            background: #f8fbff;
            color: #34506e;
            font-family: "SF Mono", "JetBrains Mono", monospace;
            font-size: 12px;
            white-space: pre-wrap;
        }

        @keyframes rise {
            from { opacity: .4; transform: translateY(10px) scale(.99); }
            to { opacity: 1; transform: translateY(0) scale(1); }
        }

        @media (max-width: 1100px) {
            .nav { display: none; }
            .hero, .dashboard { grid-template-columns: 1fr; }
            .upload-card, .files-panel { min-height: auto; }
        }

        @media (max-width: 720px) {
            .topbar-inner, .page-shell, .app-wrap { width: calc(100vw - 18px); }
            .topbar-inner { height: auto; padding: 14px 0; align-items: flex-start; }
            .hero-copy h1 { font-size: clamp(38px, 12vw, 56px); }
            .upload-inner { padding: 48px 12px 18px; }
            .drop-zone { height: 250px; }
            .file-row { grid-template-columns: auto 1fr; }
            .file-actions { grid-column: 1 / -1; justify-content: flex-end; }
        }
    </style>
</head>
<body>
    <header class="topbar">
        <div class="topbar-inner">
            <a class="brand" href="#">
                <div class="brand-mark"></div>
                <div class="brand-text">
                    <strong>Dosya<span>Kutusu</span></strong>
                    <span>Güvenli paylaşım platformu</span>
                </div>
            </a>

            <nav class="nav" aria-label="Ana menü">
                <a class="active" href="#">Anasayfa</a>
                <a href="#" onclick="scrollToUpload(); return false;">Yükle</a>
                <a href="#" onclick="scrollToFiles(); return false;">Dosyalarım</a>
            </nav>
        </div>
    </header>

    <section id="authView" class="auth-shell">
        <div class="auth-card">
            <div class="auth-top">
                <div class="brand-mark"></div>
                <div>
                    <strong style="font-size:22px; letter-spacing:-0.04em;">DosyaKutusu</strong>
                    <div style="color:var(--muted); font-size:13px;">Hesabınıza giriş yapın</div>
                </div>
            </div>

            <h1>Dosya paylaşımına giriş yap</h1>
            <p>Dosyalarına erişmek, yüklemek ve paylaşmak için hesabına giriş yap veya yeni kullanıcı oluştur.</p>

            <form id="loginForm">
                <div class="field">
                    <label>Kullanıcı adı</label>
                    <input id="loginUser" autocomplete="username" required />
                </div>
                <div class="field">
                    <label>Şifre</label>
                    <input id="loginPass" type="password" autocomplete="current-password" required />
                </div>
                <button class="primary-btn" type="submit">Giriş yap</button>
            </form>

            <div class="register-toggle">
                Hesabın yok mu?
                <button id="showRegister" class="text-link" type="button">Kayıt ol</button>
            </div>

            <form id="registerForm" class="hidden">
                <div class="field">
                    <label>Yeni kullanıcı adı</label>
                    <input id="regUser" autocomplete="username" required />
                </div>
                <div class="field">
                    <label>Şifre</label>
                    <input id="regPass" type="password" autocomplete="new-password" required />
                </div>
                <div class="field">
                    <label>Rol</label>
                    <select id="regRole">
                        <option value="user">user</option>
                        <option value="admin">admin</option>
                    </select>
                </div>
                <button class="secondary-btn" type="submit">Hesap oluştur</button>
                <button id="showLogin" class="ghost-btn" type="button">Giriş ekranına dön</button>
            </form>

            <div id="authMsg" class="status"></div>
        </div>
    </section>

    <main id="appView" class="app-wrap hidden">
        <div class="app-head">
            <div>
                <div class="hero-badge">DOSYA YÜKLEME ALANI</div>
                <h1 style="margin:12px 0 0; font-size:24px; letter-spacing:-0.04em;">Dosya Paylaşım Paneli</h1>
                <div id="who" class="who"></div>
            </div>
            <button id="logoutBtn" class="logout-btn">Çıkış yap</button>
        </div>

        <section class="dashboard">
            <article class="upload-card" id="uploadSection">
                <div class="upload-inner">
                    <h2>Dosyalarını sürükle & bırak</h2>
                    <p>veya</p>
                    <p>Dosya seçmek için tıklayın</p>

                    <div class="drop-zone" id="dropZone">
                        <input id="fileInput" type="file" />
                        <div class="drop-light"></div>
                        <div class="floating-chip chip-pdf">PDF</div>
                        <div class="floating-chip chip-img">IMG</div>
                        <div class="floating-chip chip-doc">DOC</div>
                        <div class="drop-copy">
                            <strong>Dosyalarını Buraya Bırak</strong>
                            <span>ya da tıklayıp seç</span>
                        </div>
                        <div class="hand-illustration"></div>
                    </div>

                    <div id="selectedFile" class="selected-file">Henüz dosya seçilmedi</div>

                    <button id="uploadBtn" class="upload-action" disabled>YÜKLE</button>
                    <div class="panel-actions">
                        <button class="secondary-btn" type="button" onclick="scrollToFiles();">Dosyalarım</button>
                        <button class="ghost-btn" type="button" id="refreshBtnTop">Yenile</button>
                    </div>
                </div>
            </article>

            <aside class="files-panel" id="filesSection">
                <h3>DOSYALARIM</h3>
                <div id="files" class="file-list"></div>
                <div style="margin-top:16px;">
                    <label style="display:block; font-size:12px; color:#7c8aa1; font-weight:800; margin-bottom:6px;">Silinecek dosya adı</label>
                    <input id="deleteName" placeholder="Dosya adı yazın" />
                    <button id="deleteBtn" class="ghost-btn" style="margin-top:10px; background:#fff0f0; color:#e64545; border-color:#ffd6d6;">Sil</button>
                </div>
            </aside>
        </section>
    </main>

<script>
let token = "";
let me = "";
let role = "";

const authView = document.getElementById('authView');
const appView = document.getElementById('appView');
const loginForm = document.getElementById('loginForm');
const registerForm = document.getElementById('registerForm');
const authMsg = document.getElementById('authMsg');
const filesEl = document.getElementById('files');
const fileInput = document.getElementById('fileInput');
const dropZone = document.getElementById('dropZone');
const selectedFile = document.getElementById('selectedFile');

function setAuthMessage(msg, ok = false) {
    authMsg.textContent = msg;
    authMsg.classList.remove('ok', 'err');
    if (!msg) {
        return;
    }
    authMsg.classList.add(ok ? 'ok' : 'err');
}

function authHeaders() {
    return token ? { "Authorization": "Bearer " + token } : {};
}

function showAuth(registerMode) {
    registerForm.classList.toggle('hidden', !registerMode);
    loginForm.classList.toggle('hidden', registerMode);
    setAuthMessage('');
}

function scrollToUpload() {
    document.getElementById('uploadSection').scrollIntoView({ behavior: 'smooth', block: 'start' });
}

function scrollToFiles() {
    document.getElementById('filesSection').scrollIntoView({ behavior: 'smooth', block: 'start' });
}

// Girişten sonra kullanıcıyı doğrudan çalışma alanına alıyoruz.
function openDashboard() {
    authView.classList.add('hidden');
    appView.classList.remove('hidden');
    document.getElementById('who').textContent = `Giriş: ${me} (${role})`;
    selectedFile.textContent = 'Henüz dosya seçilmedi';
    document.getElementById('uploadBtn').disabled = true;
    scrollToUpload();
}

// Dosya silme isteğini panel üzerinden buradan yönetiyoruz.
async function deleteByName(name) {
    const res = await fetch('/api/files?name=' + encodeURIComponent(name), {
        method: 'DELETE',
        headers: { ...authHeaders() }
    });
    await listFiles();
}

function openAuth() {
    appView.classList.add('hidden');
    authView.classList.remove('hidden');
    showAuth(false);
}

// Kayıt akışını sade tutuyoruz: önce kullanıcıyı oluşturuyoruz, sonra girişe yönlendiriyoruz.
async function registerUser() {
    const username = document.getElementById('regUser').value.trim();
    const password = document.getElementById('regPass').value;
    const roleVal = document.getElementById('regRole').value;

    const res = await fetch('/api/register', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ username, password, role: roleVal })
    });

    const data = await res.json();
    if (data.ok) {
        setAuthMessage('Kayıt başarılı. Şimdi giriş yapabilirsin.', true);
        showAuth(false);
        document.getElementById('loginUser').value = username;
        document.getElementById('loginPass').focus();
    } else {
        setAuthMessage(data.message || 'Kayıt başarısız');
    }
}

async function login() {
    const username = document.getElementById('loginUser').value.trim();
    const password = document.getElementById('loginPass').value;

    const res = await fetch('/api/login', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ username, password })
    });

    const data = await res.json();
    if (!data.ok) {
        setAuthMessage(data.message || 'Giriş başarısız');
        return;
    }

    token = data.token;
    me = data.username;
    role = data.role;
    openDashboard();
    await listFiles();
}

async function logout() {
    if (token) {
        const res = await fetch('/api/logout', {
            method: 'POST',
            headers: { ...authHeaders() }
        });
        await res.json();
    }
    token = "";
    me = "";
    role = "";
    openAuth();
}

// Dosya satırlarını ekranda okunur ve tek tip gösteriyoruz.
async function listFiles() {
    const res = await fetch('/api/files', { headers: { ...authHeaders() } });
    const data = await res.json();

    filesEl.innerHTML = '';
    if (!data.ok) {
        filesEl.textContent = data.message || 'Liste alınamadı';
        return;
    }

    if (!data.files.length) {
        filesEl.innerHTML = '<div style="padding:14px;color:#6f7c91;">Henüz dosya yok.</div>';
        return;
    }

    for (const f of data.files) {
        const row = document.createElement('div');
        row.className = 'file-row';

        const icon = document.createElement('div');
        icon.className = 'file-icon';
        icon.innerHTML = `
            <svg viewBox="0 0 24 24" fill="none" aria-hidden="true">
                <path d="M7 3h6l4 4v14H7V3Z" fill="rgba(255,255,255,0.92)"/>
                <path d="M13 3v5h5" fill="none" stroke="#5f8fe8" stroke-width="1.8" stroke-linejoin="round"/>
                <path d="M9 12h6M9 15h6" stroke="#5f8fe8" stroke-width="1.8" stroke-linecap="round"/>
            </svg>`;

        const text = document.createElement('div');
        text.className = 'file-meta';
        text.innerHTML = `<strong>${f.name}</strong><span>${f.owner}<br>${f.size} bytes</span>`;

        const actions = document.createElement('div');
        actions.className = 'file-actions';

        const btn = document.createElement('button');
        btn.className = 'share-btn';
        btn.textContent = 'İndir';
        btn.onclick = () => {
            window.open(`/api/download?name=${encodeURIComponent(f.name)}&token=${encodeURIComponent(token)}`, '_blank');
        };

        actions.appendChild(btn);

        if (role === 'admin' || me === f.owner) {
            const delBtn = document.createElement('button');
            delBtn.className = 'inline-delete-btn';
            delBtn.textContent = 'SİL';
            delBtn.onclick = async () => {
                await deleteByName(f.name);
            };
            actions.appendChild(delBtn);
        }

        row.appendChild(icon);
        row.appendChild(text);
        row.appendChild(actions);
        filesEl.appendChild(row);
    }
}

async function uploadFile() {
    if (!token) {
        selectedFile.textContent = 'Önce giriş yapmalısın.';
        return;
    }
    const file = fileInput.files[0];
    if (!file) {
        selectedFile.textContent = 'Lütfen önce bir dosya seç.';
        return;
    }

    selectedFile.textContent = `Yükleniyor: ${file.name}`;
    const res = await fetch('/api/upload?name=' + encodeURIComponent(file.name), {
        method: 'POST',
        headers: { ...authHeaders() },
        body: file
    });
    const data = await res.json();
    fileInput.value = '';
    document.getElementById('uploadBtn').disabled = true;
    selectedFile.textContent = data.ok ? `Yüklendi: ${file.name}` : (data.message || 'Yükleme başarısız');
    await listFiles();
}

async function deleteFile() {
    if (!token) {
        selectedFile.textContent = 'Önce giriş yapmalısın.';
        return;
    }
    const name = document.getElementById('deleteName').value.trim();
    if (!name) {
        return;
    }

    await deleteByName(name);
}

document.getElementById('showRegister').addEventListener('click', () => showAuth(true));
document.getElementById('showLogin').addEventListener('click', () => showAuth(false));
document.getElementById('logoutBtn').addEventListener('click', logout);
document.getElementById('refreshBtnTop').addEventListener('click', listFiles);
document.getElementById('uploadBtn').addEventListener('click', uploadFile);
document.getElementById('deleteBtn').addEventListener('click', deleteFile);

// Dosya seçimini görünür hale getirip yükle butonunu buna bağlıyoruz.
fileInput.addEventListener('change', async () => {
    if (fileInput.files.length > 0) {
        selectedFile.textContent = `Seçilen dosya: ${fileInput.files[0].name}`;
        document.getElementById('uploadBtn').disabled = false;
    } else {
        selectedFile.textContent = 'Henüz dosya seçilmedi';
        document.getElementById('uploadBtn').disabled = true;
    }
});

loginForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    await login();
});

registerForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    await registerUser();
});

openAuth();
</script>
</body>
</html>
)HTML";

class WebServer
{
public:
    WebServer(int port, fs::path baseDir)
        : port_(port),
          baseDir_(std::move(baseDir)),
          auth_(baseDir_ / "users.db"),
          catalog_(baseDir_ / "storage", baseDir_ / "files.db")
    {
        fs::create_directories(baseDir_);
    }

    void run()
    {
        int listenSock = socket(AF_INET, SOCK_STREAM, 0);
        if (listenSock < 0)
        {
            throw std::runtime_error("socket create failed");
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
            throw std::runtime_error("bind failed");
        }

        if (listen(listenSock, 64) < 0)
        {
            close(listenSock);
            throw std::runtime_error("listen failed");
        }

        std::cout << "[WEB] Listening on 0.0.0.0:" << port_ << "\n";

        while (true)
        {
            sockaddr_in clientAddr{};
            socklen_t len = sizeof(clientAddr);
            int clientSock = accept(listenSock, reinterpret_cast<sockaddr *>(&clientAddr), &len);
            if (clientSock < 0)
            {
                continue;
            }
            std::thread(&WebServer::handleClient, this, clientSock).detach();
        }
    }

private:
    bool requireSession(const HttpRequest &req, SessionInfo &out)
    {
        std::string token = bearerToken(req);
        if (token.empty())
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(sessionMu_);
        auto it = sessions_.find(token);
        if (it == sessions_.end())
        {
            return false;
        }
        out = it->second;
        return true;
    }

    void handleClient(int sock)
    {
        HttpRequest req;
        if (!parseRequest(sock, req))
        {
            close(sock);
            return;
        }

        if (req.method == "OPTIONS")
        {
            sendResponse(sock, 200, "application/json", "{}");
            close(sock);
            return;
        }

        if (req.method == "GET" && req.path == "/")
        {
            sendResponse(sock, 200, "text/html; charset=utf-8", kIndexHtml);
            close(sock);
            return;
        }

        if (req.method == "POST" && req.path == "/api/register")
        {
            std::string body(req.body.begin(), req.body.end());
            std::string username = jsonField(body, "username");
            std::string password = jsonField(body, "password");
            std::string role = jsonField(body, "role");

            username = trim(username);
            password = trim(password);

            if (username.empty() || password.empty())
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"username and password required\"}");
                close(sock);
                return;
            }

            if (role != "admin")
            {
                role = "user";
            }

            if (auth_.exists(username))
            {
                sendResponse(sock, 409, "application/json", "{\"ok\":false,\"message\":\"username already exists\"}");
                close(sock);
                return;
            }

            bool ok = auth_.registerUser(username, password, role);
            if (ok)
            {
                sendResponse(sock, 200, "application/json", "{\"ok\":true,\"message\":\"user created\"}");
            }
            else
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"register failed\"}");
            }
            close(sock);
            return;
        }

        if (req.method == "POST" && req.path == "/api/login")
        {
            std::string body(req.body.begin(), req.body.end());
            std::string username = jsonField(body, "username");
            std::string password = jsonField(body, "password");

            SessionInfo session;
            if (!auth_.login(username, password, session))
            {
                sendResponse(sock, 401, "application/json", "{\"ok\":false,\"message\":\"invalid credentials\"}");
                close(sock);
                return;
            }

            std::string token = makeToken();
            {
                std::lock_guard<std::mutex> lock(sessionMu_);
                sessions_[token] = session;
            }

            std::ostringstream out;
            out << "{\"ok\":true,\"token\":\"" << token
                << "\",\"username\":\"" << jsonEscape(session.username)
                << "\",\"role\":\"" << jsonEscape(session.role) << "\"}";
            sendResponse(sock, 200, "application/json", out.str());
            close(sock);
            return;
        }

        if (req.method == "POST" && req.path == "/api/logout")
        {
            std::string token = bearerToken(req);
            if (!token.empty())
            {
                std::lock_guard<std::mutex> lock(sessionMu_);
                sessions_.erase(token);
            }
            sendResponse(sock, 200, "application/json", "{\"ok\":true,\"message\":\"logged out\"}");
            close(sock);
            return;
        }

        if (req.method == "GET" && req.path == "/api/files")
        {
            SessionInfo session;
            if (!requireSession(req, session))
            {
                sendResponse(sock, 401, "application/json", "{\"ok\":false,\"message\":\"auth required\"}");
                close(sock);
                return;
            }

            auto files = catalog_.list();
            std::ostringstream out;
            out << "{\"ok\":true,\"files\":[";
            for (size_t i = 0; i < files.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << "{\"name\":\"" << jsonEscape(files[i].first)
                    << "\",\"owner\":\"" << jsonEscape(files[i].second.owner)
                    << "\",\"size\":" << files[i].second.size << '}';
            }
            out << "]}";
            sendResponse(sock, 200, "application/json", out.str());
            close(sock);
            return;
        }

        if (req.method == "POST" && req.path == "/api/upload")
        {
            SessionInfo session;
            if (!requireSession(req, session))
            {
                sendResponse(sock, 401, "application/json", "{\"ok\":false,\"message\":\"auth required\"}");
                close(sock);
                return;
            }

            auto q = parseQuery(req.query);
            auto it = q.find("name");
            if (it == q.end() || it->second.empty())
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"name required\"}");
                close(sock);
                return;
            }

            bool ok = catalog_.saveFile(it->second, req.body, session.username);
            if (ok)
            {
                sendResponse(sock, 200, "application/json", "{\"ok\":true,\"message\":\"uploaded\"}");
            }
            else
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"upload failed\"}");
            }
            close(sock);
            return;
        }

        if (req.method == "GET" && req.path == "/api/download")
        {
            SessionInfo session;
            if (!requireSession(req, session))
            {
                sendResponse(sock, 401, "application/json", "{\"ok\":false,\"message\":\"auth required\"}");
                close(sock);
                return;
            }

            auto q = parseQuery(req.query);
            auto it = q.find("name");
            if (it == q.end())
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"name required\"}");
                close(sock);
                return;
            }

            std::vector<char> bytes;
            if (!catalog_.loadFile(it->second, bytes))
            {
                sendResponse(sock, 404, "application/json", "{\"ok\":false,\"message\":\"not found\"}");
                close(sock);
                return;
            }

            std::vector<std::string> headers;
            headers.push_back("Content-Disposition: attachment; filename=\"" + it->second + "\"");
            sendBinaryResponse(sock, 200, "application/octet-stream", bytes, headers);
            close(sock);
            return;
        }

        if (req.method == "DELETE" && req.path == "/api/files")
        {
            SessionInfo session;
            if (!requireSession(req, session))
            {
                sendResponse(sock, 401, "application/json", "{\"ok\":false,\"message\":\"auth required\"}");
                close(sock);
                return;
            }

            auto q = parseQuery(req.query);
            auto it = q.find("name");
            if (it == q.end() || it->second.empty())
            {
                sendResponse(sock, 400, "application/json", "{\"ok\":false,\"message\":\"name required\"}");
                close(sock);
                return;
            }

            bool ok = catalog_.removeFile(it->second, session);
            if (ok)
            {
                sendResponse(sock, 200, "application/json", "{\"ok\":true,\"message\":\"deleted\"}");
            }
            else
            {
                sendResponse(sock, 403, "application/json", "{\"ok\":false,\"message\":\"cannot delete\"}");
            }
            close(sock);
            return;
        }

        sendResponse(sock, 404, "application/json", "{\"ok\":false,\"message\":\"not found\"}");
        close(sock);
    }

    int port_;
    fs::path baseDir_;
    AuthStore auth_;
    FileCatalog catalog_;

    std::unordered_map<std::string, SessionInfo> sessions_;
    std::mutex sessionMu_;
};

int main(int argc, char *argv[])
{
    int port = 8080;
    fs::path dataDir = "web_data";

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
        WebServer app(port, dataDir);
        app.run();
    }
    catch (const std::exception &ex)
    {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
