// tls.cpp - see tls.h.
#include "tls.h"
#include <cstring>
#include <vector>

#if defined(_WIN32)
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <windows.h>
#include <security.h>
#include <schannel.h>
#include <sspi.h>

namespace net {
struct SchannelTls : Tls {
    CredHandle cred{};
    CtxtHandle ctx{};
    bool haveCred = false, haveCtx = false, done = false;
    SecPkgContext_StreamSizes sizes{};
    std::string host, in;                    // in: what came from the network, not yet used
    ~SchannelTls() override { if (haveCtx) DeleteSecurityContext(&ctx); if (haveCred) FreeCredentialsHandle(&cred); }
    bool ready() const override { return done && !failed; }
    void fail(const std::string& why) { failed = true; err = why; }
    static std::wstring wide(const std::string& s) { std::wstring w(s.begin(), s.end()); return w; }
    void start() {
        SCHANNEL_CRED sc{};
        sc.dwVersion = SCHANNEL_CRED_VERSION;
        sc.dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_USE_STRONG_CRYPTO | SCH_CRED_NO_DEFAULT_CREDS;
        SECURITY_STATUS st = AcquireCredentialsHandleW(nullptr, (LPWSTR)UNISP_NAME_W, SECPKG_CRED_OUTBOUND, nullptr, &sc, nullptr, nullptr, &cred, nullptr);
        if (st != SEC_E_OK) { fail("Windows would not start a secure connection"); return; }
        haveCred = true;
        step(true);
    }
    /** One turn of the handshake: whatever has come in, and whatever must go out. */
    void step(bool first) {
        const DWORD flags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_EXTENDED_ERROR;
        while (!failed && !done) {
            SecBuffer ib[2] = {}, ob[1] = {};
            ib[0].BufferType = SECBUFFER_TOKEN; ib[0].pvBuffer = in.empty() ? nullptr : &in[0]; ib[0].cbBuffer = (unsigned long)in.size();
            ib[1].BufferType = SECBUFFER_EMPTY;
            ob[0].BufferType = SECBUFFER_TOKEN;
            SecBufferDesc id{SECBUFFER_VERSION, 2, ib}, od{SECBUFFER_VERSION, 1, ob};
            DWORD outFlags = 0;
            std::wstring target = wide(host);
            SECURITY_STATUS st = InitializeSecurityContextW(&cred, first ? nullptr : &ctx, (SEC_WCHAR*)target.c_str(), flags, 0, 0, first ? nullptr : &id, 0, first ? &ctx : nullptr, &od, &outFlags, nullptr);
            if (first) haveCtx = true;
            first = false;
            if (ob[0].pvBuffer && ob[0].cbBuffer) { wire.append((const char*)ob[0].pvBuffer, ob[0].cbBuffer); FreeContextBuffer(ob[0].pvBuffer); }
            if (st == SEC_E_INCOMPLETE_MESSAGE) return;                    // more from the network first
            if (st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED) {
                if (ib[1].BufferType == SECBUFFER_EXTRA && ib[1].cbBuffer) in = in.substr(in.size() - ib[1].cbBuffer); else in.clear();
                if (st == SEC_E_OK) {
                    done = true;
                    if (QueryContextAttributesW(&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes) != SEC_E_OK) fail("the secure connection could not be measured");
                    if (!in.empty()) decrypt();
                    return;
                }
                if (in.empty()) return;                                   // wait for the server's next message
                continue;
            }
            fail(st == SEC_E_UNTRUSTED_ROOT || st == SEC_E_CERT_UNKNOWN || st == SEC_E_WRONG_PRINCIPAL || st == SEC_E_CERT_EXPIRED ? "the server's certificate could not be trusted" : "the secure handshake failed");
            return;
        }
    }
    void decrypt() {
        while (!failed && !in.empty()) {
            SecBuffer b[4] = {};
            b[0].BufferType = SECBUFFER_DATA; b[0].pvBuffer = &in[0]; b[0].cbBuffer = (unsigned long)in.size();
            for (int i = 1; i < 4; i++) b[i].BufferType = SECBUFFER_EMPTY;
            SecBufferDesc d{SECBUFFER_VERSION, 4, b};
            SECURITY_STATUS st = DecryptMessage(&ctx, &d, 0, nullptr);
            if (st == SEC_E_INCOMPLETE_MESSAGE) return;
            if (st != SEC_E_OK && st != SEC_I_RENEGOTIATE) { if (st == SEC_I_CONTEXT_EXPIRED) fail("the connection was closed"); else fail("the secure connection broke"); return; }
            std::string extra;
            for (int i = 1; i < 4; i++) {
                if (b[i].BufferType == SECBUFFER_DATA) plain.append((const char*)b[i].pvBuffer, b[i].cbBuffer);
                if (b[i].BufferType == SECBUFFER_EXTRA) extra.assign((const char*)b[i].pvBuffer, b[i].cbBuffer);
            }
            in = extra;
            if (st == SEC_I_RENEGOTIATE) { done = false; step(false); }   // TLS 1.3 sends tickets after the handshake: Schannel wants them read this way
        }
    }
    void feed(const char* data, size_t n) override {
        if (failed) return;
        in.append(data, n);
        if (!done) step(false); else decrypt();
    }
    void encrypt(const std::string& data) override {
        if (!ready()) return;
        size_t off = 0;
        while (off < data.size()) {
            size_t n = std::min<size_t>(data.size() - off, sizes.cbMaximumMessage);
            std::string buf(sizes.cbHeader + n + sizes.cbTrailer, '\0');
            memcpy(&buf[sizes.cbHeader], data.data() + off, n);
            SecBuffer b[4] = {};
            b[0].BufferType = SECBUFFER_STREAM_HEADER; b[0].pvBuffer = &buf[0]; b[0].cbBuffer = sizes.cbHeader;
            b[1].BufferType = SECBUFFER_DATA; b[1].pvBuffer = &buf[sizes.cbHeader]; b[1].cbBuffer = (unsigned long)n;
            b[2].BufferType = SECBUFFER_STREAM_TRAILER; b[2].pvBuffer = &buf[sizes.cbHeader + n]; b[2].cbBuffer = sizes.cbTrailer;
            b[3].BufferType = SECBUFFER_EMPTY;
            SecBufferDesc d{SECBUFFER_VERSION, 4, b};
            if (EncryptMessage(&ctx, 0, &d, 0) != SEC_E_OK) { fail("could not encrypt"); return; }
            wire.append(buf.data(), b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer);
            off += n;
        }
    }
};
std::shared_ptr<Tls> tlsClient(const std::string& host) {
    auto t = std::make_shared<SchannelTls>();
    t->host = host;
    t->start();
    return t;
}
}  // namespace net

