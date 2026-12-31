#include "cover_db.hpp"

#include <app/i18n.hpp>

#include <app/cheats_online.hpp>

#include <cmrc/cmrc.hpp>
#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <mutex>
#include <sstream>
#include <unordered_map>

CMRC_DECLARE(Ymir_sdl3_rc);

namespace app::covers {

namespace {

    struct Database {
        std::unordered_map<std::string, std::string> bySerial;
        std::vector<std::string> names;
        std::vector<cheats::online::OnlineGame> searchable; // names cleaned up for the search
    };

    const Database &Get() {
        static Database db;
        static std::once_flag once;
        std::call_once(once, [] {
            auto embedfs = cmrc::Ymir_sdl3_rc::get_filesystem();
            if (!embedfs.exists("covers/saturn_covers.txt")) {
                return;
            }
            const cmrc::file file = embedfs.open("covers/saturn_covers.txt");
            std::istringstream in{std::string(file.begin(), file.end())};
            std::string line;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty() || line[0] == '#') {
                    continue;
                }
                if (line[0] == '=') {
                    db.names.push_back(line.substr(1));
                    continue;
                }
                const size_t tab = line.find('\t');
                if (tab != std::string::npos) {
                    db.bySerial.emplace(line.substr(0, tab), line.substr(tab + 1));
                }
            }
            db.searchable.reserve(db.names.size());
            for (const auto &name : db.names) {
                db.searchable.push_back(
                    {.title = cheats::online::CleanName(name), .region = cheats::online::RegionFromName(name)});
            }
        });
        return db;
    }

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

    bool Fetch(CURL *curl, const std::string &url, std::string &data, long &status, std::string &error) {
        data.clear();
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        const CURLcode res = curl_easy_perform(curl);
        status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (res != CURLE_OK) {
            error = curl_easy_strerror(res);
            return false;
        }
        if (status != 200) {
            error = status == 404 ? TR("capa não encontrada no acervo") : "HTTP " + std::to_string(status);
            return false;
        }
        // PNG signature
        if (data.size() < 8 || static_cast<unsigned char>(data[0]) != 0x89 || data[1] != 'P' || data[2] != 'N' ||
            data[3] != 'G') {
            error = TR("o arquivo baixado não é uma imagem PNG");
            return false;
        }
        return true;
    }

} // namespace

std::string NormSerial(std::string_view serial) {
    std::string out;
    for (char c : serial) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

std::string NameForSerial(std::string_view serial) {
    const std::string key = NormSerial(serial);
    if (key.empty()) {
        return {};
    }
    const auto &db = Get();
    if (auto it = db.bySerial.find(key); it != db.bySerial.end()) {
        return it->second;
    }
    return {};
}

std::vector<std::string> SearchByName(std::string_view query, std::string_view region, size_t max) {
    const auto &db = Get();
    std::vector<std::string> result;
    for (int index : cheats::online::Search(db.searchable, query, region)) {
        if (result.size() >= max) {
            break;
        }
        result.push_back(db.names[index]);
    }
    return result;
}

std::string BestNameMatch(std::string_view gameName, std::string_view region) {
    const std::string clean = cheats::online::CleanName(gameName);
    const auto queryWords = Words(clean);
    if (queryWords.empty()) {
        return {};
    }
    for (const auto &candidate : SearchByName(clean, region, 5)) {
        const auto words = Words(cheats::online::CleanName(candidate));
        const bool all = std::all_of(queryWords.begin(), queryWords.end(), [&](const std::string &w) {
            return std::find(words.begin(), words.end(), w) != words.end();
        });
        if (all) {
            return candidate;
        }
    }
    return {};
}

std::string RegionOfCover(std::string_view coverName) {
    return cheats::online::RegionFromName(coverName);
}

bool Download(const std::string &coverName, std::string &data, std::string &error) {
    CURL *curl = curl_easy_init();
    if (curl == nullptr) {
        error = "curl_easy_init";
        return false;
    }
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Visionmir-covers");
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(
        curl, CURLOPT_WRITEFUNCTION, +[](char *ptr, size_t size, size_t nmemb, void *clientp) -> size_t {
            static_cast<std::string *>(clientp)->append(ptr, size * nmemb);
            return size * nmemb;
        });
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &data);

    char *escaped = curl_easy_escape(curl, (coverName + ".png").c_str(), 0);
    const std::string file = escaped != nullptr ? escaped : "";
    curl_free(escaped);

    // The GitHub repository first, then libretro's own server
    const std::string urls[] = {
        "https://raw.githubusercontent.com/libretro-thumbnails/Sega_-_Saturn/master/Named_Boxarts/" + file,
        "https://thumbnails.libretro.com/Sega%20-%20Saturn/Named_Boxarts/" + file,
    };
    bool ok = false;
    for (const auto &url : urls) {
        long status = 0;
        if (Fetch(curl, url, data, status, error)) {
            ok = true;
            break;
        }
    }
    curl_easy_cleanup(curl);
    return ok;
}

size_t SerialCount() {
    return Get().bySerial.size();
}

size_t CoverCount() {
    return Get().names.size();
}

} // namespace app::covers
