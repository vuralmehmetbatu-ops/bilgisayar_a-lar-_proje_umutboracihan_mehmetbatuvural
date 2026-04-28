#pragma once

#include <arpa/inet.h>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

inline bool sendAll(int sock, const char *data, size_t len)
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

inline bool recvAll(int sock, char *data, size_t len)
{
    size_t received = 0;
    while (received < len)
    {
        ssize_t n = recv(sock, data + received, len - received, 0);
        if (n <= 0)
        {
            return false;
        }
        received += static_cast<size_t>(n);
    }
    return true;
}

inline bool sendLine(int sock, const std::string &line)
{
    std::string payload = line + "\n";
    return sendAll(sock, payload.c_str(), payload.size());
}

inline bool recvLine(int sock, std::string &out)
{
    out.clear();
    char ch = '\0';
    while (true)
    {
        ssize_t n = recv(sock, &ch, 1, 0);
        if (n <= 0)
        {
            return false;
        }
        if (ch == '\n')
        {
            return true;
        }
        out.push_back(ch);
    }
}
