#include "game_library_view.hpp"

#include <app/settings.hpp>

#include <ymir/media/disc.hpp>
#include <ymir/media/loader/loader.hpp>

#include <app/events/emu_event_factory.hpp>
#include <app/events/gui_event_factory.hpp>
#include <app/imgui_data.hpp>
#include <app/services/graphics_service.hpp>
#include <app/game_files.hpp>
#include <app/game_icon.hpp>
#include <app/services/save_state_service.hpp>
#include <app/i18n.hpp>
#include <app/user_profiles.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/ui/theme.hpp>
#include <app/ui/defs/settings_defs.hpp>
#include <app/cheats_online.hpp>
#include <app/cover_db.hpp>

#include <util/sdl_file_dialog.hpp>

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_misc.h>


#include <app/game_shortcut.hpp>

#include <imgui_internal.h>
#include <stb_image.h>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <system_error>

namespace fs = std::filesystem;

namespace app::ui {

namespace {

    // File extensions of the disc images Ymir can load. Track files (.bin, .img, .sub) are not listed because they are
    // opened through their .cue, .ccd or .mds file.
    constexpr std::array<std::string_view, 5> kGameExtensions = {".cue", ".chd", ".iso", ".ccd", ".mds"};

    // Image formats stb_image can decode
    constexpr std::array<std::string_view, 3> kCoverExtensions = {".png", ".jpg", ".jpeg"};

    // How deep inside each library folder the scan goes (0 = only the folder itself)
    constexpr int kMaxScanDepth = 4;

    // Covers are scaled down to this size at most, which is plenty for the cards and saves memory
    constexpr int kMaxCoverWidth = 360;
    constexpr int kMaxCoverHeight = 480;

    // Card colors used while a game has no cover
    constexpr std::array<ImU32, 12> kTints = {
        IM_COL32(0x8A, 0x3B, 0x2E, 255), IM_COL32(0x5B, 0x4A, 0x2C, 255), IM_COL32(0x2F, 0x5A, 0x3C, 255),
        IM_COL32(0x3A, 0x32, 0x77, 255), IM_COL32(0x24, 0x50, 0x6B, 255), IM_COL32(0x5A, 0x2A, 0x4F, 255),
        IM_COL32(0x7A, 0x5A, 0x16, 255), IM_COL32(0x7A, 0x2F, 0x48, 255), IM_COL32(0x2E, 0x4A, 0x7A, 255),
        IM_COL32(0x6B, 0x2E, 0x2E, 255), IM_COL32(0x36, 0x50, 0x6A, 255), IM_COL32(0x4A, 0x3A, 0x6E, 255),
    };

    // Visionmir colors
#define kColAccent ::app::ui::theme::LibAccent()
#define kColAccentBright ::app::ui::theme::LibAccentBright()
#define kColCardBorder ::app::ui::theme::LibCardBorder()
    constexpr ImU32 kColBadgeBar = IM_COL32(0, 0, 0, 90);
    constexpr ImU32 kColBadge = IM_COL32(255, 255, 255, 46);
#define kColText ::app::ui::theme::LibText()
#define kColTextMuted ::app::ui::theme::LibTextMuted()
    constexpr ImU32 kColWhite = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 kColFavorite = IM_COL32(0xF5, 0xA5, 0x24, 255);
#define kColHoverShade ::app::ui::theme::LibHoverShade()
    constexpr ImVec4 kColSidebarBg{0.067f, 0.086f, 0.153f, 1.0f};

