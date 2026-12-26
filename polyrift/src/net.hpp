// Dependency-free HTTP + WebSocket server (single thread, select() based).
// Serves the static client from a folder and upgrades /ws/* requests to WebSockets.
#pragma once
#include <cstdint>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

namespace net {

#ifdef _WIN32
using sock_t = uintptr_t;
#else
using sock_t = int;
#endif

struct Conn {
    sock_t fd = 0;
    std::string in, out;
    size_t outPos = 0;
    size_t headScan = 0;   // how much of `in` has already been searched for the end of the request head
    bool ws = false;       // upgraded to WebSocket
    bool closing = false;  // close once the output buffer is flushed
    bool dead = false;     // remove at end of poll
    // A plain HTTP answer has gone out and this side is shut (see Server::flush): what the client
    // still sends is read and dropped until it closes or this time (milliseconds) has passed.
    int64_t lingerUntil = 0;
    size_t drained = 0;    // bytes dropped while lingering
    bool peerDone = false; // plain HTTP: the client has shut its side; it still gets the rest of its answer
    std::string path;      // request path of the WebSocket upgrade
    std::string ip;        // peer address (or the proxy-reported one with trustProxy)
    uint32_t peer = 0;     // the address the socket really comes from (IPv4, host byte order)
    void* user = nullptr;  // owned by the application
    int64_t created = 0, lastActive = 0;  // milliseconds, steady clock
    int64_t sentAt = 0;    // plain HTTP: when the client last took a part of the answer
    bool left = false;     // WebSocket: onClose has been called (its last bytes may still be on their way)
    int64_t msgWindow = 0;
    int msgCount = 0;
    // A message the client sent in pieces (WebSocket fragmentation): the pieces so far, and the
    // opcode of its first piece (0 = no message in pieces under way).
    std::string frag;
    int fragOp = 0;
    // The page that opened this WebSocket is not known to be one of this server's own (it was let in
    // only because the Host header could not tell, or because --allow-origin "*" lets every site in).
    // Developer codes and staff tokens from such a connection are not looked at (Room::onMessage).
    bool foreignPage = false;
};

// "10.0.0.5" or "10.0.0.0/8" (an IPv4 address, or a network of them) into an address and a mask, both
// in host byte order. False when it is neither (--proxy-address checks what it is given with this).
bool parseNet(const std::string& text, uint32_t& addr, uint32_t& mask);

// The address a player is known by (bans, limits, guessing guards, Tag): an IPv4 address as it is (a
// port after it is taken off, and an IPv4 address written as IPv6, ::ffff:1.2.3.4, becomes 1.2.3.4); an
// IPv6 address cut to its /64 network, "2001:db8:0:1::/64", because one subscriber is usually given a
// whole /64 and could otherwise take a fresh address for every ban; anything else cut to 64 printable
// characters. Only X-Forwarded-For (from a trusted proxy) can bring anything but IPv4.
std::string normalizeAddress(const std::string& text);

// "https://Game.Example:443/x" -> "game.example": the host (and the port, unless it is the scheme's
// own) of an Origin or of a URL in servers.json, in lower case. Empty when it is not an http(s) address.
std::string originAuthority(const std::string& origin);

class Server {
public:
    std::function<void(Conn&)> onOpen;
    std::function<void(Conn&)> onClose;
    std::function<void(Conn&, const uint8_t*, size_t)> onMessage;

    // Abuse limits. Sensible defaults for a small public server; all adjustable from main.cpp.
    int maxConns = 600;        // total sockets
    int maxPerIp = 6;          // WebSocket connections per address, 0 = unlimited. Sockets of any kind per
                               // address: four times this plus eight (see Server::socketsPerIp)
    bool trustProxy = false;   // take the client address from X-Forwarded-For (only behind your own reverse proxy,
                               // and only from a connection that comes from a proxy's address: Server::fromProxy)
    // With trustProxy, the addresses a reverse proxy of this server's own connects from: this machine
    // (127.x) always, and these networks (--proxy-address), each an address and a mask. Not every private
    // address: in a container every player can arrive from the bridge's private address, and then anyone
    // could claim any address with X-Forwarded-For.
    std::vector<std::pair<uint32_t, uint32_t>> proxyNets;
    bool fromProxy(uint32_t peer) const;
    int httpTimeoutMs = 10000; // a plain HTTP request must arrive within this, and its answer may not stand still for longer...
    int httpMaxMs = 120000;    // ...nor take longer than this in all (a slow phone still gets its files; nobody holds a connection for ever)
    // The longest request head (request line and headers) that is read: a longer one is answered 431 and
    // the connection closed. A browser's head is one or two KB, cookies included. (Heads used to be read
    // up to 1 MB, and the whole buffer was searched again for the blank line every time a few more bytes
    // arrived, so one address dripping bytes into a few such heads kept the server busy and lagged every arena.)
    size_t maxHead = 16 * 1024;
    // After a plain HTTP answer the server shuts its side and reads what the client still sends for
    // up to this long before closing (a lingering close; see Server::flush).
    int lingerMs = 1000;
    int wsIdleMs = 45000;      // drop WebSockets that send nothing for this long (the client pings every 10 s)
    int maxMsgsPerSec = 200;   // per connection
    // What may wait to be sent to one WebSocket before it is dropped as hopelessly slow. A snapshot is a
    // few KB and the init message about 98 KB, so this is plenty; 600 connections at it are 300 MB.
    size_t maxQueued = 512 * 1024;
    // Plain HTTP (files, /status, /changes.md) per address, while maxPerIp > 0: a byte allowance of
    // httpBurstBytes that refills at httpBytesPerSec. Each answer costs its size, at least httpMinCost,
    // and one that does not fit is answered 429 instead. A whole page load is about 300 KB.
    int64_t httpBurstBytes = 4 << 20;
    int64_t httpBytesPerSec = 512 << 10;
    int64_t httpMinCost = 2048;
    // New WebSocket connections per address (only while maxPerIp > 0): wsBurst in a row, then one every
    // wsRefillMs. A reload or a change of slot is one connection, so players never notice; a script that
    // opens and closes connections as fast as it can is held to 20 a minute. Every connection is sent the
    // arena's ~98 KB init message, so without this one address could make the server send megabytes a second.
    int wsBurst = 12;
    int wsRefillMs = 3000;

