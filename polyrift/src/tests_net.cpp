// The network self-test (part of --selftest): a real net::Server on a free port of this machine,
// and plain sockets that talk to it the way browsers, broken clients and attackers would. Checks
// the static files (no way out of the public folder), the HTTP and WebSocket handshakes, how
// frames are read (messages in pieces too), and the limits: --max-per-ip, the total of sockets, messages a second, idle
// and slow connections, and --trust-proxy.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "net.hpp"
#include "tests.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
namespace {
using raw_t = SOCKET;
const raw_t BAD_SOCK = INVALID_SOCKET;
void closeRaw(raw_t s) { closesocket(s); }
bool blocked() { return WSAGetLastError() == WSAEWOULDBLOCK; }
void nonBlocking(raw_t s) { u_long m = 1; ioctlsocket(s, FIONBIO, &m); }
const int SEND_FLAGS = 0;
}  // namespace
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>
namespace {
using raw_t = int;
const raw_t BAD_SOCK = -1;
void closeRaw(raw_t s) { ::close(s); }
bool blocked() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
void nonBlocking(raw_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#ifdef MSG_NOSIGNAL
const int SEND_FLAGS = MSG_NOSIGNAL;
#else
const int SEND_FLAGS = 0;
#endif
}  // namespace
#endif

namespace {

int64_t msNow() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// One client socket. `got` is everything the server has sent it; `closed` once the server hung up.
struct Peer {
    raw_t fd = BAD_SOCK;
    std::string got;
    bool closed = false;
    bool reset = false;   // ...and not in an orderly way: Windows then throws away what had arrived but was not read yet
    int slowMs = 0;       // take at most 16 KB in this many milliseconds (0: whatever there is)
    int64_t tookAt = 0;
    Peer() = default;
    Peer(const Peer&) = delete;
    Peer& operator=(const Peer&) = delete;
    ~Peer() { shut(); }
    void shut() {
        if (fd != BAD_SOCK) closeRaw(fd);
        fd = BAD_SOCK;
    }
    void drain() {  // read whatever has arrived, without waiting
        if (fd == BAD_SOCK || closed) return;
        if (slowMs && msNow() - tookAt < slowMs) return;
        tookAt = msNow();
        char buf[16384];
        for (;;) {
            const int n = int(::recv(fd, buf, int(sizeof(buf)), 0));
            if (n > 0) { got.append(buf, size_t(n)); if (slowMs) return; continue; }
            if (n == 0 || !blocked()) closed = true;  // an orderly close, or a reset
            if (n != 0 && closed) reset = true;
            return;
        }
    }
};

// The test bench: the server, what its callbacks saw, and ways to drive it.
struct Bench {
    net::Server server;
    std::vector<std::string> opened;    // "ip path" of every WebSocket the server accepted
    std::vector<std::string> messages;  // every WebSocket message it was handed, in order
    int closes = 0;
    std::vector<std::unique_ptr<Peer>> peers;

    Bench() {
        server.onOpen = [this](net::Conn& c) { opened.push_back(c.ip + " " + c.path); };
        server.onClose = [this](net::Conn&) { closes++; };
        server.onMessage = [this](net::Conn& c, const uint8_t* d, size_t n) {
            std::string m((const char*)d, n);
            messages.push_back(m);
            if (m.rfind("echo:", 0) == 0) server.send(c, std::string(size_t(std::atoi(m.c_str() + 5)), 'e'), true);
        };
        server.onStatus = [] { return std::string("{\"players\":0}"); };
    }

