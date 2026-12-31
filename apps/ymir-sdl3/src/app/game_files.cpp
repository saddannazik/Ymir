#include "game_files.hpp"

#include <app/services/save_state_service.hpp>

#include <ymir/media/disc.hpp>
#include <ymir/media/loader/loader.hpp>

#include <mutex>
#include <system_error>
#include <unordered_map>

namespace fs = std::filesystem;

namespace app::game_files {

namespace {

    std::string ToUTF8(const fs::path &path) {
        const auto u8 = path.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    fs::path FromUTF8(const std::string &text) {
        return fs::path{std::u8string{text.begin(), text.end()}};
    }

    std::string CleanCode(const std::string &code) {
        std::string out;
        for (char c : code) {
            if (c > ' ' && c < 0x7F && std::string_view{"<>:\"/\\|?*[];="}.find(c) == std::string_view::npos) {
                out += c;
            }
        }
        return out;
    }

} // namespace

std::string DiscCode(const fs::path &discPath) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::string> cache;
    const std::string key = ToUTF8(discPath);
    {
        std::lock_guard lock{mutex};
        if (auto it = cache.find(key); it != cache.end()) {
            return it->second;
        }
    }
    std::string code;
    ymir::media::Disc disc{};
    if (!discPath.empty() && ymir::media::LoadDisc(discPath, disc, false, [](auto, auto) {})) {
        code = CleanCode(disc.header.productNumber);
        // Disc number of multi-disc games ("CD-2/3" -> "-D2"), so that each disc keeps its own files
        const std::string &info = disc.header.deviceInfo;
        const size_t cd = info.find("CD-");
        if (!code.empty() && cd != std::string::npos && cd + 5 < info.size() + 1) {
            const char number = cd + 3 < info.size() ? info[cd + 3] : '\0';
            const size_t slash = info.find('/', cd);
            const char total = slash != std::string::npos && slash + 1 < info.size() ? info[slash + 1] : '\0';
            if (number >= '1' && number <= '9' && total > '1' && total <= '9') {
                code += "-D";
                code += number;
            }
        }
    }
    std::lock_guard lock{mutex};
    cache[key] = code;
    return code;
}

fs::path Find(const fs::path &folder, const fs::path &discPath, const std::string &extension,
              const std::string &knownCode) {
    const std::string name = services::SaveStatesFolderName(discPath);
    const std::string code = knownCode.empty() ? DiscCode(discPath) : CleanCode(knownCode);
    const fs::path plain = folder / FromUTF8(name + extension);
    if (code.empty()) {
        return plain;
    }
    const std::string tag = " [" + code + "]" + extension;
    const fs::path tagged = folder / FromUTF8(name + tag);

    std::error_code ec{};
    if (fs::is_regular_file(tagged, ec)) {
        return tagged;
    }
    // A file from before the disc codes: give it the code
    if (fs::is_regular_file(plain, ec)) {
        fs::rename(plain, tagged, ec);
        return ec ? plain : tagged;
    }
    // The same game with another file name (e.g. on another PC): take its file
    for (const auto &entry : fs::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const std::string file = ToUTF8(entry.path().filename());
        if (file.size() > tag.size() && file.compare(file.size() - tag.size(), tag.size(), tag) == 0) {
            std::error_code ec2{};
            fs::rename(entry.path(), tagged, ec2);
            return ec2 ? entry.path() : tagged;
        }
    }
    return tagged;
}

} // namespace app::game_files
