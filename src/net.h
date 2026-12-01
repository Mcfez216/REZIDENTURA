// net.h - the little network layer shared by the game and the server (rezserver). Plain TCP, one line per message:
// fields separated by tabs, with tabs, newlines and backslashes escaped. Binary data (a saved game) travels as base64.
// Works on Windows (WinSock) and on Linux/macOS (BSD sockets). No threads: everything is non-blocking and polled.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include <memory>
#include "tls.h"

namespace net {

// ---- the wire format
std::string escape(const std::string& s);
std::string unescape(const std::string& s);
std::string join(const std::vector<std::string>& fields);           // escaped, tab-separated, no newline
std::vector<std::string> split(const std::string& line);           // the reverse
std::vector<std::string> splitSub(const std::string& s, char sep = '\x1f');
std::string joinSub(const std::vector<std::string>& v, char sep = '\x1f');
std::string base64(const std::vector<uint8_t>& data);
std::vector<uint8_t> unbase64(const std::string& s);
std::string sha256hex(const std::string& data);
std::string randomHex(int bytes);
int64_t unixNow();
bool validName(const std::string& n);                               // 3-16 letters, digits, _ and -

// ---- sockets
bool startup();                                                      // WSAStartup on Windows; harmless elsewhere
typedef intptr_t Sock;
const Sock BAD = -1;
Sock listenOn(int port, std::string& err);
Sock acceptFrom(Sock listener, std::string& peer);
Sock connectTo(const std::string& host, int port, std::string& err); // starts a non-blocking connect
void closeSock(Sock s);
void setNonBlocking(Sock s);
/** Waits up to ms for any of the sockets to be readable (or writable, for those in w). Returns the readable ones. */
std::vector<Sock> wait(const std::vector<Sock>& r, const std::vector<Sock>& w, int ms, std::vector<Sock>* writable = nullptr);

std::string sha1raw(const std::string& data);                      // 20 bytes (for the WebSocket handshake only)

/**
 * One connection: buffers what comes in, splits it into lines, and buffers what goes out.
 * The same lines travel either over plain TCP or inside WebSocket messages, so that the game can reach a server behind
 * a web proxy such as a Cloudflare Tunnel. A server's connection is told to sniff(): it answers a WebSocket handshake
 * (or a plain web request, with a page) if one comes, and otherwise speaks plain TCP. A game's connection that calls
 * startWs() sends the handshake first and holds its lines until the server has accepted it.
 */
struct Conn {
    Sock s = BAD;
    std::string in, out;
    bool dead = false;
    std::string why;                                                 // why it died, when the WebSocket handshake failed
    void send(const std::vector<std::string>& fields);
    bool pump();                                                     // read and write what can be; false when closed
    bool line(std::string& l);                                       // the next complete line, if any
    void sniff() { mode = 1; }                                       // server side: WebSocket or plain TCP, as the client speaks
    void startWs(const std::string& host, const std::string& path);  // client side: speak WebSocket
    bool isWs() const { return mode == 2 || mode == 4; }
    int mode = 0;                                                    // 0 plain, 1 sniffing, 2 WebSocket (server), 3 handshaking, 4 WebSocket (client),
                                                                     // 8 a web request waiting for respond(), 9 answered (closing)
    // a web request (mode 8): the server answers it with respond()
    std::string httpMethod, httpPath, httpHead, httpBody, realIp;
    bool viaProxy = false;                                           // it came through a proxy (Cloudflare): the headers said so
    bool secure = false;                                             // and the proxy says the player's side of it was encrypted (https/wss)
    std::string httpHeader(const std::string& name) const;
    void respond(const std::string& status, const std::string& type, const std::string& body, const std::string& extra = "");
    std::string raw, held, key;
    std::shared_ptr<Tls> tls;                                        // an encrypted connection (wss://), if any
    bool startTls(const std::string& host);                          // client side: before anything is sent
    void take(const char* data, size_t n);                           // what came in, decrypted if need be
private:
    void frame(int opcode, const std::string& payload);
    void decode();
};

}  // namespace net