    std::string ToUTF8(const fs::path &path) {
        const std::u8string u8 = path.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    fs::path FromUTF8(const std::string &str) {
        return fs::path{std::u8string{str.begin(), str.end()}};
    }

    std::string ToLowerASCII(std::string str) {
        std::transform(str.begin(), str.end(), str.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return str;
    }

    std::string ToUpperASCII(std::string str) {
        std::transform(str.begin(), str.end(), str.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return str;
    }

    std::string Trim(const std::string &str) {
        const size_t start = str.find_first_not_of(" \t-_.");
        if (start == std::string::npos) {
            return {};
        }
        const size_t end = str.find_last_not_of(" \t-_.");
        return str.substr(start, end - start + 1);
    }

    bool HasExtension(const fs::path &path, auto &extensions) {
        const std::string ext = ToLowerASCII(ToUTF8(path.extension()));
        return std::find(extensions.begin(), extensions.end(), ext) != extensions.end();
    }

    // Removes the last UTF-8 character of a string
    void PopUTF8Char(std::string &str) {
        while (!str.empty()) {
            const unsigned char c = static_cast<unsigned char>(str.back());
            str.pop_back();
            if ((c & 0xC0) != 0x80) {
                break; // removed the first byte of the character
            }
        }
    }

    // Shortens a text with "..." so that it fits in the given width
    std::string Ellipsize(const std::string &text, float maxWidth) {
        if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth) {
            return text;
        }
        std::string result = text;
        while (!result.empty()) {
            PopUTF8Char(result);
            const std::string candidate = Trim(result) + "...";
            if (ImGui::CalcTextSize(candidate.c_str()).x <= maxWidth) {
                return candidate;
            }
        }
        return "...";
    }

    // Word-wraps a title into at most two lines that fit in the given width
    std::vector<std::string> WrapTitle(const std::string &text, float maxWidth) {
        std::vector<std::string> lines;
        std::string current;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t next = text.find(' ', pos);
            if (next == std::string::npos) {
                next = text.size();
            }
            const std::string word = text.substr(pos, next - pos);
            const std::string attempt = current.empty() ? word : current + " " + word;
            if (current.empty() || ImGui::CalcTextSize(attempt.c_str()).x <= maxWidth) {
                current = attempt;
            } else {
                lines.push_back(current);
                current = word;
                if (lines.size() == 1) {
                    // Last line: put the rest of the title in it and shorten if needed
                    current = text.substr(pos);
                    break;
                }
            }
            pos = next + 1;
        }
        if (!current.empty()) {
            lines.push_back(current);
        }
        for (auto &line : lines) {
            line = Ellipsize(line, maxWidth);
        }
        return lines;
    }

} // namespace

// =====================================================================================================================
// Setup and configuration

GameLibraryView::GameLibraryView(SharedContext &context)
    : m_context(context) {}

GameLibraryView::~GameLibraryView() {
    if (m_headerWorker.joinable()) {
        m_headerWorker.request_stop();
        m_headerWorker.join();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Visionmir: regions from the disc headers

std::string GameLibraryView::HeaderKey(const fs::path &path) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    const auto time = fs::last_write_time(path, ec).time_since_epoch().count();
    return fmt::format("{}|{}|{}", ToUTF8(path), size, time);
}

void GameLibraryView::LoadHeaderCache() {
    m_headerRegions.clear();
    m_headerSerials.clear();
    std::ifstream in{m_context.profile.GetPath(ProfilePath::PersistentState) / "library-regions.txt"};
    std::string line;
    while (in && std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // "<key>=<area symbols>" (the key has no '=': path|size|time; the path may, so split at the last one)
        const size_t eq = line.rfind('=');
        if (eq != std::string::npos && eq > 0) {
            // "<areas>;<disc code>" (lines from before the disc codes have only the areas: read again)
            const std::string key = line.substr(0, eq);
            std::string value = line.substr(eq + 1);
            if (const size_t semi = value.find(';'); semi != std::string::npos) {
                m_headerSerials[key] = value.substr(semi + 1);
                value.resize(semi);
            }
            m_headerRegions[key] = value;
        }
    }
}

void GameLibraryView::SaveHeaderCache() const {
    std::ofstream out{m_context.profile.GetPath(ProfilePath::PersistentState) / "library-regions.txt"};
    for (const auto &[key, areas] : m_headerRegions) {
        auto it = m_headerSerials.find(key);
        out << key << "=" << areas << ";" << (it != m_headerSerials.end() ? it->second : std::string{"-"}) << "\n";
    }
}

GameLibraryView::Region GameLibraryView::RegionFromHeader(const std::string &areas, Region nameRegion) {
    // Area symbols: J = Japan; T, K = Asia/Korea; U, B = North and South America; E, A, L = PAL (Europe)
    auto regionOf = [](char c) {
        switch (c) {
        case 'J': return Region::Japan;
        case 'U':
        case 'B': return Region::USA;
        case 'E':
        case 'A':
        case 'L': return Region::Europe;
        case 'T':
        case 'K': return Region::Korea;
        default: return Region::Unknown;
        }
    };
    std::vector<Region> found;
    for (char c : areas) {
        const Region r = regionOf(c);
        if (r != Region::Unknown && std::find(found.begin(), found.end(), r) == found.end()) {
            found.push_back(r);
        }
    }
    if (found.empty()) {
        return nameRegion;
    }
    // Brazilian releases use the North American code: keep "Brasil" from the file name
    auto allows = [&](Region r) {
        return std::find(found.begin(), found.end(), r == Region::Brazil ? Region::USA : r) != found.end();
    };
    if (nameRegion != Region::Unknown && allows(nameRegion)) {
        return nameRegion;
    }
    return found.front();
}

void GameLibraryView::StartHeaderReader() {
    if (m_headerWorker.joinable()) {
        m_headerWorker.request_stop();
        m_headerWorker.join();
    }
    std::vector<fs::path> pending;
    for (const auto &game : m_games) {
        const std::string key = HeaderKey(game.path);
        if (!m_headerRegions.contains(key) || !m_headerSerials.contains(key)) {
            pending.push_back(game.path);
        }
    }
    if (pending.empty()) {
        return;
    }
    m_headerWorker = std::jthread([this, pending = std::move(pending)](std::stop_token stop) {
        for (const auto &path : pending) {
            if (stop.stop_requested()) {
                return;
            }
            ymir::media::Disc disc{};
            std::string areas;
            std::string serial;
            if (ymir::media::LoadDisc(path, disc, false, [](auto, auto) {})) {
                areas = disc.header.rawCompatAreaCode;
                // Keep only the symbols (letters), without spaces or padding
                areas.erase(std::remove_if(areas.begin(), areas.end(), [](char c) { return c < 'A' || c > 'Z'; }),
                            areas.end());
                // Disc code (product number), such as "T-1214G"; only printable characters, no ';' or '='
                for (char c : disc.header.productNumber) {
                    if (c > ' ' && c < 0x7F && c != ';' && c != '=') {
                        serial += c;
                    }
                }
            }
            std::lock_guard lock{m_headerMutex};
            m_headerResults.push_back({.key = HeaderKey(path),
                                       .areas = areas.empty() ? std::string{"-"} : areas,
                                       .serial = serial.empty() ? std::string{"-"} : serial});
        }
    });
}

void GameLibraryView::ApplyHeaderResults() {
    std::vector<HeaderResult> results;
    {
        std::lock_guard lock{m_headerMutex};
        results.swap(m_headerResults);
    }
    if (results.empty()) {
        return;
    }
    for (auto &result : results) {
        m_headerRegions[result.key] = result.areas;
        m_headerSerials[result.key] = result.serial;
    }
    SaveHeaderCache();
    // Update the regions (and so the covers) of the games that were read
    for (auto &game : m_games) {
        auto it = m_headerRegions.find(HeaderKey(game.path));
        if (it == m_headerRegions.end()) {
            continue;
        }
        const Region region = RegionFromHeader(it->second, game.nameRegion);
        if (region != game.region) {
            game.region = region;
            RefreshCover(game.path);
        }
    }
    // Visionmir: the disc codes may point to covers downloaded from the internet
    RefreshAllCovers();
}

fs::path GameLibraryView::ConfigPath() const {
    return m_context.profile.GetPath(ProfilePath::PersistentState) / "library.txt";
}

void GameLibraryView::Load() {
    m_folders.clear();
    m_favorites.clear();
    m_customNames.clear();
    LoadHeaderCache();

    std::ifstream in{ConfigPath()};
    std::string line;
    while (in && std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "folder" && !value.empty()) {
            m_folders.push_back(FromUTF8(value));
        } else if (key == "favorite" && !value.empty()) {
            m_favorites.insert(value);
        } else if (key == "view") {
            m_gridView = value != "list";
        } else if (key == "cover_format") {
            const int format = std::atoi(value.c_str());
            m_coverFormat = static_cast<CoverFormat>(std::clamp(format, 0, 3));
        } else if (key == "grid_size") {
            m_gridSize = std::clamp((float)std::atof(value.c_str()), 0.0f, 1.0f);
        } else if (key == "show_on_startup") {
            m_showOnStartup = value != "0";
        } else if (key == "full_screen") {
            m_libraryFullScreen = value == "1";
        } else if (key == "name") {
            // "name=<game path>|<name shown in the library>"
            const size_t bar = value.find('|');
            if (bar != std::string::npos && bar + 1 < value.size()) {
                m_customNames[value.substr(0, bar)] = value.substr(bar + 1);
            }
        }
    }

    Scan();
}

void GameLibraryView::SetLibraryFullScreen(bool fullScreen) {
    if (m_libraryFullScreen != fullScreen) {
        m_libraryFullScreen = fullScreen;
        SaveConfig();
    }
}

bool GameLibraryView::ConsumeFullScreenToggle() {
    return std::exchange(m_fullScreenToggleRequested, false);
}

void GameLibraryView::SaveConfig() const {
    std::error_code ec;
    fs::create_directories(ConfigPath().parent_path(), ec);

    std::ofstream out{ConfigPath()};
    out << "# Visionmir game library\n";
    out << "view=" << (m_gridView ? "grid" : "list") << "\n";
    out << "show_on_startup=" << (m_showOnStartup ? "1" : "0") << "\n";
    out << "full_screen=" << (m_libraryFullScreen ? "1" : "0") << "\n";
    out << "cover_format=" << static_cast<int>(m_coverFormat) << "\n";
    out << "grid_size=" << m_gridSize << "\n";
    for (const auto &folder : m_folders) {
        out << "folder=" << ToUTF8(folder) << "\n";
    }
    for (const auto &favorite : m_favorites) {
        out << "favorite=" << favorite << "\n";
    }
    for (const auto &[path, name] : m_customNames) {
        out << "name=" << path << "|" << name << "\n";
    }
}

bool GameLibraryView::IsFavorite(const Game &game) const {
    return m_favorites.contains(ToUTF8(game.path));
}

void GameLibraryView::ToggleFavorite(const Game &game) {
    const std::string key = ToUTF8(game.path);
    if (!m_favorites.erase(key)) {
        m_favorites.insert(key);
    }
    SaveConfig();
}

bool GameLibraryView::IsRecent(const Game &game) const {
    const auto &recent = m_context.state.recentDiscs;
    return std::any_of(recent.begin(), recent.end(),
                       [&](const fs::path &path) { return path.lexically_normal() == game.path.lexically_normal(); });
}

bool GameLibraryView::ConsumeLaunchRequest() {
    const bool requested = m_launchRequested;
    m_launchRequested = false;
    return requested;
}

// =====================================================================================================================
// Folder scan

GameLibraryView::Game GameLibraryView::MakeGame(const fs::path &path) {
    Game game{};
    game.path = path;
    game.format = ToUpperASCII(ToUTF8(path.extension()).substr(1));
    game.folder = ToUTF8(path.parent_path());

    // File names usually look like "Title (Region) (Disc 1) [tags]". Keep the title, read the region from the tags
    // and keep the disc number as a detail.
    const std::string stem = ToUTF8(path.stem());
    std::string title;
    std::vector<std::string> details;
    size_t i = 0;
    while (i < stem.size()) {
        const char c = stem[i];
        if (c == '(' || c == '[') {
            const char close = c == '(' ? ')' : ']';
            const size_t end = stem.find(close, i + 1);
            if (end == std::string::npos) {
                title += stem.substr(i);
                break;
            }
            const std::string tag = stem.substr(i + 1, end - i - 1);
            const std::string lower = ToLowerASCII(tag);

            auto contains = [&](std::string_view word) { return lower.find(word) != std::string::npos; };
            if (game.region == Region::Unknown) {
                // A tag can hold several parts: "(J-BR)" (Japanese game translated to Portuguese), "(USA, Europe)".
                // The first part that names a region wins, so "(J-BR)" is a Japanese game.
                std::vector<std::string> parts;
                std::string part;
                for (char ch : lower) {
                    if (ch == '-' || ch == ',' || ch == ' ' || ch == '/' || ch == '+' || ch == '_') {
                        if (!part.empty()) {
                            parts.push_back(part);
                        }
                        part.clear();
                    } else {
                        part += ch;
                    }
                }
                if (!part.empty()) {
                    parts.push_back(part);
                }
                parts.insert(parts.begin(), lower); // the whole tag first ("ntsc-j", "japan")
                for (const std::string &p : parts) {
                    // Also the Portuguese and short forms: "(Japão)", "(JPN)", "(Jap)", "(EUA)", "(Europa)", "(Brasil)"
                    auto has = [&](std::string_view word) { return p.find(word) != std::string::npos; };
                    if (has("japan") || has("jap") || p == "jp" || p == "jpn" || p == "j" || p == "ntsc-j") {
                        game.region = Region::Japan;
                    } else if (has("usa") || p == "eua" || p == "us" || p == "u" || p == "ntsc-u") {
                        game.region = Region::USA;
                    } else if (has("europ") || p == "eu" || p == "eur" || p == "e" || p == "pal") {
                        game.region = Region::Europe;
                    } else if (has("brazil") || has("brasil") || p == "br" || p == "b") {
                        game.region = Region::Brazil;
                    } else if (has("korea") || p == "kr" || p == "k") {
                        game.region = Region::Korea;
                    }
                    if (game.region != Region::Unknown) {
                        break;
                    }
                }
            }
            if (contains("disc") || contains("disk") || contains("cd ")) {
                details.push_back(tag);
            }
            i = end + 1;
        } else {
            title += c;
            ++i;
        }
    }

    game.nameRegion = game.region;
    game.title = Trim(title);
    if (game.title.empty()) {
        game.title = stem;
    }
    for (size_t d = 0; d < details.size(); ++d) {
        game.details += (d > 0 ? " · " : "") + details[d];
    }

    // Pick a stable color from the title
    const size_t hash = std::hash<std::string>{}(ToLowerASCII(game.title));
    game.tint = kTints[hash % kTints.size()];

    return game;
}

fs::path GameLibraryView::FindCover(const fs::path &gamePath, bool onlyGameInFolder,
                                    const std::vector<fs::path> &coversDirs) {
    std::error_code ec;
    const fs::path dir = gamePath.parent_path();
    const fs::path stem = gamePath.stem();

    std::vector<fs::path> candidates;
    // Visionmir: first the Covers folders next to the emulator ("Covers/Auto/Game.png", ...), in the format's order
    for (const auto &coversDir : coversDirs) {
        for (const auto ext : kCoverExtensions) {
            candidates.push_back(coversDir / fs::path{stem}.concat(ext));
        }
    }
    for (const auto ext : kCoverExtensions) {
        // "Game.png" next to "Game.cue"
        candidates.push_back(dir / fs::path{stem}.concat(ext));
        // "covers/Game.png"
        candidates.push_back(dir / "covers" / fs::path{stem}.concat(ext));
    }
    if (onlyGameInFolder) {
        // One folder per game: "cover.png" or "folder.jpg"
        for (const auto ext : kCoverExtensions) {
            candidates.push_back(dir / fs::path{"cover"}.concat(ext));
            candidates.push_back(dir / fs::path{"folder"}.concat(ext));
        }
    }

    for (const auto &candidate : candidates) {
        if (fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }
    return {};
}

void GameLibraryView::Scan() {
    m_games.clear();
    m_selected = -1;

    std::set<fs::path> seen;
    for (const auto &folder : m_folders) {
        std::error_code ec;
        if (!fs::is_directory(folder, ec)) {
            continue;
        }

        auto it = fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec);
        const auto end = fs::recursive_directory_iterator{};
        while (!ec && it != end) {
            const fs::directory_entry &entry = *it;
            if (it.depth() >= kMaxScanDepth && entry.is_directory(ec)) {
                it.disable_recursion_pending();
            }
            if (entry.is_regular_file(ec) && HasExtension(entry.path(), kGameExtensions)) {
                const fs::path normal = entry.path().lexically_normal();
                if (seen.insert(normal).second) {
                    m_games.push_back(MakeGame(normal));
                }
            }
            it.increment(ec);
        }
    }

    // Count games per folder, to know when generic cover names ("cover.png") can be used
    std::unordered_map<std::string, int> gamesPerFolder;
    for (const auto &game : m_games) {
        ++gamesPerFolder[game.folder];
    }
    PrepareCoverFolders();
    // Regions already read from the disc headers
    for (auto &game : m_games) {
        if (auto it = m_headerRegions.find(HeaderKey(game.path)); it != m_headerRegions.end()) {
            game.region = RegionFromHeader(it->second, game.nameRegion);
        }
    }
    for (auto &game : m_games) {
        game.coverPath = ResolveCover(game.path, gamesPerFolder[game.folder] == 1, game.region);
        if (auto it = m_customNames.find(ToUTF8(game.path)); it != m_customNames.end()) {
            game.title = it->second;
        }
    }

    std::sort(m_games.begin(), m_games.end(), [](const Game &a, const Game &b) {
        const std::string la = ToLowerASCII(a.title);
        const std::string lb = ToLowerASCII(b.title);
        if (la != lb) {
            return la < lb;
        }
        return a.details < b.details;
    });

    // Visionmir: read the region of the new games from their disc headers
    StartHeaderReader();
}

// =====================================================================================================================
// Covers

GameLibraryView::Cover GameLibraryView::LoadCover(const fs::path &path) {
    Cover cover{};
    cover.failed = true;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (graphics == nullptr) {
        return cover;
    }

    // Read the file through std::ifstream so that paths with accents work on Windows
    std::ifstream in{path, std::ios::binary};
    if (!in) {
        return cover;
    }
    std::vector<char> fileData{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    if (fileData.empty()) {
        return cover;
    }

    int srcW = 0, srcH = 0, channels = 0;
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(fileData.data()),
                                            static_cast<int>(fileData.size()), &srcW, &srcH, &channels, 4);
    if (pixels == nullptr || srcW <= 0 || srcH <= 0) {
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
        return cover;
    }

    // Scale down large images with a box filter
    const float scale = std::min({1.0f, (float)kMaxCoverWidth / srcW, (float)kMaxCoverHeight / srcH});
    const int dstW = std::max(1, (int)std::lround(srcW * scale));
    const int dstH = std::max(1, (int)std::lround(srcH * scale));

    auto data = std::make_shared<std::vector<uint8_t>>((size_t)dstW * dstH * 4);
    for (int y = 0; y < dstH; ++y) {
        const int sy0 = y * srcH / dstH;
        const int sy1 = std::max(sy0 + 1, (y + 1) * srcH / dstH);
        for (int x = 0; x < dstW; ++x) {
            const int sx0 = x * srcW / dstW;
            const int sx1 = std::max(sx0 + 1, (x + 1) * srcW / dstW);
            uint32_t sum[4] = {0, 0, 0, 0};
            for (int sy = sy0; sy < sy1; ++sy) {
                for (int sx = sx0; sx < sx1; ++sx) {
                    const stbi_uc *p = pixels + ((size_t)sy * srcW + sx) * 4;
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            const uint32_t count = (uint32_t)((sy1 - sy0) * (sx1 - sx0));
            uint8_t *dst = data->data() + ((size_t)y * dstW + x) * 4;
            for (int c = 0; c < 4; ++c) {
                dst[c] = (uint8_t)(sum[c] / count);
            }
        }
    }
    stbi_image_free(pixels);

    // The setup function runs again whenever the graphics backend is recreated, so it keeps its own copy of the pixels
    auto result = graphics->CreateTexture(
        {
            .width = static_cast<uint32>(dstW),
            .height = static_cast<uint32>(dstH),
            .format = gfx::PixelFormat::R8G8B8A8_UNORM,
            .access = gfx::TextureAccess::Static,
            .filterMode = gfx::TextureFilterMode::Linear,
            .name = "[Visionmir] Game cover",
        },
        [data, dstW, dstH](gfx::GUITextureHandle, bool, void *dst, size_t pitch) {
            auto *bytes = static_cast<uint8_t *>(dst);
            for (int y = 0; y < dstH; ++y) {
                std::memcpy(bytes + y * pitch, data->data() + (size_t)y * dstW * 4, (size_t)dstW * 4);
            }
        });
    if (!result) {
        return cover;
    }

    cover.texture = result.Value();
    cover.size = ImVec2((float)dstW, (float)dstH);
    cover.failed = false;
    return cover;
}

const GameLibraryView::Cover *GameLibraryView::GetCover(const Game &game) {
    if (game.coverPath.empty()) {
        return nullptr;
    }
    const std::string key = ToUTF8(game.coverPath);
    if (auto it = m_covers.find(key); it != m_covers.end()) {
        return it->second.failed ? nullptr : &it->second;
    }
    // Load a few covers per frame so that opening a big library doesn't freeze the window
    if (m_coversLoadedThisFrame >= 2) {
        return nullptr;
    }
    ++m_coversLoadedThisFrame;
    auto [it, inserted] = m_covers.emplace(key, LoadCover(game.coverPath));
    return it->second.failed ? nullptr : &it->second;
}

// =====================================================================================================================
// Visionmir: box shown when a game is opened

std::string GameLibraryView::DrawGameCover(const fs::path &discPath, ImVec2 size) {
    // The game as the library knows it; one from outside the library folders is looked up once and kept
    const fs::path wanted = discPath.lexically_normal();
    const Game *found = nullptr;
    for (const auto &game : m_games) {
        if (game.path.lexically_normal() == wanted) {
            found = &game;
            break;
        }
    }
    if (found == nullptr) {
        const std::string key = ToUTF8(discPath);
        auto it = m_coverLookups.find(key);
        if (it == m_coverLookups.end()) {
            Game game = MakeGame(discPath);
            if (auto hit = m_headerRegions.find(HeaderKey(discPath)); hit != m_headerRegions.end()) {
                game.region = RegionFromHeader(hit->second, game.nameRegion);
            }
            game.coverPath = ResolveCover(discPath, false, game.region);
            if (auto nit = m_customNames.find(key); nit != m_customNames.end()) {
                game.title = nit->second;
            }
            it = m_coverLookups.emplace(key, std::move(game)).first;
        }
        found = &it->second;
    }

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + size.x, min.y + size.y);
    ImDrawList *drawList = ImGui::GetWindowDrawList();
    const float rounding = ImGui::GetFontSize() * 0.25f;
    m_coversLoadedThisFrame = 0;
    const Cover *cover = GetCover(*found);
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (cover != nullptr && graphics != nullptr && cover->size.x > 0.0f && cover->size.y > 0.0f) {
        const ImTextureID texture = graphics->GetImGuiTextureID(cover->texture);
        const float imageAspect = cover->size.x / cover->size.y;
        float w = size.x;
        float h = size.x / imageAspect;
        if (h > size.y) {
            h = size.y;
            w = size.y * imageAspect;
        }
        const ImVec2 imgMin(min.x + (size.x - w) * 0.5f, min.y + (size.y - h) * 0.5f);
        drawList->AddImageRounded(texture, imgMin, ImVec2(imgMin.x + w, imgMin.y + h), ImVec2(0, 0), ImVec2(1, 1),
                                  IM_COL32_WHITE, rounding);
    } else {
        // No cover: the colored card, like in the library
        drawList->AddRectFilled(min, max, found->tint != 0 ? found->tint : kColAccent, rounding);
        const ImVec2 iconSize = ImGui::CalcTextSize(ICON_MS_CODE);
        drawList->AddText(ImVec2(min.x + (size.x - iconSize.x) * 0.5f, min.y + (size.y - iconSize.y) * 0.5f),
                          IM_COL32_WHITE, ICON_MS_CODE);
    }
    ImGui::Dummy(size);
    return found->title;
}

void GameLibraryView::NotifyGameLoaded(const fs::path &discPath) {
    m_splash.active = false;
    m_profileSplash.active = false;
    if (discPath.empty()) {
        return;
    }
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();

    // Profile box (its own options)
    if (settings.gui.profileBox) {
        m_profileSplash.name = m_context.profile.GetUserProfile();
        m_profileSplash.mode = settings.gui.profileBoxMode;
        m_profileSplash.position = settings.gui.profileBoxPosition;
        m_profileSplash.seconds = (float)std::clamp(settings.gui.profileBoxSeconds, 2, 8);
        m_profileSplash.start = -1.0;
        m_profileSplash.active = true;
    }

    if (!settings.gui.launchBox) {
        return;
    }

    // The game as the library knows it (name, cover); a game from outside the library folders is looked up the same way
    const fs::path wanted = discPath.lexically_normal();
    const Game *found = nullptr;
    for (const auto &game : m_games) {
        if (game.path.lexically_normal() == wanted) {
            found = &game;
            break;
        }
    }
    if (found == nullptr) {
        std::error_code ec{};
        for (const auto &game : m_games) {
            if (fs::equivalent(game.path, discPath, ec) && !ec) {
                found = &game;
                break;
            }
            ec.clear();
        }
    }
    if (found != nullptr) {
        m_splash.game = *found;
    } else {
        m_splash.game = MakeGame(discPath);
        if (auto it = m_headerRegions.find(HeaderKey(discPath)); it != m_headerRegions.end()) {
            m_splash.game.region = RegionFromHeader(it->second, m_splash.game.nameRegion);
        }
        m_splash.game.coverPath = ResolveCover(discPath, false, m_splash.game.region);
        if (auto it = m_customNames.find(ToUTF8(discPath)); it != m_customNames.end()) {
            m_splash.game.title = it->second;
        }
    }

    m_splash.profile = m_context.profile.GetUserProfile();
    m_splash.showProfile = !settings.gui.profileBox; // the profile has its own box
    m_splash.mode = settings.gui.launchBoxMode;
    m_splash.position = settings.gui.launchBoxPosition;
    m_splash.seconds = (float)std::clamp(settings.gui.launchBoxSeconds, 2, 8);
    m_splash.start = -1.0;
    m_splash.active = true;
}

bool GameLibraryView::LaunchSplashHoldsEmulator() const {
    return m_splash.active && m_splash.mode == 1;
}

void GameLibraryView::DrawLaunchSplash() {
    DrawGameSplash();
    DrawProfileSplash();
}

// Position of a small box: 0 = bottom left, 1 = bottom right, 2 = top left, 3 = top right, 4 = top center,
// 5 = bottom center
static ImVec2 SmallBoxPos(const ImGuiViewport *viewport, int position, float boxW, float boxH, float margin) {
    const float leftX = viewport->WorkPos.x + margin;
    const float rightX = viewport->WorkPos.x + viewport->WorkSize.x - margin - boxW;
    const float centerX = std::floor(viewport->WorkPos.x + (viewport->WorkSize.x - boxW) * 0.5f);
    const float topY = viewport->WorkPos.y + margin;
    const float bottomY = viewport->WorkPos.y + viewport->WorkSize.y - margin - boxH;
    switch (position) {
    case 1: return ImVec2(rightX, bottomY);
    case 2: return ImVec2(leftX, topY);
    case 3: return ImVec2(rightX, topY);
    case 4: return ImVec2(centerX, topY);
    case 5: return ImVec2(centerX, bottomY);
    default: return ImVec2(leftX, bottomY);
    }
}

void GameLibraryView::DrawProfileSplash() {
    if (!m_profileSplash.active) {
        return;
    }
    const double now = ImGui::GetTime();
    if (m_profileSplash.start < 0.0) {
        m_profileSplash.start = now;
    }
    const float elapsed = (float)(now - m_profileSplash.start);
    const float duration = m_profileSplash.seconds;
    const float fadeIn = 0.25f;
    const float fadeOut = 0.5f;
    if (elapsed >= duration) {
        m_profileSplash.active = false;
        return;
    }
    float alpha = 1.0f;
    if (elapsed < fadeIn) {
        alpha = elapsed / fadeIn;
    } else if (elapsed > duration - fadeOut) {
        alpha = (duration - elapsed) / fadeOut;
    }
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    auto withAlpha = [alpha](ImU32 color) {
        const ImU32 a = (ImU32)((float)((color >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
        return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    };

    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float scale = imguiData->displayScale;
    ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImDrawList *drawList = ImGui::GetForegroundDrawList(viewport);
    ImFont *bold = imguiData->fonts.sansSerif.bold;
    ImFont *regular = imguiData->fonts.sansSerif.regular;
    ImGui::PushFont(regular, 100.0f);
    const float fontRatio = ImGui::GetFontSize() / 100.0f;
    ImGui::PopFont();
    const float smallSize = imguiData->fontSizes.small * fontRatio;
    const float largeSize = imguiData->fontSizes.large * fontRatio;

    const std::string &profile = m_profileSplash.name;
    const std::string name = profile.empty() ? std::string{TR("Padrão")} : profile;
    const bool big = m_profileSplash.mode == 1;
    const float progress = std::min(1.0f, elapsed / (duration - fadeOut));

    if (!big) {
        // ---- Small box: photo, "PERFIL", name, loading bar ----
        const float pad = 10.0f * scale;
        const float avatar = 46.0f * scale;
        const float boxW = 240.0f * scale;
        const float boxH = avatar + pad * 2;
        const ImVec2 boxMin = SmallBoxPos(viewport, m_profileSplash.position, boxW, boxH, 16.0f * scale);
        const ImVec2 boxMax(boxMin.x + boxW, boxMin.y + boxH);
        const float rounding = 8.0f * scale;
        drawList->AddRectFilled(ImVec2(boxMin.x + 2 * scale, boxMin.y + 6 * scale),
                                ImVec2(boxMax.x + 2 * scale, boxMax.y + 6 * scale), withAlpha(IM_COL32(0, 0, 0, 110)),
                                rounding);
        drawList->AddRectFilled(boxMin, boxMax, withAlpha(IM_COL32(0x0E, 0x13, 0x24, 235)), rounding);
        drawList->AddRect(boxMin, boxMax, withAlpha(IM_COL32(0x34, 0x3E, 0x62, 255)), rounding);
        m_avatars.DrawAt(drawList, ImVec2(boxMin.x + pad, boxMin.y + pad), profile, avatar, alpha);

        const float textX = boxMin.x + pad + avatar + 12.0f * scale;
        const float textW = boxMax.x - pad - textX;
        const float totalH = smallSize + 4 * scale + largeSize + 6 * scale + 3 * scale;
        float y = boxMin.y + (boxH - totalH) * 0.5f;
        drawList->AddText(regular, smallSize, ImVec2(textX, y), withAlpha(IM_COL32(0x7C, 0x86, 0xA3, 255)),
                          TR("PERFIL"));
        y += smallSize + 4 * scale;
        ImGui::PushFont(bold, largeSize / fontRatio);
        const std::string fitted = Ellipsize(name, textW);
        ImGui::PopFont();
        drawList->AddText(bold, largeSize, ImVec2(textX, y), withAlpha(kColText), fitted.c_str());
        y += largeSize + 6 * scale;
        const float barH = 3.0f * scale;
        drawList->AddRectFilled(ImVec2(textX, y), ImVec2(textX + textW, y + barH),
                                withAlpha(IM_COL32(0x2A, 0x33, 0x52, 255)), barH * 0.5f);
        drawList->AddRectFilled(ImVec2(textX, y), ImVec2(textX + textW * progress, y + barH),
                                withAlpha(kColAccentBright), barH * 0.5f);
    } else {
        // ---- Big box in the center: big photo, name, "Perfil", loading bar ----
        const float pad = 26.0f * scale;
        const float gap = 12.0f * scale;
        const float avatar = 140.0f * scale;
        const float boxW = 340.0f * scale;
        const float titleSize = largeSize * 1.5f;
        const float boxH = pad + avatar + gap + titleSize + gap + smallSize + gap + 5 * scale + pad;
        const ImVec2 boxMin(std::floor(viewport->WorkPos.x + (viewport->WorkSize.x - boxW) * 0.5f),
                            std::floor(viewport->WorkPos.y + (viewport->WorkSize.y - boxH) * 0.5f));
        const ImVec2 boxMax(boxMin.x + boxW, boxMin.y + boxH);
        const float rounding = 10.0f * scale;
        drawList->AddRectFilled(ImVec2(boxMin.x + 3 * scale, boxMin.y + 8 * scale),
                                ImVec2(boxMax.x + 3 * scale, boxMax.y + 8 * scale), withAlpha(IM_COL32(0, 0, 0, 120)),
                                rounding);
        drawList->AddRectFilled(boxMin, boxMax, withAlpha(IM_COL32(0x12, 0x18, 0x29, 245)), rounding);
        drawList->AddRect(boxMin, boxMax, withAlpha(IM_COL32(0x34, 0x3E, 0x62, 255)), rounding);
        const float cx = (boxMin.x + boxMax.x) * 0.5f;
        float y = boxMin.y + pad;
        m_avatars.DrawAt(drawList, ImVec2(cx - avatar * 0.5f, y), profile, avatar, alpha);
        y += avatar + gap;
        auto centered = [&](ImFont *font, float size, ImU32 color, const std::string &text) {
            ImGui::PushFont(font, size / fontRatio);
            const std::string fitted = Ellipsize(text, boxW - pad * 2);
            const float w = ImGui::CalcTextSize(fitted.c_str()).x;
            ImGui::PopFont();
            drawList->AddText(font, size, ImVec2(std::floor(cx - w * 0.5f), y), withAlpha(color), fitted.c_str());
        };
        centered(bold, titleSize, kColText, name);
        y += titleSize + gap;
        centered(regular, smallSize, kColTextMuted, TR("Perfil"));
        y += smallSize + gap;
        const float barH = 5.0f * scale;
        const float barX = boxMin.x + pad;
        const float barW = boxW - pad * 2;
        drawList->AddRectFilled(ImVec2(barX, y), ImVec2(barX + barW, y + barH),
                                withAlpha(IM_COL32(0x2A, 0x33, 0x52, 255)), barH * 0.5f);
        drawList->AddRectFilled(ImVec2(barX, y), ImVec2(barX + barW * progress, y + barH), withAlpha(kColAccentBright),
                                barH * 0.5f);
    }
}

void GameLibraryView::DrawGameSplash() {
    if (!m_splash.active) {
        return;
    }

    const double now = ImGui::GetTime();
    if (m_splash.start < 0.0) {
        m_splash.start = now; // counts from the first frame, after the slow work of opening the disc
    }
    const float elapsed = (float)(now - m_splash.start);
    const bool center = m_splash.mode == 1;
    const float duration = m_splash.seconds;
    const float fadeIn = center ? 0.0f : 0.25f;
    const float fadeOut = center ? 0.4f : 0.5f;
    if (elapsed >= duration) {
        m_splash.active = false;
        return;
    }
    float alpha = 1.0f;
    if (fadeIn > 0.0f && elapsed < fadeIn) {
        alpha = elapsed / fadeIn;
    } else if (elapsed > duration - fadeOut) {
        alpha = (duration - elapsed) / fadeOut;
    }
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    auto withAlpha = [alpha](ImU32 color) {
        const ImU32 a = (ImU32)((float)((color >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
        return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    };

    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float scale = imguiData->displayScale;
    ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImDrawList *drawList = ImGui::GetForegroundDrawList(viewport);
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();

    const Game &game = m_splash.game;
    m_coversLoadedThisFrame = 0;
    const Cover *cover = GetCover(game);

    const char *profileName = m_splash.profile.empty() ? TR("Padrão") : m_splash.profile.c_str();
    std::string info;
    if (game.region != Region::Unknown) {
        info = fmt::format("{} · ", TR(RegionName(game.region)));
    }
    if (center && !game.format.empty()) {
        info += fmt::format("{} · ", game.format);
    }
    if (m_splash.showProfile) {
        info += fmt::format("{} {}", TR("Perfil"), profileName);
    } else if (info.size() >= 3 && info.compare(info.size() - 3, 3, " · ") == 0) {
        info.resize(info.size() - 3);
    }

    // Draws the cover (or a colored card with the title) inside the given box, keeping the image's shape
    auto drawCover = [&](ImVec2 min, ImVec2 max, float rounding) {
        if (cover != nullptr && graphics != nullptr) {
            const ImTextureID texture = graphics->GetImGuiTextureID(cover->texture);
            const float boxW = max.x - min.x;
            const float boxH = max.y - min.y;
            const float imageAspect = cover->size.x / cover->size.y;
            float w = boxW;
            float h = boxW / imageAspect;
            if (h > boxH) {
                h = boxH;
                w = boxH * imageAspect;
            }
            const ImVec2 imgMin(min.x + (boxW - w) * 0.5f, min.y + (boxH - h) * 0.5f);
            drawList->AddImageRounded(texture, imgMin, ImVec2(imgMin.x + w, imgMin.y + h), ImVec2(0, 0), ImVec2(1, 1),
                                      withAlpha(kColWhite), rounding);
        } else {
            drawList->AddRectFilled(min, max, withAlpha(game.tint != 0 ? game.tint : kColAccent), rounding);
        }
    };

    ImFont *bold = imguiData->fonts.sansSerif.bold;
    ImFont *regular = imguiData->fonts.sansSerif.regular;
    // Sizes in pixels, as drawn (ImGui scales the sizes given to PushFont)
    ImGui::PushFont(regular, 100.0f);
    const float fontRatio = ImGui::GetFontSize() / 100.0f;
    ImGui::PopFont();
    const float smallSize = imguiData->fontSizes.small * fontRatio;
    const float mediumSize = imguiData->fontSizes.medium * fontRatio;
    const float largeSize = imguiData->fontSizes.large * fontRatio;

    if (!center) {
        // ---- Corner box: small cover, "INICIANDO", name, region and profile, bar with the time left ----
        const float pad = 10.0f * scale;
        const float coverW = 56.0f * scale;
        const float coverH = 70.0f * scale;
        const float boxW = 330.0f * scale;
        const float boxH = coverH + pad * 2;
        const float margin = 16.0f * scale;
        const float leftX = viewport->WorkPos.x + margin;
        const float rightX = viewport->WorkPos.x + viewport->WorkSize.x - margin - boxW;
        const float centerX = std::floor(viewport->WorkPos.x + (viewport->WorkSize.x - boxW) * 0.5f);
        const float topY = viewport->WorkPos.y + margin;
        const float bottomY = viewport->WorkPos.y + viewport->WorkSize.y - margin - boxH;
        ImVec2 boxMin(leftX, bottomY);
        switch (m_splash.position) {
        case 1: boxMin = ImVec2(rightX, bottomY); break;
        case 2: boxMin = ImVec2(leftX, topY); break;
        case 3: boxMin = ImVec2(rightX, topY); break;
        case 4: boxMin = ImVec2(centerX, topY); break;
        case 5: boxMin = ImVec2(centerX, bottomY); break;
        default: break;
        }
        const ImVec2 boxMax(boxMin.x + boxW, boxMin.y + boxH);
        const float rounding = 8.0f * scale;
        drawList->AddRectFilled(ImVec2(boxMin.x + 2 * scale, boxMin.y + 6 * scale),
                                ImVec2(boxMax.x + 2 * scale, boxMax.y + 6 * scale), withAlpha(IM_COL32(0, 0, 0, 110)),
                                rounding);
        drawList->AddRectFilled(boxMin, boxMax, withAlpha(IM_COL32(0x0E, 0x13, 0x24, 235)), rounding);
        drawList->AddRect(boxMin, boxMax, withAlpha(IM_COL32(0x34, 0x3E, 0x62, 255)), rounding);

        const ImVec2 coverMin(boxMin.x + pad, boxMin.y + pad);
        drawCover(coverMin, ImVec2(coverMin.x + coverW, coverMin.y + coverH), 4.0f * scale);

        const float textX = coverMin.x + coverW + 12.0f * scale;
        const float textW = boxMax.x - pad - textX;
        const float totalTextH = smallSize + 4 * scale + largeSize + 4 * scale + smallSize + 6 * scale + 3 * scale;
        float y = boxMin.y + (boxH - totalTextH) * 0.5f;
        drawList->AddText(regular, smallSize, ImVec2(textX, y), withAlpha(IM_COL32(0x7C, 0x86, 0xA3, 255)),
                          TR("INICIANDO"));
        y += smallSize + 4 * scale;
        ImGui::PushFont(bold, largeSize / fontRatio);
        const std::string title = Ellipsize(game.title, textW);
        ImGui::PopFont();
        drawList->AddText(bold, largeSize, ImVec2(textX, y), withAlpha(kColText), title.c_str());
        y += largeSize + 4 * scale;
        ImGui::PushFont(regular, smallSize / fontRatio);
        const std::string infoLine = Ellipsize(info, textW);
        ImGui::PopFont();
        drawList->AddText(regular, smallSize, ImVec2(textX, y), withAlpha(kColTextMuted), infoLine.c_str());
        y += smallSize + 6 * scale;
        const float barH = 3.0f * scale;
        const float left = std::min(1.0f, elapsed / (duration - fadeOut)); // fills up, like a loading bar
        drawList->AddRectFilled(ImVec2(textX, y), ImVec2(textX + textW, y + barH),
                                withAlpha(IM_COL32(0x2A, 0x33, 0x52, 255)), barH * 0.5f);
        drawList->AddRectFilled(ImVec2(textX, y), ImVec2(textX + textW * left, y + barH), withAlpha(kColAccentBright),
                                barH * 0.5f);
    } else {
        // ---- Center box: dark screen, big cover, name, region, format and profile, "Carregando..." ----
        const ImVec2 areaMin = viewport->WorkPos;
        const ImVec2 areaMax(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y);
        drawList->AddRectFilled(areaMin, areaMax, withAlpha(IM_COL32(0x06, 0x08, 0x0F, 255)));

        // Bigger than the mockup's first version, as asked
        const float pad = 28.0f * scale;
        const float gap = 14.0f * scale;
        const float coverW = 184.0f * scale;
        const float coverH = 230.0f * scale;
        const float boxW = 420.0f * scale;
        const float innerW = boxW - pad * 2;
        const float titleSize = largeSize * 1.5f;
        const float infoSize = mediumSize;
        const float boxH = pad + coverH + gap + titleSize + gap + infoSize + gap + 5 * scale + gap + infoSize + pad;
        const ImVec2 boxMin(std::floor((areaMin.x + areaMax.x - boxW) * 0.5f),
                            std::floor((areaMin.y + areaMax.y - boxH) * 0.5f));
        const ImVec2 boxMax(boxMin.x + boxW, boxMin.y + boxH);
        const float rounding = 10.0f * scale;
        drawList->AddRectFilled(boxMin, boxMax, withAlpha(IM_COL32(0x12, 0x18, 0x29, 255)), rounding);
        drawList->AddRect(boxMin, boxMax, withAlpha(IM_COL32(0x34, 0x3E, 0x62, 255)), rounding);

        const float cx = (boxMin.x + boxMax.x) * 0.5f;
        float y = boxMin.y + pad;
        drawCover(ImVec2(cx - coverW * 0.5f, y), ImVec2(cx + coverW * 0.5f, y + coverH), 6.0f * scale);
        y += coverH + gap;

        auto centeredText = [&](ImFont *font, float size, ImU32 color, const std::string &text) {
            ImGui::PushFont(font, size / fontRatio);
            const std::string fitted = Ellipsize(text, innerW);
            const float w = ImGui::CalcTextSize(fitted.c_str()).x;
            ImGui::PopFont();
            drawList->AddText(font, size, ImVec2(std::floor(cx - w * 0.5f), y), withAlpha(color), fitted.c_str());
        };
        centeredText(bold, titleSize, kColText, game.title);
        y += titleSize + gap;
        centeredText(regular, infoSize, kColTextMuted, info);
        y += infoSize + gap;

        // Bar that fills up while the box is shown
        const float barH = 5.0f * scale;
        const float progress = std::min(1.0f, elapsed / (duration - fadeOut));
        const float barX = boxMin.x + pad;
        drawList->AddRectFilled(ImVec2(barX, y), ImVec2(barX + innerW, y + barH),
                                withAlpha(IM_COL32(0x2A, 0x33, 0x52, 255)), barH * 0.5f);
        drawList->AddRectFilled(ImVec2(barX, y), ImVec2(barX + innerW * progress, y + barH),
                                withAlpha(kColAccentBright), barH * 0.5f);
        y += barH + gap;
        centeredText(regular, infoSize, IM_COL32(0x7C, 0x86, 0xA3, 255), TR("Carregando…"));
    }
}

// =====================================================================================================================
// Folder picker

void GameLibraryView::OpenAddFolderDialog() {
    FolderDialogParams params{};
    params.dialogTitle = TR("Selecione a pasta com os jogos");
    params.defaultPath = m_folders.empty() ? fs::path{} : m_folders.back();
    params.userdata = this;
    params.callback =
        util::WrapSingleSelectionCallback<&GameLibraryView::OnFolderSelected, &GameLibraryView::OnFolderCancelled,
                                          &GameLibraryView::OnFolderError>;
    m_context.EnqueueEvent(events::gui::SelectFolder(std::move(params)));
}

void GameLibraryView::OnFolderSelected(void *userdata, fs::path path, int) {
    auto *self = static_cast<GameLibraryView *>(userdata);
    std::lock_guard lock{self->m_pendingFolderMutex};
    self->m_pendingFolder = std::move(path);
}

void GameLibraryView::OnFolderCancelled(void *, int) {}

void GameLibraryView::OnFolderError(void *userdata, const char *message, int) {
    auto *self = static_cast<GameLibraryView *>(userdata);
    self->m_context.DisplayMessage(fmt::format(fmt::runtime(TR("Não foi possível abrir a seleção de pasta: {}")), message));
}

void GameLibraryView::AddFolder(const fs::path &folder) {
    const fs::path normal = folder.lexically_normal();
    if (std::find(m_folders.begin(), m_folders.end(), normal) == m_folders.end()) {
        m_folders.push_back(normal);
        SaveConfig();
    }
    Scan();
}

void GameLibraryView::RemoveFolder(size_t index) {
    if (index < m_folders.size()) {
        m_folders.erase(m_folders.begin() + index);
        SaveConfig();
        Scan();
    }
}

// =====================================================================================================================
// Filtering and launching

const char *GameLibraryView::RegionCode(Region region) {
    switch (region) {
    case Region::Japan: return "JP";
    case Region::USA: return "US";
    case Region::Europe: return "EU";
    case Region::Brazil: return "BR";
    case Region::Korea: return "KR";
    default: return "";
    }
}

const char *GameLibraryView::RegionName(Region region) {
    switch (region) {
    case Region::Japan: return "Japão";
    case Region::USA: return "América do Norte";
    case Region::Europe: return "Europa";
    case Region::Brazil: return "Brasil";
    case Region::Korea: return "Coreia";
    default: return "Desconhecida";
    }
}

bool GameLibraryView::PassesFilter(const Game &game) const {
    switch (m_filter) {
    case Filter::All: break;
    case Filter::Favorites:
        if (!IsFavorite(game)) {
            return false;
        }
        break;
    case Filter::Recent:
        if (!IsRecent(game)) {
            return false;
        }
        break;
    case Filter::Japan:
        if (game.region != Region::Japan) {
            return false;
        }
        break;
    case Filter::USA:
        if (game.region != Region::USA) {
            return false;
        }
        break;
    case Filter::Europe:
        if (game.region != Region::Europe) {
            return false;
        }
        break;
    case Filter::Other:
        if (game.region == Region::Japan || game.region == Region::USA || game.region == Region::Europe) {
            return false;
        }
        break;
    }

    if (m_search[0] != '\0') {
        const std::string needle = ToLowerASCII(m_search);
        if (ToLowerASCII(game.title).find(needle) == std::string::npos &&
            ToLowerASCII(ToUTF8(game.path.filename())).find(needle) == std::string::npos) {
            return false;
        }
    }
    return true;
}

std::vector<int> GameLibraryView::VisibleGames() const {
    std::vector<int> visible;
    for (int i = 0; i < (int)m_games.size(); ++i) {
        if (PassesFilter(m_games[i])) {
            visible.push_back(i);
        }
    }
    return visible;
}

void GameLibraryView::Launch(const Game &game) {
    m_context.EnqueueEvent(events::emu::LoadDisc(game.path));
    m_launchRequested = true;
}

// =====================================================================================================================
// Drawing

void GameLibraryView::Display() {
    m_coversLoadedThisFrame = 0;

    // Pick up a folder chosen in the dialog
    {
        std::optional<fs::path> folder;
        {
            std::lock_guard lock{m_pendingFolderMutex};
            folder.swap(m_pendingFolder);
        }
        if (folder) {
            AddFolder(*folder);
        }
    }
    // ... the regions read from the disc headers ...
    ApplyHeaderResults();
    // ... covers downloaded from the internet ...
    PollCoverJobs();
    // ... and a cover chosen in the right-click menu
    {
        std::optional<std::pair<fs::path, fs::path>> cover;
        {
            std::lock_guard lock{m_pendingCoverMutex};
            cover.swap(m_pendingCover);
        }
        if (cover) {
            SetCover(cover->first, cover->second, m_pendingCoverCategory);
        }
    }

    const float fontSize = ImGui::GetFontSize();


    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize * 1.75f, fontSize * 1.4f));
    if (ImGui::BeginChild("##library_main", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) {
        ImGui::PopStyleVar();
        if (m_folders.empty()) {
            DrawEmptyState();
        } else if (m_games.empty()) {
            // Folders without games: the header (with the Pastas button) stays, so the folder can be changed
            DrawHeader(0);
            ImGui::Spacing();
            DrawEmptyState();
        } else {
            const std::vector<int> visible = VisibleGames();
            DrawHeader((int)visible.size());
            // Space between the top bar and the covers (the hover effect makes the covers grow a little)
            ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 1.4f));
            if (visible.empty()) {
                ImGui::Spacing();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted),
                                   TR("Nenhum jogo corresponde a este filtro ou busca."));
            } else if (m_gridView) {
                DrawGrid(visible);
            } else {
                DrawList(visible);
            }
            DrawFooter((int)visible.size());
        }
    } else {
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();

    DrawRenameDialog();
    DrawCoverUpdater();
    DrawCoverPicker();

    // Result of the last menu action, at the bottom of the screen for a few seconds
    if (!m_menuMessage.empty() && ImGui::GetTime() - m_menuMessageTime < 4.0) {
        const ImVec2 vp = ImGui::GetMainViewport()->WorkPos;
        const ImVec2 vs = ImGui::GetMainViewport()->WorkSize;
        const ImVec2 size = ImGui::CalcTextSize(m_menuMessage.c_str());
        const ImVec2 pad(fontSize, fontSize * 0.6f);
        const ImVec2 pos(vp.x + (vs.x - size.x) * 0.5f - pad.x, vp.y + vs.y - size.y - pad.y * 2 - fontSize * 2);
        ImDrawList *dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(pos, ImVec2(pos.x + size.x + pad.x * 2, pos.y + size.y + pad.y * 2),
                          IM_COL32(0x12, 0x18, 0x29, 240), fontSize * 0.4f);
        dl->AddRect(pos, ImVec2(pos.x + size.x + pad.x * 2, pos.y + size.y + pad.y * 2), kColAccent, fontSize * 0.4f);
        dl->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y), IM_COL32_WHITE, m_menuMessage.c_str());
    }
}

void GameLibraryView::DrawSidebar(float width) {
    const float fontSize = ImGui::GetFontSize();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColSidebarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize * 0.75f, fontSize * 1.25f));
    if (ImGui::BeginChild("##library_sidebar", ImVec2(width, 0), ImGuiChildFlags_AlwaysUseWindowPadding)) {
        auto sectionTitle = [&](const char *text) {
            ImGui::Dummy(ImVec2(0, fontSize * 0.25f));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + fontSize * 0.6f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted), "%s", text);
            ImGui::Dummy(ImVec2(0, fontSize * 0.1f));
        };

