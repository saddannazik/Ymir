#include "profile_archive.hpp"

#include <app/i18n.hpp>

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace app::profile_archive {

namespace {

    constexpr const char *kLockFileName = ".visionmir-em-uso.txt";

    uint32_t Crc32(const unsigned char *data, size_t size) {
        static const auto table = [] {
            std::array<uint32_t, 256> t{};
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k) {
                    c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                t[i] = c;
            }
            return t;
        }();
        uint32_t crc = 0xFFFFFFFFu;
        for (size_t i = 0; i < size; ++i) {
            crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    std::string ToUTF8(const fs::path &path) {
        const auto u8 = path.generic_u8string();
        return std::string{u8.begin(), u8.end()};
    }

    fs::path FromUTF8(const std::string &text) {
        return fs::path{std::u8string{text.begin(), text.end()}};
    }

    void Put16(std::vector<unsigned char> &out, uint16_t v) {
        out.push_back(static_cast<unsigned char>(v & 0xFF));
        out.push_back(static_cast<unsigned char>(v >> 8));
    }
    void Put32(std::vector<unsigned char> &out, uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            out.push_back(static_cast<unsigned char>((v >> (i * 8)) & 0xFF));
        }
    }
    uint16_t Get16(const unsigned char *p) {
        return static_cast<uint16_t>(p[0] | (p[1] << 8));
    }
    uint32_t Get32(const unsigned char *p) {
        return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }

    bool ReadAll(const fs::path &path, std::vector<unsigned char> &out) {
        std::ifstream in{path, std::ios::binary};
        if (!in) {
            return false;
        }
        out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return true;
    }

    // DOS date/time of now
    void DosNow(uint16_t &time, uint16_t &date) {
        const std::time_t t = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        time = static_cast<uint16_t>((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2));
        date = static_cast<uint16_t>(((std::max(tm.tm_year, 80) - 80) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday);
    }

    struct Entry {
        std::string name; // inside the zip, with '/'
        uint16_t method = 0;
        uint32_t crc = 0;
        uint32_t compSize = 0;
        uint32_t size = 0;
        uint32_t localOffset = 0;
    };

    // Reads the central directory of a zip
    bool ListEntries(const std::vector<unsigned char> &zip, std::vector<Entry> &entries, std::string &error) {
        error = TR("o arquivo não é um .zip válido");
        if (zip.size() < 22) {
            return false;
        }
        // End of central directory: search backwards (there may be a comment)
        size_t eocd = std::string::npos;
        const size_t minPos = zip.size() > 0x10000 + 22 ? zip.size() - 0x10000 - 22 : 0;
        for (size_t i = zip.size() - 22 + 1; i-- > minPos;) {
            if (Get32(&zip[i]) == 0x06054b50) {
                eocd = i;
                break;
            }
        }
        if (eocd == std::string::npos) {
            return false;
        }
        const uint16_t count = Get16(&zip[eocd + 10]);
        size_t pos = Get32(&zip[eocd + 16]);
        for (uint16_t n = 0; n < count; ++n) {
            if (pos + 46 > zip.size() || Get32(&zip[pos]) != 0x02014b50) {
                return false;
            }
            Entry e{};
            e.method = Get16(&zip[pos + 10]);
            e.crc = Get32(&zip[pos + 16]);
            e.compSize = Get32(&zip[pos + 20]);
            e.size = Get32(&zip[pos + 24]);
            const uint16_t nameLen = Get16(&zip[pos + 28]);
            const uint16_t extraLen = Get16(&zip[pos + 30]);
            const uint16_t commentLen = Get16(&zip[pos + 32]);
            e.localOffset = Get32(&zip[pos + 42]);
            if (pos + 46 + nameLen > zip.size()) {
                return false;
            }
            e.name.assign(reinterpret_cast<const char *>(&zip[pos + 46]), nameLen);
            std::replace(e.name.begin(), e.name.end(), '\\', '/');
            entries.push_back(std::move(e));
            pos += 46 + nameLen + extraLen + commentLen;
        }
        error.clear();
        return true;
    }

    // Data of one entry (stored or deflated)
    bool EntryData(const std::vector<unsigned char> &zip, const Entry &e, std::vector<unsigned char> &out,
                   std::string &error) {
        error = TR("o arquivo .zip está danificado");
        const size_t lh = e.localOffset;
        if (lh + 30 > zip.size() || Get32(&zip[lh]) != 0x04034b50) {
            return false;
        }
        const size_t data = lh + 30 + Get16(&zip[lh + 26]) + Get16(&zip[lh + 28]);
        if (data + e.compSize > zip.size()) {
            return false;
        }
        if (e.method == 0) {
            out.assign(zip.begin() + data, zip.begin() + data + e.compSize);
        } else if (e.method == 8) {
            out.resize(e.size);
            const int got = e.size == 0 ? 0
                                        : stbi_zlib_decode_noheader_buffer(reinterpret_cast<char *>(out.data()),
                                                                           static_cast<int>(e.size),
                                                                           reinterpret_cast<const char *>(&zip[data]),
                                                                           static_cast<int>(e.compSize));
            if (got != static_cast<int>(e.size)) {
                return false;
            }
        } else {
            error = TR("o .zip usa uma compressão que o Visionmir não lê");
            return false;
        }
        if (Crc32(out.data(), out.size()) != e.crc) {
            return false;
        }
        error.clear();
        return true;
    }

    // The single top folder of the zip ("Dan/..."), or empty if the files are loose
    std::string RootOf(const std::vector<Entry> &entries) {
        std::string root;
        for (const auto &e : entries) {
            const size_t slash = e.name.find('/');
            if (slash == std::string::npos) {
                return {};
            }
            const std::string first = e.name.substr(0, slash);
            if (root.empty()) {
                root = first;
            } else if (root != first) {
                return {};
            }
        }
        return root;
    }

    // Relative path inside the profile (without the root folder); empty for folders
    std::string Relative(const Entry &e, const std::string &root) {
        std::string rel = root.empty() ? e.name : e.name.substr(root.size() + 1);
        if (rel.empty() || rel.back() == '/') {
            return {};
        }
        return rel;
    }

    bool SafeRelative(const std::string &rel) {
        if (rel.empty() || rel[0] == '/' || rel.find(':') != std::string::npos) {
            return false;
        }
        size_t start = 0;
        while (start <= rel.size()) {
            const size_t end = rel.find('/', start);
            const std::string part = rel.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (part == "..") {
                return false;
            }
            if (end == std::string::npos) {
                break;
            }
            start = end + 1;
        }
        return true;
    }

} // namespace

bool Export(const fs::path &folder, const std::string &rootName, const fs::path &zipPath, bool includeStates,
            std::string &error) {
    std::vector<unsigned char> zip;
    std::vector<unsigned char> central;
    uint16_t count = 0;
    uint16_t dosTime = 0, dosDate = 0;
    DosNow(dosTime, dosDate);

    std::error_code ec{};
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            continue;
        }
        const fs::path rel = it->path().lexically_relative(folder);
        const std::string relText = ToUTF8(rel);
        if (relText == kLockFileName) {
            continue;
        }
        if (!includeStates && (relText.starts_with("States/") || relText == "States")) {
            continue;
        }
        std::vector<unsigned char> data;
        if (!ReadAll(it->path(), data)) {
            error = TR("não foi possível ler ") + relText;
            return false;
        }
        if (data.size() >= 0xFFFFFFFFull || zip.size() + data.size() >= 0xF0000000ull || count == 0xFFFF) {
            error = TR("o perfil é grande demais para um .zip");
            return false;
        }
        const std::string name = rootName + "/" + relText;
        const uint32_t crc = Crc32(data.data(), data.size());
        const uint32_t offset = static_cast<uint32_t>(zip.size());
        const uint32_t size = static_cast<uint32_t>(data.size());

        // Local header (stored, UTF-8 name)
        Put32(zip, 0x04034b50);
        Put16(zip, 20);
        Put16(zip, 0x0800);
        Put16(zip, 0);
        Put16(zip, dosTime);
        Put16(zip, dosDate);
        Put32(zip, crc);
        Put32(zip, size);
        Put32(zip, size);
        Put16(zip, static_cast<uint16_t>(name.size()));
        Put16(zip, 0);
        zip.insert(zip.end(), name.begin(), name.end());
        zip.insert(zip.end(), data.begin(), data.end());

        // Central directory entry
        Put32(central, 0x02014b50);
        Put16(central, 20);
        Put16(central, 20);
        Put16(central, 0x0800);
        Put16(central, 0);
        Put16(central, dosTime);
        Put16(central, dosDate);
        Put32(central, crc);
        Put32(central, size);
        Put32(central, size);
        Put16(central, static_cast<uint16_t>(name.size()));
        Put16(central, 0);
        Put16(central, 0);
        Put16(central, 0);
        Put16(central, 0);
        Put32(central, 0);
        Put32(central, offset);
        central.insert(central.end(), name.begin(), name.end());
        ++count;
    }
    if (ec) {
        error = TR("não foi possível ler a pasta do perfil: ") + ec.message();
        return false;
    }

    const uint32_t centralOffset = static_cast<uint32_t>(zip.size());
    zip.insert(zip.end(), central.begin(), central.end());
    Put32(zip, 0x06054b50);
    Put16(zip, 0);
    Put16(zip, 0);
    Put16(zip, count);
    Put16(zip, count);
    Put32(zip, static_cast<uint32_t>(central.size()));
    Put32(zip, centralOffset);
    Put16(zip, 0);

    std::ofstream out{zipPath, std::ios::binary | std::ios::trunc};
    if (!out) {
        error = TR("não foi possível criar o arquivo .zip");
        return false;
    }
    out.write(reinterpret_cast<const char *>(zip.data()), static_cast<std::streamsize>(zip.size()));
    if (!out) {
        error = TR("não foi possível gravar o arquivo .zip");
        return false;
    }
    return true;
}

