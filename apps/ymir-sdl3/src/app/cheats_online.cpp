#include "cheats_online.hpp"

#include <app/cheats.hpp>

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <regex>
#include <sstream>
#include <system_error>

namespace app::cheats::online {

namespace {

    std::string Trim(std::string_view s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
            s.remove_prefix(1);
        }
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
            s.remove_suffix(1);
        }
        return std::string(s);
    }

    void ReplaceAll(std::string &s, std::string_view from, std::string_view to) {
        size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos) {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    }

    // Removes Markdown/HTML from a piece of text: [text](url) -> text, **, `, <tags>, entities
    std::string PlainText(std::string_view in) {
        std::string s(in);
        static const std::regex link(R"(\[([^\]]*)\]\([^)]*\))");
        s = std::regex_replace(s, link, "$1");
        static const std::regex tag(R"(<[^>]*>)");
        s = std::regex_replace(s, tag, "");
        std::string out;
        for (char c : s) {
            if (c != '*' && c != '`' && c != '\\') {
                out += c;
            }
        }
        ReplaceAll(out, "&amp;", "&");
        ReplaceAll(out, "&#39;", "'");
        ReplaceAll(out, "&quot;", "\"");
        ReplaceAll(out, "&lt;", "<");
        ReplaceAll(out, "&gt;", ">");
        // Collapses spaces
        std::string collapsed;
        bool space = false;
        for (char c : out) {
            if (std::isspace(static_cast<unsigned char>(c))) {
                space = true;
            } else {
                if (space && !collapsed.empty()) {
                    collapsed += ' ';
                }
                space = false;
                collapsed += c;
            }
        }
        return collapsed;
    }

    std::string Upper(std::string s) {
        for (char &c : s) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return s;
    }

    std::string NormalizeRegion(std::string r) {
        r = Upper(Trim(r));
        if (r == "JP" || r == "JPN" || r == "J" || r == "JAPAN" || r == "JAP") {
            return "JAPAN";
        }
        if (r == "US" || r == "USA" || r == "U" || r == "NA" || r == "NTSC-U") {
            return "USA";
        }
        if (r == "EU" || r == "EUR" || r == "E" || r == "EUROPE" || r == "PAL") {
            return "EUROPE";
        }
        if (r == "BR" || r == "BRAZIL" || r == "BRASIL") {
            return "BRAZIL";
        }
        if (r == "KR" || r == "KOREA") {
            return "KOREA";
        }
        return {};
    }

    // Lowercase letters and digits, everything else becomes a space
    std::vector<std::string> Words(std::string_view s) {
        std::vector<std::string> words;
        std::string current;
        for (char c : s) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (std::isalnum(uc) || uc >= 0x80) {
                current += static_cast<char>(std::tolower(uc));
            } else if (!current.empty()) {
                words.push_back(std::move(current));
                current.clear();
            }
        }
        if (!current.empty()) {
            words.push_back(std::move(current));
        }
        return words;
    }

    std::string Today() {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d", local.tm_mday, local.tm_mon + 1, local.tm_year + 1900);
        return buf;
    }

} // namespace