        auto item = [&](const char *label, Filter filter, int count) {
            const bool selected = m_filter == filter;
            const float itemHeight = fontSize * 2.1f;
            if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_None, ImVec2(0, itemHeight))) {
                m_filter = filter;
            }
            // Count aligned to the right
            const std::string countStr = std::to_string(count);
            const ImVec2 max = ImGui::GetItemRectMax();
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 textSize = ImGui::CalcTextSize(countStr.c_str());
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(max.x - textSize.x - fontSize * 0.6f, min.y + (itemHeight - textSize.y) * 0.5f), kColTextMuted,
                countStr.c_str());
        };

        int favorites = 0, recent = 0, japan = 0, usa = 0, europe = 0, other = 0;
        for (const auto &game : m_games) {
            favorites += IsFavorite(game);
            recent += IsRecent(game);
            switch (game.region) {
            case Region::Japan: ++japan; break;
            case Region::USA: ++usa; break;
            case Region::Europe: ++europe; break;
            default: ++other; break;
            }
        }

        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
        sectionTitle("BIBLIOTECA");
        item(TR("   Todos os jogos"), Filter::All, (int)m_games.size());
        item("   Favoritos", Filter::Favorites, favorites);
        item("   Jogados recentemente", Filter::Recent, recent);

        sectionTitle(TR("REGIÃO"));
        item(TR("   Japão"), Filter::Japan, japan);
        item(TR("   América do Norte"), Filter::USA, usa);
        item("   Europa", Filter::Europe, europe);
        if (other > 0) {
            item("   Outras", Filter::Other, other);
        }
        ImGui::PopStyleVar();

        sectionTitle("PASTAS");
        std::optional<size_t> removeIndex;
        for (size_t i = 0; i < m_folders.size(); ++i) {
            ImGui::PushID((int)i);
            const std::string folder = ToUTF8(m_folders[i]);
            const float removeWidth = ImGui::GetFrameHeight();
            const float removeX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - removeWidth;
            const float textWidth = ImGui::GetContentRegionAvail().x - removeWidth - ImGui::GetStyle().ItemSpacing.x;
            ImGui::AlignTextToFramePadding();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + fontSize * 0.6f);
            ImGui::TextUnformatted(Ellipsize(folder, textWidth - fontSize * 0.6f).c_str());
            ImGui::SetItemTooltip("%s", folder.c_str());
            ImGui::SameLine(removeX);
            if (ImGui::Button(ICON_MS_CLOSE, ImVec2(removeWidth, 0))) {
                removeIndex = i;
            }
            ImGui::SetItemTooltip(TR("Remover esta pasta da biblioteca\n(os arquivos não são apagados)"));
            ImGui::PopID();
        }
        if (removeIndex) {
            RemoveFolder(*removeIndex);
        }

        ImGui::Spacing();
        if (ImGui::Button(fmt::format("{} {}", ICON_MS_CREATE_NEW_FOLDER, TR("Adicionar pasta")).c_str(),
                          ImVec2(-FLT_MIN, 0))) {
            OpenAddFolderDialog();
        }

        ImGui::Spacing();
        ImGui::Spacing();
        if (ImGui::Checkbox(TR("Abrir ao iniciar"), &m_showOnStartup)) {
            SaveConfig();
        }
        ImGui::SetItemTooltip(TR("Mostra a biblioteca quando o Visionmir abre sem um jogo carregado."));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void GameLibraryView::DrawHeader(int visibleCount) {
    (void)visibleCount;
    // Visionmir: the whole top bar is drawn bigger than the rest of the interface
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(ImGui::GetStyle().FramePadding.x * 1.4f, ImGui::GetStyle().FramePadding.y * 1.6f));
    const float fontSize = ImGui::GetFontSize();
    const float headerStartX = ImGui::GetCursorPosX();
    const float headerWidth = ImGui::GetContentRegionAvail().x;
    const float buttonWidth = ImGui::GetFrameHeight() * 1.3f;
    const float searchWidth = fontSize * 14.0f;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;

    // Visionmir: the regions are no longer filters (the left column was removed)
    if (m_filter != Filter::All && m_filter != Filter::Favorites && m_filter != Filter::Recent) {
        m_filter = Filter::All;
    }

    // ---- Left: profile in use, then the Todos / Favoritos / Recentes tabs ----
    const std::string &profileName = m_context.profile.GetUserProfile();
    const char *profileLabel = profileName.empty() ? TR("Padrão") : profileName.c_str();
    const float avatarSize = ImGui::GetFrameHeight();
    const float profileWidth = avatarSize + ImGui::CalcTextSize(profileLabel).x + fontSize * 2.2f;
    // Profile chip; click to switch profiles
    {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        ImGui::PushID("##perfil_chip");
        const bool clicked = ImGui::InvisibleButton("##chip", ImVec2(profileWidth, avatarSize));
        const bool hovered = ImGui::IsItemHovered();
        ImGui::SetItemTooltip("%s", TR("Perfil em uso (clique para trocar)"));
        ImDrawList *dl = ImGui::GetWindowDrawList();
        // Saturn Branco: pink chip (the Reset button's color); Saturn Cinza: blue chip (the mode's blue); both with
        // white text. The other modes keep the dark chip.
        const int mode = ui::theme::CurrentMode();
        const bool pinkChip = mode == ui::theme::SaturnWhite;
        const bool blueChip = mode == ui::theme::SaturnGray;
        const bool coloredChip = pinkChip || blueChip;
        ImU32 chipFill = hovered ? IM_COL32(0x1D, 0x27, 0x42, 255) : IM_COL32(0x12, 0x18, 0x29, 255);
        ImU32 chipBorder = kColAccent;
        if (pinkChip) {
            chipFill = hovered ? IM_COL32(0xE0, 0x4E, 0x82, 255) : IM_COL32(0xD6, 0x33, 0x6C, 255);
            chipBorder = IM_COL32(0xB8, 0x24, 0x58, 255);
        } else if (blueChip) {
            chipFill = hovered ? IM_COL32(0x4A, 0x93, 0xF0, 255) : IM_COL32(0x2F, 0x7D, 0xE1, 255);
            chipBorder = IM_COL32(0x1F, 0x5F, 0xB8, 255);
        }
        dl->AddRectFilled(start, ImVec2(start.x + profileWidth, start.y + avatarSize), chipFill, avatarSize * 0.5f);
        dl->AddRect(start, ImVec2(start.x + profileWidth, start.y + avatarSize), chipBorder, avatarSize * 0.5f);
        ImGui::SetCursorScreenPos(start);
        m_avatars.Draw(profileName, avatarSize);
        dl->AddText(ImVec2(start.x + avatarSize + fontSize * 0.5f, start.y + (avatarSize - fontSize) * 0.5f),
                    IM_COL32_WHITE, profileLabel);
        dl->AddText(ImVec2(start.x + profileWidth - fontSize * 1.2f, start.y + (avatarSize - fontSize) * 0.5f),
                    coloredChip ? IM_COL32_WHITE : kColTextMuted, ICON_MS_EXPAND_MORE);
        // The whole chip as the last item, so that the next item on the line goes after it (not after the photo)
        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy(ImVec2(profileWidth, avatarSize));
        if (clicked) {
            ImGui::OpenPopup("##perfis_popup");
        }
        if (ImGui::BeginPopup("##perfis_popup")) {
            auto item = [&](const std::string &name) {
                ImGui::PushID(name.empty() ? "##padrao" : name.c_str());
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float h = fontSize * 1.8f;
                if (ImGui::Selectable("##p", name == profileName, 0, ImVec2(fontSize * 12.0f, h))) {
                    user_profiles::RequestUse(m_context, name);
                }
                const ImVec2 next = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(pos);
                m_avatars.Draw(name, h);
                ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x + h + fontSize * 0.5f, pos.y + (h - fontSize) * 0.5f),
                                                    ImGui::GetColorU32(ImGuiCol_Text),
                                                    name.empty() ? TR("Padrão") : name.c_str());
                ImGui::SetCursorScreenPos(next);
                ImGui::Dummy(ImVec2(0, 0));
                ImGui::PopID();
            };
            item("");
            for (const auto &name : user_profiles::List(m_context)) {
                item(name);
            }
            ImGui::Separator();
            if (ImGui::Selectable(fmt::format("{}  {}", ICON_MS_SETTINGS, TR("Gerenciar perfis...")).c_str())) {
                m_context.EnqueueEvent(events::gui::OpenSettings(ui::SettingsTab::Profiles));
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }

    // Separator between the profile and the tabs
    ImGui::SameLine(0.0f, fontSize * 0.6f);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + avatarSize * 0.15f), ImVec2(p.x, p.y + avatarSize * 0.85f),
                                            kColCardBorder);
        ImGui::Dummy(ImVec2(1.0f, avatarSize));
    }

    int favorites = 0, recent = 0;
    for (const auto &game : m_games) {
        favorites += IsFavorite(game);
        recent += IsRecent(game);
    }
    auto tab = [&](const char *label, Filter filter, int count) {
        ImGui::SameLine(0.0f, fontSize * 0.5f);
        const bool active = m_filter == filter;
        const std::string text = fmt::format("{}  {}###tab{}", TR(label), count, static_cast<int>(filter));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, avatarSize * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fontSize * 0.8f, ImGui::GetStyle().FramePadding.y));
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kColAccent));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kColAccentBright));
        }
        if (ImGui::Button(text.c_str())) {
            m_filter = filter;
        }
        if (active) {
            ImGui::PopStyleColor(2);
        }
        ImGui::PopStyleVar(2);
    };
    tab("Todos", Filter::All, (int)m_games.size());
    tab("Favoritos", Filter::Favorites, favorites);
    tab("Recentes", Filter::Recent, recent);

    // ---- Right: search, Pastas, cover format, grid, list, refresh ----
    const std::string foldersText = fmt::format("{} {}", ICON_MS_FOLDER, TR("Pastas"));
    const char *foldersLabel = foldersText.c_str();
    const float foldersWidth = ImGui::CalcTextSize(foldersLabel).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    // Where the left part (profile and tabs) ends, in window coordinates
    const float leftEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX();

    // Visionmir: "Tela cheia" button in the middle of the bar
    const std::string fullScreenText =
        m_libraryFullScreen ? fmt::format("{} {}###lib_fullscreen", ICON_MS_FULLSCREEN_EXIT, TR("Sair da tela cheia"))
                            : fmt::format("{} {}###lib_fullscreen", ICON_MS_FULLSCREEN, TR("Tela cheia"));
    const float fullScreenW = ImGui::CalcTextSize(fullScreenText.c_str(), nullptr, true).x + fontSize * 1.6f;
    const float gap = fontSize * 1.5f;

    // The search box shrinks a little when the window is narrow
    const float fixedRight = foldersWidth + buttonWidth * 4 + spacing * 5;
    const float minSearchW = fontSize * 9.0f;
    float searchW = searchWidth;
    const float roomOnLine = headerStartX + headerWidth - leftEnd - gap * 2.0f - fullScreenW;
    if (roomOnLine < fixedRight + searchW) {
        searchW = std::max(fontSize * 7.0f, roomOnLine - fixedRight);
    }
    const float rightWidth = searchW + fixedRight;
    // Visionmir: the narrowest window where everything fits on one line (used as the window's minimum size)
    m_minWindowWidth = leftEnd + gap * 2.0f + fullScreenW + minSearchW + fixedRight + headerStartX + fontSize;

    auto fullScreenButton = [&] {
        const bool active = m_libraryFullScreen;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, avatarSize * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fontSize * 0.8f, ImGui::GetStyle().FramePadding.y));
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kColAccent));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kColAccentBright));
        }
        if (ImGui::Button(fullScreenText.c_str(), ImVec2(fullScreenW, 0.0f))) {
            m_fullScreenToggleRequested = true;
        }
        if (active) {
            ImGui::PopStyleColor(2);
        }
        ImGui::PopStyleVar(2);
        ImGui::SetItemTooltip("%s", TR("Tela cheia só da biblioteca (F11 liga e desliga, Esc sai).\n"
                                       "Os jogos seguem a opção deles."));
    };

    // Visionmir: F11 turns the library's full screen on and off, Esc leaves it (not while typing in the search box)
    if (!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || !ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow))) {
        if (ImGui::IsKeyPressed(ImGuiKey_F11, false) ||
            (m_libraryFullScreen && ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
            m_fullScreenToggleRequested = true;
        }
    }

    if (leftEnd + gap * 2.0f + fullScreenW + rightWidth <= headerStartX + headerWidth) {
        // Everything fits on one line: the button in the middle of the free space, the right part at the right edge
        const float rightStart = headerStartX + headerWidth - rightWidth;
        const float midX = std::max(leftEnd + gap, (leftEnd + rightStart - fullScreenW) * 0.5f);
        ImGui::SameLine(midX);
        fullScreenButton();
        ImGui::SameLine(rightStart);
    } else {
        ImGui::SameLine(0.0f, gap);
        fullScreenButton();
        // Narrow window: the right part goes to a second line, aligned to the right (or to the left if even that
        // doesn't fit)
        ImGui::SetCursorPosX(std::max(headerStartX, headerStartX + headerWidth - rightWidth));
    }

    ImGui::SetNextItemWidth(searchW);
    ImGui::InputTextWithHint("##search", fmt::format("{} {}", ICON_MS_SEARCH, TR("Buscar na biblioteca")).c_str(), m_search, sizeof(m_search));

    // Game folders, "Adicionar pasta" and "Abrir ao iniciar" (they were in the left column)
    ImGui::SameLine();
    if (ImGui::Button(foldersLabel)) {
        ImGui::OpenPopup("##pastas_popup");
    }
    ImGui::SetItemTooltip("%s", TR("Pastas de jogos da biblioteca"));
    if (ImGui::BeginPopup("##pastas_popup")) {
        ImGui::TextDisabled("%s", TR("PASTAS DE JOGOS"));
        std::optional<size_t> removeIndex;
        const float listWidth = fontSize * 20.0f;
        for (size_t i = 0; i < m_folders.size(); ++i) {
            ImGui::PushID((int)i);
            const std::string folder = ToUTF8(m_folders[i]);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Ellipsize(folder, listWidth).c_str());
            ImGui::SetItemTooltip("%s", folder.c_str());
            ImGui::SameLine(listWidth + fontSize);
            if (ImGui::Button(ICON_MS_CLOSE)) {
                removeIndex = i;
            }
            ImGui::SetItemTooltip("%s", TR("Remover esta pasta da biblioteca\n(os arquivos não são apagados)"));
            ImGui::PopID();
        }
        if (removeIndex) {
            RemoveFolder(*removeIndex);
        }
        ImGui::Spacing();
        if (ImGui::Button(fmt::format("{} {}", ICON_MS_CREATE_NEW_FOLDER, TR("Adicionar pasta")).c_str(), ImVec2(-FLT_MIN, 0))) {
            OpenAddFolderDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::Spacing();
        if (ImGui::Checkbox(TR("Abrir ao iniciar"), &m_showOnStartup)) {
            SaveConfig();
        }
        ImGui::SetItemTooltip("%s", TR("Mostra a biblioteca quando o Visionmir abre sem um jogo carregado."));
        ImGui::EndPopup();
    }

    auto toggleButton = [&](const char *icon, bool active, const char *tooltip) {
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kColAccent));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kColAccentBright));
        }
        ImGui::SameLine();
        const bool clicked = ImGui::Button(icon, ImVec2(buttonWidth, 0));
        if (active) {
            ImGui::PopStyleColor(2);
        }
        ImGui::SetItemTooltip("%s", tooltip);
        return clicked;
    };

    // Visionmir: shape of the covers in the grid
    {
        static constexpr const char *kFormatNames[] = {"Intermediário (4:5)", "Automático", "Japão (1:1)",
                                                       "EUA / Europa (5:8)"};
        if (toggleButton(ICON_MS_ASPECT_RATIO, false, TR("Formato das capas"))) {
            ImGui::OpenPopup("##formato_capas");
        }
        if (ImGui::BeginPopup("##formato_capas")) {
            ImGui::TextDisabled("%s", TR("Formato das capas"));
            ImGui::Separator();
            for (int n = 0; n < 4; ++n) {
                if (ImGui::Selectable(TR(kFormatNames[n]), static_cast<int>(m_coverFormat) == n)) {
                    m_coverFormat = static_cast<CoverFormat>(n);
                    SaveConfig();
                    RefreshAllCovers(); // each format looks first in its own category folder
                }
            }
            ImGui::EndPopup();
        }
    }
    if (toggleButton(ICON_MS_GRID_VIEW, m_gridView, TR("Exibir em grade")) && !m_gridView) {
        m_gridView = true;
        SaveConfig();
    }
    if (toggleButton(ICON_MS_LIST, !m_gridView, TR("Exibir em lista")) && m_gridView) {
        m_gridView = false;
        SaveConfig();
    }
    if (toggleButton(ICON_MS_REFRESH, false, TR("Procurar jogos novamente nas pastas"))) {
        Scan();
    }
    ImGui::PopStyleVar();
    ImGui::PopFont();
}

