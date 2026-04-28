#include "net_utils.hpp"

#include <arpa/inet.h>
#include <curses.h>
#include <filesystem>
#include <fstream>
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

std::string promptInput(WINDOW *win, int y, int x, const std::string &label, bool hidden = false)
{
    mvwprintw(win, y, x, "%s", label.c_str());
    wclrtoeol(win);
    wrefresh(win);

    echo();
    if (hidden)
    {
        noecho();
    }

    char buf[512] = {0};
    mvwgetnstr(win, y, x + static_cast<int>(label.size()), buf, static_cast<int>(sizeof(buf) - 1));

    if (hidden)
    {
        echo();
    }
    noecho();

    return std::string(buf);
}

void showMessage(WINDOW *win, const std::string &msg)
{
    int h = 0;
    int w = 0;
    getmaxyx(win, h, w);
    mvwprintw(win, h - 3, 2, "%*s", w - 4, " ");
    mvwprintw(win, h - 3, 2, "%s", msg.c_str());
    box(win, 0, 0);
    wrefresh(win);
}

int connectToServer(const std::string &host, int port)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        return -1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, host.c_str(), &serverAddr.sin_addr) <= 0)
    {
        close(sock);
        return -1;
    }

    if (connect(sock, reinterpret_cast<sockaddr *>(&serverAddr), sizeof(serverAddr)) < 0)
    {
        close(sock);
        return -1;
    }

    return sock;
}

bool uploadFile(int sock, const fs::path &localPath, const std::string &remoteName, std::string &outMsg)
{
    if (!fs::exists(localPath))
    {
        outMsg = "Lokal dosya bulunamadi";
        return false;
    }

    uint64_t size = fs::file_size(localPath);
    std::string header = "UPLOAD " + remoteName + " " + std::to_string(size);
    if (!sendLine(sock, header))
    {
        outMsg = "Sunucuya gonderim hatasi";
        return false;
    }

    std::string line;
    if (!recvLine(sock, line))
    {
        outMsg = "Sunucu yanit vermedi";
        return false;
    }
    if (!startsWith(line, "OK"))
    {
        outMsg = line;
        return false;
    }

    std::ifstream in(localPath, std::ios::binary);
    std::vector<char> buffer(4096);
    while (in)
    {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        std::streamsize n = in.gcount();
        if (n > 0 && !sendAll(sock, buffer.data(), static_cast<size_t>(n)))
        {
            outMsg = "Dosya gonderimi kesildi";
            return false;
        }
    }

    if (!recvLine(sock, line))
    {
        outMsg = "Sunucu son yanit vermedi";
        return false;
    }

    outMsg = line;
    return startsWith(line, "OK");
}

bool downloadFile(int sock, const std::string &remoteName, const fs::path &localPath, std::string &outMsg)
{
    if (!sendLine(sock, "DOWNLOAD " + remoteName))
    {
        outMsg = "Sunucuya gonderim hatasi";
        return false;
    }

    std::string line;
    if (!recvLine(sock, line))
    {
        outMsg = "Sunucu yanit vermedi";
        return false;
    }
    if (!startsWith(line, "OK "))
    {
        outMsg = line;
        return false;
    }

    auto parts = split(line);
    if (parts.size() < 2)
    {
        outMsg = "Boyut bilgisi alinamadi";
        return false;
    }

    uint64_t size = 0;
    try
    {
        size = static_cast<uint64_t>(std::stoull(parts[1]));
    }
    catch (...)
    {
        outMsg = "Boyut bilgisi gecersiz";
        return false;
    }

    std::ofstream out(localPath, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        outMsg = "Lokal dosya acilamadi";
        return false;
    }

    std::vector<char> buffer(4096);
    uint64_t remaining = size;
    while (remaining > 0)
    {
        size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, buffer.size()));
        if (!recvAll(sock, buffer.data(), chunk))
        {
            outMsg = "Dosya indirilemedi";
            return false;
        }
        out.write(buffer.data(), static_cast<std::streamsize>(chunk));
        remaining -= chunk;
    }

    outMsg = "OK Dosya indirildi";
    return true;
}

