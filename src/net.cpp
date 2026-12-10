// net.cpp - see net.h.
#include "net.h"
#include <chrono>
#include <cstring>
#include <random>
#ifdef _WIN32
#ifndef FD_SETSIZE
#define FD_SETSIZE 1024
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#endif

namespace net {

std::string escape(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (char c : s) {
        if (c == '\\') o += "\\\\"; else if (c == '\t') o += "\\t"; else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else o += c;
    }
    return o;
}
std::string unescape(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        char c = s[++i];
        o += c == 't' ? '\t' : c == 'n' ? '\n' : c == 'r' ? '\r' : c;
    }
    return o;
}
std::string join(const std::vector<std::string>& f) {
    std::string o;
    for (size_t i = 0; i < f.size(); i++) { if (i) o += '\t'; o += escape(f[i]); }
    return o;
}
std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) {
        size_t b = line.find('\t', a);
        v.push_back(unescape(line.substr(a, b == std::string::npos ? std::string::npos : b - a)));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return v;
}
std::vector<std::string> splitSub(const std::string& s, char sep) {
    std::vector<std::string> v;
    if (s.empty()) return v;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(sep, a);
        v.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return v;
}
std::string joinSub(const std::vector<std::string>& v, char sep) {
    std::string o;
    for (size_t i = 0; i < v.size(); i++) { if (i) o += sep; o += v[i]; }
    return o;
}

static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string base64(const std::vector<uint8_t>& d) {
    std::string o;
    o.reserve((d.size() + 2) / 3 * 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < d.size() ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0);
        o += B64[(v >> 18) & 63]; o += B64[(v >> 12) & 63];
        o += i + 1 < d.size() ? B64[(v >> 6) & 63] : '=';
        o += i + 2 < d.size() ? B64[v & 63] : '=';
    }
    return o;
}
std::vector<uint8_t> unbase64(const std::string& s) {
    int T[256];
    for (int& x : T) x = -1;
    for (int i = 0; i < 64; i++) T[(unsigned char)B64[i]] = i;
    std::vector<uint8_t> o;
    o.reserve(s.size() * 3 / 4);
    uint32_t v = 0; int bits = 0;
    for (unsigned char c : s) {
        if (T[c] < 0) continue;
        v = (v << 6) | (uint32_t)T[c]; bits += 6;
        if (bits >= 8) { bits -= 8; o.push_back((uint8_t)((v >> bits) & 0xFF)); }
    }
    return o;
}

