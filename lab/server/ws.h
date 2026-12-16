// Coop Lab: a minimal WebSocket server (RFC 6455): the handshake, frames in
// and out. One thread per client; the caller gives the session's loop.
#pragma once
#include <string>
#include <cstring>
#include <cstdint>
#include <functional>
#include <thread>
#include <mutex>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace ws {

inline std::string Sha1(const std::string &in) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string m = in;
    uint64_t bits = (uint64_t)in.size() * 8;
    m += (char)0x80;
    while (m.size() % 64 != 56) m += (char)0;
    for (int k = 7; k >= 0; k--) m += (char)(bits >> (k * 8));
    auto rol = [](uint32_t v, int s) { return (v << s) | (v >> (32 - s)); };
    for (size_t c = 0; c < m.size(); c += 64) {
        uint32_t w[80];
        for (int k = 0; k < 16; k++)
            w[k] = (uint8_t)m[c + k * 4] << 24 | (uint8_t)m[c + k * 4 + 1] << 16 | (uint8_t)m[c + k * 4 + 2] << 8 | (uint8_t)m[c + k * 4 + 3];
        for (int k = 16; k < 80; k++) w[k] = rol(w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16], 1);
        uint32_t a = h[0], b = h[1], cc = h[2], d = h[3], e = h[4];
        for (int k = 0; k < 80; k++) {
            uint32_t f, kk;
            if (k < 20) f = (b & cc) | (~b & d), kk = 0x5A827999;
            else if (k < 40) f = b ^ cc ^ d, kk = 0x6ED9EBA1;
            else if (k < 60) f = (b & cc) | (b & d) | (cc & d), kk = 0x8F1BBCDC;
            else f = b ^ cc ^ d, kk = 0xCA62C1D6;
            uint32_t t = rol(a, 5) + f + e + kk + w[k];
            e = d, d = cc, cc = rol(b, 30), b = a, a = t;
        }
        h[0] += a, h[1] += b, h[2] += cc, h[3] += d, h[4] += e;
    }
    std::string out;
    for (int k = 0; k < 5; k++)
        for (int s = 3; s >= 0; s--) out += (char)(h[k] >> (s * 8));
    return out;
}
inline std::string B64(const std::string &s) {
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < s.size(); i += 3) {
        uint32_t v = (uint8_t)s[i] << 16 | (uint8_t)s[i + 1] << 8 | (uint8_t)s[i + 2];
        o += t[v >> 18], o += t[(v >> 12) & 63], o += t[(v >> 6) & 63], o += t[v & 63];
    }
    if (i + 1 == s.size()) {
        uint32_t v = (uint8_t)s[i] << 16;
        o += t[v >> 18], o += t[(v >> 12) & 63], o += "==";
    } else if (i + 2 == s.size()) {
        uint32_t v = (uint8_t)s[i] << 16 | (uint8_t)s[i + 1] << 8;
        o += t[v >> 18], o += t[(v >> 12) & 63], o += t[(v >> 6) & 63], o += '=';
    }
    return o;
}

struct Conn {
    int fd;
    std::mutex wl; // (writes from two threads)
    bool open = true;
    bool SendRaw(const void *p, size_t n) {
        const char *c = (const char *)p;
        while (n) {
            ssize_t k = ::send(fd, c, n, MSG_NOSIGNAL);
            if (k <= 0) return open = false;
            c += k, n -= (size_t)k;
        }
        return true;
    }
    // one frame: op 1 text, 2 binary; head (optional) then body
    bool Send(int op, const void *head, size_t hn, const void *body, size_t bn) {
        std::lock_guard<std::mutex> l(wl);
        if (!open) return false;
        uint8_t h[10];
        size_t n = hn + bn, k = 0;
        h[k++] = (uint8_t)(0x80 | op);
        if (n < 126) h[k++] = (uint8_t)n;
        else if (n < 65536) h[k++] = 126, h[k++] = (uint8_t)(n >> 8), h[k++] = (uint8_t)n;
        else {
            h[k++] = 127;
            for (int s = 7; s >= 0; s--) h[k++] = (uint8_t)((uint64_t)n >> (s * 8));
        }
        return SendRaw(h, k) && (!hn || SendRaw(head, hn)) && (!bn || SendRaw(body, bn));
    }
    bool Text(const std::string &s) { return Send(1, nullptr, 0, s.data(), s.size()); }
    bool RecvN(void *p, size_t n) {
        char *c = (char *)p;
        while (n) {
            ssize_t k = ::recv(fd, c, n, 0);
            if (k <= 0) return open = false;
            c += k, n -= (size_t)k;
        }
        return true;
    }
    // the next message (text or binary); false: closed
    bool Recv(std::string &out) {
        out.clear();
        for (;;) {
            uint8_t h[2];
            if (!RecvN(h, 2)) return false;
            int op = h[0] & 15;
            uint64_t n = h[1] & 127;
            if (n == 126) {
                uint8_t e[2];
                if (!RecvN(e, 2)) return false;
                n = e[0] << 8 | e[1];
            } else if (n == 127) {
                uint8_t e[8];
                if (!RecvN(e, 8)) return false;
                n = 0;
                for (int k = 0; k < 8; k++) n = n << 8 | e[k];
            }
            uint8_t mk[4] = {0, 0, 0, 0};
            if (h[1] & 128 && !RecvN(mk, 4)) return false;
            if (n > (16u << 20)) return open = false;
            std::string b(n, '\0');
            if (n && !RecvN(b.data(), n)) return false;
            for (size_t k = 0; k < n; k++) b[k] ^= mk[k & 3];
            if (op == 8) return open = false;
            if (op == 9) { Send(10, nullptr, 0, b.data(), b.size()); continue; }
            if (op == 10) continue;
            out += b;
            if (h[0] & 0x80) return true;
        }
    }
};

// listen on port; each client: the handshake, then session(conn) on its thread
inline void Serve(int port, std::function<void(Conn &)> session) {
    int s = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(s, (sockaddr *)&a, sizeof a) < 0 || ::listen(s, 8) < 0) {
        perror("cooplab: websocket");
        return;
    }
    for (;;) {
        int c = ::accept(s, nullptr, nullptr);
        if (c < 0) continue;
        std::thread([c, session] {
            int one1 = 1;
            setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one1, sizeof one1);
            int big = 4 << 20;
            setsockopt(c, SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
            std::string req;
            char buf[2048];
            while (req.find("\r\n\r\n") == std::string::npos && req.size() < 16384) {
                ssize_t k = ::recv(c, buf, sizeof buf, 0);
                if (k <= 0) { ::close(c); return; }
                req.append(buf, (size_t)k);
            }
            std::string key;
            size_t p = req.find("Sec-WebSocket-Key:");
            if (p == std::string::npos) p = req.find("sec-websocket-key:");
            if (p != std::string::npos) {
                p += 18;
                while (req[p] == ' ') p++;
                key = req.substr(p, req.find("\r\n", p) - p);
            }
            if (key.empty()) { ::close(c); return; }
            std::string acc = B64(Sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
            std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acc + "\r\n\r\n";
            Conn cn{c};
            if (cn.SendRaw(resp.data(), resp.size())) session(cn);
            ::shutdown(c, SHUT_RDWR);
            ::close(c);
        }).detach();
    }
}

} // namespace ws