void GameLibraryView::DrawEmptyState() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 avail = ImGui::GetContentRegionAvail();

    const bool noFolders = m_folders.empty();
    const char *title = noFolders ? TR("Sua biblioteca está vazia") : TR("Nenhum jogo encontrado");
    const char *line1 = noFolders ? TR("Adicione a pasta onde ficam os seus jogos de Sega Saturn.")
                                  : TR("As pastas da biblioteca não têm imagens de disco reconhecidas.");
    const char *line2 = "Formatos aceitos: CUE, CHD, ISO, CCD e MDS.";
    const char *line3 = TR("Para mostrar a capa, coloque uma imagem PNG ou JPG com o mesmo nome do jogo.");

    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail.y * 0.28f);

    auto centered = [&](const char *text, ImU32 color) {
        const float width = ImGui::CalcTextSize(text).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - width) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
    };

    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.xlarge);
    centered(title, kColText);
    ImGui::PopFont();
    ImGui::Spacing();
    centered(line1, kColTextMuted);
    centered(line2, kColTextMuted);
    centered(line3, kColTextMuted);
    ImGui::Dummy(ImVec2(0, fontSize));

    const std::string buttonLabelStr = fmt::format("{} {}", ICON_MS_CREATE_NEW_FOLDER, TR("Adicionar pasta de jogos"));
    const char *buttonLabel = buttonLabelStr.c_str();
    const ImVec2 buttonSize(ImGui::CalcTextSize(buttonLabel).x + fontSize * 2.5f, fontSize * 2.6f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - buttonSize.x) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kColAccent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(kColAccentBright));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(kColWhite));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, fontSize * 0.5f);
    if (ImGui::Button(buttonLabel, buttonSize)) {
        OpenAddFolderDialog();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    if (!noFolders) {
        ImGui::Dummy(ImVec2(0, fontSize * 0.5f));
        const char *refreshLabel = ICON_MS_REFRESH " Procurar novamente";
        const float refreshWidth = ImGui::CalcTextSize(refreshLabel).x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - refreshWidth) * 0.5f));
        if (ImGui::Button(refreshLabel)) {
            Scan();
        }
    }
}