// SHA-256 (FIPS 180-4), small and dependency-free
std::string sha256hex(const std::string& data) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
        0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<uint8_t> m(data.begin(), data.end());
    uint64_t bitlen = (uint64_t)m.size() * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t)(bitlen >> (i * 8)));
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)m[off + i * 4] << 24 | (uint32_t)m[off + i * 4 + 1] << 16 | (uint32_t)m[off + i * 4 + 2] << 8 | m[off + i * 4 + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    static const char* X = "0123456789abcdef";
    std::string o;
    for (uint32_t v : h) for (int i = 28; i >= 0; i -= 4) o += X[(v >> i) & 15];
    return o;
}
std::string randomHex(int bytes) {
    std::random_device rd;
    std::mt19937_64 g(((uint64_t)rd() << 32) ^ rd() ^ (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count());
    static const char* X = "0123456789abcdef";
    std::string o;
    for (int i = 0; i < bytes * 2; i++) o += X[g() & 15];
    return o;
}
int64_t unixNow() { return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
bool validName(const std::string& n) {
    if (n.size() < 3 || n.size() > 16) return false;
    for (char c : n) if (!(isalnum((unsigned char)c) || c == '_' || c == '-')) return false;
    return true;
}

// ---- sockets
bool startup() {
#ifdef _WIN32
    static bool done = false;
    if (done) return true;
    WSADATA w;
    done = WSAStartup(MAKEWORD(2, 2), &w) == 0;
    return done;
#else
    signal(SIGPIPE, SIG_IGN);
    return true;
#endif
}
static int lastErr() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}
static bool wouldBlock(int e) {
#ifdef _WIN32
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY;
#else
    return e == EWOULDBLOCK || e == EAGAIN || e == EINPROGRESS || e == EINTR;
#endif
}
void closeSock(Sock s) {
    if (s == BAD) return;
#ifdef _WIN32
    closesocket((SOCKET)s);
#else
    close((int)s);
#endif
}
void setNonBlocking(Sock s) {
#ifdef _WIN32
    u_long one = 1;
    ioctlsocket((SOCKET)s, FIONBIO, &one);
#else
    fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int one2 = 1;
    setsockopt((decltype(socket(0, 0, 0)))s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one2, sizeof one2);
}
Sock listenOn(int port, std::string& err) {
    startup();
    auto s = socket(AF_INET, SOCK_STREAM, 0);
    if ((Sock)s == BAD || (intptr_t)s < 0) { err = "socket() failed"; return BAD; }
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (sockaddr*)&a, sizeof a) != 0) { err = "cannot bind port " + std::to_string(port) + " (already in use?)"; closeSock((Sock)s); return BAD; }
    if (listen(s, 64) != 0) { err = "listen() failed"; closeSock((Sock)s); return BAD; }
    setNonBlocking((Sock)s);
    return (Sock)s;
}
Sock acceptFrom(Sock l, std::string& peer) {
    sockaddr_in a;
    socklen_t n = sizeof a;
    auto s = accept((decltype(socket(0, 0, 0)))l, (sockaddr*)&a, &n);
    if ((intptr_t)s < 0 || (Sock)s == BAD) return BAD;
    char buf[64] = "?";
    inet_ntop(AF_INET, &a.sin_addr, buf, sizeof buf);
    peer = buf;
    setNonBlocking((Sock)s);
    return (Sock)s;
}
Sock connectTo(const std::string& host, int port, std::string& err) {
    startup();
    addrinfo hints, *res = nullptr;
    std::memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) { err = "cannot find the server " + host; return BAD; }
    auto s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if ((intptr_t)s < 0) { freeaddrinfo(res); err = "socket() failed"; return BAD; }
    setNonBlocking((Sock)s);
    int r = connect(s, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res);
    if (r != 0 && !wouldBlock(lastErr())) { closeSock((Sock)s); err = "cannot connect to " + host; return BAD; }
    return (Sock)s;
}
std::vector<Sock> wait(const std::vector<Sock>& r, const std::vector<Sock>& w, int ms, std::vector<Sock>* writable) {
    fd_set rs, ws;
    FD_ZERO(&rs); FD_ZERO(&ws);
    intptr_t mx = 0;
    for (Sock s : r) if (s != BAD) { FD_SET((decltype(socket(0, 0, 0)))s, &rs); mx = std::max(mx, s); }
    for (Sock s : w) if (s != BAD) { FD_SET((decltype(socket(0, 0, 0)))s, &ws); mx = std::max(mx, s); }
    timeval tv;
    tv.tv_sec = ms / 1000; tv.tv_usec = (ms % 1000) * 1000;
    std::vector<Sock> out;
    if (select((int)mx + 1, &rs, &ws, nullptr, &tv) <= 0) return out;
    for (Sock s : r) if (s != BAD && FD_ISSET((decltype(socket(0, 0, 0)))s, &rs)) out.push_back(s);
    if (writable) for (Sock s : w) if (s != BAD && FD_ISSET((decltype(socket(0, 0, 0)))s, &ws)) writable->push_back(s);
    return out;
}

// SHA-1 (FIPS 180-4): only for Sec-WebSocket-Accept, as RFC 6455 requires
std::string sha1raw(const std::string& data) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::vector<uint8_t> m(data.begin(), data.end());
    uint64_t bitlen = (uint64_t)m.size() * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t)(bitlen >> (i * 8)));
    auto rotl = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)m[off + i * 4] << 24 | (uint32_t)m[off + i * 4 + 1] << 16 | (uint32_t)m[off + i * 4 + 2] << 8 | m[off + i * 4 + 3];
        for (int i = 16; i < 80; i++) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotl(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string o;
    for (uint32_t v : h) for (int i = 24; i >= 0; i -= 8) o += (char)((v >> i) & 0xFF);
    return o;
}

static const char* WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC11B65";
static std::string lowerStr(std::string x) { for (auto& c : x) c = (char)tolower((unsigned char)c); return x; }
static std::string header(const std::string& head, const std::string& name) {
    std::string lh = lowerStr(head), ln = "\r\n" + lowerStr(name) + ":";
    size_t p = lh.find(ln);
    if (p == std::string::npos) return "";
    p += ln.size();
    size_t e = head.find("\r\n", p);
    std::string v = head.substr(p, e == std::string::npos ? std::string::npos : e - p);
    while (!v.empty() && v.front() == ' ') v.erase(v.begin());
    while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
    return v;
}
std::string Conn::httpHeader(const std::string& name) const { return header(httpHead, name); }
void Conn::respond(const std::string& status, const std::string& type, const std::string& body, const std::string& extra) {
    out += "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\nCache-Control: no-store\r\n"
           "X-Frame-Options: DENY\r\n" + extra + "Connection: close\r\n\r\n" + body;
    mode = 9;                                              // answered: closed once it is sent
}
static std::string b64s(const std::string& x) { return base64(std::vector<uint8_t>(x.begin(), x.end())); }

