#include "i18n.hpp"

#include "i18n_table.hpp"

#include <mutex>
#include <string>
#include <unordered_map>

namespace app::i18n {

namespace {

    Language g_language = Language::Portuguese;

    std::mutex g_mutex;

    // Portuguese text -> entry of the table
    const std::unordered_map<std::string_view, const Entry *> &Index() {
        static const auto index = [] {
            std::unordered_map<std::string_view, const Entry *> map;
            for (const Entry &entry : kTable) {
                map.emplace(entry.pt, &entry);
            }
            return map;
        }();
        return index;
    }

    // Results with an ImGui ID suffix ("Texto##id"), built once per language
    std::unordered_map<std::string, std::string> g_withSuffix;

    const char *Lookup(std::string_view text) {
        const auto &index = Index();
        auto it = index.find(text);
        if (it == index.end()) {
            return nullptr;
        }
        const Entry &e = *it->second;
        switch (g_language) {
        case Language::English: return e.en;
        case Language::Spanish: return e.es;
        default: return e.pt;
        }
    }

    const std::unordered_map<std::string_view, const EntryEn *> &IndexEn() {
        static const auto index = [] {
            std::unordered_map<std::string_view, const EntryEn *> map;
            for (const EntryEn &entry : kTableEn) {
                map.emplace(entry.en, &entry);
            }
            return map;
        }();
        return index;
    }

} // namespace

const char *TrEn(const char *text) {
    if (text == nullptr || g_language == Language::English) {
        return text;
    }
    const auto &index = IndexEn();
    auto it = index.find(std::string_view{text});
    if (it == index.end()) {
        return text;
    }
    return g_language == Language::Spanish ? it->second->es : it->second->pt;
}

void SetLanguage(Language language) {
    std::lock_guard lock{g_mutex};
    if (language != g_language) {
        g_language = language;
        g_withSuffix.clear();
    }
}

Language GetLanguage() {
    return g_language;
}

const char *Tr(const char *text) {
    if (text == nullptr || g_language == Language::Portuguese) {
        return text;
    }
    const std::string_view view{text};
    const size_t hash = view.find("##");
    if (hash == std::string_view::npos) {
        const char *found = Lookup(view);
        return found != nullptr ? found : text;
    }

    // Translate the visible part and keep the ID
    std::lock_guard lock{g_mutex};
    auto cached = g_withSuffix.find(std::string{view});
    if (cached != g_withSuffix.end()) {
        return cached->second.c_str();
    }
    const char *found = Lookup(view.substr(0, hash));
    std::string result = found != nullptr ? std::string{found} + std::string{view.substr(hash)} : std::string{view};
    return g_withSuffix.emplace(std::string{view}, std::move(result)).first->second.c_str();
}

} // namespace app::i18n
