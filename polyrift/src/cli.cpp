// The command line (see cli.hpp). Moved out of main.cpp unchanged, so that the self-test can
// check it; main() applies what it reads.
#include "cli.hpp"
#include "moderation.hpp"
#include "net.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

// Eight slots: every version of a family of modes takes turns in one slot.
const char* const DEFAULT_SLOTS =
    "ffa/maze/portalffa/portalmaze,"
    "2tdm/4tdm/maze2tdm/maze4tdm/portal2tdm/portal4tdm/portalmaze2tdm/portalmaze4tdm,"
    "dom/mazedom/portaldom/portalmazedom,"
    "mother/ctf/mazemother/mazectf/portalmother/portalctf/portalmazemother/portalmazectf,"
    "siege/assault/portalassault,"
    "rush/endless/mazerush/mazeendless/portalrush/portalendless/portalmazerush/portalmazeendless,"
    "tag/br/koth/mazetag/mazebr/mazekoth/portalbr/portalkoth/portalmazebr/portalmazekoth,"
    "sandbox";

bool parseMode(const std::string& name, Mode& out) {
    static const std::pair<const char*, Mode> names[] = {
        {"ffa", M_FFA}, {"maze", M_MAZE}, {"2tdm", M_TDM2}, {"4tdm", M_TDM4}, {"dom", M_DOM}, {"mazedom", M_MAZEDOM}, {"rush", M_RUSH},
        {"sandbox", M_SANDBOX}, {"tag", M_TAG}, {"br", M_BR}, {"mother", M_MOTHER}, {"koth", M_KOTH}, {"siege", M_SIEGE}, {"ctf", M_CTF},
        {"endless", M_ENDLESS}, {"assault", M_ASSAULT}};
    for (const auto& n : names)
        if (name == n.first) { out = n.second; return true; }
    return false;
}

// "portalmaze2tdm", "maze4tdm", "portalffa", "mazeportalrush": the words "portal" and "maze", in
// either order, in front of a mode's name. "maze" alone is the maze FFA, as it always was, and
// "portalmaze" its portal version. Siege and the Sandbox have no other versions.
bool parseVariant(const std::string& name, Variant& out) {
    std::string rest = name;
    bool maze = false, portal = false;
    for (bool more = true; more;) {
        more = false;
        if (!portal && rest.rfind("portal", 0) == 0) { portal = more = true; rest.erase(0, 6); }
        if (!maze && rest.rfind("maze", 0) == 0 && rest != "mazedom") { maze = more = true; rest.erase(0, 4); }
    }
    if (rest.empty() && maze) rest = "ffa";  // "maze", "portalmaze"
    Mode m;
    if (!parseMode(rest, m)) return false;
    if (m == M_MAZE || m == M_MAZEDOM) {  // ("mazedom" is a name of its own)
        if (maze) return false;
        maze = true;
        m = m == M_MAZE ? M_FFA : M_DOM;
    }
    if ((m == M_SIEGE || m == M_SANDBOX) && (maze || portal)) return false;
    out = Variant(m == M_FFA && maze ? M_MAZE : m == M_DOM && maze ? M_MAZEDOM : m, maze, portal);
    return true;
}

std::vector<std::vector<Variant>> parseSlots(const std::string& spec) {
    std::vector<std::vector<Variant>> slots(1);
    std::string word;
    auto flush = [&]() {
        Variant m;
        if (!parseVariant(word, m)) return false;
        slots.back().push_back(m);
        word.clear();
        return true;
    };
    for (char ch : spec) {
        if (ch == '/' || ch == '|') { if (!flush()) return {}; }
        else if (ch == ',') { if (!flush()) return {}; slots.emplace_back(); }
        else word.push_back(ch);
    }
    if (!flush() || slots.size() > 12) return {};
    return slots;
}