void Conn::send(const std::vector<std::string>& fields) {
    std::string l = join(fields) + "\n";
    if (mode == 3 || mode == 1) held += l;               // not yet: the handshake is not done
    else if (isWs()) frame(1, l);
    else out += l;
}
void Conn::frame(int opcode, const std::string& payload) {
    bool masked = mode == 3 || mode == 4;                  // a client masks what it sends (RFC 6455, 5.3)
    std::string f;
    f += (char)(0x80 | opcode);
    size_t n = payload.size();
    uint8_t mb = masked ? 0x80 : 0;
    if (n < 126) f += (char)(mb | n);
    else if (n < 65536) { f += (char)(mb | 126); f += (char)(n >> 8); f += (char)(n & 0xFF); }
    else { f += (char)(mb | 127); for (int i = 7; i >= 0; i--) f += (char)((uint64_t)n >> (i * 8)); }
    if (masked) {
        std::string mk = randomHex(4), m4;
        for (int i = 0; i < 4; i++) m4 += (char)strtol(mk.substr(i * 2, 2).c_str(), nullptr, 16);
        f += m4;
        size_t at = f.size();
        f += payload;
        for (size_t i = 0; i < n; i++) f[at + i] ^= m4[i & 3];
    } else f += payload;
    out += f;
}
void Conn::startWs(const std::string& host, const std::string& path) {
    mode = 3;
    std::string k = randomHex(16), kb;
    for (int i = 0; i < 16; i++) kb += (char)strtol(k.substr(i * 2, 2).c_str(), nullptr, 16);
    key = b64s(kb);
    out += "GET " + (path.empty() ? std::string("/") : path) + " HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
           "Sec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: Rezidentura\r\n\r\n";
}
/** What came in, according to the mode: the handshake, WebSocket frames, or plain lines. */
void Conn::decode() {
    if (mode == 1) {                                       // the server: is this a web request?
        if (raw.size() < 5) return;
        bool get = raw.compare(0, 4, "GET ") == 0, postReq = raw.compare(0, 5, "POST ") == 0;
        if (!get && !postReq) { mode = 0; in += raw; raw.clear(); out += held; held.clear(); return; }
        size_t e = raw.find("\r\n\r\n");
        if (e == std::string::npos) { if (raw.size() > 16384) dead = true; return; }
        std::string head = raw.substr(0, e + 2);
        // who is really at the other end: through Cloudflare the connection comes from cloudflared, and the header says
        viaProxy = !header(head, "Cf-Ray").empty() || !header(head, "Cf-Connecting-Ip").empty() || !header(head, "X-Forwarded-For").empty();
        std::string ip = header(head, "Cf-Connecting-Ip");
        if (ip.empty()) { ip = header(head, "X-Forwarded-For"); if (size_t c = ip.find(','); c != std::string::npos) ip = ip.substr(0, c); }
        if (!ip.empty()) realIp = ip;
        secure = lowerStr(header(head, "X-Forwarded-Proto")) == "https" || header(head, "Cf-Visitor").find("https") != std::string::npos;
        std::string k = header(head, "Sec-WebSocket-Key");
        if (k.empty() || lowerStr(header(head, "Upgrade")) != "websocket") {
            // a web request: the whole of it (a form's body too), for the program to answer with respond()
            size_t len = (size_t)atol(header(head, "Content-Length").c_str());
            if (len > (1u << 20)) { dead = true; return; }
            if (raw.size() < e + 4 + len) return;
            httpHead = head;
            httpBody = raw.substr(e + 4, len);
            size_t sp1 = head.find(' '), sp2 = head.find(' ', sp1 + 1);
            httpMethod = head.substr(0, sp1);
            httpPath = sp2 == std::string::npos ? "/" : head.substr(sp1 + 1, sp2 - sp1 - 1);
            raw.clear();
            mode = 8;
            return;
        }
        raw.erase(0, e + 4);
        out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + b64s(sha1raw(k + WS_GUID)) + "\r\n\r\n";
        mode = 2;
        std::string h = held; held.clear();
        if (!h.empty()) frame(1, h);
    }
    if (mode == 3) {                                       // the game: has the server accepted?
        size_t e = raw.find("\r\n\r\n");
        if (e == std::string::npos) { if (raw.size() > 16384) dead = true; return; }
        std::string head = raw.substr(0, e + 2);
        raw.erase(0, e + 4);
        size_t sp = head.find(' ');
        std::string code = sp == std::string::npos ? "" : head.substr(sp + 1, 3);
        if (code != "101" || header(head, "Sec-WebSocket-Accept") != b64s(sha1raw(key + WS_GUID))) {
            why = code == "101" ? "the server's answer to the handshake was wrong" : "the web server answered " + (code.empty() ? std::string("nothing useful") : code) + " instead of opening the connection";
            dead = true;
            return;
        }
        mode = 4;
        std::string h = held; held.clear();
        if (!h.empty()) frame(1, h);
    }
    if (mode == 0) { in += raw; raw.clear(); return; }
    while (isWs()) {                                       // frames
        if (raw.size() < 2) return;
        uint8_t b0 = (uint8_t)raw[0], b1 = (uint8_t)raw[1];
        int op = b0 & 0x0F;
        bool masked = b1 & 0x80;
        uint64_t n = b1 & 0x7F;
        size_t p = 2;
        if (n == 126) { if (raw.size() < 4) return; n = (uint64_t)(uint8_t)raw[2] << 8 | (uint8_t)raw[3]; p = 4; }
        else if (n == 127) { if (raw.size() < 10) return; n = 0; for (int i = 0; i < 8; i++) n = n << 8 | (uint8_t)raw[2 + i]; p = 10; }
        if (n > (64u << 20)) { dead = true; return; }
        size_t need = p + (masked ? 4 : 0) + (size_t)n;
        if (raw.size() < need) return;
        std::string pl = raw.substr(p + (masked ? 4 : 0), (size_t)n);
        if (masked) for (size_t i = 0; i < pl.size(); i++) pl[i] ^= raw[p + (i & 3)];
        raw.erase(0, need);
        if (op == 0 || op == 1 || op == 2) in += pl;       // the lines, in order, however the messages were cut
        else if (op == 8) { frame(8, ""); dead = true; return; }
        else if (op == 9) frame(10, pl);                   // ping: pong
    }
}