bool Read(const fs::path &zipPath, Info &info, std::string &error) {
    info = {};
    std::vector<unsigned char> zip;
    if (!ReadAll(zipPath, zip)) {
        error = TR("não foi possível abrir o arquivo");
        return false;
    }
    std::vector<Entry> entries;
    if (!ListEntries(zip, entries, error)) {
        return false;
    }
    info.rootName = RootOf(entries);
    for (const auto &e : entries) {
        const std::string rel = Relative(e, info.rootName);
        if (rel.empty()) {
            continue;
        }
        info.bytes += e.size;
        if (rel.starts_with("States/")) {
            ++info.saveStates;
        }
        if (info.photo.empty() && (rel == "avatar.png" || rel == "avatar.jpg" || rel == "avatar.jpeg")) {
            std::string ignored;
            EntryData(zip, e, info.photo, ignored);
        }
    }
    if (info.rootName.empty()) {
        // loose files: the profile's name comes from the file name
        info.rootName = ToUTF8(zipPath.stem());
        const std::string suffix = " - perfil Visionmir";
        if (info.rootName.ends_with(suffix)) {
            info.rootName.resize(info.rootName.size() - suffix.size());
        }
    }
    return true;
}

bool Extract(const fs::path &zipPath, const fs::path &destFolder, std::string &error) {
    std::vector<unsigned char> zip;
    if (!ReadAll(zipPath, zip)) {
        error = TR("não foi possível abrir o arquivo");
        return false;
    }
    std::vector<Entry> entries;
    if (!ListEntries(zip, entries, error)) {
        return false;
    }
    const std::string root = RootOf(entries);
    std::error_code ec{};
    fs::create_directories(destFolder, ec);
    for (const auto &e : entries) {
        const std::string rel = Relative(e, root);
        if (rel.empty() || rel == kLockFileName) {
            continue;
        }
        if (!SafeRelative(rel)) {
            continue; // never writes outside the profile's folder
        }
        std::vector<unsigned char> data;
        if (!EntryData(zip, e, data, error)) {
            return false;
        }
        const fs::path target = destFolder / FromUTF8(rel);
        fs::create_directories(target.parent_path(), ec);
        std::ofstream out{target, std::ios::binary | std::ios::trunc};
        out.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!out) {
            error = TR("não foi possível gravar ") + rel;
            return false;
        }
    }
    return true;
}

} // namespace app::profile_archive