std::vector<OnlineGame> Parse(const std::string &markdown) {
    std::vector<OnlineGame> games;
    static const std::regex codeRegex(R"(([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{4}))");

    OnlineGame *game = nullptr;
    auto finishGame = [&] {
        if (game != nullptr && game->cheats.empty()) {
            games.pop_back();
        }
        game = nullptr;
    };

    std::istringstream in{markdown};
    std::string rawLine;
    while (std::getline(in, rawLine)) {
        std::string line = Trim(rawLine);
        if (line.empty()) {
            continue;
        }
        // "## Title (Region)" or "## Title (Region) / SubPage"
        if (line.size() > 2 && line[0] == '#' && line[1] == '#') {
            finishGame();
            size_t start = line.find_first_not_of('#');
            std::string heading = PlainText(start == std::string::npos ? "" : std::string_view(line).substr(start));
            std::string sub;
            if (const size_t slash = heading.find(" / "); slash != std::string::npos) {
                sub = Trim(std::string_view(heading).substr(slash + 3));
                heading = Trim(std::string_view(heading).substr(0, slash));
            }
            OnlineGame g{};
            // Region: the last parentheses of the heading
            if (const size_t open = heading.rfind('('); open != std::string::npos && heading.back() == ')') {
                g.region = NormalizeRegion(heading.substr(open + 1, heading.size() - open - 2));
                if (!g.region.empty()) {
                    heading = Trim(std::string_view(heading).substr(0, open));
                }
            }
            if (!sub.empty()) {
                // "UnlimitedItemCodes" -> "Unlimited Item Codes"
                std::string spaced;
                for (size_t i = 0; i < sub.size(); ++i) {
                    const unsigned char c = static_cast<unsigned char>(sub[i]);
                    const unsigned char p = i > 0 ? static_cast<unsigned char>(sub[i - 1]) : ' ';
                    if (i > 0 && ((std::isupper(c) && (std::islower(p) || std::isdigit(p))) ||
                                  (std::isdigit(c) && std::isalpha(p)))) {
                        spaced += ' ';
                    }
                    spaced += sub[i];
                }
                heading += " / " + spaced;
            }
            g.title = heading;
            games.push_back(std::move(g));
            game = &games.back();
            continue;
        }
        if (game == nullptr || line[0] != '|') {
            continue; // Intro, master code line, links
        }
        // Table row: | Cheat | Code(s) | ...
        std::vector<std::string> cells;
        {
            std::string cell;
            for (size_t i = 1; i < line.size(); ++i) {
                if (line[i] == '|' && line[i - 1] != '\\') {
                    cells.push_back(Trim(cell));
                    cell.clear();
                } else {
                    cell += line[i];
                }
            }
            if (!Trim(cell).empty()) {
                cells.push_back(Trim(cell));
            }
        }
        if (cells.empty()) {
            continue;
        }
        const std::string name = PlainText(cells[0]);
        std::string codes;
        for (size_t c = 1; c < cells.size(); ++c) {
            for (std::sregex_iterator it(cells[c].begin(), cells[c].end(), codeRegex), end; it != end; ++it) {
                const std::string code = Upper((*it)[1].str()) + " " + Upper((*it)[2].str());
                Op op;
                bool ignored;
                if (ParseLine(code, op, ignored) && !ignored) {
                    if (!codes.empty()) {
                        codes += '\n';
                    }
                    codes += code;
                }
            }
        }
        if (codes.empty()) {
            continue; // Header, separator, notes
        }
        if (name.empty() && !game->cheats.empty()) {
            game->cheats.back().codes += '\n' + codes; // Continuation of the previous cheat
        } else {
            game->cheats.push_back({.name = name.empty() ? std::string("?") : name, .codes = codes});
        }
    }
    finishGame();
    return games;
}

bool Download(std::string &out, std::string &error) {
    out.clear();
    CURL *curl = curl_easy_init();
    if (curl == nullptr) {
        error = "curl_easy_init";
        return false;
    }
    curl_easy_setopt(curl, CURLOPT_URL, kListURL);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Visionmir-cheats");
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(
        curl, CURLOPT_WRITEFUNCTION, +[](char *data, size_t size, size_t nmemb, void *clientp) -> size_t {
            static_cast<std::string *>(clientp)->append(data, size * nmemb);
            return size * nmemb;
        });
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
    const CURLcode res = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }
    if (status != 200) {
        error = "HTTP " + std::to_string(status);
        return false;
    }
    if (out.empty()) {
        error = "vazio";
        return false;
    }
    return true;
}

std::string RegionFromName(std::string_view name) {
    // Looks at every (...) and [...] of the name, last first
    std::string s(name);
    for (size_t close = s.size(); close-- > 0;) {
        if (s[close] != ')' && s[close] != ']') {
            continue;
        }
        const char openChar = s[close] == ')' ? '(' : '[';
        const size_t open = s.rfind(openChar, close);
        if (open == std::string::npos) {
            break;
        }
        // "(USA, Europe)" counts as the first one
        std::string inside = s.substr(open + 1, close - open - 1);
        if (const size_t comma = inside.find(','); comma != std::string::npos) {
            inside.resize(comma);
        }
        if (std::string region = NormalizeRegion(inside); !region.empty()) {
            return region;
        }
        close = open;
    }
    return {};
}