#elif defined(REZ_OPENSSL)
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <cstdlib>

namespace net {
struct OpenTls : Tls {
    SSL_CTX* ctx = nullptr;
    SSL* ssl = nullptr;
    BIO *rb = nullptr, *wb = nullptr;
    bool done = false;
    ~OpenTls() override { if (ssl) SSL_free(ssl); if (ctx) SSL_CTX_free(ctx); }
    bool ready() const override { return done && !failed; }
    void pullWire() { char b[16384]; int n; while ((n = BIO_read(wb, b, sizeof b)) > 0) wire.append(b, (size_t)n); }
    void pump() {
        if (!done) {
            int r = SSL_do_handshake(ssl);
            if (r == 1) done = true;
            else { int e = SSL_get_error(ssl, r); if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) { failed = true; err = SSL_get_verify_result(ssl) != X509_V_OK ? "the server's certificate could not be trusted" : "the secure handshake failed"; } }
        }
        if (done) { char b[16384]; int n; while ((n = SSL_read(ssl, b, sizeof b)) > 0) plain.append(b, (size_t)n); }
        pullWire();
    }
    void feed(const char* data, size_t n) override { if (failed) return; BIO_write(rb, data, (int)n); pump(); }
    void encrypt(const std::string& data) override { if (!ready() || data.empty()) return; SSL_write(ssl, data.data(), (int)data.size()); pullWire(); }
};
std::shared_ptr<Tls> tlsClient(const std::string& host) {
    auto t = std::make_shared<OpenTls>();
    t->ctx = SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_verify(t->ctx, SSL_VERIFY_PEER, nullptr);
    if (const char* ca = getenv("REZ_TLS_CA")) SSL_CTX_load_verify_locations(t->ctx, ca, nullptr);     // (the tests' own certificate authority)
    else SSL_CTX_set_default_verify_paths(t->ctx);
    t->ssl = SSL_new(t->ctx);
    t->rb = BIO_new(BIO_s_mem()); t->wb = BIO_new(BIO_s_mem());
    SSL_set_bio(t->ssl, t->rb, t->wb);
    SSL_set_tlsext_host_name(t->ssl, host.c_str());
    SSL_set1_host(t->ssl, host.c_str());
    SSL_set_connect_state(t->ssl);
    t->pump();
    return t;
}
}  // namespace net

#else
namespace net {
std::shared_ptr<Tls> tlsClient(const std::string&) { return nullptr; }
}
#endif