void GameLibraryView::DrawGameContextMenu(const Game &game) {
    if (!ImGui::BeginPopupContextItem("##game_menu")) {
        return;
    }
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    auto &profile = m_context.profile;
    auto openFolder = [](const fs::path &folder) {
        std::error_code ec;
        fs::create_directories(folder, ec);
#ifdef _WIN32
        if (OpenFolderInExplorer(folder)) {
            return;
        }
#endif
        SDL_OpenURL(("file:///" + ToUTF8(folder)).c_str());
    };
    auto label = [](const char *icon, const char *text) { return fmt::format("{}  {}", icon, TR(text)); };

    ImGui::TextDisabled("%s", game.title.c_str());
    ImGui::Separator();

    bool favorite = IsFavorite(game);
    if (ImGui::Checkbox(TR("Favoritar"), &favorite)) {
        ToggleFavorite(game);
    }
    ImGui::Separator();

    if (ImGui::MenuItem(label(ICON_MS_PLAY_ARROW, TR("Iniciar jogo")).c_str())) {
        Launch(game);
    }
    if (ImGui::MenuItem(label(ICON_MS_FOLDER, TR("Abrir pasta local do jogo")).c_str())) {
        openFolder(game.path.parent_path());
    }
    ImGui::Separator();

    // Saves of the profile in use
    if (ImGui::MenuItem(label(ICON_MS_SAVE, TR("Memória interna do Saturn (saves)")).c_str())) {
        openFolder(settings.system.internalBackupRAMPerGame
                       ? profile.GetPath(ProfilePath::InternalBackups) / "Games"
                       : profile.GetPath(ProfilePath::InternalBackups));
    }
    if (ImGui::MenuItem(label(ICON_MS_SD_CARD, "Cartucho de Backup RAM (saves)").c_str())) {
        openFolder(profile.GetPath(ProfilePath::CartridgeBackups));
    }
    if (ImGui::MenuItem(label(ICON_MS_HISTORY, "Save States").c_str())) {
        // The game's own folder; a game that was never opened has none yet, so the main folder opens instead
        const auto base = profile.GetPath(ProfilePath::SaveStates);
        const auto gameFolder = services::FindSaveStatesFolderByName(base, game.path);
        if (gameFolder.empty()) {
            m_context.DisplayMessage(fmt::format("{} \"{}\"", TR("Ainda não há pasta de estados salvos para"),
                                                 services::SaveStatesFolderName(game.path)));
        }
        openFolder(gameFolder.empty() ? base : gameFolder);
    }
    if (ImGui::MenuItem(label(ICON_MS_UPLOAD_FILE, "Saves exportados").c_str())) {
        openFolder(profile.GetPath(ProfilePath::ExportedBackups));
    }
    ImGui::Separator();

    if (ImGui::MenuItem(label(ICON_MS_PHOTO_CAMERA, TR("Abrir pasta de screenshots")).c_str())) {
        // The game's own folder if it already has screenshots, otherwise the main folder
        const auto base = profile.GetPath(ProfilePath::Screenshots);
        const auto gameFolder = services::FindSaveStatesFolderByName(base, game.path);
        openFolder(gameFolder.empty() ? base : gameFolder);
    }
    if (ImGui::MenuItem(label(ICON_MS_PHOTO_LIBRARY, TR("Abrir pasta de capas de jogos")).c_str())) {
        openFolder(profile.GetPath(ProfilePath::Covers));
    }
    ImGui::Separator();

    // Cover categories: Todas as categorias (Covers/Auto), EUA / Europa (Covers/USA-EUR), Japão (Covers/JPN)
    static constexpr const char *kCategoryNames[] = {"Todas as categorias", "EUA / Europa", "Japão"};
    // Shape of each category, shown on the right
    static constexpr const char *kCategoryRatios[] = {"qualquer", "5:8", "1:1"};
    if (ImGui::BeginMenu(label(ICON_MS_IMAGE, TR("Escolher capa")).c_str())) {
        for (int c = 0; c < 3; ++c) {
            if (ImGui::MenuItem(TR(kCategoryNames[c]), TR(kCategoryRatios[c]))) {
                m_coverTarget = game.path;
                m_coverTargetCategory = static_cast<CoverCategory>(c);
                m_context.EnqueueEvent(events::gui::OpenFile({
                    .dialogTitle = TR("Escolher capa do jogo"),
                    .defaultPath = {},
                    .filters = {{TR("Imagens (*.png, *.jpg)"), "png;jpg;jpeg"}},
                    .userdata = this,
                    .callback = util::WrapSingleSelectionCallback<&GameLibraryView::OnCoverSelected,
                                                                  &util::NoopCancelFileDialogCallback,
                                                                  &GameLibraryView::OnCoverError>,
                }));
            }
            ImGui::SetItemTooltip("%s", ToUTF8(fs::path{"Covers"} / CoverCategoryDir(static_cast<CoverCategory>(c)).filename()).c_str());
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem(label(ICON_MS_TRAVEL_EXPLORE, TR("Baixar capa online...")).c_str())) {
        OpenCoverPicker(game);
    }
    {
        bool any = false;
        for (int c = 0; c < 3; ++c) {
            any |= !CoverInCategory(game.path, static_cast<CoverCategory>(c)).empty();
        }
        if (ImGui::BeginMenu(label(ICON_MS_HIDE_IMAGE, TR("Remover capa")).c_str(), any)) {
            for (int c = 0; c < 3; ++c) {
                if (CoverInCategory(game.path, static_cast<CoverCategory>(c)).empty()) {
                    continue;
                }
                if (ImGui::MenuItem(TR(kCategoryNames[c]), TR(kCategoryRatios[c]))) {
                    RemoveCover(game.path, static_cast<CoverCategory>(c));
                }
            }
            ImGui::EndMenu();
        }
    }
    ImGui::Separator();

    if (ImGui::MenuItem(label(ICON_MS_CODE, "Cheats...").c_str())) {
        m_context.EnqueueEvent(events::gui::OpenCheats(game.path));
    }
    ImGui::Separator();

    if (ImGui::MenuItem(label(ICON_MS_EDIT, TR("Renomear jogo...")).c_str())) {
        m_renameTarget = game.path;
        std::snprintf(m_renameBuffer, sizeof(m_renameBuffer), "%s", game.title.c_str());
        m_openRename = true;
    }
#ifdef _WIN32
    if (ImGui::MenuItem(label(ICON_MS_LINK, TR("Criar atalho do jogo")).c_str())) {
        std::string error;
        // Visionmir: with a cover, the shortcut gets an icon made from it (cut to a square, Visionmir seal)
        fs::path iconPath{};
        if (!game.coverPath.empty()) {
            const fs::path ico = m_context.profile.GetPath(ProfilePath::Covers) / "Icons" /
                                 (services::SaveStatesFolderName(game.path) + ".ico");
            std::string iconError;
            if (MakeGameIcon(game.coverPath, ico, iconError)) {
                iconPath = ico;
            }
        }
        if (CreateGameShortcut(game.path, game.title, error, iconPath)) {
            m_menuMessage = fmt::format(fmt::runtime(TR("Atalho \"{}\" criado na Área de Trabalho.")), game.title);
        } else {
            m_menuMessage = fmt::format(fmt::runtime(TR("Não foi possível criar o atalho: {}")), error);
        }
        m_menuMessageTime = ImGui::GetTime();
    }
#else
    ImGui::MenuItem(label(ICON_MS_LINK, TR("Criar atalho do jogo")).c_str(), nullptr, false, false);
#endif
    ImGui::Separator();

    {
        // Visionmir: a mark when the game has its own settings
        const auto configFile = game_files::Find(m_context.profile.GetPath(ProfilePath::BackupMemory) / "Config",
                                                 game.path);
        std::error_code ec{};
        const bool hasConfig = std::filesystem::is_regular_file(configFile, ec);
        if (ImGui::MenuItem(label(ICON_MS_SETTINGS, TR("Configurar jogo...")).c_str(),
                            hasConfig ? TR("personalizado") : nullptr)) {
            m_context.EnqueueEvent(events::gui::OpenGameConfig(game.path));
        }
    }

    ImGui::EndPopup();
}

void GameLibraryView::OnCoverSelected(void *userdata, std::filesystem::path path, int) {
    auto *self = static_cast<GameLibraryView *>(userdata);
    std::lock_guard lock{self->m_pendingCoverMutex};
    self->m_pendingCover.emplace(self->m_coverTarget, path);
    self->m_pendingCoverCategory = self->m_coverTargetCategory;
}

void GameLibraryView::OnCoverError(void *, const char *, int) {}

fs::path GameLibraryView::CoverCategoryDir(CoverCategory category) const {
    const fs::path covers = m_context.profile.GetPath(ProfilePath::Covers);
    switch (category) {
    case CoverCategory::USA: return covers / "USA-EUR";
    case CoverCategory::Japan: return covers / "JPN";
    default: return covers / "Auto";
    }
}

std::vector<fs::path> GameLibraryView::CoverSearchDirs(Region region) const {
    using enum CoverCategory;
    switch (m_coverFormat) {
    case CoverFormat::USA: return {CoverCategoryDir(USA), CoverCategoryDir(Auto), CoverCategoryDir(Japan)};
    case CoverFormat::Japan: return {CoverCategoryDir(Japan), CoverCategoryDir(Auto), CoverCategoryDir(USA)};
    default:
        // Intermediário and Automático: first the cover of the game's own region, then whatever the other folders have
        switch (region) {
        case Region::Japan: return {CoverCategoryDir(Japan), CoverCategoryDir(Auto), CoverCategoryDir(USA)};
        case Region::USA:
        case Region::Europe:
        case Region::Brazil: return {CoverCategoryDir(USA), CoverCategoryDir(Auto), CoverCategoryDir(Japan)};
        default: return {CoverCategoryDir(Auto), CoverCategoryDir(USA), CoverCategoryDir(Japan)};
        }
    }
}

fs::path GameLibraryView::CoverInCategory(const fs::path &gamePath, CoverCategory category) const {
    std::error_code ec;
    const fs::path dir = CoverCategoryDir(category);
    for (const auto ext : kCoverExtensions) {
        const fs::path path = dir / fs::path{gamePath.stem()}.concat(ext);
        if (fs::is_regular_file(path, ec)) {
            return path;
        }
    }
    return {};
}

void GameLibraryView::PrepareCoverFolders() {
    // The three category folders, and the covers loose in Covers/ (from before the categories) moved to Covers/Auto
    std::error_code ec;
    const fs::path covers = m_context.profile.GetPath(ProfilePath::Covers);
    for (int c = 0; c < 3; ++c) {
        fs::create_directories(CoverCategoryDir(static_cast<CoverCategory>(c)), ec);
    }
    const fs::path autoDir = CoverCategoryDir(CoverCategory::Auto);
    for (const auto &entry : fs::directory_iterator(covers, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        std::string ext = ToUTF8(entry.path().extension());
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (ext != ".png" && ext != ".jpg" && ext != ".jpeg") {
            continue;
        }
        const fs::path target = autoDir / entry.path().filename();
        std::error_code moveError;
        if (!fs::exists(target, moveError)) {
            fs::rename(entry.path(), target, moveError);
        }
    }
}

void GameLibraryView::ForgetCover(const fs::path &path) {
    auto it = m_covers.find(ToUTF8(path));
    if (it == m_covers.end()) {
        return;
    }
    if (it->second.texture != gfx::kInvalidGUITextureHandle) {
        if (auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>()) {
            graphics->DestroyTexture(it->second.texture);
        }
    }
    m_covers.erase(it);
}

void GameLibraryView::RefreshAllCovers() {
    // The images already loaded stay in the cache; only which file each game uses changes
    std::unordered_map<std::string, int> gamesPerFolder;
    for (const auto &game : m_games) {
        ++gamesPerFolder[game.folder];
    }
    for (auto &game : m_games) {
        game.coverPath = ResolveCover(game.path, gamesPerFolder[game.folder] == 1, game.region);
    }
}

void GameLibraryView::SetCover(const fs::path &gamePath, const fs::path &image, CoverCategory category) {
    std::string ext = ToUTF8(image.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (ext != ".png" && ext != ".jpg" && ext != ".jpeg") {
        m_menuMessage = TR("A capa precisa ser PNG ou JPG.");
        m_menuMessageTime = ImGui::GetTime();
        return;
    }
    const fs::path dir = CoverCategoryDir(category);
    std::error_code ec;
    fs::create_directories(dir, ec);
    RemoveCover(gamePath, category); // the old copy in this category, whatever its extension
    const fs::path target = dir / fs::path{gamePath.stem()}.concat(ext);
    fs::copy_file(image, target, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        m_menuMessage = fmt::format(fmt::runtime(TR("Não foi possível copiar a capa: {}")), ec.message());
        m_menuMessageTime = ImGui::GetTime();
    }
    ForgetCover(target);
    RefreshCover(gamePath);
}

void GameLibraryView::RemoveCover(const fs::path &gamePath, CoverCategory category) {
    const fs::path dir = CoverCategoryDir(category);
    std::error_code ec;
    for (const auto ext : kCoverExtensions) {
        const fs::path path = dir / fs::path{gamePath.stem()}.concat(ext);
        ForgetCover(path);
        fs::remove(path, ec);
    }
    RefreshCover(gamePath);
}

void GameLibraryView::RefreshCover(const fs::path &gamePath) {
    std::unordered_map<std::string, int> gamesPerFolder;
    for (const auto &game : m_games) {
        ++gamesPerFolder[game.folder];
    }
    for (auto &game : m_games) {
        if (game.path == gamePath) {
            game.coverPath = ResolveCover(game.path, gamesPerFolder[game.folder] == 1, game.region);
        }
    }
}

void GameLibraryView::DrawRenameDialog() {
    const float fontSize = ImGui::GetFontSize();
    if (m_openRename) {
        ImGui::OpenPopup("##renomear_jogo");
        m_openRename = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("##renomear_jogo", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
    ImGui::TextUnformatted(TR("Renomear jogo"));
    ImGui::PopFont();
    ImGui::TextDisabled("%s", TR("Muda só o nome mostrado na biblioteca; o arquivo continua igual."));
    ImGui::Spacing();
    ImGui::SetNextItemWidth(fontSize * 22.0f);
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool enter =
        ImGui::InputText("##nome_jogo", m_renameBuffer, sizeof(m_renameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TextDisabled("%s", ToUTF8(m_renameTarget.filename()).c_str());
    ImGui::Spacing();

    const std::string key = ToUTF8(m_renameTarget);
    auto apply = [&](const std::string &name) {
        if (name.empty()) {
            m_customNames.erase(key);
        } else {
            m_customNames[key] = name;
        }
        SaveConfig();
        const Game original = MakeGame(m_renameTarget);
        for (auto &game : m_games) {
            if (game.path == m_renameTarget) {
                game.title = name.empty() ? original.title : name;
            }
        }
        ImGui::CloseCurrentPopup();
    };

    std::string typed{m_renameBuffer};
    while (!typed.empty() && typed.back() == ' ') {
        typed.pop_back();
    }
    while (!typed.empty() && typed.front() == ' ') {
        typed.erase(typed.begin());
    }

    if (ImGui::Button(TR("Nome original"))) {
        apply({});
    }
    ImGui::SetItemTooltip("%s", TR("Volta a usar o nome tirado do arquivo."));
    ImGui::SameLine();
    const float bw = fontSize * 6.5f;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button(TR("Cancelar"), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(typed.empty());
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(kColAccent));
    if (ImGui::Button(TR("Renomear"), ImVec2(bw, 0)) || (enter && !typed.empty())) {
        apply(typed);
    }
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

void GameLibraryView::HandleGamepad(const std::vector<int> &visible, int columns) {
    m_gamepadLaunch = false;

    // The gamepad buttons player 1 configured in the Controles window: D-pad, A and Start. Only gamepad inputs count
    // here; the keyboard already works through the interface.
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    auto &inputContext = m_context.inputContext;
    // Player 1's controller: the 3D Control Pad has its own binds
    const bool analogPad = settings.input.ports[0].type == ymir::peripheral::PeripheralType::AnalogPad;
    auto &padBinds = settings.input.ports[0].controlPad.binds;
    auto &analogBinds = settings.input.ports[0].analogPad.binds;
    struct {
        input::InputBind &left, &right, &up, &down, &a, &start, &dpad;
    } binds = analogPad ? decltype(binds){analogBinds.left, analogBinds.right, analogBinds.up, analogBinds.down,
                                           analogBinds.a, analogBinds.start, analogBinds.dpad}
                        : decltype(binds){padBinds.left, padBinds.right, padBinds.up, padBinds.down, padBinds.a,
                                           padBinds.start, padBinds.dpad};
    auto held = [&](const input::InputBind &bind) {
        for (const input::InputElement &element : bind.elements) {
            if (element.type == input::InputElement::Type::GamepadButton &&
                inputContext.IsPressed(element.gamepadButton.id, element.gamepadButton.button)) {
                return true;
            }
        }
        return false;
    };
    // The analog D-pad bind (D-pad and stick of a controller)
    float dpadX = 0.0f;
    float dpadY = 0.0f;
    for (const input::InputElement &element : binds.dpad.elements) {
        if (element.type == input::InputElement::Type::GamepadAxis2D) {
            auto [x, y] = inputContext.GetAxis2D(element.gamepadAxis2D.id, element.gamepadAxis2D.axis);
            if (std::abs(x) > std::abs(dpadX)) {
                dpadX = x;
            }
            if (std::abs(y) > std::abs(dpadY)) {
                dpadY = y;
            }
        }
    }
    const bool left = held(binds.left) || dpadX < -0.5f;
    const bool right = held(binds.right) || dpadX > 0.5f;
    const bool up = held(binds.up) || dpadY < -0.5f;
    const bool down = held(binds.down) || dpadY > 0.5f;
    const bool confirm = held(binds.a) || held(binds.start);

    // Edge detection with key repeat while a direction is held
    const double now = ImGui::GetTime();
    const int dir = left ? 1 : right ? 2 : up ? 3 : down ? 4 : 0;
    bool step = false;
    if (dir != 0 && dir != m_padDir) {
        step = true;
        m_padRepeatAt = now + 0.35;
    } else if (dir != 0 && now >= m_padRepeatAt) {
        step = true;
        m_padRepeatAt = now + 0.09;
    }
    m_padDir = dir;
    const bool confirmPressed = confirm && !m_padConfirmHeld;
    m_padConfirmHeld = confirm;

    if (visible.empty() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        return;
    }
    // Only while the library is the window in use: not when a menu, the settings or another window has focus
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow)) {
        return;
    }

    int move = 0;
    if (step) {
        switch (dir) {
        case 1: move = -1; break;
        case 2: move = 1; break;
        case 3: move = -columns; break;
        case 4: move = columns; break;
        }
    }

    int pos = -1;
    for (size_t n = 0; n < visible.size(); ++n) {
        if (visible[n] == m_selected) {
            pos = static_cast<int>(n);
            break;
        }
    }
    if (move != 0) {
        pos = pos < 0 ? 0 : std::clamp(pos + move, 0, static_cast<int>(visible.size()) - 1);
        m_selected = visible[pos];
        m_scrollToSelected = true;
    }
    // A or Start launches the selected game
    if (pos >= 0 && confirmPressed) {
        m_gamepadLaunch = true;
    }
}

// Visionmir: height kept free under the grid/list for the footer
float GameLibraryView::FooterHeight() const {
    return FooterRowHeight() + ImGui::GetStyle().ItemSpacing.y * 2.0f + 1.0f;
}

// Row of the footer: as tall as the favorite icons, which are drawn at twice the font size
float GameLibraryView::FooterRowHeight() const {
    return ImGui::GetFontSize() * 2.0f + ImGui::GetStyle().FramePadding.y * 2.0f;
}

void GameLibraryView::DrawFooter(int count) {
    const float fontSize = ImGui::GetFontSize();
    ImGui::Separator();
    const float rowY = ImGui::GetCursorPosY();
    const float rowH = FooterRowHeight();
    const float smallRowY = rowY + std::floor((rowH - ImGui::GetFrameHeight()) * 0.5f); // normal items, centered

    // Left: number of games
    ImGui::SetCursorPosY(smallRowY);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted), "%d %s", count,
                       count == 1 ? TR("jogo") : TR("jogos"));

    // Visionmir: volume, a thin line with a dot (unlike the thick cover-size bar on the right). Same volume as
    // Configurações > Áudio. Click the speaker to mute; mouse wheel over the line: 5% steps.
    {
        auto &settings = m_context.serviceLocator.GetRequired<Settings>();
        const bool light = ui::theme::Current().light;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const float frameH = ImGui::GetFrameHeight();

        // Divider
        ImGui::SameLine(0.0f, fontSize * 0.9f);
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            dl->AddLine(ImVec2(p.x, p.y + frameH * 0.2f), ImVec2(p.x, p.y + frameH * 0.8f),
                        light ? IM_COL32(0xC9, 0xC7, 0xBF, 255) : IM_COL32(0x34, 0x3E, 0x62, 255));
            ImGui::Dummy(ImVec2(1.0f, frameH));
        }

        const bool muted = settings.audio.mute.Get();
        const float volume = std::clamp(settings.audio.volume.Get(), 0.0f, 1.0f);

        // Speaker: mutes/unmutes
        ImGui::SameLine(0.0f, fontSize * 0.9f);
        const char *icon = muted ? ICON_MS_VOLUME_OFF : (volume < 0.5f ? ICON_MS_VOLUME_DOWN : ICON_MS_VOLUME_UP);
        {
            const ImVec2 iconSize = ImGui::CalcTextSize(ICON_MS_VOLUME_UP);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##vol_mute", ImVec2(iconSize.x, frameH))) {
                settings.audio.mute = !muted;
                settings.MakeDirty();
            }
            const bool hovered = ImGui::IsItemHovered();
            ImU32 color = hovered ? kColAccent : kColTextMuted;
            if (muted && !hovered) {
                color = (color & 0x00FFFFFF) | 0x90000000;
            }
            dl->AddText(ImVec2(p.x, p.y + (frameH - iconSize.y) * 0.5f), color, icon);
            ImGui::SetItemTooltip("%s", muted ? TR("Ligar o som") : TR("Mudo"));
        }

        // The line
        ImGui::SameLine(0.0f, fontSize * 0.5f);
        const float lineW = fontSize * 7.0f;
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##vol_line", ImVec2(lineW, frameH));
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        float newVolume = volume;
        if (active) {
            newVolume = std::clamp((ImGui::GetIO().MousePos.x - p.x) / lineW, 0.0f, 1.0f);
        }
        if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
            newVolume = std::clamp(std::round(volume * 20.0f + (ImGui::GetIO().MouseWheel > 0.0f ? 1.0f : -1.0f)) /
                                       20.0f,
                                   0.0f, 1.0f);
        }
        if (newVolume != volume) {
            settings.audio.volume = newVolume;
            if (muted) {
                settings.audio.mute = false; // moving the volume turns the sound back on
            }
            settings.MakeDirty();
        }
        const float shown = (muted && !active) ? 0.0f : newVolume;
        const float thick = std::max(2.0f, std::floor(fontSize * 0.18f));
        const float cy = std::floor(p.y + frameH * 0.5f);
        const ImU32 trackColor = light ? IM_COL32(0xC9, 0xC7, 0xBF, 255) : IM_COL32(0x34, 0x3E, 0x62, 255);
        dl->AddRectFilled(ImVec2(p.x, cy - thick * 0.5f), ImVec2(p.x + lineW, cy + thick * 0.5f), trackColor,
                          thick * 0.5f);
        dl->AddRectFilled(ImVec2(p.x, cy - thick * 0.5f), ImVec2(p.x + lineW * shown, cy + thick * 0.5f), kColAccent,
                          thick * 0.5f);
        const float knobR = fontSize * 0.33f;
        const ImVec2 knob(p.x + lineW * shown, cy);
        if (hovered || active) {
            dl->AddCircleFilled(knob, knobR * 1.8f, (kColAccent & 0x00FFFFFF) | 0x2E000000);
        }
        dl->AddCircleFilled(knob, knobR, kColAccent);
        if (hovered || active) {
            ImGui::SetTooltip("%d%%", static_cast<int>(std::round(newVolume * 100.0f)));
        }

        // Percentage (or Mudo)
        ImGui::SameLine(0.0f, fontSize * 0.7f);
        ImGui::AlignTextToFramePadding();
        if (muted) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted), "%s", TR("Mudo"));
        } else {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted), "%d%%",
                               static_cast<int>(std::round(volume * 100.0f)));
        }
    }

    // Middle: favorite pages of the Configurações window (star on each page), as big icons
    {
        const auto &favorites = m_context.serviceLocator.GetRequired<Settings>().gui.favoriteSettingsTabs;
        if (!favorites.empty()) {
            const float iconSize = rowH;
            const float gap = fontSize * 2.0f; // space between the icons
            const float groupW = iconSize * favorites.size() + gap * (favorites.size() - 1);
            const float startX = ImGui::GetWindowContentRegionMin().x +
                                 std::floor((ImGui::GetContentRegionMax().x - ImGui::GetWindowContentRegionMin().x -
                                             groupW) * 0.5f);
            float x = startX;
            const char *hoveredLabel = nullptr;
            int iconIndex = 0; // position of the icon (for the colors of the Saturn Branco mode)
            ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 2.0f); // icons at twice the size
            for (int value : favorites) {
                const auto tab = static_cast<ui::SettingsTab>(value);
                for (const auto &category : ui::kSettingsCategories) {
                    if (category.tab != tab) {
                        continue;
                    }
                    // Square button drawn by hand, so the icon is always in the middle of the highlight
                    ImGui::SetCursorPos(ImVec2(x, rowY));
                    ImGui::PushID(value);
                    const bool clicked = ImGui::InvisibleButton("##fav_page", ImVec2(iconSize, iconSize));
                    ImGui::PopID();
                    {
                        const ImVec2 bmin = ImGui::GetItemRectMin();
                        const ImVec2 bmax = ImGui::GetItemRectMax();
                        ImDrawList *dl = ImGui::GetWindowDrawList();
                        // Saturn Branco mode: green, yellow and blue, like the A, B and C buttons of the white
                        // controller (by position); the other modes use the text color
                        static constexpr ImU32 kButtonColors[] = {IM_COL32(0x2D, 0x9B, 0x4E, 255),
                                                                  IM_COL32(0xF2, 0xC1, 0x2E, 255),
                                                                  IM_COL32(0x2E, 0x5B, 0xD9, 255)};
                        const bool colored = ui::theme::CurrentMode() == ui::theme::SaturnWhite;
                        const ImU32 iconColor =
                            colored ? kButtonColors[std::min(iconIndex, 2)] : ImGui::GetColorU32(ImGuiCol_Text);
                        const ImU32 tint = (iconColor & ~IM_COL32_A_MASK);
                        if (ImGui::IsItemActive()) {
                            dl->AddRectFilled(bmin, bmax,
                                              colored ? (tint | (110u << IM_COL32_A_SHIFT))
                                                      : ImGui::GetColorU32(ImGuiCol_ButtonActive),
                                              ImGui::GetStyle().FrameRounding);
                        } else if (ImGui::IsItemHovered()) {
                            dl->AddRectFilled(bmin, bmax,
                                              colored ? (tint | (60u << IM_COL32_A_SHIFT))
                                                      : ImGui::GetColorU32(ImGuiCol_ButtonHovered),
                                              ImGui::GetStyle().FrameRounding);
                        }
                        const ImVec2 textSize = ImGui::CalcTextSize(category.icon);
                        dl->AddText(ImVec2(std::floor((bmin.x + bmax.x - textSize.x) * 0.5f),
                                           std::floor((bmin.y + bmax.y - textSize.y) * 0.5f)),
                                    iconColor, category.icon);
                    }
                    if (ImGui::IsItemHovered()) {
                        hoveredLabel = category.label; // the tooltip is shown after the big font is popped
                    }
                    if (clicked) {
                        if (tab == ui::SettingsTab::Input) {
                            // Controles opens its own window, as in the Configurações side menu
                            m_context.EnqueueEvent(events::gui::OpenPeripheralBindsEditor(0, 0));
                        } else {
                            m_context.EnqueueEvent(events::gui::OpenSettings(tab));
                        }
                    }
                    x += iconSize + gap;
                    ++iconIndex;
                    break;
                }
            }
            ImGui::PopFont();
            if (hoveredLabel != nullptr) {
                // Small text, like a label
                const YmirImGuiData *imguiData = GetYmirImGuiData();
                ImGui::PushFont(imguiData->fonts.sansSerif.regular, imguiData->fontSizes.small);
                ImGui::SetTooltip("%s", TR(hoveredLabel));
                ImGui::PopFont();
            }
        }
    }

    // Size of the covers: small grid icon, slider, big grid icon (on the right)
    const float sliderW = fontSize * 10.0f;
    const float iconW = ImGui::GetFrameHeight(); // the icons are square buttons: - and +
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float totalW = iconW * 2.0f + sliderW + spacing * 2.0f;
    // Right: size of the covers
    ImGui::SetCursorPos(ImVec2(ImGui::GetContentRegionMax().x - totalW, smallRowY));
    ImGui::BeginDisabled(!m_gridView);
    // Flat icon buttons that change the size a little at a time
    auto stepButton = [&](const char *icon, const char *id, float step, const char *tooltip) {
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
        ImGui::PushID(id);
        const bool clicked = ImGui::Button(icon, ImVec2(iconW, iconW));
        ImGui::PopID();
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", TR(tooltip));
        if (clicked) {
            m_gridSize = std::clamp(m_gridSize + step, 0.0f, 1.0f);
            SaveConfig();
        }
    };
    stepButton(ICON_MS_APPS, "grid_smaller", -0.1f, TR("Capas menores"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(sliderW);
    if (ImGui::SliderFloat("##grid_size", &m_gridSize, 0.0f, 1.0f, "", ImGuiSliderFlags_AlwaysClamp)) {
        m_gridSizeDirty = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit() || (m_gridSizeDirty && !ImGui::IsItemActive())) {
        m_gridSizeDirty = false;
        SaveConfig();
    }
    ImGui::SetItemTooltip("%s", TR("Tamanho das capas (Ctrl + rodinha do mouse na grade)"));
    ImGui::SameLine();
    stepButton(ICON_MS_GRID_VIEW, "grid_bigger", 0.1f, TR("Capas maiores"));
    ImGui::EndDisabled();

    // The footer row ends below the big icons
    ImGui::SetCursorPosY(rowY + rowH);
    ImGui::Dummy(ImVec2(0, 0));
}

void GameLibraryView::DrawGrid(const std::vector<int> &visible) {
    const float fontSize = ImGui::GetFontSize();
    const float gap = fontSize * 1.15f;
    // Visionmir: card width from the footer slider (6 to 16 times the font size; 9.5 was the old fixed size)
    const float minCardWidth = fontSize * (6.0f + 10.0f * std::clamp(m_gridSize, 0.0f, 1.0f));
    const float rounding = fontSize * 0.5f;

    // Ctrl + mouse wheel over the grid changes the size of the covers instead of scrolling
    const ImGuiIO &io = ImGui::GetIO();
    const bool zoomWheel = io.KeyCtrl && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    // Saturn Branco mode: the covers sit on a light gray area with a border, inside the white window
    const bool grayArea = ui::theme::CurrentMode() == ui::theme::SaturnWhite;
    if (grayArea) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0xD4, 0xD3, 0xCC, 255));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0xC4, 0xC2, 0xBA, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, fontSize * 0.4f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize * 0.9f, fontSize * 0.9f));
    }
    const bool gridOpen = ImGui::BeginChild(
        "##library_grid", ImVec2(0, -FooterHeight()),
        grayArea ? (ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding) : ImGuiChildFlags_None,
        zoomWheel ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None);
    if (grayArea) {
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
    }
    if (!gridOpen) {
        ImGui::EndChild();
        return;
    }
    if (zoomWheel && io.MouseWheel != 0.0f && ImGui::IsWindowHovered()) {
        m_gridSize = std::clamp(m_gridSize + io.MouseWheel * 0.05f, 0.0f, 1.0f);
        SaveConfig();
    }

    // Visionmir: always leave room for the scrollbar, whether it's showing or not. ContentRegionAvail already leaves
    // it out while it shows, so it's added back first; otherwise the columns change when the scrollbar comes and goes,
    // which makes it come and go again (the grid shook at some cover sizes)
    const bool scrollbarShown = ImGui::GetCurrentWindow()->ScrollbarY;
    const float availWidth = ImGui::GetContentRegionAvail().x + (scrollbarShown ? ImGui::GetStyle().ScrollbarSize : 0.0f) -
                             ImGui::GetStyle().ScrollbarSize;
    const int columns = std::max(1, (int)((availWidth + gap) / (minCardWidth + gap)));
    const float cardWidth = std::floor((availWidth - gap * (columns - 1)) / columns);
    const float lineHeight = ImGui::GetTextLineHeight();
    const float textBlockHeight = lineHeight * 2.0f + fontSize * 0.5f;
    // Height of each row: the tallest cover in it (all the same except in the Automatic format)
    auto rowCoverHeight = [&](size_t first) {
        float height = 0.0f;
        for (size_t i = first; i < std::min(visible.size(), first + (size_t)columns); ++i) {
            height = std::max(height, std::floor(cardWidth / CoverAspect(m_games[visible[i]])));
        }
        return height;
    };
    float rowHeight = 0.0f;
    const float badgeBarHeight = fontSize * 1.4f;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    ImDrawList *drawList = ImGui::GetWindowDrawList();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
    HandleGamepad(visible, columns);

    for (size_t n = 0; n < visible.size(); ++n) {
        const int index = visible[n];
        const Game &game = m_games[index];

        if (n % columns != 0) {
            ImGui::SameLine();
        } else {
            rowHeight = rowCoverHeight(n);
        }
        const float coverHeight = std::floor(cardWidth / CoverAspect(game));
        const float cardHeight = rowHeight + textBlockHeight;

        ImGui::PushID(index);
        ImGui::InvisibleButton("##card", ImVec2(cardWidth, cardHeight));
        const bool hovered = ImGui::IsItemHovered();
        const bool visibleOnScreen = ImGui::IsItemVisible();
        const ImVec2 cardMin = ImGui::GetItemRectMin();
        // Covers sit on the bottom of the row, so the titles line up
        const ImVec2 coverMin(cardMin.x, cardMin.y + rowHeight - coverHeight);
        const ImVec2 coverMax(cardMin.x + cardWidth, cardMin.y + rowHeight);

        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            m_selected = index;
        }
        if (m_scrollToSelected && m_selected == index) {
            ImGui::SetScrollHereY(0.5f);
            m_scrollToSelected = false;
        }
        bool launch = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        if (m_gamepadLaunch && m_selected == index) {
            launch = true;
            m_gamepadLaunch = false;
        }
        if (m_selected == index && ImGui::IsWindowFocused() &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
            launch = true;
        }
        if (ImGui::BeginItemTooltip()) {
            ImGui::TextUnformatted(game.title.c_str());
            ImGui::TextDisabled("%s", ToUTF8(game.path).c_str());
            ImGui::TextDisabled("%s %s", TR("Região:"), TR(RegionName(game.region)));
            ImGui::TextDisabled("%s %s", TR("Capa:"),
                                game.coverPath.empty() ? TR("(nenhuma)") : ToUTF8(game.coverPath).c_str());
            ImGui::EndTooltip();
        }
        DrawGameContextMenu(game);

        if (visibleOnScreen) {
            // Cover, or a colored card with the title while there is none
            const Cover *cover = GetCover(game);
            if (cover != nullptr && graphics != nullptr) {
                const ImTextureID texture = graphics->GetImGuiTextureID(cover->texture);
                const float imageAspect = cover->size.x / cover->size.y;
                const float cardAspect = cardWidth / coverHeight;
                if (std::abs(imageAspect - cardAspect) < 0.02f) {
                    // The cover has the card's shape
                    drawList->AddImageRounded(texture, coverMin, coverMax, ImVec2(0, 0), ImVec2(1, 1), kColWhite,
                                              rounding);
                } else {
                    // Background: the cover filling the card, dark and blurred (a few shifted, faint copies)
                    ImVec2 uvMin(0, 0), uvMax(1, 1);
                    if (imageAspect > cardAspect) {
                        const float visibleFrac = cardAspect / imageAspect;
                        uvMin.x = (1.0f - visibleFrac) * 0.5f;
                        uvMax.x = 1.0f - uvMin.x;
                    } else {
                        const float visibleFrac = imageAspect / cardAspect;
                        uvMin.y = (1.0f - visibleFrac) * 0.5f;
                        uvMax.y = 1.0f - uvMin.y;
                    }
                    drawList->AddRectFilled(coverMin, coverMax, IM_COL32(0x0E, 0x12, 0x20, 255), rounding);
                    const float blur = fontSize * 0.45f;
                    const ImVec2 offsets[] = {{0, 0},       {blur, 0},     {-blur, 0},    {0, blur},
                                              {0, -blur},   {blur, blur},  {-blur, blur}, {blur, -blur},
                                              {-blur, -blur}};
                    drawList->PushClipRect(coverMin, coverMax, true);
                    for (const ImVec2 &o : offsets) {
                        drawList->AddImage(texture, ImVec2(coverMin.x + o.x - blur, coverMin.y + o.y - blur),
                                           ImVec2(coverMax.x + o.x + blur, coverMax.y + o.y + blur), uvMin, uvMax,
                                           IM_COL32(110, 110, 110, 40));
                    }
                    drawList->PopClipRect();
                    // The whole cover, centered
                    ImVec2 imgMin = coverMin, imgMax = coverMax;
                    if (imageAspect > cardAspect) {
                        const float h = cardWidth / imageAspect;
                        imgMin.y = coverMin.y + (coverHeight - h) * 0.5f;
                        imgMax.y = imgMin.y + h;
                    } else {
                        const float w = coverHeight * imageAspect;
                        imgMin.x = coverMin.x + (cardWidth - w) * 0.5f;
                        imgMax.x = imgMin.x + w;
                    }
                    drawList->AddImage(texture, imgMin, imgMax, ImVec2(0, 0), ImVec2(1, 1), kColWhite);
                }
            } else {
                drawList->AddRectFilled(coverMin, coverMax, game.tint, rounding);

                // Title written on the card
                ImGui::PushFont(imguiData->fonts.sansSerif.bold, imguiData->fontSizes.large);
                const float pad = fontSize * 0.75f;
                const float titleLineHeight = ImGui::GetTextLineHeight();
                std::vector<std::string> lines = WrapTitle(game.title, cardWidth - pad * 2);
                float y = coverMax.y - pad - titleLineHeight * lines.size();
                for (const auto &line : lines) {
                    drawList->AddText(ImVec2(coverMin.x + pad, y), kColWhite, line.c_str());
                    y += titleLineHeight;
                }
                ImGui::PopFont();
            }

            // Top bar with the region badge and the favorite star
            drawList->AddRectFilled(coverMin, ImVec2(coverMax.x, coverMin.y + badgeBarHeight), kColBadgeBar, rounding,
                                    ImDrawFlags_RoundCornersTop);
            const float textY = coverMin.y + (badgeBarHeight - lineHeight) * 0.5f;
            if (IsFavorite(game)) {
                drawList->AddText(ImVec2(coverMin.x + fontSize * 0.45f, textY), kColFavorite, ICON_MS_STAR);
            } else {
                drawList->AddText(ImVec2(coverMin.x + fontSize * 0.5f, textY), kColWhite, "SATURN");
            }
            if (const char *code = RegionCode(game.region); code[0] != '\0') {
                const ImVec2 codeSize = ImGui::CalcTextSize(code);
                const ImVec2 badgeMax(coverMax.x - fontSize * 0.4f, coverMin.y + badgeBarHeight - fontSize * 0.2f);
                const ImVec2 badgeMin(badgeMax.x - codeSize.x - fontSize * 0.6f, coverMin.y + fontSize * 0.2f);
                drawList->AddRectFilled(badgeMin, badgeMax, kColBadge, fontSize * 0.2f);
                drawList->AddText(ImVec2(badgeMin.x + fontSize * 0.3f, textY), kColWhite, code);
            }

            // Hover: dark shade with a "Jogar" button
            if (hovered) {
                drawList->AddRectFilled(ImVec2(coverMin.x, coverMin.y + badgeBarHeight), coverMax, kColHoverShade,
                                        rounding, ImDrawFlags_RoundCornersBottom);
                const char *playLabel = ICON_MS_PLAY_ARROW " Jogar";
                const ImVec2 labelSize = ImGui::CalcTextSize(playLabel);
                const ImVec2 pillSize(labelSize.x + fontSize * 1.6f, labelSize.y + fontSize * 0.9f);
                const ImVec2 center((coverMin.x + coverMax.x) * 0.5f, (coverMin.y + coverMax.y) * 0.5f);
                const ImVec2 pillMin(center.x - pillSize.x * 0.5f, center.y - pillSize.y * 0.5f);
                const ImVec2 pillMax(center.x + pillSize.x * 0.5f, center.y + pillSize.y * 0.5f);
                const bool pillHovered = ImGui::IsMouseHoveringRect(pillMin, pillMax);
                drawList->AddRectFilled(pillMin, pillMax, pillHovered ? kColAccentBright : kColAccent,
                                        pillSize.y * 0.5f);
                drawList->AddText(ImVec2(pillMin.x + fontSize * 0.8f, pillMin.y + fontSize * 0.45f), kColWhite,
                                  playLabel);
                if (pillHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    launch = true;
                }
            }

            // Border: accent when selected or hovered
            const bool highlighted = hovered || m_selected == index;
            drawList->AddRect(coverMin, coverMax, highlighted ? kColAccentBright : kColCardBorder, rounding, 0,
                              highlighted ? fontSize * 0.18f : 1.0f);

            // Title and details below the cover
            const float textX = cardMin.x;
            float textLineY = coverMax.y + fontSize * 0.45f;
            drawList->AddText(ImVec2(textX, textLineY), kColText, Ellipsize(game.title, cardWidth).c_str());
            textLineY += lineHeight;
            std::string meta = game.format;
            if (!game.details.empty()) {
                meta += " · " + game.details;
            }
            drawList->AddText(ImVec2(textX, textLineY), kColTextMuted, Ellipsize(meta, cardWidth).c_str());
        }

        if (launch) {
            Launch(game);
        }
        ImGui::PopID();
    }
    ImGui::PopStyleVar();

    ImGui::EndChild();
}

