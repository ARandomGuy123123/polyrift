// The command line: every option main() understands, read into one struct so the self-test can
// check the parsing without starting a server.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "room.hpp"

// The slots a server runs when --slots is not given.
extern const char* const DEFAULT_SLOTS;

// A mode name as typed in --slots and --sim ("ffa", "2tdm", ...).
bool parseMode(const std::string& name, Mode& out);
// A version of a mode as typed in --slots and --sim: "portalmaze2tdm", "maze", "assault"...
bool parseVariant(const std::string& name, Variant& out);
// "ffa/maze,2tdm/portal4tdm,rush" -> one list of versions per slot (at most 12). Empty result = bad input.
std::vector<std::vector<Variant>> parseSlots(const std::string& spec);

struct Options {
    int port = 3000;
    bool portGiven = false;  // --port on the command line: the PORT environment variable is then not looked at
    std::string publicDir = "public", bindAddr = "0.0.0.0";
    int selftest = 0, startLevel = 1, bots = -1, maxPlayers = 40, maxPerIp = 6;
    int freeLevel = MAX_LEVEL, bossMinutes = 6, arenaMinutes = 0;
    bool arenaMinutesSet = false;
    bool trustProxy = false;
    std::string devCode, slotSpec = DEFAULT_SLOTS;
    double mutations = 100;
    std::string simMode;
    int simMinutes = 0;
    uint32_t simSeed = 1;
    // Arena defaults (Room::botLevelDefault, chatDefault, idleDefault); -1 / false = not given.
    int botLevel = -1;
    bool noChat = false;
    int idleSeconds = -1;
    // Bandwidth and CPU: snapshots a second while playing, how often a quiet polygon is sent at least,
    // entity sleep, and the threads the arenas tick on.
    int snapshotRate = 30, quietPolygons = 3, threads = 1;
    bool noSleep = false;
    // Moderation (moderation.hpp): staff tokens, the files, the word filter; and a private server's join token.
    std::vector<std::string> modTokens, adminTokens;
    std::string roleFile, banFile = "bans.txt", wordFile, logDir = "logs", joinToken;
    bool noFilter = false;
    // Web sites whose pages may connect besides this server's own and those in public/servers.json
    // (--allow-origin, as typed: "https://site.example", "site.example:8080", or "*" for every site).
    std::vector<std::string> allowOrigins;
    std::vector<std::string> proxyAddresses;  // --proxy-address: where the reverse proxy connects from, besides this machine
};

enum class ParseResult {
    Run,    // go on: serve, --selftest or --sim
    Help,   // --help: print the usage, exit 0
    Usage,  // an unknown option, or one without its value: print the usage, exit 1
    Error,  // a bad value: print `error` to stderr, exit 1
};

// Reads argv into `o`. Numbers are clamped to their ranges, as they always were; anything that is not
// a number counts as 0 before the clamp. Changes nothing outside `o`.
ParseResult parseOptions(int argc, char** argv, Options& o, std::string& error);
// Applies the arena defaults to Room (what parseOptions used to set while it read).
void applyRoomDefaults(const Options& o);
// Sets up moderation from the options: tokens, the role file, bans and the word filter. False, with
// `error` set, when a token is bad or a file given cannot be read.
bool applyModeration(const Options& o, std::string& error);
void printUsage(const char* exe);
