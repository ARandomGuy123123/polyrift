// The network self-test (part of --selftest): a real net::Server on a free port of this machine,
// and plain sockets that talk to it the way browsers, broken clients and attackers would. Checks
// the static files (no way out of the public folder), the HTTP and WebSocket handshakes, how
// frames are read, and the limits: --max-per-ip, the total of sockets, messages a second, idle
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
        char buf[16384];
        for (;;) {
            const int n = int(::recv(fd, buf, int(sizeof(buf)), 0));
            if (n > 0) { got.append(buf, size_t(n)); continue; }
            if (n == 0 || !blocked()) closed = true;  // an orderly close, or a reset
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
    Peer& connect() {
        peers.push_back(std::make_unique<Peer>());
        Peer& p = *peers.back();
        p.fd = (raw_t)::socket(AF_INET, SOCK_STREAM, 0);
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

    int requests = 0, frameChecks = 0;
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
        // Not GET, not HTTP, or never finished.
        const std::string tlsHello("\x16\x03\x01\x02\x00\x01\x00\x01\xfc\x03\x03\r\n\r\n", 15);  // (NUL bytes inside: not a C string)
        for (const std::string& req : {std::string("POST / HTTP/1.1\r\nContent-Length: 0\r\n\r\n"), std::string("HEAD / HTTP/1.1\r\n\r\n"),
                                       std::string("PUT /index.html HTTP/1.1\r\n\r\n"), std::string("\r\n\r\n"), std::string("GARBAGE\r\n\r\n"), tlsHello,
                                       std::string("get / HTTP/1.1\r\n\r\n")}) {
            r = b.request(req);
            requests++;
            if (!startsWith(r, "HTTP/1.1 405 Method Not Allowed")) fail("a request that is not a GET is answered 405 (" + std::to_string(req.size()) + " bytes)");
        }
        r = b.request("GET / HTTP/1.1\r\n\r\nGET /sub/a.txt HTTP/1.1\r\n\r\nGET /status HTTP/1.1\r\n\r\n");
        requests++;
        if (count(r, "HTTP/1.1 ") != 1) fail("one request per connection: pipelined requests after the first are not answered");
        {   // a request that never ends with a blank line: dropped when it passes 1 MB
            Peer& p = b.connect();
            b.write(p, "GET / HTTP/1.1\r\nX-Junk: " + std::string(1100000, 'j'));
            b.pump(2000, [&] { return p.closed; });
            if (!p.closed || !p.got.empty()) fail("a request head of more than 1 MB is dropped without an answer");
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
        }
        {
            const size_t before = b.opened.size();
            r = b.request("GET /ws/1 HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n");  // no key
            if (b.opened.size() != before || !startsWith(r, "HTTP/1.1 404")) fail("an upgrade without Sec-WebSocket-Key is not a WebSocket");
            r = b.request("GET /ws/1 HTTP/1.1\r\nno colon here\r\n:\r\nUpgrade:\r\nSec-WebSocket-Key: x\r\n\r\n");  // odd header lines
            if (b.opened.size() != before || !startsWith(r, "HTTP/1.1 404")) fail("header lines without a colon or a value are skipped");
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
        b.server.shutdown();
    }
    fs::remove_all(root, ec);
    std::printf("network: %s (%d HTTP requests: files, every way out of the public folder, bad methods, pipelining, 1 MB and slow heads; "
                "the WebSocket handshake; %d frame checks; --max-per-ip, new WebSockets a minute, sockets per address, the total, messages a second, idle sockets, --trust-proxy)\n",
                bad ? "FAILED" : "ok", requests, frameChecks);
    return bad;
}