bool Conn::startTls(const std::string& host) {
    tls = tlsClient(host);
    if (!tls) { why = "this build of the game cannot make secure connections"; return false; }
    if (tls->failed) { why = tls->err; return false; }
    return true;
}
void Conn::take(const char* data, size_t n) {
    if (mode == 0) in.append(data, n); else { raw.append(data, n); decode(); }
}
bool Conn::pump() {
    if (dead || s == BAD) return false;
    char buf[65536];
    for (int k = 0; k < 64; k++) {
        int n = (int)recv((decltype(socket(0, 0, 0)))s, buf, sizeof buf, 0);
        if (n > 0) {
            if (tls) {                                     // through the encryption first
                tls->feed(buf, (size_t)n);
                if (tls->failed) { why = tls->err; dead = true; return false; }
                if (!tls->plain.empty()) { std::string p; p.swap(tls->plain); take(p.data(), p.size()); }
            } else take(buf, (size_t)n);
            if (dead) return false;
            if (in.size() > (64u << 20) || raw.size() > (80u << 20)) { dead = true; return false; }
            continue;
        }
        if (n == 0) { dead = true; return false; }
        if (!wouldBlock(lastErr())) { dead = true; return false; }
        break;
    }
    std::string* wire = &out;
    if (tls) {                                             // what goes out is encrypted, once the handshake is done
        if (tls->ready() && !out.empty()) { tls->encrypt(out); out.clear(); }
        if (tls->failed) { why = tls->err; dead = true; return false; }
        wire = &tls->wire;
    }
    while (!wire->empty()) {
        int n = (int)::send((decltype(socket(0, 0, 0)))s, wire->data(), (int)std::min<size_t>(wire->size(), 1 << 20), 0);
        if (n > 0) { wire->erase(0, (size_t)n); continue; }
        if (n < 0 && !wouldBlock(lastErr())) { dead = true; return false; }
        break;
    }
    if (mode == 9 && out.empty()) { dead = true; return false; }      // a web page, sent: done
    return true;
}
bool Conn::line(std::string& l) {
    size_t p = in.find('\n');
    if (p == std::string::npos) return false;
    l = in.substr(0, p);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    in.erase(0, p + 1);
    return true;
}

}  // namespace net
