#include "net.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef FD_SETSIZE
#define FD_SETSIZE 1024
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
static void closeSock(net::sock_t s) { closesocket((SOCKET)s); }
static void shutWrite(net::sock_t s) { ::shutdown((SOCKET)s, SD_SEND); }
static bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
static void setNonBlocking(net::sock_t s) {
    u_long m = 1;
    ioctlsocket((SOCKET)s, FIONBIO, &m);
}
#define SEND_FLAGS 0
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
static void closeSock(net::sock_t s) { ::close(s); }
static void shutWrite(net::sock_t s) { ::shutdown(s, SHUT_WR); }
static bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void setNonBlocking(net::sock_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
#endif

namespace net {

// ---------------------------------------------------------------- SHA-1 / Base64
// Only needed for the WebSocket handshake (Sec-WebSocket-Accept).
static std::string sha1(const std::string& msg) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::string m = msg;
    uint64_t bits = uint64_t(msg.size()) * 8;
    m.push_back(char(0x80));
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back(char((bits >> (i * 8)) & 0xff));
    auto rol = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t(uint8_t(m[off + i * 4])) << 24) | (uint32_t(uint8_t(m[off + i * 4 + 1])) << 16) |
                   (uint32_t(uint8_t(m[off + i * 4 + 2])) << 8) | uint32_t(uint8_t(m[off + i * 4 + 3]));
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string out;
    for (uint32_t v : h)
        for (int i = 3; i >= 0; i--) out.push_back(char((v >> (i * 8)) & 0xff));
    return out;
}

static std::string base64(const std::string& in) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t v = (uint8_t(in[i]) << 16) | (uint8_t(in[i + 1]) << 8) | uint8_t(in[i + 2]);
        out.push_back(T[(v >> 18) & 63]); out.push_back(T[(v >> 12) & 63]);
        out.push_back(T[(v >> 6) & 63]);  out.push_back(T[v & 63]);
    }
    if (i + 1 == in.size()) {
        uint32_t v = uint8_t(in[i]) << 16;
        out.push_back(T[(v >> 18) & 63]); out.push_back(T[(v >> 12) & 63]);
        out += "==";
    } else if (i + 2 == in.size()) {
        uint32_t v = (uint8_t(in[i]) << 16) | (uint8_t(in[i + 1]) << 8);
        out.push_back(T[(v >> 18) & 63]); out.push_back(T[(v >> 12) & 63]);
        out.push_back(T[(v >> 6) & 63]);  out.push_back('=');
    }
    return out;
}

static int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

// ---------------------------------------------------------------- which pages may connect
// The host[:port] of a Host header, in lower case, without the default ports.
static std::string hostAuthority(std::string h) {
    h = lower(h);
    const size_t a = h.find_first_not_of(" \t"), b = h.find_last_not_of(" \t");
    h = a == std::string::npos ? std::string() : h.substr(a, b - a + 1);
    for (const char* port : {":80", ":443"})
        if (h.size() > std::strlen(port) && h.compare(h.size() - std::strlen(port), std::string::npos, port) == 0) h.erase(h.size() - std::strlen(port));
    return h;
}

std::string originAuthority(const std::string& origin) {
    const std::string o = lower(origin);
    std::string rest, port;
    if (o.rfind("http://", 0) == 0) { rest = o.substr(7); port = ":80"; }
    else if (o.rfind("https://", 0) == 0) { rest = o.substr(8); port = ":443"; }
    else return "";
    rest = rest.substr(0, rest.find_first_of("/?#"));
    // A host name or address (letters, digits, dots and dashes, or [an IPv6 address]), then an optional :port.
    size_t hostEnd;
    if (!rest.empty() && rest[0] == '[') {
        hostEnd = rest.find(']');
        if (hostEnd == std::string::npos || hostEnd < 2) return "";
        for (size_t i = 1; i < hostEnd; i++)
            if (!std::isxdigit((unsigned char)rest[i]) && rest[i] != ':' && rest[i] != '.') return "";
        hostEnd++;
    } else {
        hostEnd = rest.find(':');
        if (hostEnd == std::string::npos) hostEnd = rest.size();
        if (hostEnd == 0) return "";
        for (size_t i = 0; i < hostEnd; i++)
            if (!std::isalnum((unsigned char)rest[i]) && rest[i] != '.' && rest[i] != '-') return "";
    }
    if (hostEnd < rest.size()) {
        if (rest[hostEnd] != ':' || hostEnd + 1 == rest.size() || rest.size() - hostEnd > 6) return "";
        for (size_t i = hostEnd + 1; i < rest.size(); i++)
            if (!std::isdigit((unsigned char)rest[i])) return "";
    }
    if (rest.size() > port.size() && rest.compare(rest.size() - port.size(), std::string::npos, port) == 0) rest.erase(rest.size() - port.size());
    return rest;
}

static bool parseIPv4(const std::string& s, uint32_t& out);  // (below)

// "localhost", "127.x.x.x" or "[::1]", with or without a port: this machine. (A whole address: a site
// may be called "127.evil.example", and that is a stranger's.)
static bool loopback(const std::string& authority) {
    std::string h = authority;
    if (!h.empty() && h[0] == '[') h = h.substr(0, h.find(']') + 1);
    else h = h.substr(0, h.find(':'));
    uint32_t a;
    return h == "localhost" || h == "[::1]" || (parseIPv4(h, a) && (a >> 24) == 127);
}