void printUsage(const char* exe) {
    std::printf(
        "usage: %s [options]\n"
        "  --port N           port to listen on (default 3000, or the PORT environment variable)\n"
        "  --bind ADDR        address to listen on: 0.0.0.0 = everyone (default), 127.0.0.1 = this machine only\n"
        "  --public DIR       folder with the web client (default ./public)\n"
        "  --bots N           bots per arena when it is empty; they make room as players join (default 12-16)\n"
        "  --bot-level LEVEL  how well the bots play: easy, normal (default), hard, or mixed (every bot rolls its own)\n"
        "  --max-players N    players allowed in one arena (default 40)\n"
        "  --max-per-ip N     connections (and tanks, waiting ones included) allowed from one address, 0 = unlimited (default 6)\n"
        "  --trust-proxy      read the player's address from X-Forwarded-For (only behind your own reverse proxy).\n"
        "                     The header is only read from connections from this machine (127.x)\n"
        "  --proxy-address ADDR  your reverse proxy connects from this address or network (10.0.0.5, 172.17.0.0/16)\n"
        "                     too: X-Forwarded-For is read from it as well. May be given more than once; implies\n"
        "                     --trust-proxy. Name only your own proxy: anyone connecting from it can claim any address\n"
        "  --start-level N    every tank in every arena spawns at this level (1-45)\n"
        "  --free-level N     holding the level-up key (N) raises a tank to this level for free; 0 = off (default 45)\n"
        "  --boss-minutes N   minutes between boss visits, 0 = no bosses (default 6)\n"
        "  --mutations N      how common mutated polygons are (shiny, legendary, shadow, rainbow, trans, polyhedra):\n"
        "                     a multiplier on the base odds of 1 in 50,000 for shiny. Default 100 (1 shiny in 500);\n"
        "                     0 = none, 1 = the base odds, 20000 = see them all within minutes\n"
        "  --arena-minutes N  FFA, Maze, Teams and Tag arenas close and restart after this many minutes, 0 = never\n"
        "                     (default 45 while any slot has more than one mode, otherwise 0)\n"
        "  --no-chat          players cannot chat (by default they can: Enter, one line of up to 80 characters)\n"
        "  --idle-seconds N   a player who touches no key or button for this long is sent back to the start screen\n"
        "                     (half as long on the death screen), 0 = never (default 180)\n"
        "  --dev-code CODE    code that unlocks the Developer tank, 8 to 64 characters. Without this option\n"
        "                     (or with \"off\") nobody can. Five wrong codes lock out the address they came from\n"
        "  --mod-token TOKEN  a moderator's token (8 to 64 characters, typed into the same box as the developer\n"
        "                     code); moderators kick, ban for up to a day and broadcast with $ commands in chat.\n"
        "                     May be given more than once\n"
        "  --admin-token TOKEN  an admin's token: everything a moderator can do, and permanent bans, $close,\n"
        "                     $level and $team. May be given more than once\n"
        "  --role-file FILE   more tokens, one a line: \"admin TOKEN\" or \"moderator TOKEN\" (# starts a comment)\n"
        "  --ban-file FILE    where permanent bans are kept (default bans.txt, made with the first one)\n"
        "  --word-filter FILE more words for the chat and name filter, one a line; \"off\" switches the filter off\n"
        "  --log-dir DIR      where chat reports and the staff log go (default logs, made when first needed)\n"
        "  --allow-origin SITE  a web site whose pages may connect besides this server's own and the servers\n"
        "                     in public/servers.json, e.g. https://yourgame.example (may be given more than\n"
        "                     once; \"*\" = every site). Once given, only those: use it behind a proxy that does\n"
        "                     not pass the Host header on, or pages of other sites cannot be told apart\n"
        "  --join-token TOKEN a private server: only pages that connect with ?join=TOKEN get in (the server\n"
        "                     picker asks for it); /status still answers, and says the server is private.\n"
        "                     12 to 64 letters, digits, - or _. Ten wrong tokens shut an address out for 10 minutes\n"
        "  --snapshot-rate N  snapshots a second sent to each player: 30 (default), 15 or 10. Fewer use less\n"
        "                     bandwidth and feel less smooth; the client smooths what it gets\n"
        "  --quiet-polygons N a polygon that sits still is sent at least once in N snapshots (default 3);\n"
        "                     1 sends every polygon in every snapshot, as before\n"
        "  --no-sleep         polygons that sit still are simulated every tick anyway (by default they rest)\n"
        "  --threads N        arenas tick on N threads (default 1; at most one a slot). Worth it only for\n"
        "                     busy servers with several CPU cores\n"
        "  --slots LIST       arenas to run. Slots are separated by commas; a slot with several modes separated\n"
        "                     by / picks one at random for every new game. Modes: ffa 2tdm 4tdm dom rush endless\n"
        "                     mother siege assault ctf tag br koth sandbox. Put maze and/or portal in front of a\n"
        "                     name for its maze and wormhole versions (maze2tdm, portalffa, portalmazedom; maze\n"
        "                     alone is the maze FFA). Siege and sandbox come in one version only.\n"
        "                     (default: eight slots, every version of each family of modes in one slot)\n"
        "  --selftest TICKS   simulate every mode without networking and print statistics\n"
        "  --sim MODE MINUTES bots only, no network, at full speed: prints each game's result, then kills and\n"
        "                     deaths by class (for balance work). Honours --bots, --bot-level, --free-level, --boss-minutes\n"
        "                     and --mutations; --seed N gives another run (the same seed repeats a run exactly)\n",
        exe);
}