float GameLibraryView::CoverAspect(const Game &game) const {
    switch (m_coverFormat) {
    case CoverFormat::Japan: return 1.0f;
    case CoverFormat::USA: return 0.625f;
    case CoverFormat::Automatic:
        // The cover's own shape (once it was loaded), kept between the US and the square format
        if (!game.coverPath.empty()) {
            if (auto it = m_covers.find(ToUTF8(game.coverPath)); it != m_covers.end() && !it->second.failed &&
                                                                    it->second.size.y > 0.0f) {
                return std::clamp(it->second.size.x / it->second.size.y, 0.625f, 1.0f);
            }
        }
        return 0.8f;
    default: return 0.8f;
    }
}

void GameLibraryView::DrawList(const std::vector<int> &visible) {
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("##library_list", 5, flags, ImVec2(0, -FooterHeight()))) {
        return;
    }
    const float fontSize = ImGui::GetFontSize();
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("##fav", ImGuiTableColumnFlags_WidthFixed, fontSize * 1.5f);
    ImGui::TableSetupColumn(TR("Título"), ImGuiTableColumnFlags_WidthStretch, 3.0f);
    ImGui::TableSetupColumn(TR("Região"), ImGuiTableColumnFlags_WidthFixed, fontSize * 9.0f);
    ImGui::TableSetupColumn("Formato", ImGuiTableColumnFlags_WidthFixed, fontSize * 4.5f);
    ImGui::TableSetupColumn(TR("Pasta"), ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableHeadersRow();

    HandleGamepad(visible, 1);

    for (const int index : visible) {
        const Game &game = m_games[index];
        ImGui::PushID(index);
        ImGui::TableNextRow(ImGuiTableRowFlags_None, fontSize * 2.0f);

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (IsFavorite(game)) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColFavorite), ICON_MS_STAR);
        }

        ImGui::TableNextColumn();
        std::string label = game.title;
        if (!game.details.empty()) {
            label += " (" + game.details + ")";
        }
        const bool selected = m_selected == index;
        if (ImGui::Selectable(label.c_str(), selected,
                              ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                              ImVec2(0, fontSize * 2.0f - ImGui::GetStyle().CellPadding.y * 2))) {
            m_selected = index;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                Launch(game);
            }
        }
        if (m_scrollToSelected && selected) {
            ImGui::SetScrollHereY(0.5f);
            m_scrollToSelected = false;
        }
        DrawGameContextMenu(game);
        if (selected && m_gamepadLaunch) {
            m_gamepadLaunch = false;
            Launch(game);
        }
        if (selected && ImGui::IsWindowFocused() &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
            Launch(game);
        }

        ImGui::TableNextColumn();
        ImGui::TextUnformatted(TR(RegionName(game.region)));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(game.format.c_str());
        ImGui::TableNextColumn();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColTextMuted), "%s", game.folder.c_str());

        ImGui::PopID();
    }
    ImGui::EndTable();
}

