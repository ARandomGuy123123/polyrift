// Moderation, shared by every arena: staff tokens and their roles, address bans, the word filter,
// chat reports and the operator log. Everything here is used from the network's thread only (packets,
// connections, the command line), never from an arena's tick, so it needs no locks.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mod {

enum Role : uint8_t { R_NONE = 0, R_MODERATOR = 1, R_ADMIN = 2 };
constexpr size_t TOKEN_MIN = 8, TOKEN_MAX = 64;  // a staff token's length (like the developer code)
const char* roleName(int role);                  // "moderator", "admin", "player"

// Staff tokens: --mod-token, --admin-token and the lines of --role-file ("admin TOKEN" or
// "moderator TOKEN"; # starts a comment). False, with `err` set, for a bad token or file.
bool addToken(const std::string& token, Role role, std::string& err);
bool loadRoleFile(const std::string& path, std::string& err);
Role roleFor(const std::string& code);  // R_NONE if no token matches
bool hasTokens();
void clearTokens();  // (the self-test)

// Bans, by address. A temporary ban lasts while the server runs; a permanent one is also written to
// the ban file (--ban-file, default bans.txt in the working folder, made with the first permanent
// ban) and read back at the next start.
void setBanFile(const std::string& path);
bool loadBans(std::string& err);  // the ban file is missing: no bans, and true
bool banned(const std::string& addr, int* minutesLeft = nullptr);  // minutesLeft: 0 for a permanent ban
void ban(const std::string& addr, int minutes, const std::string& name);  // minutes 0 = permanent
bool unban(const std::string& addr);
std::vector<std::string> listBans();  // "1.2.3.4 (name) for 25 more minutes"
void clearBans();  // (the self-test: forgets them all, the file is not touched)

// The word filter for chat lines and names: each listed word, wherever a word starts with it, is
// replaced with asterisks. Capitals and the usual stand-ins (0 for o, 1 for i, $ for s...) are seen
// through. --word-filter FILE adds a word a line to the built-in list; "off" switches it off.
void setFilter(bool on);
bool loadWordFile(const std::string& path, std::string& err);
std::string filter(const std::string& text);
const std::vector<std::string>& words();

// Logs (--log-dir, default logs): every staff command goes into operators.log, and a chat report
// is written to a file of its own. Both are made when first needed.
void setLogDir(const std::string& dir);
void opLog(const std::string& line);
bool writeReport(const std::string& slot, const std::string& body, std::string& path);
// May this address send a chat report now? One an address every REPORT_GAP seconds, whichever of its
// tabs and arenas it comes from, and REPORT_HOUR in an hour for the whole server, so that reports
// cannot be used to fill the disk. `wait`: seconds to go when not.
constexpr int REPORT_GAP = 180, REPORT_HOUR = 30;
bool reportAllowed(const std::string& addr, int& wait);
void clearReportLimits();  // (the self-test)
std::string clockText();  // the wall-clock time, "2026-12-20 18:44:03"
void setQuiet(bool quiet);  // (the self-test) nothing printed for the staff log

}  // namespace mod
