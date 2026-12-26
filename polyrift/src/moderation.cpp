// Moderation: staff tokens, bans, the word filter and the logs (the mod:: functions, see
// moderation.hpp), and the Room's side of it: chat lines (packets 9 and 12), the $ commands staff
// type into the chat box, and the global leaderboard.
#include "moderation.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

#include "net.hpp"
#include "room.hpp"
#include "room_internal.hpp"

namespace mod {
namespace {
struct Token { std::string code; Role role; };
std::vector<Token> g_tokens;

struct Ban { int64_t until = 0; std::string name; };  // until: steady-clock seconds, 0 = permanent
std::map<std::string, Ban> g_bans;
std::string g_banFile = "bans.txt";

bool g_filterOn = true;
// A short list of common swear words and slurs; --word-filter FILE adds more.
std::vector<std::string> g_words = {"fuck", "shit", "cunt", "bitch", "bastard", "asshole", "whore", "slut",
                                    "pussy", "faggot", "nigger", "nigga", "retard", "rapist", "motherf",
                                    "bullshit", "horseshit", "batshit", "dipshit", "clusterfuck", "dumbfuck"};  // (words that only end in one are not found by it)
// Ordinary words that start like one of those: left alone when they stand as a whole word.
const char* const FINE_WORDS[] = {"pussycat", "pussycats", "pussyfoot", "pussyfooting", "retardant", "retardants", "shitake", "shitakes",
                                  "shitzu", "shitzus", "niggard", "niggardly"};

std::string g_logDir = "logs";
bool g_quiet = false;

int64_t nowSec() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool sameCode(const std::string& a, const std::string& b) {  // compare without stopping at the first difference
    unsigned diff = unsigned(a.size() ^ b.size());
    for (size_t i = 0; i < a.size(); i++) diff |= unsigned(a[i] ^ b[i % std::max<size_t>(1, b.size())]);
    return diff == 0;
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// The next line of a file its owner wrote. Some editors (Windows' Notepad, PowerShell) begin a file with a byte order mark:
// it is no part of the first line, where it hid a word from the filter and a role from the role file.
bool nextLine(std::ifstream& f, std::string& line) {
    const bool first = f.tellg() == std::streampos(0);
    if (!std::getline(f, line)) return false;
    if (first && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
    return true;
}

// An address as it may be written to a file and a log: printable ASCII only.
std::string clean(const std::string& s) {
    std::string out;
    for (char ch : s)
        if (ch > 32 && ch < 127) out += ch;
    return out.substr(0, 64);
}

// An address typed by hand (the ban file, $unban), in the form the server knows its visitors by: an IPv6
// address stands for its /64 network, and one that wraps an IPv4 address is that address.
std::string typedAddress(const std::string& s) {
    std::string a = clean(s);
    if (a.size() > 3 && a.find(':') != std::string::npos && a.compare(a.size() - 3, 3, "/64") == 0) a.resize(a.size() - 3);
    return clean(net::normalizeAddress(a));
}

// One line of the ban file: the address on it (empty: a comment or a blank line) and the name after it.
std::string banLine(const std::string& line, std::string& name) {
    const std::string s = trim(line.substr(0, line.find('#')));
    const size_t sp = s.find_first_of(" \t");
    name = sp == std::string::npos ? std::string() : trim(s.substr(sp));
    return typedAddress(s.substr(0, sp));
}

// Write the permanent bans to the ban file. What its owner wrote there stays: comments, blank lines, and addresses
// added by hand since the start. Only the lines of `lifted` go, the address whose ban has just been lifted.
// The new text goes to a file beside it, which then takes its place: a full disk costs none of the bans kept before.
void saveBans(const std::string& lifted = "") {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string text, line, name;
    std::map<std::string, bool> there;
    const bool exists = fs::exists(g_banFile, ec), regular = fs::is_regular_file(g_banFile, ec);
    if (regular) {
        std::ifstream old(g_banFile);
        while (std::getline(old, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::string addr = banLine(line, name);
            if (!addr.empty() && addr == lifted) continue;
            const auto it = g_bans.find(addr);
            if (!addr.empty() && it != g_bans.end() && it->second.until == 0) {
                there[addr] = true;
                const std::string now = trim(it->second.name.substr(0, it->second.name.find('#')));
                if (now != name) {  // banned again under another name
                    const size_t note = line.find('#');
                    line = addr + " " + now + (note == std::string::npos ? std::string() : "  " + line.substr(note));
                }
            }
            text += line + "\n";
        }
        if (!old.is_open() || old.bad()) {
            std::fprintf(stderr, "warning: could not read the ban file %s, so it was left as it is\n", g_banFile.c_str());
            return;
        }
    }
    if (text.empty()) text = "# Permanent bans, one address a line (what follows the address is the player's name then).\n";
    for (const auto& kv : g_bans)
        if (kv.second.until == 0 && !there.count(kv.first)) text += kv.first + " " + kv.second.name + "\n";
    if (!exists || regular) {
        const fs::path file = fs::is_symlink(g_banFile, ec) ? fs::canonical(g_banFile, ec) : fs::path(g_banFile);
        fs::path fresh = file;
        fresh += ".new";
        std::ofstream f(fresh, std::ios::trunc);
        if (f) {
            f << text;
            f.close();  // (a full disk only shows once the text has really been written)
            if (!f) {
                fs::remove(fresh, ec);
                std::fprintf(stderr, "warning: the ban file %s could not be written in full: the last change to it will be missing after a restart\n", g_banFile.c_str());
                return;
            }
            if (regular) fs::permissions(fresh, fs::status(file, ec).permissions(), ec);
            fs::rename(fresh, file, ec);
            if (!ec) return;
            fs::remove(fresh, ec);
        }
    }
    // No file can be put beside it or in its place (a folder that may not be written to, a file mounted by itself): write to it directly.
    std::ofstream f(g_banFile, std::ios::trunc);
    if (!f) {
        std::fprintf(stderr, "warning: could not write the ban file %s\n", g_banFile.c_str());
        return;
    }
    f << text;
    f.close();
    if (!f) std::fprintf(stderr, "warning: the ban file %s could not be written in full: its bans will be missing after a restart\n", g_banFile.c_str());
}

// The letter a character stands for in the filter (capitals, and digits and signs that stand in for letters).
char fold(char ch) {
    if (ch >= 'A' && ch <= 'Z') return char(ch - 'A' + 'a');
    switch (ch) {
        case '0': return 'o';
        case '1': case '!': case '|': return 'i';
        case '3': return 'e';
        case '4': case '@': return 'a';
        case '5': case '$': return 's';
        case '7': case '+': return 't';
        default: return ch;
    }
}
bool wordChar(char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'); }
}  // namespace

const char* roleName(int role) { return role >= R_ADMIN ? "admin" : role == R_MODERATOR ? "moderator" : "player"; }

bool addToken(const std::string& token, Role role, std::string& err) {
    if (token.size() < TOKEN_MIN || token.size() > TOKEN_MAX) {
        err = "a staff token must be " + std::to_string(TOKEN_MIN) + " to " + std::to_string(TOKEN_MAX) + " characters long";
        return false;
    }
    for (char ch : token)
        if (ch <= 32 || ch >= 127) {
            err = "a staff token may only hold printable characters without spaces";
            return false;
        }
    for (Token& t : g_tokens)
        if (t.code == token) { t.role = std::max(t.role, role); return true; }
    g_tokens.push_back({token, role});
    return true;
}

bool loadRoleFile(const std::string& path, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "cannot read the role file " + path; return false; }
    std::string line;
    int n = 0;
    while (nextLine(f, line)) {
        n++;
        // A comment starts at the beginning of the line or after a space: a token may hold a # of its own.
        for (size_t i = 0; i < line.size(); i++)
            if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')) line.resize(i);
        line = trim(line);
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string role, token;
        ss >> role >> token;
        for (char& ch : role) ch = fold(ch);
        const Role r = role == "admin" ? R_ADMIN : (role == "moderator" || role == "mod") ? R_MODERATOR : R_NONE;
        if (r == R_NONE || token.empty()) { err = path + " line " + std::to_string(n) + ": expected \"admin TOKEN\" or \"moderator TOKEN\""; return false; }
        if (!addToken(token, r, err)) { err = path + " line " + std::to_string(n) + ": " + err; return false; }
    }
    if (f.bad()) { err = "cannot read the role file " + path; return false; }  // (a folder, or a disk error: opening it was no sign of that)
    return true;
}

Role roleFor(const std::string& code) {
    Role best = R_NONE;
    if (code.size() > TOKEN_MAX) return best;
    for (const Token& t : g_tokens)  // (every token is compared, so the time taken says nothing)
        if (sameCode(code, t.code) && t.role > best) best = t.role;
    return best;
}
bool hasTokens() { return !g_tokens.empty(); }
void clearTokens() { g_tokens.clear(); }

void setBanFile(const std::string& path) { g_banFile = path; }
bool loadBans(std::string& err) {
    std::ifstream f(g_banFile);
    std::error_code ec;
    if (!f && !std::filesystem::exists(g_banFile, ec)) return true;
    // It is there but cannot be read: say so, or everybody who was banned for good would be let in without a word.
    if (!f) { err = "cannot read the ban file " + g_banFile; return false; }
    std::string line, name;
    while (std::getline(f, line)) {
        const std::string addr = banLine(line, name);
        if (!addr.empty()) g_bans[addr] = Ban{0, name};
    }
    if (f.bad()) { err = "cannot read the ban file " + g_banFile; return false; }
    return true;
}

bool banned(const std::string& addr, int* minutesLeft) {
    if (addr.empty()) return false;
    auto it = g_bans.find(addr);
    if (it == g_bans.end()) return false;
    if (it->second.until && it->second.until <= nowSec()) {
        g_bans.erase(it);
        return false;
    }
    if (minutesLeft) *minutesLeft = it->second.until ? int((it->second.until - nowSec() + 59) / 60) : 0;
    return true;
}

void ban(const std::string& addr, int minutes, const std::string& name) {
    const std::string a = clean(addr);
    if (a.empty()) return;
    // Never shortens a ban, and never turns a permanent one into a temporary one. (Whether there was a
    // ban already used to be judged by its name, so a permanent ban read from the file without a name
    // was taken for a new one: a temporary ban replaced it, and the next save left it out of the file.)
    auto it = g_bans.find(a);
    const bool existed = it != g_bans.end();
    Ban& b = existed ? it->second : g_bans[a];
    if (minutes <= 0) b.until = 0;
    else if (!existed) b.until = nowSec() + int64_t(minutes) * 60;
    else if (b.until != 0) b.until = std::max(b.until, nowSec() + int64_t(minutes) * 60);
    b.name = name;
    if (b.until == 0) saveBans();  // a permanent ban, new or renamed: the file follows
}

bool unban(const std::string& addr) {
    auto it = g_bans.find(typedAddress(addr));
    if (it == g_bans.end()) return false;
    const bool perm = it->second.until == 0;
    const std::string lifted = it->first;
    g_bans.erase(it);
    if (perm) saveBans(lifted);
    return true;
}

std::vector<std::string> listBans() {
    std::vector<std::string> out;
    for (auto it = g_bans.begin(); it != g_bans.end();) {
        int left = 0;
        if (!banned(it->first, &left)) { it = g_bans.begin(); out.clear(); continue; }  // (an expired one was dropped: start over)
        out.push_back(it->first + (it->second.name.empty() ? "" : " (" + it->second.name + ")") +
                      (left ? " for " + std::to_string(left) + " more minute" + (left == 1 ? "" : "s") : " for good"));
        ++it;
    }
    return out;
}
void clearBans() { g_bans.clear(); }

void setFilter(bool on) { g_filterOn = on; }
bool loadWordFile(const std::string& path, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "cannot read the word list " + path; return false; }
    std::string line;
    while (nextLine(f, line)) {
        line = trim(line.substr(0, line.find('#')));
        std::string w;
        for (char ch : line) w += fold(ch);
        if (w.size() >= 2 && std::find(g_words.begin(), g_words.end(), w) == g_words.end()) g_words.push_back(w);
    }
    if (f.bad()) { err = "cannot read the word list " + path; return false; }
    return true;
}
const std::vector<std::string>& words() { return g_words; }

namespace {
// The plain letter a character passes for: accents, full-width and "mathematical" letters, and the Cyrillic and
// Greek letters that look like a Latin one. 0 = it is not one of those.
char latin(uint32_t cp) {
    if (cp >= 0xff01 && cp <= 0xff5e) cp -= 0xfee0;  // full width
    if (cp < 0x80) return wordChar(char(cp)) || fold(char(cp)) != char(cp) ? fold(char(cp)) : 0;
    if (cp >= 0x1d400 && cp <= 0x1d6a3) return char('a' + (cp - 0x1d400) % 26);
    if (cp >= 0x24b6 && cp <= 0x24e9) return char('a' + (cp - 0x24b6) % 26);
    static const std::map<uint32_t, char> like = [] {
        std::map<uint32_t, char> m;
        const std::pair<char, const char32_t*> rows[] = {
            {'a', U"àáâãäåāăąǎаАαΑɑ"}, {'b', U"ьЬвВβΒ"}, {'c', U"çćčсСϲ"}, {'d', U"ďđԁ"}, {'e', U"èéêëēėęěеЕєεΕё"}, {'f', U"ƒ"}, {'g', U"ğģǧɡԍ"},
            {'h', U"ħһнНΗ"}, {'i', U"ìíîïīįıіІїιΙ"}, {'j', U"јЈ"}, {'k', U"ķкКκΚ"}, {'l', U"łļľĺӏ"}, {'m', U"мМΜ"}, {'n', U"ñńňņηΝ"}, {'o', U"òóôõöøōőоОοΟ"},
            {'p', U"рРρΡ"}, {'r', U"řŕŗг"}, {'s', U"şśšșѕЅ"}, {'t', U"ţťțтТτΤ"}, {'u', U"ùúûüūůűųυцμ"}, {'v', U"νѵ"}, {'w', U"ŵωѡ"}, {'x', U"хХχΧ"}, {'y', U"ýÿуУγΥ"}, {'z', U"žźżΖ"}};
        for (const auto& row : rows)
            for (const char32_t* p = row.second; *p; p++) m[uint32_t(*p)] = row.first;
        const char32_t caps[] = U"ÀÁÂÃÄÅÇÈÉÊËÌÍÎÏÑÒÓÔÕÖØÙÚÛÜÝŞŠ";
        const char low[] = "aaaaaaceeeeiiiinoooooouuuuyss";
        for (size_t i = 0; low[i]; i++) m[uint32_t(caps[i])] = low[i];
        return m;
    }();
    const auto it = like.find(cp);
    return it == like.end() ? 0 : it->second;
}

// One character of a line as the filter sees it.
struct Glyph {
    size_t at, len;
    char letter;  // what it passes for (0 = no letter)
    bool plain;   // a letter or a digit itself, not a sign that stands in for one (the "!" after a word is just that)
    char kind;    // 'L' a letter or digit, ' ' a space, '.' a sign that can stand between the letters of a word, 'm' a mark on the one before, 'o' anything else
};
std::vector<Glyph> glyphs(const std::string& text) {
    std::vector<Glyph> out;
    for (size_t i = 0; i < text.size();) {
        uint32_t cp = 0;
        const size_t n = std::max<size_t>(1, utf8Next(text, i, cp));
        const char c = latin(cp);
        const bool mark = (cp >= 0x300 && cp <= 0x36f) || (cp >= 0x483 && cp <= 0x489) || (cp >= 0x20d0 && cp <= 0x20ff) || textModifier(cp);
        const bool sign = (cp < 0x80 && cp > ' ' && cp != '\'') || cp == 0xb7 || cp == 0x2022 || (cp >= 0x2010 && cp <= 0x2015) || cp == 0x2026;  // (not an apostrophe: "who're")
        out.push_back({i, n, c, cp >= 0x80 || wordChar(char(cp)), c ? 'L' : mark ? 'm' : cp == ' ' ? ' ' : sign ? '.' : 'o'});
        i += n;
    }
    return out;
}

// Does the word `w` start at g[i], written with signs between its letters ("s.h.i.t", "sh-it"), with look-alike
// letters, or letter by letter with spaces ("s h i t")? Returns where it ends, or 0.
size_t disguised(const std::vector<Glyph>& g, size_t i, const std::string& w) {
    auto next = [&](size_t j) {  // past the marks on this one
        for (j++; j < g.size() && g[j].kind == 'm'; j++) {}
        return j;
    };
    size_t j = i;
    bool signs = false, spaces = false, single = true;  // single: every letter stands alone
    for (size_t k = 0; k < w.size(); k++) {
        if (k) {
            int gap = 0;
            while (j < g.size() && gap < 4 && (g[j].kind == '.' || g[j].kind == ' ')) {
                (g[j].kind == ' ' ? spaces : signs) = true;
                gap++;
                j = next(j);
            }
            if (!gap) single = false;
        }
        if (j >= g.size() || g[j].letter != w[k]) return 0;
        j = next(j);
    }
    size_t end = j;
    std::string rest;
    while (end < g.size() && (g[end].kind == 'L' || g[end].kind == 'm')) {
        if (g[end].letter && g[end].plain) rest += g[end].letter;
        end++;
    }
    if (spaces) return single && rest.empty() && w.size() > 2 ? j : 0;  // ("push it" is two words, "s h i t" is one)
    // With a sign inside, only the whole word or one of its usual endings: "who.really" is nobody's insult.
    static const char* const ENDINGS[] = {"", "s", "y", "ed", "er", "ers", "ing", "in", "ty", "head", "face"};
    if (signs && std::none_of(std::begin(ENDINGS), std::end(ENDINGS), [&](const char* x) { return rest == x; })) return 0;
    return end;
}

// The run of letters and digits that starts at text[i], as the filter reads it.
std::string runAt(const std::string& folded, const std::string& text, size_t i) {
    size_t end = i;
    while (end < text.size() && wordChar(text[end])) end++;
    return folded.substr(i, end - i);
}
bool fineWord(const std::string& run) {
    return std::any_of(std::begin(FINE_WORDS), std::end(FINE_WORDS), [&](const char* w) { return run == w; }) &&
           std::find(g_words.begin(), g_words.end(), run) == g_words.end();  // (unless this server's own list has it)
}
// Does the word `w` start at folded[i]? A letter held down counts once ("fuuuck"), from three in a row:
// two are how some ordinary words are spelt ("shiitake"). Returns where it ends, or 0.
size_t startsWord(const std::string& folded, size_t i, const std::string& w) {
    if (folded.compare(i, w.size(), w) == 0) return i + w.size();
    for (size_t k = 0; k < w.size();) {
        size_t want = 1, have = 0;
        while (k + want < w.size() && w[k + want] == w[k]) want++;
        while (i + have < folded.size() && folded[i + have] == w[k]) have++;
        if (have < want || (have > want && have < 3)) return 0;
        i += have;
        k += want;
    }
    return i;
}

// The second look: words in disguise. (Only the list's plain-letter words can be.)
std::string unmask(const std::string& text) {
    const std::vector<Glyph> g = glyphs(text);
    std::vector<bool> star(g.size(), false);
    bool any = false;
    for (size_t i = 0; i < g.size(); i++) {
        if (g[i].kind != 'L') continue;
        size_t before = i;
        while (before > 0 && g[before - 1].kind == 'm') before--;
        if (before > 0 && g[before - 1].kind == 'L') continue;  // only where a word starts, as below
        std::string run;
        for (size_t k = i; k < g.size() && g[k].kind == 'L' && g[k].plain; k++) run += g[k].letter;
        if (fineWord(run)) continue;
        for (const std::string& w : g_words) {
            const size_t end = disguised(g, i, w);
            if (!end) continue;
            for (size_t k = i; k < end; k++) star[k] = g[k].kind != ' ';
            any = true;
            break;
        }
    }
    if (!any) return text;
    std::string out;
    for (size_t i = 0; i < g.size(); i++) out += star[i] ? std::string("*") : text.substr(g[i].at, g[i].len);
    return out;
}
}  // namespace

std::string filter(const std::string& text) {
    if (!g_filterOn || text.empty()) return text;
    std::string out = text;
    std::string folded(text.size(), ' ');
    for (size_t i = 0; i < text.size(); i++) folded[i] = fold(text[i]);
    for (size_t i = 0; i < text.size(); i++) {
        if (i > 0 && wordChar(text[i - 1])) continue;  // only where a word starts ("class" is not "ass")
        if (fineWord(runAt(folded, text, i))) continue;
        for (const std::string& w : g_words)
            if (size_t end = startsWord(folded, i, w)) {
                // the word and the rest of the run of letters it starts ("shitty" goes whole)
                while (end < text.size() && wordChar(text[end])) end++;
                for (size_t k = i; k < end; k++) out[k] = '*';
                break;
            }
    }
    return unmask(out);
}

void setLogDir(const std::string& dir) { g_logDir = dir; }

namespace {
std::map<std::string, int64_t> g_reportAt;  // address -> when it last reported (steady-clock seconds)
std::vector<int64_t> g_reportsHour;         // when each report of the last hour was made
}  // namespace

bool reportAllowed(const std::string& addr, int& wait) {
    const int64_t now = nowSec();
    g_reportsHour.erase(std::remove_if(g_reportsHour.begin(), g_reportsHour.end(), [&](int64_t t) { return now - t >= 3600; }), g_reportsHour.end());
    if (int(g_reportsHour.size()) >= REPORT_HOUR) {
        wait = int(3600 - (now - g_reportsHour.front()));
        return false;
    }
    if (!addr.empty()) {
        for (auto it = g_reportAt.begin(); it != g_reportAt.end();)  // (forget the addresses whose wait is over)
            it = now - it->second >= REPORT_GAP ? g_reportAt.erase(it) : std::next(it);
        auto it = g_reportAt.find(addr);
        if (it != g_reportAt.end()) {
            wait = int(REPORT_GAP - (now - it->second));
            return false;
        }
        g_reportAt[addr] = now;
    }
    g_reportsHour.push_back(now);
    return true;
}
void clearReportLimits() {
    g_reportAt.clear();
    g_reportsHour.clear();
}

std::string clockText() {
    const std::time_t t = std::time(nullptr);
    char buf[32] = "";
    std::tm tm{};
#ifdef _WIN32
    const bool ok = localtime_s(&tm, &t) == 0;
#else
    const bool ok = localtime_r(&t, &tm) != nullptr;
#endif
    if (ok) std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

static bool ensureLogDir() {
    std::error_code ec;
    std::filesystem::create_directories(g_logDir, ec);
    return !ec;
}

void setQuiet(bool quiet) { g_quiet = quiet; }

void opLog(const std::string& line) {
    if (!g_quiet) std::printf("[staff] %s\n", line.c_str());
    if (!ensureLogDir()) return;
    std::ofstream f(g_logDir + "/operators.log", std::ios::app);
    if (f) f << clockText() << " " << line << "\n";
}

bool writeReport(const std::string& slot, const std::string& body, std::string& path) {
    if (!ensureLogDir()) return false;
    std::string stamp = clockText();
    for (char& ch : stamp)
        if (ch == ' ' || ch == ':') ch = '-';
    std::string base = g_logDir + "/report-" + stamp + "-slot" + clean(slot);
    path = base + ".txt";
    std::error_code ec;
    for (int i = 2; std::filesystem::exists(path, ec) && i < 100; i++) path = base + "-" + std::to_string(i) + ".txt";
    std::ofstream f(path);
    if (!f) return false;
    f << body;
    f.close();  // (a full disk only shows once the text has really been written)
    return bool(f);
}

}  // namespace mod

// ================================================================ chat lines (packets 9 and 12)
// One line, shown above the sender's tank and in the chat list of everyone in the arena, or (team
// chat, packet 12) of the sender's team only. A line that starts with $ is a command instead, and
// is never shown to anyone (Room::staffCommand); commands work with chat switched off.
void Room::chatLine(Client& c, Entity* e, const std::string& raw, bool team) {
    if (raw.size() > 4 * CHAT_MAX_CHARS) return;
    std::string text = sanitizeChat(raw, CHAT_MAX_CHARS);
    if (text.empty()) return;
    const bool command = text[0] == '$';
    if (!command && (!chat || !e || e->tank->client != &c)) return;  // only from a tank that is in the arena
    // Three lines in a row, then one every two seconds; saying the same thing again takes ten seconds.
    if (tickNo < c.chatTick) c.chatTick = c.chatWarnTick = c.lastChatTick = -100000;  // a new arena counts from zero
    c.chatTokens = std::min(3.f, c.chatTokens + float(std::min(tickNo - c.chatTick, 100000)) / float(2 * TICK_RATE));
    c.chatTick = tickNo;
    const bool repeat = !command && text == c.lastChat && tickNo - c.lastChatTick < 10 * TICK_RATE;
    // All the tabs of one address share an allowance as well (CHAT_SHARE), or one person with six of them could fill everybody's screen.
    ChatShare* share = nullptr;
    if (!command && !c.addr.empty()) {
        auto full = [&](const ChatShare& s) { return s.tokens + float(tickNo - s.tick) / float(CHAT_SHARE_TICKS) >= CHAT_SHARE; };
        if (chatShare_.size() > 200)  // (forget the ones that are back to a full allowance)
            for (auto it = chatShare_.begin(); it != chatShare_.end();) it = full(it->second) ? chatShare_.erase(it) : std::next(it);
        share = &chatShare_.emplace(c.addr, ChatShare{CHAT_SHARE, tickNo}).first->second;
        share->tokens = std::min(CHAT_SHARE, share->tokens + float(tickNo - share->tick) / float(CHAT_SHARE_TICKS));
        share->tick = tickNo;
    }
    const bool own = tickNo - c.chatOwnTick >= CHAT_OWN_TICKS;  // (one person's tabs must not silence the others at their address)
    if (repeat || c.chatTokens < 1 || (share && share->tokens < 1 && !own)) {
        if (tickNo - c.chatWarnTick >= TICK_RATE) {
            c.chatWarnTick = tickNo;
            sendMsg(&c, repeat ? "You have just said that" : "You are sending messages too fast");
        }
        return;
    }
    c.chatTokens -= 1;
    if (command) {
        staffCommand(c, text);
        return;
    }
    if (team && teamCount_ == 0) {
        sendMsg(&c, "Team chat is for the team modes. Here everyone hears you: send the line without the team prefix.");
        return;
    }
    if (share && share->tokens >= 1) share->tokens -= 1;
    c.chatOwnTick = tickNo;
    c.lastChat = text;  // (as it was typed, before the filter: that is what the next line is compared with)
    text = mod::filter(text);
    c.lastChatTick = tickNo;
    statChats++;
    // Remember it for a report: the last CHAT_LOG_SECONDS of the arena's chat.
    chatLog_.push_back({tickNo, mod::clockText(), c.name, c.addr, text, c.uid, team});
    size_t old = 0;
    while (old < chatLog_.size() && tickNo - chatLog_[old].tick > CHAT_LOG_SECONDS * TICK_RATE) old++;
    if (chatLog_.size() - old > 2000) old = chatLog_.size() - 2000;  // (a busy arena: the newest 2000 lines)
    if (old) chatLog_.erase(chatLog_.begin(), chatLog_.begin() + long(old));
    sendChat(*e, c.name, text, team);
}

// A player by "#12" (the number $players shows) or by name: the whole name, any capitals, or the
// start of exactly one name. Null, and the asker told why, when there is no such player or several.
Client* Room::findClient(const std::string& who, Client& asker) {
    if (who.empty()) { sendMsg(&asker, "Say who: a name, or a number from $players."); return nullptr; }
    const bool quoted = who.size() > 2 && (who.rfind("\"#", 0) == 0 || who == "\"me\"") && who.back() == '"';  // (splitWho)
    if (who[0] == '#') {
        // Digits only, and no number too big for one: 4294967297 is not #1, nor is 1abc.
        const bool number = who.size() > 1 && who.size() <= 11 && who.find_first_not_of("0123456789", 1) == std::string::npos;
        const unsigned long long uid = number ? std::strtoull(who.c_str() + 1, nullptr, 10) : 0;
        if (uid > 0 && uid <= 0xffffffffull)
            if (Client* c = clientByUid(uint32_t(uid))) return c;
        sendMsg(&asker, "Nobody here has the number " + who + ". $players lists them.");
        return nullptr;
    }
    auto low = [](std::string s) {
        for (char& ch : s)
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        return s;
    };
    const std::string w = low(quoted ? who.substr(1, who.size() - 2) : who);
    std::vector<Client*> exact, starts;
    for (Client* c : clients) {
        if (c->name.empty()) continue;
        const std::string n = low(c->name);
        if (n == w) exact.push_back(c);
        else if (n.rfind(w, 0) == 0) starts.push_back(c);
    }
    // Names are not unique: with two players of the same name, picking one would act on whoever
    // joined first, maybe not the one meant (and a troll could take a name to shield behind it).
    if (exact.size() > 1) {
        std::string nums;
        for (const Client* c : exact) nums += (nums.empty() ? "#" : ", #") + std::to_string(c->uid);
        sendMsg(&asker, std::to_string(exact.size()) + " players are called " + who + " (" + nums + "): use their number from $players.");
        return nullptr;
    }
    if (exact.size() == 1) return exact[0];
    if (starts.size() == 1) return starts[0];
    sendMsg(&asker, starts.empty() ? "Nobody here is called " + who + ". $players lists them."
                                   : std::to_string(starts.size()) + " players' names start with " + who + ": use a number from $players.");
    return nullptr;
}

// "John Smith being rude": which part is the player? Names may have spaces, so it is the longest run of words that is
// somebody's whole name (or, if that is all there is, the start of one), and otherwise the first word, as findClient
// understands it. When it could be two players (Pia for spamming, or the player called "Pia spamming"?) nothing is
// done to either: false, and the asker is told their numbers. A name in "quotes" or a number leaves no doubt.
bool Room::splitWho(const std::string& text, std::string& who, std::string& tail, Client& asker) {
    auto low = [](std::string s) {
        for (char& ch : s)
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        return s;
    };
    auto cut = [&](size_t at) {
        who = text.substr(0, at);
        const size_t from = at >= text.size() ? std::string::npos : text.find_first_not_of(' ', at);
        tail = from == std::string::npos ? std::string() : text.substr(from);
    };
    auto called = [&](const std::string& name, bool start) -> const Client* {
        for (const Client* c : clients)
            if (!c->name.empty() && (start ? low(c->name).rfind(low(name), 0) == 0 : low(c->name) == low(name))) return c;
        return nullptr;
    };
    const size_t first = std::min(text.find(' '), text.size());
    if (text.empty() || text[0] == '#') { cut(first); return true; }
    if (text[0] == '"')
        if (const size_t q = text.find('"', 1); q != std::string::npos && q > 1 && (q + 1 == text.size() || text[q + 1] == ' ')) {
            cut(q + 1);
            const std::string name = who.substr(1, q - 1);
            if (name[0] != '#' && name != "me") who = name;  // (a player called "#5" or "me" keeps the quotes: findClient takes them for a name, not for number 5 or the asker)
            return true;
        }
    std::vector<const Client*> could;  // everybody it could mean, the longest name first
    size_t at = first;
    for (size_t end = text.size(); end != std::string::npos && end >= first && end > 0; end = text.rfind(' ', end - 1)) {
        const std::string name = text.substr(0, end);
        const Client* c = called(name, false);
        if (!c && end == text.size() && end > first) c = called(name, true);  // ("john sm" for John Smith)
        if (!c) continue;
        if (could.empty()) at = end;
        could.push_back(c);
    }
    if (could.size() > 1) {
        std::string names;
        for (size_t i = 0; i < could.size(); i++) names += std::string(i == 0 ? "" : i + 1 == could.size() ? " or " : ", ") + could[i]->name + " (#" + std::to_string(could[i]->uid) + ")";
        sendMsg(&asker, "That could mean " + names + ". Nothing was done: use the number, or put the name in \"quotes\".");
        return false;
    }
    cut(at);
    return true;
}

// Commands typed into the chat box, starting with $. What each role may do:
//   everyone   $help, $role, $report [why]
//   moderator  $players, $kick, $ban (up to a day), $unban, $bans, $broadcast
//   admin      $permban, $close [seconds], $level, $team, and longer bans
// Every command by staff is written to the operator log.
void Room::staffCommand(Client& c, const std::string& line) {
    std::istringstream ss(line.substr(1));
    std::string cmd;
    ss >> cmd;
    for (char& ch : cmd)
        if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    std::string rest;
    std::getline(ss, rest);
    {
        const size_t a = rest.find_first_not_of(' ');
        rest = a == std::string::npos ? std::string() : rest.substr(a);
    }
    const int role = c.role;
    const std::string who = (c.name.empty() ? std::string("#") + std::to_string(c.uid) : c.name);
    auto logged = [&](const std::string& what) {
        mod::opLog("[slot " + slot + "] " + who + " (" + mod::roleName(role) + ", " + (c.addr.empty() ? "?" : c.addr) + ") " + what);
    };
    auto need = [&](int r) {
        if (role >= r) return true;
        sendMsg(&c, std::string("$") + cmd + " is for " + (r >= mod::R_ADMIN ? "admins" : "moderators") +
                        ". Staff type their token into the code box under Play (server owner).");
        return false;
    };
    // a target who is not staff of the asker's rank or above (nobody acts on themselves this way)
    auto target = [&](const std::string& name) -> Client* {
        Client* t = findClient(name, c);
        if (!t) return nullptr;
        if (t == &c) { sendMsg(&c, "That is you."); return nullptr; }
        if (t->role >= role) { sendMsg(&c, t->name + " is staff of your rank or above."); return nullptr; }
        return t;
    };

    if (cmd == "help" || cmd.empty()) {
        std::string text = "Commands: $report [why] sends the last 10 minutes of chat to the staff · $role";
        if (role >= mod::R_MODERATOR)
            text += " · Moderators: $players · $kick who [why] · $ban who [minutes] · $unban address · $bans · $broadcast text";
        if (role >= mod::R_ADMIN) text += " · Admins: $permban who · $close [seconds] · $level who|me level · $team who|me team";
        sendMsg(&c, text);
    } else if (cmd == "role") {
        sendMsg(&c, std::string(role >= mod::R_ADMIN ? "You are an " : "You are a ") + mod::roleName(role) + " here.");
    } else if (cmd == "report") {
        if (tickNo - c.reportTick < 60 * TICK_RATE && c.reportTick > -100000) {
            sendMsg(&c, "You have sent a report a moment ago. Wait a minute before the next.");
            return;
        }
        int wait = 0;
        if (!mod::reportAllowed(c.addr, wait)) {
            sendMsg(&c, "A report was sent from your address a moment ago, or the staff have many to read. Try again in " +
                            secondsText(std::max(1, wait)) + ".");
            return;
        }
        c.reportTick = tickNo;
        std::string body = "Chat report from " + who + " (" + (c.addr.empty() ? "?" : c.addr) + ") at " + mod::clockText() + "\n";
        body += "Arena: slot " + slot + ", " + title + "\nReason: " + (rest.empty() ? "(none given)" : rest) + "\n\n";
        body += "The last " + std::to_string(CHAT_LOG_SECONDS / 60) + " minutes of chat (time, number, name, address, line):\n";
        int lines = 0;
        for (const ChatRec& r : chatLog_)
            if (tickNo - r.tick <= CHAT_LOG_SECONDS * TICK_RATE) {
                body += r.when + "  #" + std::to_string(r.uid) + "  " + r.name + "  " + (r.addr.empty() ? "?" : r.addr) + (r.team ? "  [team]  " : "  ") + r.text + "\n";
                lines++;
            }
        std::string path;
        if (mod::writeReport(slot, body, path)) {
            mod::opLog("[slot " + slot + "] report by " + who + " (" + std::to_string(lines) + " lines): " + path);
            sendMsg(&c, "Thank you. Your report and the last " + std::to_string(lines) + " lines of chat were saved for the staff.");
        } else {
            sendMsg(&c, "The report could not be saved on this server.");
        }
    } else if (cmd == "players") {
        if (!need(mod::R_MODERATOR)) return;
        std::string text;
        for (Client* o : clients) {
            if (!o->played && o->name.empty()) continue;
            text += (text.empty() ? "" : " · ") + std::string("#") + std::to_string(o->uid) + " " + (o->name.empty() ? "(start screen)" : o->name) +
                    (o->role ? std::string(" [") + mod::roleName(o->role) + "]" : "") + " " + (o->addr.empty() ? "?" : o->addr);
        }
        sendMsg(&c, text.empty() ? "Nobody here has played yet." : "Players: " + text);
    } else if (cmd == "kick") {
        if (!need(mod::R_MODERATOR)) return;
        std::string name, why;
        if (!splitWho(rest, name, why, c)) return;
        Client* t = target(name);
        if (!t) return;
        logged("kicked " + t->name + " (" + t->addr + ")" + (why.empty() ? "" : ": " + why));
        if (send) send(*t, "{\"t\":\"kicked\",\"why\":\"" + jsonEscape("You were removed from the game by a moderator." + (why.empty() ? "" : " Reason: " + why)) + "\"}", false);
        sendMsg(nullptr, t->name + " was removed from the game.");
        t->removed = true;  // (their tank goes with them: it does not wait for them to come back)
        forgetHeld(t->token, "");
        if (kickClient) kickClient(*t);
    } else if (cmd == "ban" || cmd == "permban") {
        if (!need(cmd == "permban" ? mod::R_ADMIN : mod::R_MODERATOR)) return;
        std::string name, mins;
        if (!splitWho(rest, name, mins, c)) return;
        Client* t = target(name);
        if (!t) return;
        if (t->addr.empty()) { sendMsg(&c, "That player's address is not known: they can only be kicked."); return; }
        if (t->addr == c.addr) { sendMsg(&c, t->name + " plays from your own address: a ban would shut you out too. Kick them instead."); return; }
        // A ban is by address, so it would also throw out everyone else there (one home, one school).
        // Staff of the banner's rank or above may not be thrown out that way either.
        for (const Room* r : allRooms())
            for (const Client* o : r->clients)
                if (o != t && o->addr == t->addr && o->role >= role) {
                    sendMsg(&c, t->name + " plays from the same address as staff of your rank or above: a ban would shut them out too. Kick " +
                                    t->name + " instead.");
                    return;
                }
        int minutes = 0;
        if (cmd == "ban") {
            // The length is the first word after the name, a whole number of minutes; nothing means an hour.
            // (Anything else used to count as 0, and so as a ban of one minute.)
            const std::string len = mins.substr(0, mins.find(' '));
            char* end = nullptr;
            const long asked = len.empty() ? 60 : std::strtol(len.c_str(), &end, 10);
            if (!len.empty() && (end == len.c_str() || *end != '\0' || asked < 1)) {
                sendMsg(&c, "Say how long in minutes, a whole number from 1: $ban " + name + " 30. Without a number the ban is for an hour.");
                return;
            }
            minutes = int(std::min(asked, 525600L));
            if (role < mod::R_ADMIN && minutes > 24 * 60) {
                minutes = 24 * 60;
                sendMsg(&c, "Moderators can ban for a day at most: the ban is for a day.");
            }
        }
        const std::string addr = t->addr, name2 = t->name;
        mod::ban(addr, minutes, name2);
        logged((minutes ? "banned " : "permanently banned ") + name2 + " (" + addr + ")" + (minutes ? " for " + minutesText(minutes) : ""));
        const std::string why = minutes ? "Your address is banned from this server for " + minutesText(minutes) + "." : "Your address is banned from this server.";
        for (Room* r : allRooms()) r->forgetHeld("", addr);
        for (Room* r : allRooms())  // every tab from that address, in every arena
            for (Client* o : r->clients)
                if (o->addr == addr) o->removed = true;
        for (Room* r : allRooms())
            for (Client* o : r->clients)
                if (o->addr == addr && r->send) r->send(*o, "{\"t\":\"kicked\",\"why\":\"" + jsonEscape(why) + "\"}", false);
        sendMsg(nullptr, name2 + " was banned.");
        if (kickAddr) kickAddr(addr);
    } else if (cmd == "unban") {
        if (!need(mod::R_MODERATOR)) return;
        if (rest.empty()) { sendMsg(&c, "Say which address: $bans lists them."); return; }
        const bool ok = mod::unban(rest.substr(0, rest.find(' ')));
        if (ok) logged("unbanned " + rest);
        sendMsg(&c, ok ? "The ban on " + rest + " is lifted." : "There is no ban on " + rest + ".");
    } else if (cmd == "bans") {
        if (!need(mod::R_MODERATOR)) return;
        const std::vector<std::string> list = mod::listBans();
        std::string text;
        for (size_t i = 0; i < list.size() && i < 12; i++) text += (i ? " · " : "") + list[i];
        if (list.size() > 12) text += " · and " + std::to_string(list.size() - 12) + " more";
        sendMsg(&c, list.empty() ? "Nobody is banned." : "Bans: " + text);
    } else if (cmd == "broadcast") {
        if (!need(mod::R_MODERATOR)) return;
        if (rest.empty()) { sendMsg(&c, "Say what: $broadcast The server restarts in five minutes."); return; }
        const std::string text = mod::filter(rest);  // (a chat line is CHAT_MAX_CHARS characters at most, whatever its alphabet)
        logged("broadcast: " + text);
        for (Room* r : allRooms()) {
            r->sendBanner("ANNOUNCEMENT", text, C_NEUTRAL);
            r->sendMsg(nullptr, "Announcement: " + text);
        }
    } else if (cmd == "close") {
        if (!need(mod::R_ADMIN)) return;
        if (closing()) { sendMsg(&c, "The arena is closing already."); return; }
        char* end = nullptr;
        const long asked = rest.empty() ? 0 : std::strtol(rest.c_str(), &end, 10);
        if (!rest.empty() && (end == rest.c_str() || *end != '\0' || asked < 0)) {  // (a slip of the keys must not close the arena at once)
            sendMsg(&c, "Say in how many seconds, a whole number from 0: $close 60. Without a number the arena closes at once.");
            return;
        }
        const int secs = int(std::min(asked, 3600L));
        logged("closes the arena in " + std::to_string(secs) + " s");
        if (secs == 0) {
            closeArena("An admin has closed the arena. A new round starts once it is clear.");
        } else {
            staffCloseAt_ = tickNo + secs * TICK_RATE;  // (not closeAt_: that stops the game, which has not been decided)
            sendMsg(nullptr, "An admin will close this arena in " + secondsText(secs) + ".");
        }
    } else if (cmd == "level" || cmd == "team") {
        if (!need(mod::R_ADMIN)) return;
        std::string name, value;
        if (rest.rfind("me ", 0) == 0) { name = "me"; value = rest.substr(3); }
        else if (!splitWho(rest, name, value, c)) return;
        Client* t = name == "me" ? &c : findClient(name, c);
        if (!t) return;
        Entity* te = get(t->tankId);
        if (!te || te->tank->role != R_PLAYER) { sendMsg(&c, (t == &c ? std::string("You have") : t->name + " has") + " no tank in play."); return; }
        const int v = int(std::clamp<long>(std::strtol(value.c_str(), nullptr, 10), -1, 1000));  // (a plain cast wrapped: 4294967341 was level 45)
        if (cmd == "level") {
            if (v < 1 || v > MAX_LEVEL) { sendMsg(&c, "A level from 1 to " + std::to_string(MAX_LEVEL) + ": $level " + name + " 45"); return; }
            setLevel(*te, v);
            logged("set " + t->name + " to level " + std::to_string(v));
            sendMsg(&c, t->name + " is level " + std::to_string(v) + " now.");
        } else {
            if (teamCount_ < 2) { sendMsg(&c, "This mode has no teams to move a tank between."); return; }
            if (v < 1 || v > teamCount_) { sendMsg(&c, "A team from 1 to " + std::to_string(teamCount_) + ": $team " + name + " 2"); return; }
            const int team = v - 1;
            for (Flag& f : flags_)  // Capture the Flag: a flag it carries stays behind, whichever team's it is
                if (f.carrier == te->id) {
                    f.carrier = 0;
                    f.pos = te->pos;
                    f.dropTick = tickNo;
                    sendMsg(nullptr, "The " + std::string(teamName(f.team)) + " flag was dropped! It returns home in " + std::to_string(CTF_RETURN) + " seconds.");
                }
            t->team = team;
            te->team = team;
            if (mode == M_TAG) tagSeen_[team] = true;  // (that team is in the game now: Room::spawnTank)
            te->color = teamColor(team);
            const Vec2 was = te->pos;
            te->pos = spawnPoint(team);  // (to its new team's ground: its old base would burn it now)
            te->vel = {};
            breakTethers(te->id);
            te->st.reset();  // a tank that changes sides changes with nothing on it, as in Tag: its old enemies are its team-mates now
            te->hits.clear();
            te->lastHitBy = 0;
            te->lastHitTick = -100000;
            for (const std::vector<Entity*>* list : {&ents, &pending_})  // what the tank has out goes over with it
                for (Entity* o : *list)
                    if (!o->dead && o->owner == te->id) { o->team = team; o->color = te->color; }
            bringDrones(*te, was);
            logged("moved " + t->name + " to team " + teamName(team));
            sendMsg(nullptr, t->name + " was moved to " + teamName(team) + ".");
        }
    } else {
        sendMsg(&c, "There is no command $" + cmd + ". $help lists them.");
    }
}

// The best ten players of the whole server (bots too, marked), for the leaderboard's Global view.
// Score that costs nothing is left out: the Sandbox (free levels, no damage, bosses to order) and
// developers (the Developer tank and its tools), so the list is of what was earned in play.
std::string Room::buildGlobalBoard() {
    struct Row { std::string name, arena; double score; bool bot; uint8_t color; };
    std::vector<Row> rows;
    const int developer = tankIndex("Developer");
    for (const Room* r : allRooms()) {
        if (r->mode == M_SANDBOX) continue;
        for (const Entity* e : r->ents) {
            if (e->dead || e->hp <= 0 || e->kind != K_TANK || e->tank->role != R_PLAYER) continue;
            if ((e->tank->client && e->tank->client->dev) || e->tank->def == developer) continue;
            if (std::any_of(r->held_.begin(), r->held_.end(), [&](const Held& h) { return h.dev && h.tank == e->id; })) continue;  // (a developer's too while it waits for them)
            rows.push_back({e->tank->name, r->title, e->tank->score, e->tank->bot, r->teamCount_ ? e->color : uint8_t(C_RED)});
        }
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.score > b.score; });
    std::string s = "[";
    for (size_t i = 0; i < rows.size() && i < 10; i++)
        s += std::string(i ? "," : "") + "[\"" + jsonEscape(rows[i].name) + "\"," + std::to_string((long long)rows[i].score) + "," +
             std::to_string(rows[i].color) + ",\"" + jsonEscape(rows[i].arena) + "\"," + (rows[i].bot ? "1" : "0") + "]";
    return s + "]";
}