// =====================================================================================================================
// Visionmir: online covers (see cover_db.hpp)

namespace {

    const char *CoverRegionName(int region) {
        // GameLibraryView::Region: Unknown, Japan, USA, Europe, Brazil, Korea
        switch (region) {
        case 1: return "JAPAN";
        case 2: return "USA";
        case 3: return "EUROPE";
        case 4: return "BRAZIL";
        case 5: return "KOREA";
        default: return "";
        }
    }

    bool WriteFile(const fs::path &path, const std::string &data) {
        std::error_code ec{};
        fs::create_directories(path.parent_path(), ec);
        const fs::path temp = fs::path{path}.concat(".part");
        {
            std::ofstream out{temp, std::ios::binary | std::ios::trunc};
            if (!out) {
                return false;
            }
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
            if (!out) {
                return false;
            }
        }
        fs::rename(temp, path, ec);
        if (ec) {
            fs::remove(temp, ec);
            return false;
        }
        return true;
    }

    // Pink (accent) button with white text
    bool AccentButtonLib(const char *label, const ImVec2 &size = ImVec2(0, 0)) {
        ImGui::PushStyleColor(ImGuiCol_Button, kColAccent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColAccentBright);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, kColAccent);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
        const bool clicked = ImGui::Button(label, size);
        ImGui::PopStyleColor(4);
        return clicked;
    }

} // namespace

fs::path GameLibraryView::OnlineCoverDir() const {
    return m_context.profile.GetPath(ProfilePath::Covers) / "Online";
}

std::string GameLibraryView::SerialOf(const fs::path &gamePath) const {
    auto it = m_headerSerials.find(HeaderKey(gamePath));
    if (it == m_headerSerials.end() || it->second == "-") {
        return {};
    }
    return it->second;
}

fs::path GameLibraryView::OnlineCoverFile(const fs::path &gamePath) const {
    // By disc code (the same cover for every file of the game); without a code, by the file name
    const std::string code = covers::NormSerial(SerialOf(gamePath));
    if (!code.empty()) {
        return OnlineCoverDir() / fs::path{code + ".png"};
    }
    return OnlineCoverDir() / fs::path{gamePath.stem()}.concat(".png");
}

fs::path GameLibraryView::ExistingOnlineCover(const fs::path &gamePath) const {
    std::error_code ec{};
    const std::string code = covers::NormSerial(SerialOf(gamePath));
    if (!code.empty()) {
        const fs::path byCode = OnlineCoverDir() / fs::path{code + ".png"};
        if (fs::is_regular_file(byCode, ec)) {
            return byCode;
        }
    }
    const fs::path byName = OnlineCoverDir() / fs::path{gamePath.stem()}.concat(".png");
    if (fs::is_regular_file(byName, ec)) {
        return byName;
    }
    return {};
}

fs::path GameLibraryView::ResolveCover(const fs::path &gamePath, bool onlyGameInFolder, Region region) const {
    // The covers chosen by hand (and the ones next to the game) always come first
    fs::path cover = FindCover(gamePath, onlyGameInFolder, CoverSearchDirs(region));
    if (cover.empty()) {
        cover = ExistingOnlineCover(gamePath);
    }
    return cover;
}

void GameLibraryView::PollCoverJobs() {
    std::vector<std::pair<fs::path, fs::path>> done;
    {
        std::lock_guard lock{m_coverJobsMutex};
        done.swap(m_coverJobsDone);
    }
    for (const auto &[gamePath, cover] : done) {
        ForgetCover(cover);
        RefreshCover(gamePath);
    }
}