    // Let the server and every client run for up to `ms` milliseconds, or until `done` says so.
    void pump(int ms, const std::function<bool()>& done = nullptr) {
        const int64_t end = msNow() + ms;
        for (;;) {
            server.poll(1);
            for (auto& p : peers) p->drain();
            if ((done && done()) || msNow() >= end) return;
        }
    }
    Peer& connect(int rcvbuf = 0) {  // rcvbuf: a small receive buffer, so the kernel holds little of what is not read
        peers.push_back(std::make_unique<Peer>());
        Peer& p = *peers.back();
        p.fd = (raw_t)::socket(AF_INET, SOCK_STREAM, 0);
        if (rcvbuf > 0 && p.fd != BAD_SOCK) setsockopt(p.fd, SOL_SOCKET, SO_RCVBUF, (const char*)&rcvbuf, sizeof(rcvbuf));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(uint16_t(server.port()));
        a.sin_addr.s_addr = htonl(0x7f000001);  // 127.0.0.1
        if (p.fd == BAD_SOCK || ::connect(p.fd, (sockaddr*)&a, sizeof(a)) != 0) p.closed = true;
        else nonBlocking(p.fd);
        pump(5);  // (the server accepts it, or refuses it at once)
        return p;
    }
    // Send everything, letting the server read while the socket is full.
    void write(Peer& p, const std::string& data) {
        size_t at = 0;
        const int64_t end = msNow() + 5000;
        while (at < data.size() && !p.closed && msNow() < end) {
            const int n = int(::send(p.fd, data.data() + at, int(std::min<size_t>(data.size() - at, 1 << 16)), SEND_FLAGS));
            if (n > 0) at += size_t(n);
            else if (blocked()) pump(2);
            else p.closed = true;
        }
    }
    // A plain HTTP request; returns what came back once the server has closed the connection.
    std::string request(const std::string& raw, int ms = 1000) {
        Peer& p = connect();
        write(p, raw);
        pump(ms, [&] { return p.closed; });
        return p.got;
    }
    std::string get(const std::string& path) { return request("GET " + path + " HTTP/1.1\r\nHost: localhost\r\n\r\n"); }
    // A WebSocket handshake (RFC 6455's example key). On success the 101 answer is taken out of `got`.
    Peer& upgrade(const std::string& path = "/ws/1", const std::string& extra = "") {
        Peer& p = connect();
        write(p, "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" + extra + "\r\n");
        pump(1000, [&] { return p.closed || p.got.find("\r\n\r\n") != std::string::npos; });
        if (p.got.rfind("HTTP/1.1 101", 0) == 0) p.got.erase(0, p.got.find("\r\n\r\n") + 4);
        return p;
    }
    void closeAll() {
        for (auto& p : peers) p->shut();
        peers.clear();
        pump(30);  // (the server notices and lets the sockets go)
    }
};

// A frame as a browser sends it: masked, with the shortest length that fits unless `lenBytes` says otherwise.
std::string frame(int opcode, const std::string& payload, bool fin = true, bool masked = true, int lenBytes = 0) {
    std::string f;
    f.push_back(char((fin ? 0x80 : 0) | opcode));
    const uint64_t n = payload.size();
    const int lb = lenBytes ? lenBytes : n < 126 ? 1 : n < 65536 ? 2 : 8;
    const char m = masked ? char(0x80) : char(0);
    if (lb == 1) f.push_back(char(m | char(n)));
    else if (lb == 2) { f.push_back(char(m | 126)); f.push_back(char(n >> 8)); f.push_back(char(n & 255)); }
    else { f.push_back(char(m | 127)); for (int i = 7; i >= 0; i--) f.push_back(char((n >> (i * 8)) & 255)); }
    const uint8_t key[4] = {0x37, 0xfa, 0x21, 0x3d};
    if (masked) for (uint8_t k : key) f.push_back(char(k));
    for (size_t i = 0; i < n; i++) f.push_back(masked ? char(uint8_t(payload[i]) ^ key[i & 3]) : payload[i]);
    return f;
}
// Just the head of a frame that claims `len` bytes (64-bit length form).
std::string bigHead(uint64_t len) {
    std::string f = {char(0x82), char(0x80 | 127)};
    for (int i = 7; i >= 0; i--) f.push_back(char((len >> (i * 8)) & 255));
    return f + std::string("\x01\x02\x03\x04", 4);
}

// The frames a server sent (unmasked, as servers send them). Stops at an incomplete one.
struct Frame { int opcode; std::string payload; int lenBytes; };
std::vector<Frame> frames(const std::string& s) {
    std::vector<Frame> out;
    size_t at = 0;
    while (s.size() - at >= 2) {
        const uint8_t* p = (const uint8_t*)s.data() + at;
        uint64_t n = p[1] & 0x7f;
        size_t hl = 2;
        int lb = 1;
        if (n == 126) { if (s.size() - at < 4) break; n = (uint64_t(p[2]) << 8) | p[3]; hl = 4; lb = 2; }
        else if (n == 127) { if (s.size() - at < 10) break; n = 0; for (int i = 0; i < 8; i++) n = (n << 8) | p[2 + i]; hl = 10; lb = 8; }
        if (s.size() - at < hl + n) break;
        out.push_back({p[0] & 0x0f, s.substr(at + hl, size_t(n)), lb});
        at += hl + size_t(n);
    }
    return out;
}

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
std::string bodyOf(const std::string& r) {
    const size_t e = r.find("\r\n\r\n");
    return e == std::string::npos ? "" : r.substr(e + 4);
}
int count(const std::string& s, const std::string& part) {
    int n = 0;
    for (size_t p = s.find(part); p != std::string::npos; p = s.find(part, p + 1)) n++;
    return n;
}

}  // namespace

int netSelfTest() {
    int bad = 0;
    auto fail = [&](const std::string& what) { std::printf("NETWORK TEST FAILED: %s\n", what.c_str()); bad++; };
    namespace fs = std::filesystem;

    // A public folder with two files, and a secret beside it that must never be served.
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / ("polyrift-selftest-" + std::to_string(std::random_device{}()) + "-" + std::to_string(msNow()));
    fs::create_directories(root / "public" / "sub", ec);
    const std::string index = "<!doctype html><title>selftest</title>", sub = "sub file", secret = "SECRET-7f3a9c";
    std::ofstream(root / "public" / "index.html", std::ios::binary) << index;
    std::ofstream(root / "public" / "sub" / "a.txt", std::ios::binary) << sub;
    std::ofstream(root / "secret.txt", std::ios::binary) << secret;
    if (ec) { fail("a temporary folder can be made (" + ec.message() + ")"); return bad; }

    int requests = 0, frameChecks = 0, originChecks = 0;
    for (const char* address : {"127.0.0.1:8080", "127.0.0.1x", "127.0.0.256", "127.0.0", "localhost", ""}) {
        net::Server s;
        if (s.listen(0, (root / "public").string(), address)) {
            fail(std::string("--bind takes an IPv4 address and nothing after it (") + address + ")");
            s.shutdown();
        }
    }
    {
        Bench b;
        b.server.maxPerIp = 0;
        if (!b.server.listen(0, (root / "public").string(), "127.0.0.1") || b.server.port() == 0) {
            fail("the server listens on a free port of 127.0.0.1");
            fs::remove_all(root, ec);
            return bad;
        }

        // ---- static files
        std::string r = b.get("/");
        requests++;
        if (!startsWith(r, "HTTP/1.1 200 OK") || r.find("Content-Type: text/html") == std::string::npos || bodyOf(r) != index) fail("GET / serves index.html");
        r = b.get("/sub/a.txt?cache=1");
        requests++;
        if (!startsWith(r, "HTTP/1.1 200 OK") || bodyOf(r) != sub) fail("a file in a subfolder is served, and the query string is ignored");
        r = b.get("/status");
        requests++;
        if (!startsWith(r, "HTTP/1.1 200 OK") || r.find("application/json") == std::string::npos || bodyOf(r) != "{\"players\":0}") fail("GET /status answers with the status JSON");
        r = b.get("/status?x=1");
        requests++;
        if (!startsWith(r, "HTTP/1.1 200 OK") || bodyOf(r) != "{\"players\":0}") fail("GET /status ignores a query string");
        // HEAD: the same answer without its body (uptime checkers)
        for (const char* path : {"/status", "/", "/missing.html"}) {
            const std::string get = b.get(path);
            r = b.request(std::string("HEAD ") + path + " HTTP/1.1\r\n\r\n");
            requests += 2;
            if (r.empty() || r != get.substr(0, get.size() - bodyOf(get).size())) fail(std::string("HEAD gets the headers of a GET, and no body (") + path + ")");
        }
        // Every way out of the public folder, or into something that is not a plain file in it.
        std::string secretPath = (root / "secret.txt").generic_string();
        if (secretPath.empty() || secretPath[0] != '/') secretPath = "/" + secretPath;
        const std::string escapes[] = {
            "/../secret.txt", "/sub/../../secret.txt", "/./../secret.txt", "/..", "/sub/..", "/%2e%2e/secret.txt", "/%2E%2E/secret.txt",
            "/..%2fsecret.txt", "/.%2e/secret.txt", "/..%5csecret.txt", "/..\\secret.txt", "/sub\\..\\..\\secret.txt", "/....//secret.txt",
            "/" + secretPath, secretPath, "../secret.txt", "secret.txt", "http://localhost/../secret.txt", "/index.html%00.txt",
            "/index.html\x01", "/C:/secret.txt", "/~/secret.txt", "/.", "/./", "//", "/sub/", "/sub", "/sub//", "/missing.html",
            "/" + std::string(5000, 'a'), "/%", "/\xC0\xAE\xC0\xAE/secret.txt", "/\xE2\x80\xA4\xE2\x80\xA4/secret.txt"};
        for (const std::string& path : escapes) {
            r = b.get(path);
            requests++;
            if (r.find(secret) != std::string::npos) fail("the file outside the public folder is never served (" + path.substr(0, 60) + ")");
            if (!startsWith(r, "HTTP/1.1 404 Not Found")) fail("a path that leaves the public folder or names a folder is answered 404 (" + path.substr(0, 60) + ")");
        }
        // Neither GET nor HEAD, not HTTP, or never finished.
        const std::string tlsHello("\x16\x03\x01\x02\x00\x01\x00\x01\xfc\x03\x03\r\n\r\n", 15);  // (NUL bytes inside: not a C string)
        for (const std::string& req : {std::string("POST / HTTP/1.1\r\nContent-Length: 0\r\n\r\n"), std::string("DELETE / HTTP/1.1\r\n\r\n"),
                                       std::string("PUT /index.html HTTP/1.1\r\n\r\n"), std::string("\r\n\r\n"), std::string("GARBAGE\r\n\r\n"), tlsHello,
                                       std::string("get / HTTP/1.1\r\n\r\n")}) {
            r = b.request(req);
            requests++;
            if (!startsWith(r, "HTTP/1.1 405 Method Not Allowed")) fail("a request that is not a GET or a HEAD is answered 405 (" + std::to_string(req.size()) + " bytes)");
        }
        r = b.request("GET / HTTP/1.1\r\n\r\nGET /sub/a.txt HTTP/1.1\r\n\r\nGET /status HTTP/1.1\r\n\r\n");
        requests++;
        if (count(r, "HTTP/1.1 ") != 1) fail("one request per connection: pipelined requests after the first are not answered");
        {   // a request that never ends with a blank line: refused (431) once it passes maxHead
            Peer& p = b.connect();
            b.write(p, "GET / HTTP/1.1\r\nX-Junk: " + std::string(1100000, 'j'));
            b.pump(2000, [&] { return p.closed; });
            requests++;
            if (!p.closed || !startsWith(p.got, "HTTP/1.1 431 ")) fail("a request head longer than maxHead is answered 431 and closed");
        }
        {   // a whole head past maxHead (the blank line comes too late): refused too
            r = b.request("GET / HTTP/1.1\r\nX-Junk: " + std::string(b.server.maxHead + 100, 'j') + "\r\n\r\n");
            requests++;
            if (!startsWith(r, "HTTP/1.1 431 ")) fail("a complete request head longer than maxHead is answered 431");
        }
        {   // one just under maxHead is answered as usual
            r = b.request("GET / HTTP/1.1\r\nX-Junk: " + std::string(b.server.maxHead - 200, 'j') + "\r\n\r\n");
            requests++;
            if (!startsWith(r, "HTTP/1.1 200 OK") || bodyOf(r) != index) fail("a request head just under maxHead is answered");
        }
        {   // a head that comes a byte at a time, the blank line split between reads, is still found
            Peer& p = b.connect();
            const std::string req = "GET /status HTTP/1.1\r\nHost: localhost\r\nX-Pad: " + std::string(300, '\r') + "\r\n\r\n";
            for (char ch : req) {
                if (p.closed) break;
                b.write(p, std::string(1, ch));
                b.pump(1);
            }
            b.pump(1000, [&] { return p.closed; });
            requests++;
            if (!startsWith(p.got, "HTTP/1.1 200 OK") || bodyOf(p.got) != "{\"players\":0}") fail("a request head sent a byte at a time is read");
        }
        {   // a head that grows past maxHead a byte at a time: refused as well
            Peer& p = b.connect();
            b.write(p, "GET / HTTP/1.1\r\nX-Junk: " + std::string(b.server.maxHead - 100, '\r'));
            b.pump(20);
            for (int i = 0; i < 250 && !p.closed && p.got.empty(); i++) {
                b.write(p, "\r");
                b.pump(1);
            }
            b.pump(1000, [&] { return p.closed; });
            requests++;
            if (!startsWith(p.got, "HTTP/1.1 431 ")) fail("a head that grows past maxHead a byte at a time is answered 431");
        }
        {   // and a slow one: dropped when the HTTP timeout is up
            b.server.httpTimeoutMs = 800;
            Peer& p = b.connect();
            b.write(p, "GET / HTTP/1.1\r\nHost: slow");
            b.pump(200);
            const bool early = p.closed;
            b.pump(3000, [&] { return p.closed; });
            if (early || !p.closed) fail("an unfinished request is dropped once the HTTP timeout is up, not before");
            b.server.httpTimeoutMs = 10000;
        }
        {   // a big file: a slow reader gets all of it, one that stops reading is dropped, and so is one that takes for ever
            b.closeAll();
            b.pump(1500, [&] { return b.server.connections() == 0; });
            const size_t size = 16 << 20;  // (more than the system takes in one go, a few MB)
            std::ofstream(root / "public" / "big.png", std::ios::binary) << std::string(size, 'b');
            const int perIp = b.server.maxPerIp;
            b.server.maxPerIp = 0;  // (no byte allowance)
            b.server.httpTimeoutMs = 800;
            auto ask = [&](int slowMs, int rcvbuf) -> Peer& {
                Peer& p = b.connect(rcvbuf);
                p.slowMs = slowMs;
                b.write(p, "GET /big.png HTTP/1.1\r\nHost: slow\r\n\r\n");
                return p;
            };
            Peer& slow = ask(2, 1 << 18);
            const int64_t t0 = msNow();
            b.pump(20000, [&] { return slow.closed; });
            requests++;
            if (msNow() - t0 < 1000) fail("set-up: the big file takes longer than the HTTP timeout");
            if (bodyOf(slow.got).size() != size) fail("a slow reader gets the whole file, however long the HTTP timeout is (" + std::to_string(bodyOf(slow.got).size()) + " of " + std::to_string(size) + " bytes)");
            Peer& stuck = ask(3000, 4096);  // takes 16 KB, then nothing for longer than the timeout
            b.pump(6000, [&] { return b.server.connections() == 0; });
            requests++;
            if (b.server.connections() != 0 || bodyOf(stuck.got).size() == size) fail("a client that stops taking its answer is dropped once the HTTP timeout is up");
            {   // one that has shut its own side after the request still takes the whole answer
                Peer& half = ask(2, 1 << 18);
                shutdown(half.fd, 1);  // (1: nothing more to send)
                b.pump(20000, [&] { return half.closed; });
                requests++;
                if (bodyOf(half.got).size() != size) fail("a client that has shut its side of the connection gets the whole file (" + std::to_string(bodyOf(half.got).size()) + " of " + std::to_string(size) + " bytes)");
                b.pump(1000, [&] { return b.server.connections() == 0; });
                if (b.server.connections() != 0) fail("...and its connection is closed at once when it has");
            }
            b.server.httpMaxMs = 500;
            Peer& ever = ask(20, 4096);
            b.pump(4000, [&] { return b.server.connections() == 0; });
            requests++;
            if (b.server.connections() != 0 || bodyOf(ever.got).size() == size) fail("no answer takes longer than httpMaxMs");
            b.server.httpMaxMs = net::Server().httpMaxMs;
            b.server.httpTimeoutMs = 10000;
            b.server.maxPerIp = perIp;
            fs::remove(root / "public" / "big.png", ec);
        }
        b.closeAll();

        // ---- the WebSocket handshake
        Peer& ok = b.upgrade("/ws/3?name=x");
        if (ok.closed || b.opened.size() != 1 || b.opened[0] != "127.0.0.1 /ws/3") fail("a WebSocket handshake is accepted, with the query string taken off the path");
        {
            Peer& p = b.connect();
            b.write(p, "GET /ws/1 HTTP/1.1\r\nUPGRADE: WebSocket\r\nconnection: upgrade\r\nsec-websocket-key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
            b.pump(1000, [&] { return p.got.find("\r\n\r\n") != std::string::npos; });
            if (!startsWith(p.got, "HTTP/1.1 101 Switching Protocols") || p.got.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n") == std::string::npos)
                fail("header names are read in any case, and Sec-WebSocket-Accept is RFC 6455's");
            Peer& q = b.connect();  // spaces and tabs round a value are not part of it (RFC 9110)
            b.write(q, "GET /ws/1 HTTP/1.1\r\nUpgrade:websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key:\t dGhlIHNhbXBsZSBub25jZQ== \t\r\n\r\n");
            b.pump(1000, [&] { return q.closed || q.got.find("\r\n\r\n") != std::string::npos; });
            if (q.got.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n") == std::string::npos) fail("spaces and tabs round a header's value are left out");
        }
        {
            const size_t before = b.opened.size();
            r = b.request("GET /ws/1 HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n");  // no key
            if (b.opened.size() != before || !startsWith(r, "HTTP/1.1 404")) fail("an upgrade without Sec-WebSocket-Key is not a WebSocket");
            r = b.request("GET /ws/1 HTTP/1.1\r\nno colon here\r\n:\r\nUpgrade:\r\nSec-WebSocket-Key: x\r\n\r\n");  // odd header lines
            if (b.opened.size() != before || !startsWith(r, "HTTP/1.1 404")) fail("header lines without a colon or a value are skipped");
        }

        // ---- which web pages may connect: the Origin a browser sends
        {
            auto tryOrigin = [&](const std::string& host, const std::string& origin) {
                const size_t before = b.opened.size();
                Peer& p = b.connect();
                b.write(p, "GET /ws/1 HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" +
                               (origin.empty() ? std::string() : "Origin: " + origin + "\r\n") + "\r\n");
                b.pump(1000, [&] { return p.closed || p.got.find("\r\n\r\n") != std::string::npos; });
                const bool opened = b.opened.size() > before;
                if (opened != startsWith(p.got, "HTTP/1.1 101") || (!opened && !startsWith(p.got, "HTTP/1.1 403")))
                    fail("a page let in is answered 101, one turned away 403 (" + origin + " on " + host + ")");
                return opened;
            };
            originChecks = 0;
            auto expect = [&](bool want, const std::string& host, const std::string& origin, const char* what) {
                originChecks++;
                if (tryOrigin(host, origin) != want) fail(what);
            };
            expect(true, "game.example", "https://game.example", "this server's own page may connect");
            expect(true, "game.example:3000", "http://Game.Example:3000", "...with its port, in any case");
            expect(true, "game.example", "", "a program that sends no Origin may connect");
            expect(false, "game.example", "https://evil.example", "another site's page may not connect");
            expect(false, "game.example", "http://game.example.evil.example", "nor one whose name only starts like this server's");
            expect(false, "game.example", "null", "nor a page with no site (a file, a sandboxed frame)");
            expect(false, "game.example", "javascript:alert(1)", "nor something that is not a web address");
            b.server.allowedOrigins = {"friend.example"};
            expect(true, "game.example", "https://friend.example", "a site on the list (servers.json, --allow-origin) may connect");
            // Behind a proxy that passes its own address as the Host, the site cannot be told: let in...
            expect(true, "127.0.0.1:3000", "https://yourgame.example", "behind a proxy that hides the site, pages are let in");
            expect(true, "127.0.0.1:3000\r\nX-Forwarded-Host: yourgame.example", "https://yourgame.example", "X-Forwarded-Host names the site");
            b.server.strictOrigin = true;  // ...unless --allow-origin says which sites
            expect(false, "127.0.0.1:3000", "https://evil.example", "with --allow-origin, other sites are refused behind a proxy too");
            expect(true, "127.0.0.1:3000", "https://friend.example", "with --allow-origin, the sites it names may connect");
            expect(true, "127.0.0.1:3000", "http://localhost:3000", "a page on this machine may connect to it");
            b.server.anyOrigin = true;
            expect(true, "game.example", "https://evil.example", "--allow-origin * lets every site in");
            b.server.allowedOrigins.clear();
            b.server.strictOrigin = b.server.anyOrigin = false;
            if (net::originAuthority("HTTPS://A.Example:443/x?y") != "a.example" || net::originAuthority("http://a.example:8080") != "a.example:8080" ||
                !net::originAuthority("ftp://a.example").empty() || !net::originAuthority("").empty() || !net::originAuthority("http://ftp:/x").empty() ||
                !net::originAuthority("http://a b.example").empty() || !net::originAuthority("http://user@a.example").empty() ||
                net::originAuthority("http://[::1]:3000") != "[::1]:3000")
                fail("originAuthority reduces a web address to its site");
            b.closeAll();
        }

        // ---- frames, browser to server
        auto fresh = [&]() -> Peer& {
            b.messages.clear();
            return b.upgrade();
        };
        auto waitMsgs = [&](size_t n, int ms = 500) { b.pump(ms, [&] { return b.messages.size() >= n; }); };
        {
            Peer& p = fresh();
            b.write(p, frame(2, std::string("\x00\x01\xff", 3)) + frame(1, "hello") + frame(2, std::string(300, 'm')) + frame(2, std::string(65536, 'L')));
            waitMsgs(4, 1500);
            frameChecks += 4;
            if (b.messages.size() != 4 || b.messages[0] != std::string("\x00\x01\xff", 3) || b.messages[1] != "hello" || b.messages[2] != std::string(300, 'm') ||
                b.messages[3].size() != 65536 || p.closed)
                fail("binary and text frames with 7-, 16- and 64-bit lengths (up to 64 KB) arrive whole and in order");
            // One frame a byte at a time: nothing until the last byte, then exactly one message.
            b.messages.clear();
            const std::string f = frame(2, "split across many packets");
            for (size_t i = 0; i < f.size(); i++) {
                b.write(p, f.substr(i, 1));
                b.pump(1);
                if (i + 1 < f.size() && !b.messages.empty()) { fail("a frame is not delivered before its last byte"); break; }
            }
            waitMsgs(1);
            frameChecks++;
            if (b.messages.size() != 1 || b.messages[0] != "split across many packets") fail("a frame that arrives a byte at a time is delivered once, whole");
            // Ping: a pong with the same payload. Continuation frames and reserved opcodes are never messages, and do not upset what follows.
            p.got.clear();
            b.messages.clear();
            b.write(p, frame(9, "are you there") + frame(0, "orphan continuation") + frame(3, "reserved") + frame(0xB, "reserved control") + frame(2, "after"));
            waitMsgs(1);
            b.pump(50);
            frameChecks += 3;
            const std::vector<Frame> back = frames(p.got);
            if (back.empty() || back[0].opcode != 0xA || back[0].payload != "are you there") fail("a ping is answered with a pong carrying the same bytes");
            if (b.messages.size() != 1 || b.messages[0] != "after") fail("continuation frames and reserved opcodes are not handed on, and the frames after them still are");
            // Close: the server answers with a close frame of its own and hangs up.
            p.got.clear();
            const int closes = b.closes;
            b.write(p, frame(8, ""));
            b.pump(1000, [&] { return p.closed; });
            frameChecks++;
            const std::vector<Frame> bye = frames(p.got);
            if (!p.closed || bye.size() != 1 || bye[0].opcode != 8 || b.closes != closes + 1) fail("a close frame is answered with one and the connection ends");
        }
        // Frames a browser would never send end the connection; the message is not handed on.
        struct Evil { const char* what; std::string bytes; };
        const Evil evil[] = {
            {"an unmasked frame", frame(2, "no mask", true, false)},
            {"a frame longer than 64 KB", frame(2, std::string(65537, 'x'))},
            {"a frame that claims 2^63 bytes", bigHead(uint64_t(1) << 63)},
            {"a frame that claims 2^64-1 bytes", bigHead(~uint64_t(0))},
            {"a frame that claims 4 GB", bigHead(uint64_t(1) << 32)},
        };
        for (const Evil& e : evil) {
            Peer& p = fresh();
            const int closes = b.closes;
            b.write(p, e.bytes);
            b.pump(1500, [&] { return p.closed; });
            frameChecks++;
            if (!p.closed || !b.messages.empty() || b.closes != closes + 1) fail(std::string(e.what) + " ends the connection, and nothing is handed on");
        }
        {   // half a frame, then nothing: the connection waits for the rest and stays open
            Peer& p = fresh();
            b.write(p, frame(2, std::string(1000, 'h')).substr(0, 500));
            b.pump(100);
            frameChecks++;
            if (p.closed || !b.messages.empty()) fail("half a frame is kept until the rest arrives");
        }
        // A message in pieces (fragmentation): a first frame without FIN, continuation frames, the last
        // with FIN. Browsers send these messages whole, but a proxy or another client may not.
        {
            Peer& p = fresh();
            p.got.clear();
            b.write(p, frame(2, "two ", false) + frame(0, "pieces"));
            b.write(p, frame(1, "three", false) + frame(9, "ping between") + frame(0, " small", false) + frame(0, " pieces"));
            b.write(p, frame(2, std::string(40000, 'a'), false) + frame(0, std::string(25536, 'b')));  // 64 KB, the limit, in two
            waitMsgs(3, 1500);
            b.pump(50);
            frameChecks += 3;
            if (b.messages.size() != 3 || b.messages[0] != "two pieces" || b.messages[1] != "three small pieces" ||
                b.messages[2] != std::string(40000, 'a') + std::string(25536, 'b') || p.closed)
                fail("a message in pieces is joined and handed on once, whole, up to 64 KB");
            const std::vector<Frame> back = frames(p.got);
            frameChecks++;
            if (back.size() != 1 || back[0].opcode != 0xA || back[0].payload != "ping between") fail("a ping between the pieces of a message is answered");
            // One piece at a time, each in its own packet: nothing is handed on until the last.
            b.messages.clear();
            const std::string parts[] = {frame(2, "slow ", false), frame(0, "and ", false), frame(0, "steady")};
            for (int i = 0; i < 3; i++) {
                b.write(p, parts[i]);
                b.pump(i < 2 ? 30 : 0);
                if (i < 2 && !b.messages.empty()) { fail("no piece of a message is handed on before the last"); break; }
            }
            waitMsgs(1);
            frameChecks++;
            if (b.messages.size() != 1 || b.messages[0] != "slow and steady") fail("pieces that arrive in separate packets are joined");
            // What cannot be part of a message is left out, as it always was: a new message that starts
            // before the last one was finished replaces it, and the connection goes on.
            b.messages.clear();
            b.write(p, frame(2, "unfinished", false) + frame(2, "whole") + frame(0, "late tail") + frame(2, "next"));
            waitMsgs(2);
            b.pump(50);
            frameChecks++;
            if (b.messages.size() != 2 || b.messages[0] != "whole" || b.messages[1] != "next" || p.closed)
                fail("a new message replaces an unfinished one, and its leftover pieces are ignored");
        }
        {   // pieces that add up to more than 64 KB end the connection, as one frame over 64 KB does
            Peer& p = fresh();
            const int closes = b.closes;
            b.write(p, frame(2, std::string(40000, 'x'), false) + frame(0, std::string(25537, 'y')));
            b.pump(1500, [&] { return p.closed; });
            frameChecks++;
            if (!p.closed || !b.messages.empty() || b.closes != closes + 1) fail("a message in pieces over 64 KB ends the connection, and nothing is handed on");
        }
        // Messages a second: the limit is allowed, one more is not.
        b.server.maxMsgsPerSec = 20;
        for (int n : {20, 21}) {
            Peer& p = fresh();
            std::string burst;
            for (int i = 0; i < n; i++) burst += frame(2, "m" + std::to_string(i));
            b.write(p, burst);
            b.pump(300, [&] { return p.closed; });
            frameChecks++;
            if (n == 20 && (p.closed || b.messages.size() != 20)) fail("maxMsgsPerSec messages in a second are all handed on");
            if (n == 21 && (!p.closed || b.messages.size() != 20)) fail("one message over maxMsgsPerSec in a second ends the connection");
        }
        b.server.maxMsgsPerSec = 200;
        // Server to browser: every length form, as the browser reads it.
        {
            Peer& p = fresh();
            const int sizes[] = {0, 125, 126, 65535, 65536, 70000};
            for (int n : sizes) b.write(p, frame(2, "echo:" + std::to_string(n)));
            b.pump(2000, [&] { return frames(p.got).size() >= 6; });
            const std::vector<Frame> got = frames(p.got);
            bool right = got.size() == 6;
            for (size_t i = 0; right && i < got.size(); i++)
                right = got[i].opcode == 2 && got[i].payload == std::string(size_t(sizes[i]), 'e') && got[i].lenBytes == (sizes[i] < 126 ? 1 : sizes[i] < 65536 ? 2 : 8);
            frameChecks += 6;
            if (!right) fail("the server's frames use the shortest length form and carry every byte (0 B to 70 KB)");
        }
        // Silence: a WebSocket that sends nothing for wsIdleMs is dropped.
        {
            b.server.wsIdleMs = 800;
            Peer& p = fresh();
            b.pump(200);
            const bool early = p.closed;
            b.pump(3000, [&] { return p.closed; });
            if (early || !p.closed) fail("a WebSocket that stays silent is dropped once wsIdleMs is up, not before");
            b.server.wsIdleMs = 45000;
        }
        b.closeAll();

        // ---- limits on connections
        {   // --max-per-ip 2: a third player from one address is refused, and a place frees up when one leaves
            b.server.maxPerIp = 2;
            b.opened.clear();
            Peer& one = b.upgrade();
            b.upgrade();
            Peer& third = b.upgrade();
            if (b.opened.size() != 2 || !startsWith(third.got, "HTTP/1.1 429")) fail("with --max-per-ip 2 a third WebSocket from one address is answered 429");
            one.shut();
            b.pump(50);
            Peer& again = b.upgrade();
            if (b.opened.size() != 3 || again.closed) fail("a WebSocket place freed by a player who left can be taken again");
            b.closeAll();
        }
        {   // ...and sockets of any kind: four times --max-per-ip plus eight
            b.server.maxPerIp = 1;
            for (int i = 0; i < 13; i++) b.connect();
            b.pump(50);
            int open = 0;
            for (int i = 0; i < 12; i++) open += b.peers[size_t(i)]->closed ? 0 : 1;
            if (open != 12 || !b.peers[12]->closed) fail("one address may hold 4 x --max-per-ip + 8 sockets, and the next is closed at once");
            b.closeAll();
        }
        {   // the total: when every slot is taken, the oldest connection that is not a player makes room; players are never dropped
            b.server.maxPerIp = 0;
            b.server.maxConns = 4;
            for (int i = 0; i < 4; i++) b.connect();
            Peer& late = b.connect();
            b.pump(50);
            if (!b.peers[0]->closed || b.peers[1]->closed || b.peers[3]->closed || late.closed) fail("when every slot is taken the oldest unfinished request makes room");
            b.closeAll();
            b.opened.clear();
            for (int i = 0; i < 4; i++) b.upgrade();
            Peer& out = b.connect();
            b.pump(50);
            int players = 0;
            for (int i = 0; i < 4; i++) players += b.peers[size_t(i)]->closed ? 0 : 1;
            if (b.opened.size() != 4 || players != 4 || !out.closed) fail("when every slot holds a player a newcomer is turned away and no player is dropped");
            b.server.maxConns = 600;
            b.closeAll();
        }
        {   // X-Forwarded-For is only believed with --trust-proxy, and then its right-most entry
            b.server.maxPerIp = 1;
            b.server.trustProxy = false;
            b.opened.clear();
            b.upgrade("/ws/1", "X-Forwarded-For: 10.9.9.9\r\n");
            Peer& spoof = b.upgrade("/ws/1", "X-Forwarded-For: 10.9.9.8\r\n");
            if (b.opened.size() != 1 || b.opened[0] != "127.0.0.1 /ws/1" || !startsWith(spoof.got, "HTTP/1.1 429"))
                fail("without --trust-proxy X-Forwarded-For is ignored, and cannot get round --max-per-ip");
            b.closeAll();
            b.server.trustProxy = true;
            b.opened.clear();
            b.upgrade("/ws/1", "X-Forwarded-For: 203.0.113.7, 10.0.0.5\r\n");
            b.upgrade("/ws/1", "X-Forwarded-For: 10.0.0.6\r\n");
            Peer& same = b.upgrade("/ws/1", "X-Forwarded-For: 198.51.100.1,10.0.0.5 \r\n");
            b.upgrade("/ws/1");  // no header: the socket's own address
            b.upgrade("/ws/2", "X-Forwarded-For: " + std::string(200, '7') + "\r\n");
            const std::vector<std::string> want = {"10.0.0.5 /ws/1", "10.0.0.6 /ws/1", "127.0.0.1 /ws/1", std::string(64, '7') + " /ws/2"};
            if (b.opened != want || !startsWith(same.got, "HTTP/1.1 429")) fail("with --trust-proxy the right-most X-Forwarded-For entry is the address, cut to 64 characters, and counts for --max-per-ip");
            b.closeAll();
            b.opened.clear();
            b.upgrade("/ws/3", "X-Forwarded-For: 10.0.0.8, \t \r\n");  // an empty last entry
            if (b.opened.size() != 1 || b.opened[0] != "127.0.0.1 /ws/3") fail("with --trust-proxy an empty last X-Forwarded-For entry leaves the socket's own address");
            b.closeAll();
            for (int i = 0; i < 14; i++) b.connect();  // behind a proxy every socket is the proxy's: no limit per address
            b.pump(50);
            int open = 0;
            for (auto& p : b.peers) open += p->closed ? 0 : 1;
            if (open != 14) fail("with --trust-proxy there is no limit on sockets per address");
            b.server.trustProxy = false;
            b.closeAll();
        }
        {   // --trust-proxy reads X-Forwarded-For only from a proxy's address: this machine, and --proxy-address
            net::Server s;
            const uint32_t loop[] = {0x7f000001u, 0x7f0a0b0cu};
            const uint32_t elsewhere[] = {0x0a000001u, 0xac110001u, 0xc0a80101u, 0x64400001u, 0xcb007107u, 0x08080808u, 0u};
            bool ok = !s.fromProxy(0x7f000001u);  // (not at all without --trust-proxy)
            s.trustProxy = true;
            for (uint32_t a : loop) ok = ok && s.fromProxy(a);
            for (uint32_t a : elsewhere) ok = ok && !s.fromProxy(a);
            if (!ok) fail("with --trust-proxy only this machine counts as the reverse proxy: not a private network (a container's bridge is one)");
            uint32_t addr = 0, mask = 0;
            ok = net::parseNet("172.17.0.0/16", addr, mask) && addr == 0xac110000u && mask == 0xffff0000u;
            s.proxyNets.emplace_back(addr, mask);
            ok = ok && net::parseNet("10.0.0.5", addr, mask) && addr == 0x0a000005u && mask == 0xffffffffu;
            s.proxyNets.emplace_back(addr, mask);
            ok = ok && s.fromProxy(0xac110001u) && s.fromProxy(0xac11ffffu) && s.fromProxy(0x0a000005u) && !s.fromProxy(0xac120001u) && !s.fromProxy(0x0a000006u);
            for (const char* bad : {"", "10.0.0", "10.0.0.256", "10.0.0.1/33", "10.0.0.1/", "example.org", "::1", "1.2.3.4/x", "01.2.3.4.5"})
                ok = ok && !net::parseNet(bad, addr, mask);
            if (!ok) fail("--proxy-address names an address or a network, and only those (and this machine) are believed");
        }
        {   // The address a player is known by: IPv4 as it is, IPv6 by its /64 (one subscriber's whole network)
            const std::pair<const char*, const char*> cases[] = {
                {"203.0.113.7", "203.0.113.7"}, {" 203.0.113.7 ", "203.0.113.7"}, {"203.0.113.7:4567", "203.0.113.7"},
                {"2001:db8:aa:bb:1:2:3:4", "2001:db8:aa:bb::/64"}, {"2001:DB8:AA:BB::99", "2001:db8:aa:bb::/64"},
                {"[2001:db8:aa:bb::1]:443", "2001:db8:aa:bb::/64"}, {"2001:db8::1", "2001:db8:0:0::/64"}, {"::1", "0:0:0:0::/64"},
                {"fe80::1%eth0", "fe80:0:0:0::/64"}, {"::ffff:198.51.100.9", "198.51.100.9"}, {"::ffff:c633:6409", "198.51.100.9"},
                {"not an address", "notanaddress"}, {"1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7:8:9"}, {"1::2::3", "1::2::3"}};
            bool ok = true;
            for (const auto& [in, want] : cases)
                if (net::normalizeAddress(in) != want) { ok = false; std::printf("  normalizeAddress(\"%s\") = \"%s\", wanted \"%s\"\n", in, net::normalizeAddress(in).c_str(), want); }
            ok = ok && net::normalizeAddress(std::string(200, '7')).size() == 64;
            if (!ok) fail("addresses are normalised: IPv4 without its port, IPv6 cut to its /64, the rest to 64 printable characters");
            // Two addresses of one IPv6 network are one address for --max-per-ip (and bans, and the guards).
            b.server.trustProxy = true;
            b.server.maxPerIp = 1;
            b.opened.clear();
            b.upgrade("/ws/1", "X-Forwarded-For: 2001:db8:5:6::1\r\n");
            Peer& sibling = b.upgrade("/ws/1", "X-Forwarded-For: 2001:db8:5:6:ffff::2\r\n");
            Peer& stranger = b.upgrade("/ws/1", "X-Forwarded-For: 2001:db8:5:7::1\r\n");
            if (b.opened.size() != 2 || b.opened[0] != "2001:db8:5:6::/64 /ws/1" || !startsWith(sibling.got, "HTTP/1.1 429") || stranger.closed)
                fail("behind a proxy, an IPv6 player is known by the /64: another address of it is the same player for the limits");
            b.closeAll();
            b.server.maxPerIp = 0;
            b.server.trustProxy = false;
            b.opened.clear();
        }
        {   // A private server: wrong join tokens are counted per address, and too many shut it out for a while
            b.server.maxPerIp = 0;
            b.server.trustProxy = true;  // (test addresses of their own, from X-Forwarded-For)
            b.server.joinToken = "right-token-1234";
            b.server.joinTries = 3;
            b.server.joinLockMs = 400;
            b.opened.clear();
            const std::string from = "X-Forwarded-For: 192.0.2.90\r\n";
            bool refused = true;
            for (int i = 0; i < 3; i++) refused = refused && startsWith(b.upgrade("/ws/1?join=wrong-" + std::to_string(i), from).got, "HTTP/1.1 403");
            Peer& locked = b.upgrade("/ws/1?join=right-token-1234", from);
            Peer& other = b.upgrade("/ws/1?join=right-token-1234", "X-Forwarded-For: 192.0.2.91\r\n");
            if (!refused || !startsWith(locked.got, "HTTP/1.1 429") || other.closed || b.opened.size() != 1)
                fail("wrong join tokens are answered 403; after joinTries of them that address is refused (429), the right token included, and no other address");
            b.pump(450);
            Peer& after = b.upgrade("/ws/1?join=right-token-1234", from);
            if (after.closed || b.opened.size() != 2) fail("once joinLockMs is over the address gets in with the right token");
            b.closeAll();
            // A player who gets in with the right token does not wipe the count: someone else behind the
            // same address cannot keep guessing on the strength of it.
            bool counted = true;
            for (int i = 0; i < 2; i++) counted = counted && startsWith(b.upgrade("/ws/1?join=nope", from).got, "HTTP/1.1 403");
            b.upgrade("/ws/1?join=right-token-1234", from);
            counted = counted && startsWith(b.upgrade("/ws/1?join=nope", from).got, "HTTP/1.1 403");
            counted = counted && startsWith(b.upgrade("/ws/1?join=right-token-1234", from).got, "HTTP/1.1 429");
            if (!counted || b.opened.size() != 3) fail("a right join token does not reset the count of wrong ones from its address");
            b.closeAll();
            b.server.joinToken.clear();
            b.server.joinTries = 10;
            b.server.joinLockMs = 10 * 60 * 1000;
            b.server.trustProxy = false;
        }
        {   // Which pages are known to be this server's own: only those may have their codes looked at
            std::vector<int> foreign;
            b.server.onOpen = [&](net::Conn& c) { b.opened.push_back(c.ip + " " + c.path); foreign.push_back(c.foreignPage ? 1 : 0); };
            b.upgrade("/ws/1");                                                                    // no Origin: a program
            b.upgrade("/ws/1", "Origin: http://localhost\r\n");                                    // this server's own page
            b.upgrade("/ws/1", "Origin: https://evil.example\r\n");                                // another site, let in only because Host is localhost
            b.upgrade("/ws/1", "Origin: http://127.0.0.1:8080\r\n");                               // a page on this machine
            if (foreign != std::vector<int>{0, 0, 1, 0}) fail("a page of another site may play on a server reached as localhost, but is marked as not its own");
            b.server.anyOrigin = true;
            foreign.clear();
            b.upgrade("/ws/1", "Origin: https://elsewhere.example\r\n");
            b.upgrade("/ws/1", "Origin: http://localhost\r\n");
            if (foreign != std::vector<int>{1, 0}) fail("with --allow-origin \"*\" other sites' pages get in, marked as not this server's own");
            b.server.anyOrigin = false;
            b.server.onOpen = [&b](net::Conn& c) { b.opened.push_back(c.ip + " " + c.path); };
            b.closeAll();
            b.opened.clear();
        }
        {   // DNS rebinding: a site can point its own name at this server, and the browser then sends that name as
            // Host and as Origin. So a page counts as this server's own only when the name is one it knows.
            std::vector<int> foreign;
            b.server.onOpen = [&](net::Conn& c) { b.opened.push_back(c.ip + " " + c.path); foreign.push_back(c.foreignPage ? 1 : 0); };
            auto page = [&](const std::string& host, const std::string& origin, const std::string& extra = "") {
                Peer& p = b.connect();
                b.write(p, "GET /ws/1 HTTP/1.1\r\nHost: " + host + "\r\nOrigin: " + origin + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" + extra + "\r\n");
                b.pump(1000, [&] { return p.closed || p.got.find("\r\n\r\n") != std::string::npos; });
            };
            page("rebind.example", "http://rebind.example");                 // a name it does not know: plays, but is not its own
            page("203.0.113.5:3000", "http://203.0.113.5:3000");             // reached by its address: its own
            page("[2001:db8::5]:3000", "http://[2001:db8::5]:3000");         // ...an IPv6 address too
            page("localhost:3000", "http://localhost:3000");                 // this machine
            page("127.0.0.1:3000", "https://rebind.example", "X-Forwarded-Host: rebind.example\r\n");  // a proxy reports a name it does not know
            b.server.allowedOrigins = {"game.example"};
            page("game.example", "https://game.example");                    // a name given with --allow-origin (or in servers.json)
            page("127.0.0.1:3000", "https://game.example", "X-Forwarded-Host: game.example\r\n");
            page("rebind.example", "http://rebind.example");                 // still a stranger
            b.server.allowedOrigins.clear();
            if (foreign != std::vector<int>{1, 0, 0, 0, 1, 0, 0, 1})
                fail("a page counts as this server's own only by an address, localhost, or a name given with --allow-origin or in servers.json (DNS rebinding)");
            // A name that only begins like this machine's address is a stranger's too.
            foreign.clear();
            page("127.evil.example", "http://127.evil.example");
            page("127.0.0.1:3000", "https://127.0.0.1.evil.example");
            page("127.0.0.1:3000", "http://127.0.0.9:8080");
            if (foreign != std::vector<int>{1, 1, 0}) fail("a site called 127.something is not taken for this machine, and 127.0.0.9 is");
            b.server.strictOrigin = true;
            foreign.clear();
            page("127.0.0.1:3000", "https://127.0.0.1.evil.example");
            if (!foreign.empty()) fail("with --allow-origin a site called 127.something is refused like any other");
            b.server.strictOrigin = false;
            b.server.onOpen = [&b](net::Conn& c) { b.opened.push_back(c.ip + " " + c.path); };
            b.closeAll();
            b.opened.clear();
        }
        {   // /changes.md may be read by the pages of other servers (their server list), like /status
            const fs::path changes = root / "CHANGES.md";
            std::ofstream(changes, std::ios::binary) << "# An update\n## A part\n";
            b.server.changesFile = changes.string();
            const std::string got = b.get("/changes.md");
            requests++;
            if (!startsWith(got, "HTTP/1.1 200 OK") || got.find("Access-Control-Allow-Origin: *") == std::string::npos || bodyOf(got) != "# An update\n## A part\n")
                fail("/changes.md is served, and any page may read it");
            b.server.changesFile.clear();
            const std::string none = b.get("/changes.md");
            requests++;
            if (!startsWith(none, "HTTP/1.1 404") || none.find("Access-Control-Allow-Origin: *") == std::string::npos) fail("a missing /changes.md is a 404 that any page may read");
        }
        {   // New WebSockets per address: wsBurst in a row, then one every wsRefillMs (only while --max-per-ip is on).
            // (--trust-proxy gives the test addresses of its own, untouched by the checks above.)
            b.server.maxPerIp = 100;
            b.server.trustProxy = true;
            b.server.wsBurst = 3;
            b.server.wsRefillMs = 400;
            b.opened.clear();
            const std::string from = "X-Forwarded-For: 192.0.2.77\r\n";
            for (int i = 0; i < 3; i++) b.upgrade("/ws/1", from);
            Peer& fourth = b.upgrade("/ws/1", from);
            Peer& elsewhere = b.upgrade("/ws/1", "X-Forwarded-For: 192.0.2.78\r\n");
            if (b.opened.size() != 4 || !startsWith(fourth.got, "HTTP/1.1 429") || elsewhere.closed)
                fail("one address may open wsBurst WebSockets in a row, the next is answered 429, and other addresses are not affected");
            b.pump(450);
            Peer& later = b.upgrade("/ws/1", from);
            if (b.opened.size() != 5 || later.closed) fail("after wsRefillMs the address may open one more WebSocket");
            b.closeAll();
            b.server.maxPerIp = 0;  // --max-per-ip 0 switches every limit per address off
            b.opened.clear();
            for (int i = 0; i < 6; i++) b.upgrade("/ws/1", from);
            if (b.opened.size() != 6) fail("with --max-per-ip 0 there is no limit on new WebSockets either");
            b.closeAll();
            b.server.wsBurst = 12;
            b.server.wsRefillMs = 3000;
            b.server.trustProxy = false;
        }
        {   // /changes.md is only the headings of the latest updates (What's new shows no more), made again when the file changes
            const fs::path changes = root / "CHANGES2.md";
            std::string text;
            for (int u = 1; u <= 10; u++) text += "# Update " + std::to_string(u) + "\n\nSome words.\n" + std::string(5000, 'x') + "\n## Part " + std::to_string(u) + "\n- a line\n";
            std::ofstream(changes, std::ios::binary) << text;
            b.server.changesFile = changes.string();
            std::string want;
            for (int u = 1; u <= 8; u++) want += "# Update " + std::to_string(u) + "\n## Part " + std::to_string(u) + "\n";
            const std::string got = bodyOf(b.get("/changes.md"));
            requests++;
            std::ofstream(changes, std::ios::binary) << "# Newer\n## Its part\n";  // (a different size: it is read again)
            const std::string again = bodyOf(b.get("/changes.md"));
            requests++;
            if (got != want || again != "# Newer\n## Its part\n") fail("/changes.md is the # and ## lines of the latest 8 updates, and follows the file when it changes");
            b.server.changesFile.clear();
        }
        {   // Plain HTTP per address: a byte allowance, then 429 (only while --max-per-ip is on)
            b.server.maxPerIp = 6;
            b.server.trustProxy = true;  // (addresses of their own)
            b.server.httpBurstBytes = 20000;
            b.server.httpBytesPerSec = 20000;
            const std::string big(9000, 'b');
            std::ofstream(root / "public" / "big.txt", std::ios::binary) << big;
            auto fetch = [&](const char* from) { requests++; return b.request("GET /big.txt HTTP/1.1\r\nHost: localhost\r\nX-Forwarded-For: " + std::string(from) + "\r\n\r\n"); };
            const bool first = startsWith(fetch("192.0.2.60"), "HTTP/1.1 200") && startsWith(fetch("192.0.2.60"), "HTTP/1.1 200");
            const std::string third = fetch("192.0.2.60");
            const bool other = startsWith(fetch("192.0.2.61"), "HTTP/1.1 200");
            b.pump(600);
            const bool later = startsWith(fetch("192.0.2.60"), "HTTP/1.1 200");
            b.server.maxPerIp = 0;
            bool unlimited = true;
            for (int i = 0; i < 4; i++) unlimited = unlimited && startsWith(fetch("192.0.2.62"), "HTTP/1.1 200");
            if (!first || !startsWith(third, "HTTP/1.1 429") || bodyOf(third).size() != 0 || !other || !later || !unlimited)
                fail("plain HTTP costs an address its answers' bytes: past the allowance it is answered 429, other addresses are not, it refills, and --max-per-ip 0 switches it off");
            b.server.httpBurstBytes = 4 << 20;
            b.server.httpBytesPerSec = 512 << 10;
            b.server.trustProxy = false;
            b.closeAll();
        }
        {   // A kicked player reads why: the connection is not reset by what they were still sending, and the game is rid of them at once.
            net::Conn* victim = nullptr;
            const auto opened = b.server.onOpen;
            b.server.onOpen = [&](net::Conn& c) { victim = &c; opened(c); };
            Peer& p = b.upgrade();
            b.server.onOpen = opened;
            const int closes = b.closes;
            if (!victim) fail("set-up: the player to kick is connected");
            else {
                const std::string keys = frame(2, "keys");
                ::send(p.fd, keys.data(), int(keys.size()), SEND_FLAGS);  // on its way when the kick comes: the server has not read it
                for (const int64_t t0 = msNow(); msNow() - t0 < 20;) {}
                b.server.send(*victim, "why", false);
                b.server.kick(*victim);
                b.server.poll(0);
                if (b.closes != closes + 1) fail("a kicked player is out of the game at once");
                b.pump(1000, [&] { return p.closed; });
                const auto got = frames(p.got);
                if (!p.closed || p.reset || got.size() != 2 || got[0].payload != "why" || got[1].opcode != 8) fail("a kicked player is told why, and the connection closes without a reset");
                p.shut();
                b.pump(1000, [&] { return b.server.connections() == 0; });
                if (b.closes != closes + 1 || b.server.connections() != 0) fail("a kicked connection goes away, and is reported once");
            }
        }
        {   // A WebSocket that does not read is dropped once maxQueued bytes wait for it (512 KB, where it was 4 MB)
            // The peer has a small receive buffer, so nearly all that it does not read waits in the server.
            auto sleeper = [&](size_t queued, int answers) {
                b.server.maxQueued = queued;
                b.closes = 0;
                Peer& p = b.connect(4096);
                b.write(p, "GET /ws/1 HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n");
                b.pump(300, [&] { return p.got.find("\r\n\r\n") != std::string::npos; });
                for (int i = 0; i < answers && b.closes == 0; i++) {
                    b.write(p, frame(2, "echo:262144"));  // the server answers each with 256 KB, which the peer never reads
                    b.server.poll(1);                     // (not Bench::pump: that would read for the peer)
                }
                const int64_t end = msNow() + 300;
                while (b.closes == 0 && msNow() < end) b.server.poll(1);
                const bool dropped = b.closes > 0;
                b.closeAll();
                return dropped;
            };
            const bool kept = !sleeper(16 << 20, 24);       // 6 MB waiting, under a 16 MB limit: it stays
            const bool droppedAt = sleeper(1 << 20, 24);    // the same 6 MB past a 1 MB limit: dropped
            if (!kept || !droppedAt) fail("a WebSocket that takes nothing is dropped once maxQueued bytes wait for it, and not before");
            if (net::Server().maxQueued > 512 * 1024) fail("no more than 512 KB may wait for one WebSocket");
            b.server.maxQueued = 512 * 1024;
        }
#ifndef _WIN32
        {   // No file descriptors left: a caller who cannot be let in yet does not keep the server spinning, and gets in once there is room
            const int lowest = ::socket(AF_INET, SOCK_STREAM, 0);  // (the number the next new socket gets as well)
            rlimit was{};
            if (lowest < 0 || getrlimit(RLIMIT_NOFILE, &was) != 0) fail("set-up: the limit of open files can be read");
            else {
                ::close(lowest);
                rlimit none = was;
                none.rlim_cur = rlim_t(lowest) + 1;  // room for the caller's own socket, not for the server's end of it
                setrlimit(RLIMIT_NOFILE, &none);
                b.peers.push_back(std::make_unique<Peer>());
                Peer& p = *b.peers.back();
                p.fd = ::socket(AF_INET, SOCK_STREAM, 0);
                sockaddr_in a{};
                a.sin_family = AF_INET;
                a.sin_port = htons(uint16_t(b.server.port()));
                a.sin_addr.s_addr = htonl(0x7f000001);
                const bool called = p.fd != BAD_SOCK && ::connect(p.fd, (sockaddr*)&a, sizeof(a)) == 0;
                if (called) nonBlocking(p.fd);
                int polls = 0;
                for (const int64_t t0 = msNow(); msNow() - t0 < 400; polls++) b.server.poll(20);
                const bool waiting = b.server.connections() == 0;
                setrlimit(RLIMIT_NOFILE, &was);
                if (!called || !waiting) fail("set-up: a caller waits while the server has no file descriptors");
                else {
                    if (polls > 100) fail("with no file descriptors left the server waits instead of spinning (" + std::to_string(polls) + " rounds in 0.4 s)");
                    b.write(p, "GET /status HTTP/1.1\r\nHost: localhost\r\n\r\n");
                    b.pump(2000, [&] { return p.closed; });
                    requests++;
                    if (!startsWith(p.got, "HTTP/1.1 200 OK")) fail("a caller who came while there were no file descriptors is let in afterwards");
                }
                b.closeAll();
            }
        }
#endif
        b.server.shutdown();
    }
    fs::remove_all(root, ec);
    std::printf("network: %s (%d HTTP requests: files, every way out of the public folder, bad methods, pipelining, heads past the 16 KB limit (whole, endless and a byte at a time) and slow ones; "
                "the WebSocket handshake; %d checks of which pages may connect; %d frame checks, messages in pieces included; --max-per-ip, new WebSockets a minute, sockets per address, the total, messages a second, idle sockets, --trust-proxy and the addresses it believes, --proxy-address, IPv6 players by their /64; wrong join tokens; pages not known to be this server's own, and names it does not know (DNS rebinding); /changes.md, the latest headings only; plain HTTP per address; a WebSocket that reads nothing)\n",
                bad ? "FAILED" : "ok", requests, originChecks, frameChecks);
    return bad;
}