// ---------------------------------------------------------------- addresses
// "a.b.c.d", each part 0 to 255 written in decimal, and nothing else.
static bool parseIPv4(const std::string& s, uint32_t& out) {
    uint32_t v = 0;
    int parts = 0;
    size_t i = 0;
    while (parts < 4) {
        if (i >= s.size() || !std::isdigit((unsigned char)s[i])) return false;
        uint32_t n = 0;
        size_t digits = 0;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) {
            n = n * 10 + uint32_t(s[i] - '0');
            if (++digits > 3 || n > 255) return false;
            i++;
        }
        v = (v << 8) | n;
        if (++parts < 4) {
            if (i >= s.size() || s[i] != '.') return false;
            i++;
        }
    }
    if (i != s.size()) return false;
    out = v;
    return true;
}

static std::string dotted(uint32_t a) {
    return std::to_string(a >> 24) + "." + std::to_string((a >> 16) & 255) + "." + std::to_string((a >> 8) & 255) + "." + std::to_string(a & 255);
}

// Eight 16-bit groups from an IPv6 address: "::" stands for a run of zero groups, and the last 32 bits
// may be written as an IPv4 address (::ffff:1.2.3.4).
static bool parseIPv6(const std::string& s, uint16_t g[8]) {
    if (s.empty() || s.size() > 45) return false;
    std::vector<uint32_t> head, tail;
    bool gap = false;
    std::vector<uint32_t>* cur = &head;
    size_t i = 0;
    if (s.compare(0, 2, "::") == 0) {
        gap = true;
        cur = &tail;
        i = 2;
    } else if (s[0] == ':') {
        return false;
    }
    while (i < s.size()) {
        size_t j = i;
        while (j < s.size() && s[j] != ':') j++;
        const std::string part = s.substr(i, j - i);
        if (part.find('.') != std::string::npos) {  // an IPv4 address: the last 32 bits
            uint32_t a;
            if (j != s.size() || !parseIPv4(part, a)) return false;
            cur->push_back(a >> 16);
            cur->push_back(a & 0xffff);
            i = j;
            break;
        }
        if (part.empty() || part.size() > 4) return false;
        uint32_t v = 0;
        for (char ch : part) {
            if (!std::isxdigit((unsigned char)ch)) return false;
            v = v * 16 + uint32_t(std::isdigit((unsigned char)ch) ? ch - '0' : (std::tolower((unsigned char)ch) - 'a' + 10));
        }
        cur->push_back(v);
        if (j == s.size()) { i = j; break; }
        if (j + 1 < s.size() && s[j + 1] == ':') {  // "::"
            if (gap) return false;
            gap = true;
            cur = &tail;
            i = j + 2;
            if (i == s.size()) break;
        } else {
            i = j + 1;
            if (i == s.size()) return false;  // a single ':' at the end
        }
    }
    const size_t n = head.size() + tail.size();
    if (gap ? n > 7 : n != 8) return false;
    size_t k = 0;
    for (uint32_t v : head) g[k++] = uint16_t(v);
    for (size_t z = 0; z < 8 - n; z++) g[k++] = 0;
    for (uint32_t v : tail) g[k++] = uint16_t(v);
    return true;
}

bool parseNet(const std::string& text, uint32_t& addr, uint32_t& mask) {
    const size_t slash = text.find('/');
    uint32_t a;
    if (!parseIPv4(text.substr(0, slash), a)) return false;
    int bits = 32;
    if (slash != std::string::npos) {
        const std::string b = text.substr(slash + 1);
        if (b.empty() || b.size() > 2 || !std::all_of(b.begin(), b.end(), [](char ch) { return std::isdigit((unsigned char)ch); })) return false;
        bits = std::stoi(b);
        if (bits > 32) return false;
    }
    mask = bits == 0 ? 0 : uint32_t(0xffffffffu << (32 - bits));
    addr = a & mask;
    return true;
}

std::string normalizeAddress(const std::string& text) {
    const size_t a = text.find_first_not_of(" \t"), b = text.find_last_not_of(" \t");
    std::string t = a == std::string::npos ? std::string() : text.substr(a, b - a + 1);
    if (!t.empty() && t[0] == '[') {  // [IPv6] or [IPv6]:port
        const size_t end = t.find(']');
        if (end != std::string::npos) t = t.substr(1, end - 1);
    }
    t = t.substr(0, t.find('%'));  // (an IPv6 zone: fe80::1%eth0)
    uint32_t v4;
    if (parseIPv4(t, v4)) return dotted(v4);
    const size_t colon = t.find(':');
    if (colon != std::string::npos && t.find(':', colon + 1) == std::string::npos && parseIPv4(t.substr(0, colon), v4)) return dotted(v4);  // a.b.c.d:port
    uint16_t g[8];
    if (parseIPv6(t, g)) {
        if (g[0] == 0 && g[1] == 0 && g[2] == 0 && g[3] == 0 && g[4] == 0 && g[5] == 0xffff) return dotted((uint32_t(g[6]) << 16) | g[7]);
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%x:%x:%x:%x::/64", g[0], g[1], g[2], g[3]);
        return buf;
    }
    std::string shown;
    for (char ch : t)
        if (ch > 32 && ch < 127 && shown.size() < 64) shown += ch;
    return shown;
}

// A reverse proxy of this server's own: this machine, or a network given with --proxy-address.
bool Server::fromProxy(uint32_t peer) const {
    if (!trustProxy) return false;
    if ((peer >> 24) == 127) return true;
    for (const auto& [addr, mask] : proxyNets)
        if ((peer & mask) == addr) return true;
    return false;
}

