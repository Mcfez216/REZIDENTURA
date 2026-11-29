// net.h - the little network layer shared by the game and the server (rezserver). Plain TCP, one line per message:
// fields separated by tabs, with tabs, newlines and backslashes escaped. Binary data (a saved game) travels as base64.
// Works on Windows (WinSock) and on Linux/macOS (BSD sockets). No threads: everything is non-blocking and polled.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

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

/** One connection: buffers what comes in, splits it into lines, and buffers what goes out. */
struct Conn {
    Sock s = BAD;
    std::string in, out;
    bool dead = false;
    void send(const std::vector<std::string>& fields) { out += join(fields) + "\n"; }
    bool pump();                                                     // read and write what can be; false when closed
    bool line(std::string& l);                                       // the next complete line, if any
};

}  // namespace net