ParseResult parseOptions(int argc, char** argv, Options& o, std::string& error) {
    bool joinGiven = false;  // (an empty --join-token, an unset variable in a start script, must not open a private server to everyone)
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        // (strtoll, not atoi: atoi is undefined past the range of an int; on Linux "--bots 2147483648" wrapped round to 0 bots)
        auto num = [&](int lo, int hi) { return int(std::clamp<long long>(std::strtoll(argv[++i], nullptr, 10), lo, hi)); };
        if (a == "--port" && i + 1 < argc) { o.port = num(1, 65535); o.portGiven = true; }
        else if (a == "--public" && i + 1 < argc) o.publicDir = argv[++i];
        else if (a == "--bind" && i + 1 < argc) o.bindAddr = argv[++i];
        else if (a == "--bots" && i + 1 < argc) o.bots = num(0, 60);
        else if (a == "--bot-level" && i + 1 < argc) {
            const std::string v = argv[++i];
            static const char* const names[4] = {"easy", "normal", "hard", "mixed"};
            int level = -1;
            for (int k = 0; k < 4; k++)
                if (v == names[k] || v == std::to_string(k)) level = k;
            if (level < 0) {
                error = "bad --bot-level value \"" + v + "\". Use easy, normal, hard or mixed.";
                return ParseResult::Error;
            }
            o.botLevel = level;
        }
        else if (a == "--max-players" && i + 1 < argc) o.maxPlayers = num(1, 500);
        else if (a == "--max-per-ip" && i + 1 < argc) o.maxPerIp = num(0, 100000);
        else if (a == "--trust-proxy") o.trustProxy = true;
        else if (a == "--proxy-address" && i + 1 < argc) { o.proxyAddresses.push_back(argv[++i]); o.trustProxy = true; }
        else if (a == "--dev-code" && i + 1 < argc) o.devCode = argv[++i];
        else if (a == "--no-chat") o.noChat = true;
        else if (a == "--idle-seconds" && i + 1 < argc) o.idleSeconds = num(0, 86400);
        else if (a == "--start-level" && i + 1 < argc) o.startLevel = num(1, MAX_LEVEL);
        else if (a == "--free-level" && i + 1 < argc) o.freeLevel = num(0, MAX_LEVEL);
        else if (a == "--boss-minutes" && i + 1 < argc) o.bossMinutes = num(0, 100000);
        else if (a == "--mutations" && i + 1 < argc) {
            // (std::clamp lets "nan" through as it came: it counts as 0, like any other value that is not a number)
            // (strtod, not atof: the atof of a MinGW build for Windows does not know "inf" and made it 0)
            const double v = std::strtod(argv[++i], nullptr);
            o.mutations = std::isnan(v) ? 0.0 : std::clamp(v, 0.0, 1e9);
        }
        else if (a == "--arena-minutes" && i + 1 < argc) { o.arenaMinutes = num(0, 100000); o.arenaMinutesSet = true; }
        else if (a == "--slots" && i + 1 < argc) o.slotSpec = argv[++i];
        else if (a == "--selftest" && i + 1 < argc) o.selftest = num(1, 100000000);
        else if (a == "--sim" && i + 2 < argc) { o.simMode = argv[++i]; o.simMinutes = num(1, 100000); }
        else if (a == "--seed" && i + 1 < argc) o.simSeed = uint32_t(std::strtoll(argv[++i], nullptr, 10));
        else if (a == "--mod-token" && i + 1 < argc) o.modTokens.push_back(argv[++i]);
        else if (a == "--admin-token" && i + 1 < argc) o.adminTokens.push_back(argv[++i]);
        else if (a == "--role-file" && i + 1 < argc) o.roleFile = argv[++i];
        else if (a == "--ban-file" && i + 1 < argc) o.banFile = argv[++i];
        else if (a == "--word-filter" && i + 1 < argc) {
            const std::string v = argv[++i];
            if (v == "off") o.noFilter = true;
            else o.wordFile = v;
        }
        else if (a == "--log-dir" && i + 1 < argc) o.logDir = argv[++i];
        else if (a == "--join-token" && i + 1 < argc) { o.joinToken = argv[++i]; joinGiven = true; }
        else if (a == "--allow-origin" && i + 1 < argc) o.allowOrigins.push_back(argv[++i]);
        else if (a == "--snapshot-rate" && i + 1 < argc) {
            const int v = num(1, 1000);
            o.snapshotRate = v >= 30 ? 30 : v >= 15 ? 15 : 10;  // (30 divided by a whole number: 1, 2 or 3 ticks a snapshot)
        }
        else if (a == "--quiet-polygons" && i + 1 < argc) o.quietPolygons = num(1, 10);
        else if (a == "--no-sleep") o.noSleep = true;
        else if (a == "--threads" && i + 1 < argc) o.threads = num(1, 12);
        else return a == "--help" ? ParseResult::Help : ParseResult::Usage;
    }
    if (o.devCode == "off") o.devCode.clear();
    if (!o.devCode.empty() && (int(o.devCode.size()) < DEV_CODE_MIN || int(o.devCode.size()) > DEV_CODE_MAX)) {
        error = "--dev-code must be " + std::to_string(DEV_CODE_MIN) + " to " + std::to_string(DEV_CODE_MAX) +
                " characters long. A short code can be guessed.\n"
                "Pick a longer one, or leave the option out: then nobody can become a developer.";
        return ParseResult::Error;
    }
    for (const std::string& p : o.proxyAddresses) {
        uint32_t addr, mask;
        if (!net::parseNet(p, addr, mask)) {
            error = "bad --proxy-address value \"" + p + "\". Give an IPv4 address or network, for example --proxy-address 172.17.0.1 or 10.0.0.0/8.";
            return ParseResult::Error;
        }
    }
    if (joinGiven) {
        bool ok = o.joinToken.size() >= 12 && o.joinToken.size() <= 64;  // (12 or more: short ones can be guessed)
        for (char ch : o.joinToken) ok = ok && (std::isalnum((unsigned char)ch) || ch == '-' || ch == '_');
        if (!ok) {
            error = "--join-token must be 12 to 64 letters, digits, - or _ (it travels in the page's address; a short one can be guessed).";
            return ParseResult::Error;
        }
    }
    return ParseResult::Run;
}

