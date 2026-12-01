// tls.h - an encrypted connection for the game (wss://, through Cloudflare): the game is the client, Cloudflare the
// server. On Windows: Schannel, part of Windows (no library to ship), which checks the certificate against Windows'
// own trusted roots and the host's name. In the Linux test build (REZ_OPENSSL): OpenSSL, so that the same code paths
// are tested. Elsewhere (the world server, which never needs it): not available, and the game falls back to ws://.
//
// Bytes from the network go in with feed(); what the other side sent comes out of plain. What the program wants to
// send goes in with encrypt() once ready(); what must go on the network is in wire.
#pragma once
#include <memory>
#include <string>

namespace net {
struct Tls {
    virtual ~Tls() {}
    std::string wire;                       // to send on the socket
    std::string plain;                      // decrypted, for the program
    std::string err;                        // why it failed
    bool failed = false;
    virtual bool ready() const = 0;
    virtual void feed(const char* data, size_t n) = 0;
    virtual void encrypt(const std::string& data) = 0;
};
/** A client's TLS session to host (the name the certificate must carry). nullptr if TLS is not built in. */
std::shared_ptr<Tls> tlsClient(const std::string& host);
}