void drawMenu(WINDOW *win, int selected)
{
    werase(win);
    box(win, 0, 0);
    mvwprintw(win, 1, 2, "BIL314 FileShare - Interaktif Istemci");
    mvwprintw(win, 2, 2, "Yon tuslari / j-k ile sec, Enter ile calistir, q ile cikis");

    const char *items[] = {
        "Register",
        "Login",
        "List Files",
        "Upload File",
        "Download File",
        "Delete File",
        "Logout",
        "Quit"};

    for (int i = 0; i < 8; ++i)
    {
        if (i == selected)
        {
            wattron(win, A_REVERSE);
        }
        mvwprintw(win, 4 + i, 4, "%d) %s", i + 1, items[i]);
        if (i == selected)
        {
            wattroff(win, A_REVERSE);
        }
    }

    wrefresh(win);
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

    int sock = connectToServer(host, port);
    if (sock < 0)
    {
        printf("Sunucuya baglanilamadi: %s:%d\n", host.c_str(), port);
        return 1;
    }

    std::string welcome;
    recvLine(sock, welcome);

    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);

    int h = 22;
    int w = 90;
    int y = 1;
    int x = 2;
    WINDOW *win = newwin(h, w, y, x);
    keypad(win, TRUE);

    int selected = 0;
    bool running = true;

    drawMenu(win, selected);
    showMessage(win, welcome);

    while (running)
    {
        int ch = wgetch(win);

        if (ch == 'q' || ch == 'Q')
        {
            sendLine(sock, "QUIT");
            running = false;
            continue;
        }

        if (ch == KEY_UP || ch == 'k')
        {
            selected = (selected + 7) % 8;
            drawMenu(win, selected);
            continue;
        }
        if (ch == KEY_DOWN || ch == 'j')
        {
            selected = (selected + 1) % 8;
            drawMenu(win, selected);
            continue;
        }
        if (ch >= '1' && ch <= '8')
        {
            selected = ch - '1';
            drawMenu(win, selected);
        }

        if (ch != '\n' && ch != KEY_ENTER && ch != 10 && ch != 13)
        {
            continue;
        }

        std::string line;
        if (selected == 0)
        {
            std::string u = promptInput(win, 14, 2, "Kullanici: ");
            std::string p = promptInput(win, 15, 2, "Sifre: ");
            std::string r = promptInput(win, 16, 2, "Rol (user/admin): ");
            sendLine(sock, "REGISTER " + u + " " + p + " " + r);
            if (recvLine(sock, line))
            {
                showMessage(win, line);
            }
        }
        else if (selected == 1)
        {
            std::string u = promptInput(win, 14, 2, "Kullanici: ");
            std::string p = promptInput(win, 15, 2, "Sifre: ");
            sendLine(sock, "LOGIN " + u + " " + p);
            if (recvLine(sock, line))
            {
                showMessage(win, line);
            }
        }
        else if (selected == 2)
        {
            sendLine(sock, "LIST");
            if (!recvLine(sock, line))
            {
                showMessage(win, "Sunucu baglantisi koptu");
                break;
            }
            if (!startsWith(line, "OK "))
            {
                showMessage(win, line);
            }
            else
            {
                auto p = split(line);
                size_t count = 0;
                if (p.size() > 1)
                {
                    count = static_cast<size_t>(std::stoull(p[1]));
                }
                std::string listText = "Dosyalar: ";
                for (size_t i = 0; i < count; ++i)
                {
                    if (recvLine(sock, line))
                    {
                        listText += " | " + line;
                    }
                }
                showMessage(win, listText);
            }
        }
        else if (selected == 3)
        {
            std::string lp = promptInput(win, 14, 2, "Lokal dosya yolu: ");
            std::string rn = promptInput(win, 15, 2, "Sunucuda dosya adi (bos=otomatik): ");
            fs::path p = lp;
            if (rn.empty())
            {
                rn = p.filename().string();
            }
            std::string msg;
            uploadFile(sock, p, rn, msg);
            showMessage(win, msg);
        }
        else if (selected == 4)
        {
            std::string rn = promptInput(win, 14, 2, "Sunucudaki dosya adi: ");
            std::string lp = promptInput(win, 15, 2, "Lokal hedef yol: ");
            std::string msg;
            downloadFile(sock, rn, lp, msg);
            showMessage(win, msg);
        }
        else if (selected == 5)
        {
            std::string rn = promptInput(win, 14, 2, "Silinecek dosya adi: ");
            sendLine(sock, "DELETE " + rn);
            if (recvLine(sock, line))
            {
                showMessage(win, line);
            }
        }
        else if (selected == 6)
        {
            sendLine(sock, "LOGOUT");
            if (recvLine(sock, line))
            {
                showMessage(win, line);
            }
        }
        else if (selected == 7)
        {
            sendLine(sock, "QUIT");
            recvLine(sock, line);
            showMessage(win, line.empty() ? "Cikis" : line);
            running = false;
        }

        drawMenu(win, selected);
    }

    delwin(win);
    endwin();
    close(sock);
    return 0;
}