void GameLibraryView::DrawCoverUpdater() {
    if (m_openCoverUpdater) {
        ImGui::OpenPopup("##atualizar_capas");
        m_openCoverUpdater = false;
    }
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("##atualizar_capas", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove)) {
        return;
    }
    const float width = std::min(fontSize * 38.0f, vp->WorkSize.x - fontSize * 4.0f);
    const bool running = m_coverJobsRunning;

    ImGui::PushFont(nullptr, style.FontSizeBase * 1.1f);
    ImGui::TextUnformatted(TR("Atualizar capas"));
    ImGui::PopFont();
    ImGui::Separator();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextDisabled("%s", TR("Procura cada jogo da biblioteca pelo código do disco (ex.: T-1214G) e baixa a capa "
                                 "do acervo do libretro. As capas que você escolheu à mão nunca são trocadas."));
    ImGui::PopTextWrapPos();

    ImGui::BeginDisabled(running);
    ImGui::Checkbox(TR("Baixar de novo as capas que já vieram da internet"), &m_coverRedownload);
    ImGui::EndDisabled();

    // Snapshot of the jobs
    std::vector<CoverJob> jobs;
    {
        std::lock_guard lock{m_coverJobsMutex};
        jobs = m_coverJobs;
    }
    int finished = 0, bySerial = 0, byName = 0, notFound = 0, failed = 0, skipped = 0;
    for (const auto &job : jobs) {
        switch (job.status) {
        case CoverJobStatus::BySerial: ++bySerial, ++finished; break;
        case CoverJobStatus::ByName: ++byName, ++finished; break;
        case CoverJobStatus::NotFound: ++notFound, ++finished; break;
        case CoverJobStatus::Failed: ++failed, ++finished; break;
        case CoverJobStatus::Skipped: ++finished, ++skipped; break;
        default: break;
        }
    }
    std::string currentTitle;
    for (const auto &job : jobs) {
        if (job.status == CoverJobStatus::Working) {
            currentTitle = job.title;
            break;
        }
    }
    const std::string summary =
        fmt::format(fmt::runtime(TR("{} capas novas · {} pelo nome · {} sem capa · {} com erro · {} já tinham capa")),
                    bySerial, byName, notFound, failed, m_coverAlreadyHad);

    if (!jobs.empty() || m_coverAlreadyHad > 0) {
        ImGui::Spacing();
        const float fraction = jobs.empty() ? 1.0f : static_cast<float>(finished) / static_cast<float>(jobs.size());
        constexpr ImU32 kColDone = IM_COL32(0x3F, 0xCF, 0x8E, 255);
        if (running) {
            std::string line = fmt::format(fmt::runtime(TR("Procurando... {} de {}")),
                                           std::min(finished + 1, (int)jobs.size()), jobs.size());
            if (!currentTitle.empty()) {
                line += " · " + currentTitle;
            }
            ImGui::TextUnformatted(Ellipsize(line, width).c_str());
        } else {
            // Visionmir: a clear "done" banner
            const bool stopped = skipped > 0;
            const ImU32 bg = stopped ? IM_COL32(0x4A, 0x3A, 0x12, 255) : IM_COL32(0x1F, 0x3A, 0x2E, 255);
            const ImU32 border = stopped ? IM_COL32(0x8A, 0x6A, 0x1E, 255) : IM_COL32(0x2E, 0x6B, 0x4F, 255);
            const ImU32 mark = stopped ? IM_COL32(0xFF, 0xC8, 0x4A, 255) : kColDone;
            const char *title = stopped ? TR("Busca interrompida.") : TR("Pronto! Capas atualizadas.");
            const float pad = fontSize * 0.6f;
            const float circle = fontSize * 1.7f;
            const float boxH = std::max(circle, fontSize * 2.5f) + pad * 2.0f;
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1(p0.x + width, p0.y + boxH);
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, p1, bg, fontSize * 0.3f);
            dl->AddRect(p0, p1, border, fontSize * 0.3f);
            const ImVec2 c(p0.x + pad + circle * 0.5f, p0.y + boxH * 0.5f);
            dl->AddCircleFilled(c, circle * 0.5f, mark, 32);
            const char *glyph = stopped ? "!" : ICON_MS_CHECK;
            const ImVec2 gs = ImGui::CalcTextSize(glyph);
            dl->AddText(ImVec2(c.x - gs.x * 0.5f, c.y - gs.y * 0.5f), IM_COL32(0x0B, 0x21, 0x18, 255), glyph);
            const float tx = p0.x + pad * 2.0f + circle;
            dl->AddText(ImVec2(tx, p0.y + boxH * 0.5f - fontSize * 1.15f), mark, title);
            dl->AddText(ImVec2(tx, p0.y + boxH * 0.5f + fontSize * 0.1f), IM_COL32(0xC9, 0xD1, 0xDD, 255),
                        Ellipsize(summary, width - (tx - p0.x) - pad).c_str());
            ImGui::Dummy(ImVec2(width, boxH));
        }
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, running ? kColAccent : kColDone);
        ImGui::ProgressBar(fraction, ImVec2(width, fontSize * 0.5f), "");
        ImGui::PopStyleColor();

        if (ImGui::BeginChild("##cover_jobs", ImVec2(width, fontSize * 10.0f), ImGuiChildFlags_Borders)) {
            if (jobs.empty()) {
                ImGui::TextDisabled("%s", TR("Todos os jogos já têm capa."));
            }
            for (const auto &job : jobs) {
                const char *icon = ICON_MS_SCHEDULE;
                ImU32 color = kColTextMuted;
                switch (job.status) {
                case CoverJobStatus::Working: icon = ICON_MS_DOWNLOADING, color = kColAccent; break;
                case CoverJobStatus::BySerial: icon = ICON_MS_CHECK_CIRCLE, color = IM_COL32(0x2E, 0x9A, 0x4B, 255); break;
                case CoverJobStatus::ByName: icon = ICON_MS_HELP, color = IM_COL32(0xC0, 0x8A, 0x00, 255); break;
                case CoverJobStatus::NotFound: icon = ICON_MS_CANCEL, color = kColTextMuted; break;
                case CoverJobStatus::Failed: icon = ICON_MS_ERROR, color = kColAccent; break;
                case CoverJobStatus::Skipped: icon = ICON_MS_REMOVE, color = kColTextMuted; break;
                default: break;
                }
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", icon);
                ImGui::SameLine();
                ImGui::TextUnformatted(job.title.c_str());
                if (!job.note.empty()) {
                    const float noteW = ImGui::CalcTextSize(job.note.c_str()).x;
                    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + fontSize,
                                             ImGui::GetContentRegionMax().x - noteW));
                    ImGui::TextDisabled("%s", job.note.c_str());
                }
            }
            if (running) {
                ImGui::SetScrollHereY(1.0f);
            }
        }
        ImGui::EndChild();
        if (running) {
            ImGui::TextDisabled("%s", summary.c_str());
        }
    }

    // Footer (Visionmir: a line, the credits on the left and buttons of the same size on the right; while searching
    // only "Parar"; when done, "Fechar" is the main button and "Começar" becomes "Procurar de novo")
    auto startSearch = [&] {
        if (m_coverWorker.joinable()) {
            m_coverWorker.request_stop();
            m_coverWorker.join();
        }
        // The games without a cover (or with one from the internet, if asked to download them again)
        std::vector<CoverJob> newJobs;
        m_coverAlreadyHad = 0;
        std::unordered_map<std::string, int> gamesPerFolder;
        for (const auto &game : m_games) {
            ++gamesPerFolder[game.folder];
        }
        for (const auto &game : m_games) {
            const bool manual =
                !FindCover(game.path, gamesPerFolder[game.folder] == 1, CoverSearchDirs(game.region)).empty();
            const bool online = !ExistingOnlineCover(game.path).empty();
            if (manual || (online && !m_coverRedownload)) {
                ++m_coverAlreadyHad;
                continue;
            }
            newJobs.push_back({.gamePath = game.path,
                               .title = game.title,
                               .serial = SerialOf(game.path),
                               .regionName = CoverRegionName(static_cast<int>(game.region)),
                               .target = OnlineCoverFile(game.path)});
        }
        {
            std::lock_guard lock{m_coverJobsMutex};
            m_coverJobs = std::move(newJobs);
        }
        m_coverJobsRunning = true;
        m_coverWorker = std::jthread([this](std::stop_token stop) {
            size_t index = 0;
            while (!stop.stop_requested()) {
                CoverJob job;
                {
                    std::lock_guard lock{m_coverJobsMutex};
                    if (index >= m_coverJobs.size()) {
                        break;
                    }
                    m_coverJobs[index].status = CoverJobStatus::Working;
                    job = m_coverJobs[index];
                }
                // By disc code; without one (or not in the list), by name, but only a close match
                CoverJobStatus status = CoverJobStatus::BySerial;
                std::string name = covers::NameForSerial(job.serial);
                std::string note = job.serial;
                if (name.empty()) {
                    name = covers::BestNameMatch(job.title, job.regionName);
                    status = CoverJobStatus::ByName;
                    note = name.empty() ? std::string(TR("sem capa no acervo")) : name;
                }
                if (name.empty()) {
                    status = CoverJobStatus::NotFound;
                } else {
                    std::string data;
                    std::string error;
                    if (covers::Download(name, data, error) && WriteFile(job.target, data)) {
                        std::lock_guard lock{m_coverJobsMutex};
                        m_coverJobsDone.emplace_back(job.gamePath, job.target);
                    } else {
                        status = CoverJobStatus::Failed;
                        note = error.empty() ? std::string(TR("não foi possível salvar")) : error;
                    }
                }
                {
                    std::lock_guard lock{m_coverJobsMutex};
                    m_coverJobs[index].status = status;
                    m_coverJobs[index].note = note;
                }
                ++index;
            }
            // Stopped: the ones left are skipped
            {
                std::lock_guard lock{m_coverJobsMutex};
                for (auto &job : m_coverJobs) {
                    if (job.status == CoverJobStatus::Waiting || job.status == CoverJobStatus::Working) {
                        job.status = CoverJobStatus::Skipped;
                    }
                }
            }
            m_coverJobsRunning = false;
        });
    };

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const bool done = !running && (!jobs.empty() || m_coverAlreadyHad > 0);
    const float buttonH = ImGui::GetFrameHeight();
    const float buttonW = std::max({fontSize * 7.0f, ImGui::CalcTextSize(TR("Procurar de novo")).x + style.FramePadding.x * 2.0f,
                                    ImGui::CalcTextSize(TR("Começar")).x + style.FramePadding.x * 2.0f});
    const float mainW = done ? buttonW * 1.25f : buttonW;
    const int buttonCount = running ? 1 : 2;
    const float buttonsW = running ? buttonW : buttonW + mainW + style.ItemSpacing.x;
    const float footerY = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(footerY + (buttonH - fontSize * 0.85f) * 0.5f);
    ImGui::PushFont(nullptr, style.FontSizeBase * 0.85f);
    ImGui::TextDisabled("%s %s", TR("Capas:"), covers::kCredits);
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPos(ImVec2(style.WindowPadding.x + width - buttonsW, footerY));
    (void)buttonCount;
    if (running) {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0xF8, 0x71, 0x71, 255));
        if (ImGui::Button(TR("Parar"), ImVec2(buttonW, buttonH))) {
            m_coverWorker.request_stop();
        }
        ImGui::PopStyleColor();
    } else if (done) {
        if (ImGui::Button(TR("Procurar de novo"), ImVec2(buttonW, buttonH))) {
            startSearch();
        }
        ImGui::SameLine();
        if (AccentButtonLib(TR("Fechar"), ImVec2(mainW, buttonH))) {
            ImGui::CloseCurrentPopup();
        }
    } else {
        if (ImGui::Button(TR("Fechar"), ImVec2(buttonW, buttonH))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (AccentButtonLib(TR("Começar"), ImVec2(buttonW, buttonH))) {
            startSearch();
        }
    }

    ImGui::EndPopup();
}

void GameLibraryView::OpenCoverPicker(const Game &game) {
    if (m_pickerWorker.joinable()) {
        m_pickerWorker.request_stop();
        m_pickerWorker.join();
    }
    m_pickerGame = game.path;
    m_pickerTitle = game.title;
    m_pickerSerial = SerialOf(game.path);
    m_pickerChoice = 0;

    // The disc code's cover first, then the ones with similar names (other regions)
    std::vector<PickerCandidate> candidates;
    if (std::string bySerial = covers::NameForSerial(m_pickerSerial); !bySerial.empty()) {
        candidates.push_back({.name = bySerial, .region = covers::RegionOfCover(bySerial), .bySerial = true});
    }
    for (const auto &name : covers::SearchByName(cheats::online::CleanName(game.title),
                                                  CoverRegionName(static_cast<int>(game.region)), 6)) {
        if (candidates.size() >= 4) {
            break;
        }
        const bool dup = std::any_of(candidates.begin(), candidates.end(),
                                     [&](const PickerCandidate &c) { return c.name == name; });
        if (!dup) {
            candidates.push_back({.name = name, .region = covers::RegionOfCover(name)});
        }
    }
    const fs::path previewDir = OnlineCoverDir() / ".preview";
    {
        std::lock_guard lock{m_pickerMutex};
        for (const auto &old : m_pickerCandidates) {
            if (!old.preview.empty()) {
                ForgetCover(old.preview);
            }
        }
        m_pickerCandidates = candidates;
    }
    m_openCoverPicker = true;

    m_pickerWorker = std::jthread([this, candidates, previewDir](std::stop_token stop) {
        for (size_t i = 0; i < candidates.size() && !stop.stop_requested(); ++i) {
            std::string data;
            std::string error;
            fs::path preview = previewDir / fmt::format("{}.png", i);
            const bool ok = covers::Download(candidates[i].name, data, error) && WriteFile(preview, data);
            std::lock_guard lock{m_pickerMutex};
            if (i < m_pickerCandidates.size()) {
                m_pickerCandidates[i].done = true;
                if (ok) {
                    m_pickerCandidates[i].preview = preview;
                } else {
                    m_pickerCandidates[i].error = error.empty() ? std::string(TR("não foi possível salvar")) : error;
                }
            }
        }
    });
}

void GameLibraryView::DrawCoverPicker() {
    if (m_openCoverPicker) {
        ImGui::OpenPopup("##capa_online");
        m_openCoverPicker = false;
    }
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("##capa_online", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove)) {
        return;
    }
    std::vector<PickerCandidate> candidates;
    {
        std::lock_guard lock{m_pickerMutex};
        candidates = m_pickerCandidates;
    }

    ImGui::PushFont(nullptr, style.FontSizeBase * 1.1f);
    ImGui::TextUnformatted(fmt::format(fmt::runtime(TR("Capa online: {}")), m_pickerTitle).c_str());
    ImGui::PopFont();
    ImGui::Separator();
    ImGui::TextDisabled("%s %s", TR("Código do disco:"),
                        m_pickerSerial.empty() ? TR("(não lido ainda)") : m_pickerSerial.c_str());

    const float cardW = fontSize * 9.0f;
    const float cardH = cardW * 1.4f;
    if (candidates.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("%s", TR("Nenhuma capa encontrada para este jogo no acervo."));
    }
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const auto &c = candidates[i];
        if (i > 0) {
            ImGui::SameLine(0.0f, fontSize * 0.8f);
        }
        ImGui::BeginGroup();
        ImGui::PushID(i);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##card", ImVec2(cardW, cardH)) && !c.preview.empty()) {
            m_pickerChoice = i;
        }
        ImGui::SetItemTooltip("%s", c.name.c_str());
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 max(pos.x + cardW, pos.y + cardH);
        dl->AddRectFilled(pos, max, ImGui::GetColorU32(ImGuiCol_FrameBg), fontSize * 0.25f);
        const Cover *cover = nullptr;
        if (!c.preview.empty()) {
            Game temp{};
            temp.coverPath = c.preview;
            cover = GetCover(temp);
        }
        auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
        if (cover != nullptr && graphics != nullptr && cover->size.x > 0 && cover->size.y > 0) {
            const float aspect = cover->size.x / cover->size.y;
            float w = cardW - 6.0f, h = w / aspect;
            if (h > cardH - 6.0f) {
                h = cardH - 6.0f;
                w = h * aspect;
            }
            const ImVec2 imgMin(pos.x + (cardW - w) * 0.5f, pos.y + (cardH - h) * 0.5f);
            dl->AddImage(graphics->GetImGuiTextureID(cover->texture), imgMin, ImVec2(imgMin.x + w, imgMin.y + h));
        } else {
            const char *text = !c.done ? TR("Baixando...") : (c.error.empty() ? "" : c.error.c_str());
            ImGui::PushTextWrapPos(0.0f);
            const ImVec2 ts = ImGui::CalcTextSize(text, nullptr, false, cardW - fontSize);
            dl->AddText(nullptr, 0.0f, ImVec2(pos.x + (cardW - ts.x) * 0.5f, pos.y + (cardH - ts.y) * 0.5f),
                        kColTextMuted, text, nullptr, cardW - fontSize);
            ImGui::PopTextWrapPos();
        }
        const bool chosen = m_pickerChoice == i;
        dl->AddRect(pos, max, chosen ? kColAccent : ImGui::GetColorU32(ImGuiCol_Border), fontSize * 0.25f, 0,
                    chosen ? 3.0f : 1.0f);
        std::string caption = c.region.empty() ? std::string("?") : c.region;
        if (c.bySerial) {
            caption += fmt::format(" ({})", TR("do código"));
        }
        const float capW = ImGui::CalcTextSize(caption.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (cardW - capW) * 0.5f));
        if (chosen) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kColAccent), "%s", caption.c_str());
        } else {
            ImGui::TextUnformatted(caption.c_str());
        }
        ImGui::PopID();
        ImGui::EndGroup();
    }

    // The covers chosen by hand stay in front of the downloaded one
    {
        std::unordered_map<std::string, int> gamesPerFolder;
        for (const auto &game : m_games) {
            ++gamesPerFolder[game.folder];
        }
        for (const auto &game : m_games) {
            if (game.path == m_pickerGame &&
                !FindCover(game.path, gamesPerFolder[game.folder] == 1, CoverSearchDirs(game.region)).empty()) {
                ImGui::TextDisabled("%s", TR("Este jogo tem uma capa escolhida à mão: ela continua na frente."));
                break;
            }
        }
    }

    ImGui::Spacing();
    const char *cancelLabel = TR("Cancelar");
    const char *useLabel = TR("Usar esta");
    const float buttonsW = ImGui::CalcTextSize(cancelLabel).x + ImGui::CalcTextSize(useLabel).x +
                           style.FramePadding.x * 4.0f + style.ItemSpacing.x;
    const float contentW = std::max(ImGui::GetWindowContentRegionMax().x - style.WindowPadding.x, buttonsW);
    ImGui::SetCursorPosX(style.WindowPadding.x + contentW - buttonsW);
    bool close = false;
    if (ImGui::Button(cancelLabel) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close = true;
    }
    ImGui::SameLine();
    const bool canUse = m_pickerChoice >= 0 && m_pickerChoice < static_cast<int>(candidates.size()) &&
                        !candidates[m_pickerChoice].preview.empty();
    ImGui::BeginDisabled(!canUse);
    if (AccentButtonLib(useLabel) && canUse) {
        const fs::path target = OnlineCoverFile(m_pickerGame);
        std::error_code ec{};
        fs::create_directories(target.parent_path(), ec);
        fs::copy_file(candidates[m_pickerChoice].preview, target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            m_menuMessage = fmt::format(fmt::runtime(TR("Não foi possível copiar a capa: {}")), ec.message());
            m_menuMessageTime = ImGui::GetTime();
        }
        ForgetCover(target);
        RefreshCover(m_pickerGame);
        close = true;
    }
    ImGui::EndDisabled();

    if (close) {
        if (m_pickerWorker.joinable()) {
            m_pickerWorker.request_stop();
        }
        for (const auto &c : candidates) {
            if (!c.preview.empty()) {
                ForgetCover(c.preview);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Visionmir: "Perfil aberto em outro PC"
void GameLibraryView::DrawProfileLockAsk() {
    auto &ask = m_context.profileLockAsk;
    static constexpr const char *kPopupId = "##perfil_outro_pc";
    if (ask.name.empty()) {
        return;
    }
    if (!ImGui::IsPopupOpen(kPopupId)) {
        ImGui::OpenPopup(kPopupId);
    }
    const float fontSize = ImGui::GetFontSize();
    const auto &palette = theme::Current();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kPopupId, nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const float wrapW = fontSize * 24.0f;
    const float avatar = fontSize * 3.0f;
    m_avatars.Draw(ask.name, avatar);
    ImGui::SameLine(0.0f, fontSize * 0.8f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0.0f, (avatar - fontSize * 2.6f) * 0.5f));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(fmt::format(fmt::runtime(TR("O perfil \"{}\" parece aberto em outro PC")), ask.name).c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%s", fmt::format(fmt::runtime(TR("{}, desde {}")), ask.pc, ask.since).c_str());
    ImGui::EndGroup();
    ImGui::Spacing();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapW);
    ImGui::TextUnformatted(TR("Se você jogar nos dois ao mesmo tempo, um save pode apagar o outro. Feche o Visionmir no "
                              "outro PC e espere a nuvem terminar de sincronizar."));
    ImGui::TextDisabled("%s", TR("Se o outro PC desligou sem fechar o Visionmir, pode abrir sem medo."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    const ImGuiStyle &style = ImGui::GetStyle();
    const char *padraoLabel = TR("Usar o perfil Padrão");
    const char *openLabel = TR("Abrir mesmo assim");
    const float buttonsW = ImGui::CalcTextSize(padraoLabel).x + ImGui::CalcTextSize(openLabel).x +
                           style.FramePadding.x * 4.0f + style.ItemSpacing.x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, wrapW - buttonsW));
    if (ImGui::Button(padraoLabel)) {
        ask = {};
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.accentBright);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    if (ImGui::Button(openLabel)) {
        const std::string name = ask.name;
        ask = {};
        ImGui::CloseCurrentPopup();
        user_profiles::Use(m_context, name);
    }
    ImGui::PopStyleColor(4);
    ImGui::EndPopup();
}

} // namespace app::ui