// May a page whose site is this be taken for one of this server's own? Only a name the server knows:
// an address written as numbers (a browser that asked for 203.0.113.5 really did reach this machine),
// this machine by name (localhost), or a site given with --allow-origin or listed in servers.json.
// Any other name could be a stranger's: with DNS rebinding a site makes its own name point at this
// server, and then the browser sends that name as both Host and Origin.
bool Server::knownHost(const std::string& authority) const {
    if (authority.empty()) return false;
    if (loopback(authority)) return true;
    if (authority[0] == '[') return true;  // an IPv6 address
    uint32_t a;
    if (parseIPv4(authority.substr(0, authority.find(':')), a)) return true;
    for (const std::string& o : allowedOrigins)
        if (o == authority) return true;
    return false;
}

// May a page from `origin` open a WebSocket here? (See Server::allowedOrigins.) Without this any
// web site could have its visitors' browsers join the game in the background, as bots that count
// against those visitors' own addresses.
bool Server::originAllowed(const std::string& origin, const std::string& host, const std::string& forwardedHost, bool* own) {
    bool dummy;
    bool& mine = own ? *own : dummy;
    mine = true;
    if (origin.empty()) return true;               // not a page in a browser (browsers always send Origin)
    const std::string o = originAuthority(origin);
    const std::string h = hostAuthority(host);
    const std::string fh = hostAuthority(forwardedHost.substr(0, forwardedHost.find(',')));
    if (!o.empty()) {
        for (const std::string& a : allowedOrigins)
            if (o == a) return true;
        if (loopback(o) && (h.empty() || loopback(h))) return true;  // a page on this machine
        // The site the browser asked for (or the proxy in front reports): this server's own page, if
        // the name is one it knows (Server::knownHost).
        if (o == h || (!fh.empty() && o == fh)) {
            if (knownHost(o)) return true;
            // A name it does not know: perhaps this server's own, perhaps a site that pointed its name
            // here (DNS rebinding). The page may play; its codes are not looked at (mine = false).
            mine = false;
            if (!hostWarned_) {
                hostWarned_ = true;
                std::string shown;
                for (char ch : o.substr(0, 80))
                    if (ch > 32 && ch < 127) shown += ch;
                std::printf("[origin] a page of %s is not known to be this server's own, so developer codes and staff tokens typed "
                            "into it are not accepted. If that is this server's address, start it with --allow-origin %s\n",
                            shown.c_str(), shown.c_str());
            }
            return true;
        }
    }
    // From here on the page may be let in, but it is not known to be one of this server's own: a page
    // of any site could be behind it, so it may play but its developer codes and staff tokens are not
    // looked at. (Otherwise any page its owner visits could send five wrong codes from the owner's own
    // address and lock the owner out.)
    mine = false;
    if (anyOrigin) return true;                    // every site is welcome
    if (o.empty()) return false;                   // "null" (a file or a sandboxed page) or no web address at all
    if (!strictOrigin && (h.empty() || loopback(h))) {
        // The Host header names this machine, not the site: a proxy in front that does not pass the
        // Host on. This server cannot tell its own pages from other sites' then, so it lets them in.
        if (!originWarned_) {
            originWarned_ = true;
            std::string shown, named;  // (the Host header too is the sender's own text: nothing of it but plain characters goes into the log)
            for (char ch : o.substr(0, 80))
                if (ch > 32 && ch < 127) shown += ch;
            for (char ch : h.substr(0, 80))
                if (ch > 32 && ch < 127) named += ch;
            std::printf("[origin] let in a page from %s: the Host header (\"%s\") does not say which site the browser asked for. Start the "
                        "server with --allow-origin and your site's address (or have the proxy pass the Host header on) so that pages "
                        "of other sites are refused. Until then developer codes and staff tokens typed into such pages are not "
                        "accepted.\n", shown.c_str(), named.c_str());
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- server
bool Server::listen(int port, const std::string& publicDir, const std::string& bindAddr) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
#endif
    dir_ = publicDir;
    lfd_ = (sock_t)::socket(AF_INET, SOCK_STREAM, 0);
#ifndef _WIN32
    // Lets the server restart immediately after a crash or redeploy. (On Windows this flag would
    // allow two servers on one port, so it is left off there.)
    int yes = 1;
    setsockopt(lfd_, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    uint32_t to = 0;
    if (!parseIPv4(bindAddr, to)) return false;  // (the whole of it: "0.0.0.0:8080" is not an address, and its port would go unnoticed)
    addr.sin_addr.s_addr = htonl(to);
    addr.sin_port = htons((uint16_t)port);
    if (::bind(lfd_, (sockaddr*)&addr, sizeof(addr)) != 0) return false;
    if (::listen(lfd_, 64) != 0) return false;
    setNonBlocking(lfd_);
    return true;
}

int Server::port() const {
    if (!lfd_) return 0;
    sockaddr_in addr{};
#ifdef _WIN32
    int len = sizeof(addr);
#else
    socklen_t len = sizeof(addr);
#endif
    if (::getsockname(lfd_, (sockaddr*)&addr, &len) != 0) return 0;
    return ntohs(addr.sin_port);
}

void Server::poll(int timeoutMs) {
    fd_set rs, wsn;
    FD_ZERO(&rs);
    FD_ZERO(&wsn);
    if (nowMs() >= acceptAfter_) FD_SET(lfd_, &rs);
    sock_t maxfd = lfd_;
    for (Conn& c : conns_) {
        if (!c.peerDone) FD_SET(c.fd, &rs);
        if (c.out.size() > c.outPos) FD_SET(c.fd, &wsn);
        maxfd = std::max(maxfd, c.fd);
    }
    timeval tv;
    if (timeoutMs < 0) timeoutMs = 0;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    int n = ::select(int(maxfd) + 1, &rs, &wsn, nullptr, &tv);
    if (n > 0) {
        for (Conn& c : conns_) {
            if (c.dead) continue;
            if (FD_ISSET(c.fd, &rs)) handleRead(c);
            if (!c.dead && FD_ISSET(c.fd, &wsn)) flush(c);
        }
        if (FD_ISSET(lfd_, &rs)) {
            for (;;) {
                sockaddr_in peer{};
#ifdef _WIN32
                int plen = sizeof(peer);
                sock_t fd = (sock_t)::accept(lfd_, (sockaddr*)&peer, &plen);
                if (fd == (sock_t)INVALID_SOCKET) {
                    if (WSAGetLastError() == WSAEMFILE || WSAGetLastError() == WSAENOBUFS) acceptAfter_ = nowMs() + 100;
                    break;
                }
#else
                socklen_t plen = sizeof(peer);
                sock_t fd = (sock_t)::accept(lfd_, (sockaddr*)&peer, &plen);
                if (fd < 0) {
                    // No descriptors or memory for one more: the caller stays in the queue, so select would
                    // report it again at once and the server would spin. It is asked again in a moment.
                    if (errno == EMFILE || errno == ENFILE || errno == ENOBUFS || errno == ENOMEM) acceptAfter_ = nowMs() + 100;
                    break;
                }
                if (fd >= FD_SETSIZE) { closeSock(fd); continue; }
#endif
                const uint32_t a = ntohl(peer.sin_addr.s_addr);
                // One address may not hold more than its share of the sockets, whatever it does
                // with them: without this a single machine could open every slot with idle
                // connections and nobody else could load the page. (Behind a reverse proxy every
                // connection comes from the proxy, so there the proxy has to do this job.)
                int live = 0, same = 0;
                for (const Conn& o : conns_) {
                    if (o.dead) continue;
                    live++;
                    if (o.peer == a && !o.lingerUntil) same++;  // (a lingering one is finished)
                }
                const int perAddress = socketsPerIp(a);
                if (perAddress > 0 && same >= perAddress) { closeSock(fd); continue; }
                // Full: a connection that is not a player yet (still sending its request, or
                // slow to take its answer) makes way for the newcomer, the oldest first.
                if (live >= maxConns && !makeRoom()) { closeSock(fd); continue; }
                setNonBlocking(fd);
                int yes = 1;
                setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&yes, sizeof(yes));
                conns_.emplace_back();
                Conn& c = conns_.back();
                c.fd = fd;
                c.peer = a;
                c.ip = std::to_string(a >> 24) + "." + std::to_string((a >> 16) & 255) + "." +
                       std::to_string((a >> 8) & 255) + "." + std::to_string(a & 255);
                c.created = c.lastActive = nowMs();
            }
        }
    }
    // Slow or silent connections are not allowed to hold a slot forever.
    int64_t now = nowMs();
    for (Conn& c : conns_) {
        if (c.dead) continue;
        if (!c.ws && (now - std::max(c.created, c.sentAt) > httpTimeoutMs || now - c.created > httpMaxMs)) c.dead = true;
        if (c.lingerUntil && now > c.lingerUntil) c.dead = true;
        if (c.ws && now - c.lastActive > wsIdleMs) c.dead = true;
    }
    for (auto it = conns_.begin(); it != conns_.end();) {
        // A WebSocket that is closing is out of the game at once, whatever is still on its way to it.
        if (it->ws && !it->left && (it->dead || it->closing)) {
            it->left = true;
            if (onClose) onClose(*it);
        }
        if (it->dead) {
            closeSock(it->fd);
            it = conns_.erase(it);
        } else {
            ++it;
        }
    }
}

// How many sockets of any kind (page requests and players together) one address may have open.
// It follows --max-per-ip: four times as many as it may have players, plus a few for loading the
// page. No limit when --max-per-ip is 0, or for the reverse proxy itself with --trust-proxy (every
// connection through it is the proxy's). A connection that does not come from a proxy's address is
// held to the limit as usual, --trust-proxy or not.
int Server::socketsPerIp(uint32_t peer) const {
    if (maxPerIp <= 0 || fromProxy(peer)) return 0;
    return maxPerIp * 4 + 8;
}

// Wrong join tokens (a private server), per address: joinTries in joinWindowMs, then joinLockMs of
// refusals. (Before, wrong tokens cost nothing and one address could try thousands a second.)
bool Server::joinLocked(const std::string& ip, int64_t now) {
    auto it = joinGuard_.find(ip);
    if (it == joinGuard_.end()) return false;
    if (now < it->second.lockedUntil) return true;
    if (it->second.lockedUntil && now - it->second.since > joinWindowMs) joinGuard_.erase(it);  // served its time: a fresh start
    return false;
}

void Server::joinFailed(const std::string& ip, int64_t now) {
    if (joinGuard_.size() >= 8192 && !joinGuard_.count(ip)) {
        // Make room: first whatever no longer matters, then the stalest record.
        for (auto it = joinGuard_.begin(); it != joinGuard_.end();)
            it = (now >= it->second.lockedUntil && now - it->second.since > joinWindowMs) ? joinGuard_.erase(it) : std::next(it);
        if (joinGuard_.size() >= 8192) {
            auto oldest = joinGuard_.begin();
            for (auto it = joinGuard_.begin(); it != joinGuard_.end(); ++it)
                if (it->second.since < oldest->second.since) oldest = it;
            joinGuard_.erase(oldest);
        }
    }
    JoinGuard& g = joinGuard_[ip];
    if (now - g.since > joinWindowMs) {
        g.fails = 0;
        g.since = now;
    }
    if (++g.fails >= joinTries) {
        g.fails = 0;
        g.lockedUntil = now + joinLockMs;
        g.since = now;
        std::string shown;
        for (char ch : ip.substr(0, 64))
            if (ch > 32 && ch < 127) shown += ch;
        std::printf("[join] %d wrong join tokens from %s; that address is refused for %d minutes\n", joinTries, shown.c_str(), joinLockMs / 60000);
    }
}

// Drop the oldest connection that has not become a WebSocket, to make room for a new one when
// every slot is taken. One that has not even finished its request goes before one that is being
// answered. Players are never dropped for this. Returns false when there is nobody to drop.
bool Server::makeRoom() {
    Conn* pick = nullptr;
    for (Conn& o : conns_) {
        if (o.dead || (o.ws && !o.lingerUntil)) continue;
        if (o.lingerUntil) {  // finished already: the first to go
            pick = &o;
            break;
        }
        if (!pick || (pick->closing && !o.closing) || (pick->closing == o.closing && o.created < pick->created)) pick = &o;
    }
    if (!pick) return false;
    pick->dead = true;  // closed and removed at the end of this poll
    return true;
}

// A token bucket per address: wsBurst tokens, one more every wsRefillMs, one taken by each new WebSocket.
bool Server::takeWsToken(const std::string& ip, int64_t now) {
    if (wsBurst <= 0 || wsRefillMs <= 0) return true;
    auto full = [&](const Bucket& b) { return b.tokens + double(now - b.at) / wsRefillMs >= wsBurst; };
    // Forget the addresses whose bucket has filled up again: once a minute, or when the table is big.
    if (now - bucketSweep_ > 60000 || (buckets_.size() >= 8192 && now - bucketSweep_ > 1000)) {
        bucketSweep_ = now;
        for (auto it = buckets_.begin(); it != buckets_.end();) it = full(it->second) ? buckets_.erase(it) : std::next(it);
    }
    auto it = buckets_.find(ip);
    if (it == buckets_.end()) {
        if (buckets_.size() >= 8192) return true;  // (thousands of addresses all busy: the other limits still hold)
        it = buckets_.emplace(ip, Bucket{double(wsBurst), now}).first;
    }
    Bucket& b = it->second;
    b.tokens = std::min(double(wsBurst), b.tokens + double(now - b.at) / wsRefillMs);
    b.at = now;
    if (b.tokens < 1) return false;
    b.tokens -= 1;
    return true;
}

// Plain HTTP per address: a byte allowance (httpBurstBytes, refilled at httpBytesPerSec), as
// takeWsToken does for new WebSockets. Without it one address could ask for the biggest file over
// and over and fill the server's upload.
bool Server::takeHttpBytes(const std::string& ip, int64_t bytes, int64_t now) {
    if (httpBurstBytes <= 0 || httpBytesPerSec <= 0) return true;
    const double perMs = double(httpBytesPerSec) / 1000.0;
    auto full = [&](const Bucket& b) { return b.tokens + double(now - b.at) * perMs >= double(httpBurstBytes); };
    if (now - httpSweep_ > 60000 || (httpBuckets_.size() >= 8192 && now - httpSweep_ > 1000)) {
        httpSweep_ = now;
        for (auto it = httpBuckets_.begin(); it != httpBuckets_.end();) it = full(it->second) ? httpBuckets_.erase(it) : std::next(it);
    }
    auto it = httpBuckets_.find(ip);
    if (it == httpBuckets_.end()) {
        if (httpBuckets_.size() >= 8192) return true;  // (thousands of addresses all busy: the other limits still hold)
        it = httpBuckets_.emplace(ip, Bucket{double(httpBurstBytes), now}).first;
    }
    Bucket& b = it->second;
    b.tokens = std::min(double(httpBurstBytes), b.tokens + double(now - b.at) * perMs);
    b.at = now;
    if (b.tokens < double(bytes)) return false;
    b.tokens -= double(bytes);
    return true;
}

// What /changes.md answers: the # and ## lines of the first changesEntries updates of the changelog,
// which is all What's new shows (a few KB, where the whole file is over 100 KB). Made again only
// when the file's size or time changes, so a request reads nothing from the disk.
const std::string& Server::changesDigest() {
    std::error_code ec;
    if (changesFile.empty() || !std::filesystem::is_regular_file(changesFile, ec) || ec) {
        changesDigest_.clear();
        changesFrom_.clear();
        return changesDigest_;
    }
    const int64_t size = int64_t(std::filesystem::file_size(changesFile, ec));
    const long long time = ec ? 0 : (long long)std::filesystem::last_write_time(changesFile, ec).time_since_epoch().count();
    if (!ec && changesFrom_ == changesFile && size == changesSize_ && time == changesTime_) return changesDigest_;
    changesDigest_.clear();
    changesFrom_ = changesFile;
    changesSize_ = size;
    changesTime_ = time;
    try {
        std::ifstream f(changesFile, std::ios::binary);
        std::string line;
        int updates = 0;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const bool h1 = line.rfind("# ", 0) == 0, h2 = line.rfind("## ", 0) == 0;
            if (h1 && ++updates > changesEntries) break;
            if ((h1 || h2) && updates > 0) changesDigest_ += line + "\n";
        }
    } catch (const std::exception&) {
        changesDigest_.clear();
    }
    return changesDigest_;
}

void Server::shutdown() {
    for (Conn& c : conns_) {
        if (!c.dead) flush(c);
        if (c.ws && !c.left && onClose) onClose(c);
        closeSock(c.fd);
    }
    conns_.clear();
    closeSock(lfd_);
}

void Server::handleRead(Conn& c) {
    char buf[8192];
    if (c.lingerUntil) {  // the answer is out: drop what still comes, until the client closes
        for (;;) {
            int n = (int)::recv(c.fd, buf, sizeof(buf), 0);
            if (n > 0) {
                c.drained += size_t(n);
                if (c.drained > (4u << 20)) { c.dead = true; return; }  // enough: closed anyway
                continue;
            }
            if (n == 0 || !wouldBlock()) c.dead = true;
            return;
        }
    }
    for (;;) {
        int n = (int)::recv(c.fd, buf, sizeof(buf), 0);
        if (n > 0) {
            c.in.append(buf, n);
            if (c.in.size() > (1u << 20)) { c.dead = true; return; }
            if (n < (int)sizeof(buf)) break;
            // A request head has a limit of its own (maxHead): nothing past it is worth reading now.
            // (What is left waits in the socket; handleHttp answers 431 for a head this long.)
            if (!c.ws && !c.closing && c.in.size() > maxHead) break;
        } else if (n == 0) {
            // (An answer that is still going out goes on: "nothing more to send" is not "nothing more to read".)
            if (c.closing && !c.ws && c.out.size() > c.outPos) c.peerDone = true;
            else c.dead = true;
            return;
        } else {
            if (!wouldBlock()) c.dead = true;
            break;
        }
    }
    if (c.dead) return;
    // Once an answer is on its way out the connection is finished: one request each. Anything
    // more that arrives is thrown away. (Answering every further request too would queue the
    // same file again and again for a client that never reads, until memory ran out.)
    if (c.closing) {
        c.in.clear();
        return;
    }
    if (!c.ws) {
        if (!handleHttp(c)) return;
    }
    if (c.ws) handleFrames(c);
}

// Returns true when the connection was upgraded to a WebSocket.
bool Server::handleHttp(Conn& c) {
    // Only what arrived since the last look is searched (from three bytes before it, where a blank
    // line split between two reads begins), so a head that comes a byte at a time costs no more
    // than one that comes at once.
    const size_t from = c.headScan > 3 ? c.headScan - 3 : 0;
    const size_t end = c.in.find("\r\n\r\n", from);
    if (end == std::string::npos && c.in.size() <= maxHead) {
        c.headScan = c.in.size();
        return false;
    }
    if (end == std::string::npos || end > maxHead) {  // too long: refused, unread
        c.in.clear();
        c.headScan = 0;
        c.out += "HTTP/1.1 431 Request Header Fields Too Large\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        c.closing = true;
        flush(c);
        return false;
    }
    std::string head = c.in.substr(0, end);
    c.in.erase(0, end + 4);
    c.headScan = 0;

    std::istringstream ss(head);
    std::string line, method, path;
    std::getline(ss, line);
    {
        std::istringstream rl(line);
        rl >> method >> path;
    }
    std::map<std::string, std::string> hdr;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string k = lower(line.substr(0, colon));
        std::string v = line.substr(colon + 1);
        const size_t a = v.find_first_not_of(" \t"), b = v.find_last_not_of(" \t");  // (spaces and tabs round a value are not part of it)
        hdr[k] = a == std::string::npos ? "" : v.substr(a, b - a + 1);
    }

    if (fromProxy(c.peer) && hdr.count("x-forwarded-for")) {
        // The right-most entry is the one our own reverse proxy appended. Only a connection from a
        // proxy's address (this machine, or --proxy-address) is asked: from anywhere else the header is
        // the sender's own word, and anyone could claim any address with it. Read for every request, so
        // that the allowance for plain HTTP below is per player too, not one for everybody behind the proxy.
        std::string xff = hdr["x-forwarded-for"];
        size_t comma = xff.rfind(',');
        std::string last = comma == std::string::npos ? xff : xff.substr(comma + 1);
        if (last.find_first_not_of(" \t") != std::string::npos) c.ip = normalizeAddress(last);
    }
    if (lower(hdr["upgrade"]).find("websocket") != std::string::npos && hdr.count("sec-websocket-key")) {
        bool ownPage = true;
        if (!originAllowed(hdr["origin"], hdr["host"], hdr["x-forwarded-host"], &ownPage)) {  // another site's page
            c.out += "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            c.closing = true;
            flush(c);
            return false;
        }
        if (refuse && refuse(c.ip)) {  // a banned address
            c.out += "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            c.closing = true;
            flush(c);
            return false;
        }
        if (!joinToken.empty()) {  // a private server: the page must bring the join token
            const int64_t now = nowMs();
            if (joinLocked(c.ip, now)) {  // too many wrong tokens from this address lately: not even looked at
                c.out += "HTTP/1.1 429 Too Many Requests\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                c.closing = true;
                flush(c);
                return false;
            }
            const size_t q = path.find("join=");
            std::string given = q == std::string::npos ? std::string() : path.substr(q + 5);
            given = given.substr(0, given.find('&'));
            unsigned diff = unsigned(given.size() ^ joinToken.size());
            for (size_t i = 0; i < given.size(); i++) diff |= unsigned(given[i] ^ joinToken[i % joinToken.size()]);
            if (diff != 0) {
                joinFailed(c.ip, now);
                c.out += "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                c.closing = true;
                flush(c);
                return false;
            }
            // (The right token does not wipe the count of wrong ones: others behind the same address, a
            // home or a carrier's NAT, must not be able to guess on the strength of one player who gets in.)
        }
        if (maxPerIp > 0) {
            int same = 0;
            for (const Conn& o : conns_)
                if (o.ws && !o.dead && !o.closing && o.ip == c.ip) same++;
            // Too many open at once, or opened too fast (checked second: a refusal costs nothing).
            if (same >= maxPerIp || !takeWsToken(c.ip, nowMs())) {
                c.out += "HTTP/1.1 429 Too Many Requests\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                c.closing = true;
                flush(c);
                return false;
            }
        }
        std::string accept = base64(sha1(hdr["sec-websocket-key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
        c.out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
        c.ws = true;
        c.foreignPage = !ownPage;
        c.lastActive = nowMs();
        c.path = path.substr(0, path.find('?'));
        flush(c);
        if (onOpen) onOpen(c);
        return !c.dead;
    }
    // Plain HTTP: one answer, then the connection closes. Whatever it is costs its size from the address's
    // allowance (takeHttpBytes); an answer that does not fit is replaced by 429.
    const size_t mark = c.out.size();
    const bool headOnly = method == "HEAD";  // (some uptime checkers ask that way) the same answer, without its body
    if (method != "GET" && !headOnly) {
        c.out += "HTTP/1.1 405 Method Not Allowed\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    } else if (path.substr(0, path.find('?')) == "/status" && onStatus) {
        std::string body = onStatus();
        c.out += "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
                 "\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n" + body;
    } else if (path.substr(0, path.find('?')) == "/changes.md") {  // the changelog's headings, kept beside the program rather than in the public folder
        const std::string& body = changesDigest();
        // Any page may read it, like /status: a page that plays here through its server list shows this
        // server's list of changes, not its own.
        if (body.empty()) c.out += "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 13\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n404 Not Found";
        else c.out += "HTTP/1.1 200 OK\r\nContent-Type: text/markdown; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) +
                      "\r\nCache-Control: no-cache\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n" + body;
    } else {
        serveFile(c, path);
    }
    if (headOnly)
        if (const size_t body = c.out.find("\r\n\r\n", mark); body != std::string::npos) c.out.resize(body + 4);
    if (maxPerIp > 0 && !takeHttpBytes(c.ip, std::max<int64_t>(httpMinCost, int64_t(c.out.size() - mark)), nowMs())) {
        c.out.resize(mark);
        c.out += "HTTP/1.1 429 Too Many Requests\r\nContent-Length: 0\r\nRetry-After: 2\r\nConnection: close\r\n\r\n";
    }
    c.closing = true;
    flush(c);
    return false;
}

void Server::serveFile(Conn& c, std::string path) {
    path = path.substr(0, path.find('?'));
    if (path == "/") path = "/index.html";
    bool ok = !path.empty() && path[0] == '/' && path.find("..") == std::string::npos;
    for (char ch : path)
        if (!(std::isalnum((unsigned char)ch) || ch == '.' || ch == '_' || ch == '-' || ch == '/')) ok = false;
    std::string body;
    if (ok) {
        // Only ordinary files are served. A folder ("/." or "//") can be opened like a file on
        // Linux, and reading from it throws: unanswered, that exception would end the whole server.
        const std::string full = dir_ + path;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(full, ec) || ec) {
            ok = false;
        } else {
            try {
                std::ifstream f(full, std::ios::binary);
                if (f) body.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
                else ok = false;
            } catch (const std::exception&) {  // unreadable after all: answer 404 like any other missing file
                ok = false;
                body.clear();
            }
        }
    }
    if (!ok) {
        std::string msg = "404 Not Found";
        c.out += "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: " +
                 std::to_string(msg.size()) + "\r\nConnection: close\r\n\r\n" + msg;
    } else {
        std::string ext = path.substr(path.rfind('.') + 1);
        const char* type = "application/octet-stream";
        if (ext == "html") type = "text/html; charset=utf-8";
        else if (ext == "js") type = "text/javascript; charset=utf-8";
        else if (ext == "css") type = "text/css; charset=utf-8";
        else if (ext == "json") type = "application/json";
        else if (ext == "png") type = "image/png";
        else if (ext == "svg") type = "image/svg+xml";
        else if (ext == "ico") type = "image/x-icon";
        c.out += "HTTP/1.1 200 OK\r\nContent-Type: " + std::string(type) + "\r\nContent-Length: " +
                 std::to_string(body.size()) + "\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n";
        c.out += body;
    }
}

void Server::handleFrames(Conn& c) {
    size_t pos = 0;
    while (!c.dead && !c.closing) {
        size_t avail = c.in.size() - pos;
        if (avail < 2) break;
        const uint8_t* p = (const uint8_t*)c.in.data() + pos;
        const bool fin = (p[0] & 0x80) != 0;  // the last (or only) piece of its message
        int opcode = p[0] & 0x0f;
        bool masked = (p[1] & 0x80) != 0;
        uint64_t len = p[1] & 0x7f;
        size_t hl = 2;
        if (len == 126) {
            if (avail < 4) break;
            len = (uint64_t(p[2]) << 8) | p[3];
            hl = 4;
        } else if (len == 127) {
            if (avail < 10) break;
            len = 0;
            for (int i = 0; i < 8; i++) len = (len << 8) | p[2 + i];
            hl = 10;
        }
        if (!masked || len > 65536) { c.dead = true; break; }  // clients must mask; our messages are tiny
        if (avail < hl + 4 + len) break;
        uint8_t mask[4] = {p[hl], p[hl + 1], p[hl + 2], p[hl + 3]};
        uint8_t* data = (uint8_t*)&c.in[pos + hl + 4];
        for (uint64_t i = 0; i < len; i++) data[i] ^= mask[i & 3];
        pos += hl + 4 + size_t(len);

        int64_t now = nowMs();
        c.lastActive = now;
        if (now - c.msgWindow >= 1000) { c.msgWindow = now; c.msgCount = 0; }
        if (++c.msgCount > maxMsgsPerSec) { c.dead = true; break; }  // flooding

        // A message may come in pieces: a first frame (text or binary) without FIN, then continuation
        // frames (opcode 0), the last with FIN. The pieces are joined and handed on as one message,
        // and control frames (close, ping) between them are handled as usual. What cannot be part of
        // a message is left out, as before: a continuation with nothing to continue is ignored, and a
        // new message that starts before the last one was finished replaces the unfinished one.
        if (opcode == 1 || opcode == 2) {
            c.frag.clear();
            c.fragOp = 0;
            if (fin) {
                if (onMessage) onMessage(c, data, size_t(len));
            } else {
                c.fragOp = opcode;
                c.frag.assign((const char*)data, size_t(len));
            }
        } else if (opcode == 0) {  // continuation
            if (c.fragOp) {
                if (c.frag.size() + len > 65536) { c.dead = true; break; }  // the same limit as one frame: our messages are tiny
                c.frag.append((const char*)data, size_t(len));
                if (fin) {
                    const std::string msg = std::move(c.frag);
                    c.frag.clear();
                    c.fragOp = 0;
                    if (onMessage) onMessage(c, (const uint8_t*)msg.data(), msg.size());
                }
            }
        } else if (opcode == 8) {  // close
            c.out.push_back(char(0x88));
            c.out.push_back(char(0));
            c.closing = true;
            flush(c);
        } else if (opcode == 9) {  // ping -> pong
            if (len < 126) {
                c.out.push_back(char(0x8A));
                c.out.push_back(char(len));
                c.out.append((const char*)data, size_t(len));
                flush(c);
            }
        }
    }
    if (pos > 0) c.in.erase(0, pos);
}

void Server::send(Conn& c, const std::string& payload, bool binary) {
    if (c.dead || c.closing || !c.ws) return;
    size_t len = payload.size();
    c.out.push_back(char(0x80 | (binary ? 2 : 1)));
    if (len < 126) {
        c.out.push_back(char(len));
    } else if (len < 65536) {
        c.out.push_back(char(126));
        c.out.push_back(char((len >> 8) & 0xff));
        c.out.push_back(char(len & 0xff));
    } else {
        c.out.push_back(char(127));
        for (int i = 7; i >= 0; i--) c.out.push_back(char((uint64_t(len) >> (i * 8)) & 0xff));
    }
    c.out += payload;
    if (c.out.size() - c.outPos > maxQueued) {  // hopelessly slow client (maxQueued)
        c.dead = true;
        return;
    }
    flush(c);
}

void Server::kick(Conn& c) {
    if (c.dead || c.closing || !c.ws) return;
    c.out.push_back(char(0x88));  // a close frame, after whatever is still queued
    c.out.push_back(char(0));
    c.closing = true;
    flush(c);
}

int Server::kickIp(const std::string& ip) {
    int n = 0;
    for (Conn& c : conns_)
        if (c.ws && !c.dead && !c.closing && c.ip == ip) {
            kick(c);
            n++;
        }
    return n;
}

void Server::flush(Conn& c) {
    while (c.out.size() > c.outPos) {
        int n = (int)::send(c.fd, c.out.data() + c.outPos, int(std::min<size_t>(c.out.size() - c.outPos, 1 << 16)),
                            SEND_FLAGS);
        if (n > 0) {
            c.outPos += size_t(n);
            c.sentAt = nowMs();
        } else {
            if (!wouldBlock()) c.dead = true;
            break;
        }
    }
    if (c.outPos == c.out.size()) {
        c.out.clear();
        c.outPos = 0;
        if (c.closing) {
            if (!c.lingerUntil) {
                // Closing a socket that still has unread input resets the connection, and then the
                // client may never read the answer that was just sent: Windows throws it away (a
                // head past maxHead, for one, leaves the rest of the request unread; so does a player
                // who is kicked while their keys are on the way, and is not told why). So only this
                // side is shut, which the client reads as the end of the answer, and what it still
                // sends is read and dropped for a moment (handleRead) before the socket is closed.
                shutWrite(c.fd);
                c.lingerUntil = nowMs() + lingerMs;
                if (c.peerDone) c.dead = true;  // (nothing more can come: nothing to wait for)
            }
        }
    } else if (c.outPos > (1u << 16)) {
        c.out.erase(0, c.outPos);
        c.outPos = 0;
    }
}

}  // namespace net
