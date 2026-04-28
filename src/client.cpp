#include "net_utils.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

std::vector<std::string> split(const std::string &s)
{
    std::istringstream iss(s);
    std::vector<std::string> out;
    std::string p;
    while (iss >> p)
    {
        out.push_back(p);
    }
    return out;
}

bool startsWith(const std::string &a, const std::string &b)
{
    return a.rfind(b, 0) == 0;
}

int main(int argc, char *argv[])
{
    std::string host = "127.0.0.1";
    int port = 9090;

    if (argc >= 2)
    {
        host = argv[1];
    }
    if (argc >= 3)
    {
        port = std::stoi(argv[2]);
    }

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        std::cerr << "Soket olusturulamadi\n";
        return 1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, host.c_str(), &serverAddr.sin_addr) <= 0)
    {
        std::cerr << "IP gecersiz\n";
        close(sock);
        return 1;
    }

    if (connect(sock, reinterpret_cast<sockaddr *>(&serverAddr), sizeof(serverAddr)) < 0)
    {
        std::cerr << "Sunucuya baglanilamadi\n";
        close(sock);
        return 1;
    }

    std::string line;
    if (recvLine(sock, line))
    {
        std::cout << line << "\n";
    }

    std::cout << "Komutlar: HELP, REGISTER, LOGIN, LIST, UPLOAD, DOWNLOAD, DELETE, LOGOUT, QUIT\n";

    while (true)
    {
        std::cout << "> ";
        std::string cmd;
        if (!std::getline(std::cin, cmd))
        {
            break;
        }
        if (cmd.empty())
        {
            continue;
        }

        auto parts = split(cmd);
        if (parts.empty())
        {
            continue;
        }

        if (parts[0] == "UPLOAD")
        {
            if (parts.size() != 2)
            {
                std::cout << "Kullanim: UPLOAD <lokal_dosya>\n";
                continue;
            }
            fs::path localPath = parts[1];
            if (!fs::exists(localPath))
            {
                std::cout << "Dosya bulunamadi\n";
                continue;
            }

            uint64_t size = fs::file_size(localPath);
            std::string filename = localPath.filename().string();
            std::string header = "UPLOAD " + filename + " " + std::to_string(size);
            if (!sendLine(sock, header))
            {
                std::cout << "Sunucuya gonderim hatasi\n";
                break;
            }

            if (!recvLine(sock, line))
            {
                std::cout << "Sunucu yanit vermedi\n";
                break;
            }
            if (!startsWith(line, "OK"))
            {
                std::cout << line << "\n";
                continue;
            }

            std::ifstream in(localPath, std::ios::binary);
            std::vector<char> buffer(4096);
            while (in)
            {
                in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                std::streamsize n = in.gcount();
                if (n > 0)
                {
                    if (!sendAll(sock, buffer.data(), static_cast<size_t>(n)))
                    {
                        std::cout << "Dosya gonderimi yarida kesildi\n";
                        close(sock);
                        return 1;
                    }
                }
            }

            if (!recvLine(sock, line))
            {
                std::cout << "Sunucu son yanit vermedi\n";
                break;
            }
            std::cout << line << "\n";
            continue;
        }

        if (parts[0] == "DOWNLOAD")
        {
            if (parts.size() != 3)
            {
                std::cout << "Kullanim: DOWNLOAD <sunucu_dosya_adi> <lokal_hedef>\n";
                continue;
            }

            if (!sendLine(sock, "DOWNLOAD " + parts[1]))
            {
                std::cout << "Sunucuya gonderim hatasi\n";
                break;
            }

            if (!recvLine(sock, line))
            {
                std::cout << "Sunucu yanit vermedi\n";
                break;
            }
            if (!startsWith(line, "OK "))
            {
                std::cout << line << "\n";
                continue;
            }

            uint64_t size = 0;
            try
            {
                size = static_cast<uint64_t>(std::stoull(split(line)[1]));
            }
            catch (...)
            {
                std::cout << "Sunucu boyut bilgisi gecersiz\n";
                continue;
            }

            fs::path outPath = parts[2];
            std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                std::cout << "Lokal dosya acilamadi\n";
                continue;
            }

            std::vector<char> buffer(4096);
            uint64_t remaining = size;
            while (remaining > 0)
            {
                size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, buffer.size()));
                if (!recvAll(sock, buffer.data(), chunk))
                {
                    std::cout << "Dosya indirilemedi\n";
                    close(sock);
                    return 1;
                }
                out.write(buffer.data(), static_cast<std::streamsize>(chunk));
                remaining -= chunk;
            }
            out.close();
            std::cout << "OK Dosya indirildi: " << outPath << "\n";
            continue;
        }

        if (!sendLine(sock, cmd))
        {
            std::cout << "Sunucuya gonderim hatasi\n";
            break;
        }

        if (!recvLine(sock, line))
        {
            std::cout << "Sunucu baglantisi koptu\n";
            break;
        }

        std::cout << line << "\n";

        if (parts[0] == "LIST" && startsWith(line, "OK "))
        {
            auto p = split(line);
            size_t count = 0;
            if (p.size() >= 2)
            {
                count = static_cast<size_t>(std::stoull(p[1]));
            }
            for (size_t i = 0; i < count; ++i)
            {
                if (!recvLine(sock, line))
                {
                    std::cout << "Liste tamamlanamadi\n";
                    close(sock);
                    return 1;
                }
                std::cout << "  " << line << "\n";
            }
        }

        if (parts[0] == "QUIT")
        {
            break;
        }
    }

    close(sock);
    return 0;
}