    std::function<std::string()> onStatus;  // body for GET /status (JSON; any page may read it, for server lists)
    // Bans (moderation.cpp): a WebSocket from an address this says yes to is refused (403).
    std::function<bool(const std::string& ip)> refuse;
    std::string joinToken;    // a private server: a WebSocket must ask for /ws/N?join=TOKEN (empty = anyone)
    // Wrong join tokens: one address may send joinTries of them in joinWindowMs; after that every
    // WebSocket it opens is refused (429) for joinLockMs, the right token included.
    int joinTries = 10;
    int joinWindowMs = 10 * 60 * 1000;
    int joinLockMs = 10 * 60 * 1000;
    // Which web pages may open a WebSocket (the Origin header a browser sends). A page of this server
    // (the Origin names the Host the browser asked for) always may, and so may a program that sends
    // no Origin at all. Beyond that: the sites in allowedOrigins (main.cpp puts --allow-origin and the
    // servers of public/servers.json there, as originAuthority gives them), or any site with anyOrigin.
    // strictOrigin (--allow-origin was given): only those. Without it, a page is also let in when the
    // Host header does not name a site (a reverse proxy that passes its own address on, as nginx
    // does unless told otherwise), because then this server cannot tell its own pages from others.
    std::vector<std::string> allowedOrigins;
    bool anyOrigin = false;
    bool strictOrigin = false;
    std::string changesFile;  // served as /changes.md (the client's "What's new"), empty or missing = 404
    // /changes.md is not the whole file: only the # and ## headings of its first changesEntries updates
    // (all What's new shows), made once and made again only when the file changes.
    int changesEntries = 8;

    // bindAddr is a dotted IPv4 address: "0.0.0.0" = reachable from other machines, "127.0.0.1" = this machine only.
    bool listen(int port, const std::string& publicDir, const std::string& bindAddr = "0.0.0.0");
    void shutdown();  // flush what we can and close every socket
    // Wait up to timeoutMs for network activity and process it.
    void poll(int timeoutMs);
    void send(Conn& c, const std::string& payload, bool binary);
    void kick(Conn& c);                   // close a WebSocket once what is queued for it has gone out
    int kickIp(const std::string& ip);    // ...every WebSocket from this address; how many
    size_t connections() const { return conns_.size(); }
    int port() const;  // the port listen() bound to (it picks a free one when given 0); 0 before listen()

private:
    void handleRead(Conn& c);
    bool handleHttp(Conn& c);
    void handleFrames(Conn& c);
    void serveFile(Conn& c, std::string path);
    void flush(Conn& c);
    int socketsPerIp(uint32_t peer) const;  // sockets of any kind one address may hold (0 = no limit)
    bool makeRoom();           // every slot is taken: drop the oldest connection that is not a player
    bool takeWsToken(const std::string& ip, int64_t now);  // may this address open one more WebSocket now?
    // May the page open a WebSocket here? `own` (when given) is set to whether it is known to be one
    // of this server's own pages, or a program that sends no Origin.
    bool originAllowed(const std::string& origin, const std::string& host, const std::string& forwardedHost, bool* own = nullptr);
    bool originWarned_ = false;  // the log has been told once that a proxy hides which site a page came from
    bool hostWarned_ = false;    // ...and once that a page came from a site name this server does not know as its own
    bool knownHost(const std::string& authority) const;  // a name the server may trust as its own (originAllowed)
    bool joinLocked(const std::string& ip, int64_t now);  // this address has sent too many wrong join tokens
    void joinFailed(const std::string& ip, int64_t now);
    struct JoinGuard { int fails = 0; int64_t since = 0, lockedUntil = 0; };
    std::unordered_map<std::string, JoinGuard> joinGuard_;  // per address: wrong join tokens lately

    sock_t lfd_ = 0;
    int64_t acceptAfter_ = 0;  // no file descriptors were left: new connections wait until this time (see poll)
    std::string dir_;
    std::list<Conn> conns_;
    struct Bucket { double tokens; int64_t at; };
    std::unordered_map<std::string, Bucket> buckets_;  // per address: new WebSockets it may still open
    int64_t bucketSweep_ = 0;
    std::unordered_map<std::string, Bucket> httpBuckets_;  // per address: bytes of plain HTTP it may still be sent
    int64_t httpSweep_ = 0;
    bool takeHttpBytes(const std::string& ip, int64_t bytes, int64_t now);
    std::string changesDigest_;  // what /changes.md answers (see changesEntries), and the file it was made from
    std::string changesFrom_;
    int64_t changesSize_ = -1;
    long long changesTime_ = 0;
    const std::string& changesDigest();
};

}  // namespace net