void applyRoomDefaults(const Options& o) {
    if (o.botLevel >= 0) Room::botLevelDefault = o.botLevel;
    if (o.noChat) Room::chatDefault = false;
    if (o.idleSeconds >= 0) Room::idleDefault = o.idleSeconds;
    Room::snapEvery = TICK_RATE / std::clamp(o.snapshotRate, 10, TICK_RATE);
    Room::quietEvery = std::clamp(o.quietPolygons, 1, 10);
    Room::entitySleep = !o.noSleep;
}

bool applyModeration(const Options& o, std::string& error) {
    for (const std::string& t : o.modTokens)
        if (!mod::addToken(t, mod::R_MODERATOR, error)) { error = "--mod-token: " + error; return false; }
    for (const std::string& t : o.adminTokens)
        if (!mod::addToken(t, mod::R_ADMIN, error)) { error = "--admin-token: " + error; return false; }
    if (!o.roleFile.empty() && !mod::loadRoleFile(o.roleFile, error)) return false;
    mod::setBanFile(o.banFile);
    if (!mod::loadBans(error)) return false;
    mod::setFilter(!o.noFilter);
    if (!o.wordFile.empty() && !mod::loadWordFile(o.wordFile, error)) return false;
    mod::setLogDir(o.logDir);
    return true;
}