std::string CleanName(std::string_view name) {
    std::string out;
    int depth = 0;
    for (char c : name) {
        if (c == '(' || c == '[') {
            ++depth;
        } else if (c == ')' || c == ']') {
            depth = std::max(0, depth - 1);
        } else if (depth == 0) {
            out += c;
        }
    }
    return Trim(out);
}

std::vector<int> Search(const std::vector<OnlineGame> &games, std::string_view query, std::string_view region) {
    struct Hit {
        int index;
        int score;
    };
    std::vector<Hit> hits;
    const auto queryWords = Words(query);
    std::string queryJoined;
    for (const auto &w : queryWords) {
        queryJoined += w;
    }
    for (int i = 0; i < static_cast<int>(games.size()); ++i) {
        const auto &game = games[i];
        int score = 0;
        if (queryWords.empty()) {
            score = 1;
        } else {
            const auto titleWords = Words(game.title);
            std::string titleJoined;
            for (const auto &w : titleWords) {
                titleJoined += w;
            }
            // Before the " / SubPage"
            const auto mainWords = Words(std::string_view(game.title).substr(0, game.title.find(" / ")));
            std::string mainJoined;
            for (const auto &w : mainWords) {
                mainJoined += w;
            }
            int found = 0;
            for (const auto &qw : queryWords) {
                const bool numeric = std::all_of(qw.begin(), qw.end(), [](char c) { return c >= '0' && c <= '9'; });
                bool match = false;
                for (const auto &tw : titleWords) {
                    // Numbers must match exactly ("8" doesn't match "X8"); words may be the start of a word
                    if (numeric ? tw == qw : tw.rfind(qw, 0) == 0) {
                        match = true;
                        break;
                    }
                }
                found += match ? 1 : 0;
            }
            if (mainJoined == queryJoined) {
                score = 1000;
            } else if (found == static_cast<int>(queryWords.size())) {
                score = 500 + found * 10 - static_cast<int>(mainWords.size());
            } else if (!queryJoined.empty() && titleJoined.find(queryJoined) != std::string::npos) {
                score = 400;
            } else if (found > 0 && found * 2 >= static_cast<int>(queryWords.size())) {
                score = 100 + found * 10;
            }
        }
        if (score > 0) {
            if (!region.empty() && game.region == region) {
                score += 5;
            }
            hits.push_back({i, score});
        }
    }
    std::stable_sort(hits.begin(), hits.end(), [&](const Hit &a, const Hit &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        return games[a.index].title < games[b.index].title;
    });
    std::vector<int> result;
    result.reserve(hits.size());
    for (const auto &h : hits) {
        result.push_back(h.index);
    }
    return result;
}

bool LoadCache(const std::filesystem::path &folder, Database &db) {
    std::ifstream in{folder / "online.md", std::ios::binary};
    if (!in) {
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    db.games = Parse(ss.str());
    db.codeCount = 0;
    for (const auto &g : db.games) {
        db.codeCount += static_cast<int>(g.cheats.size());
    }
    db.downloadDate.clear();
    std::ifstream info{folder / "online-data.txt"};
    std::getline(info, db.downloadDate);
    return !db.games.empty();
}

bool SaveCache(const std::filesystem::path &folder, const std::string &markdown, Database &db) {
    db.games = Parse(markdown);
    db.codeCount = 0;
    for (const auto &g : db.games) {
        db.codeCount += static_cast<int>(g.cheats.size());
    }
    if (db.games.empty()) {
        return false; // The page changed format: keeps the old copy
    }
    db.downloadDate = Today();
    std::error_code ec{};
    std::filesystem::create_directories(folder, ec);
    std::ofstream out{folder / "online.md", std::ios::binary | std::ios::trunc};
    out << markdown;
    std::ofstream info{folder / "online-data.txt", std::ios::trunc};
    info << db.downloadDate << "\n";
    return true;
}

} // namespace app::cheats::online
