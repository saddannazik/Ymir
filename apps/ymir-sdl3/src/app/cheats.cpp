#include "cheats.hpp"

#include <cctype>
#include <fstream>
#include <system_error>

namespace app::cheats {

namespace {

    std::string_view Trim(std::string_view s) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
            s.remove_prefix(1);
        }
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
            s.remove_suffix(1);
        }
        return s;
    }

    bool ParseHex(std::string_view s, uint32 &out) {
        if (s.empty()) {
            return false;
        }
        uint32 value = 0;
        for (char c : s) {
            uint32 digit;
            if (c >= '0' && c <= '9') {
                digit = c - '0';
            } else if (c >= 'a' && c <= 'f') {
                digit = c - 'a' + 10;
            } else if (c >= 'A' && c <= 'F') {
                digit = c - 'A' + 10;
            } else {
                return false;
            }
            value = (value << 4) | digit;
        }
        out = value;
        return true;
    }

    template <typename Fn>
    void ForEachLine(const std::string &text, Fn &&fn) {
        size_t start = 0;
        while (start <= text.size()) {
            size_t end = text.find('\n', start);
            if (end == std::string::npos) {
                end = text.size();
            }
            fn(std::string_view(text).substr(start, end - start));
            start = end + 1;
        }
    }

} // namespace

bool ParseLine(std::string_view line, Op &op, bool &ignored) {
    ignored = false;
    line = Trim(line);
    if (line.empty()) {
        ignored = true;
        return true;
    }
    // "AAAAAAAA VVVV" (also accepts no space or several spaces/tabs)
    std::string compact;
    for (char c : line) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            compact += c;
        }
    }
    if (compact.size() != 12) {
        return false;
    }
    // The space, if any, must separate the 8 digits from the 4 digits
    const size_t space = line.find_first_of(" \t");
    if (space != std::string_view::npos && space != 8) {
        return false;
    }
    uint32 first, value;
    if (!ParseHex(std::string_view(compact).substr(0, 8), first) ||
        !ParseHex(std::string_view(compact).substr(8, 4), value)) {
        return false;
    }
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(compact[0])));
    const uint32 address = first & 0x7FFFFFF;
    op.address = address;
    op.value = static_cast<uint16>(value);
    switch (type) {
    case '1':
        op.type = Op::Type::Write16;
        return (address & 1) == 0;
    case '3':
        op.type = Op::Type::Write8;
        return value <= 0xFF;
    case 'D':
        op.type = Op::Type::IfEqual16;
        return (address & 1) == 0;
    case 'F':
    case 'B':
        ignored = true; // Master codes
        return true;
    default: return false;
    }
}

int FindInvalidLine(const std::string &codes) {
    int lineNumber = 0;
    int invalid = 0;
    ForEachLine(codes, [&](std::string_view line) {
        ++lineNumber;
        Op op;
        bool ignored;
        if (invalid == 0 && !ParseLine(line, op, ignored)) {
            invalid = lineNumber;
        }
    });
    return invalid;
}

int CountCodes(const std::string &codes) {
    int count = 0;
    ForEachLine(codes, [&](std::string_view line) {
        Op op;
        bool ignored;
        if (ParseLine(line, op, ignored) && !ignored) {
            ++count;
        }
    });
    return count;
}

std::vector<Op> Compile(const GameCheats &cheats) {
    std::vector<Op> ops;
    if (!cheats.enabled) {
        return ops;
    }
    for (const auto &cheat : cheats.list) {
        if (!cheat.enabled) {
            continue;
        }
        std::vector<Op> cheatOps;
        bool valid = true;
        ForEachLine(cheat.codes, [&](std::string_view line) {
            Op op;
            bool ignored;
            if (!ParseLine(line, op, ignored)) {
                valid = false;
            } else if (!ignored) {
                cheatOps.push_back(op);
            }
        });
        // A condition as the last code would skip the first code of the next cheat
        if (!cheatOps.empty() && cheatOps.back().type == Op::Type::IfEqual16) {
            cheatOps.pop_back();
        }
        if (valid) {
            ops.insert(ops.end(), cheatOps.begin(), cheatOps.end());
        }
    }
    return ops;
}

// File format:
//   # comment
//   ativo=1
//   [Cheat name]
//   ligado=1
//   1606A2F4 0009
GameCheats Load(const std::filesystem::path &file) {
    GameCheats result{};
    std::ifstream in{file, std::ios::binary};
    if (!in) {
        return result;
    }
    std::string rawLine;
    Cheat *current = nullptr;
    while (std::getline(in, rawLine)) {
        std::string_view line = Trim(rawLine);
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
            line = Trim(line.substr(3)); // UTF-8 BOM
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            result.list.push_back({.name = std::string(Trim(line.substr(1, line.size() - 2)))});
            current = &result.list.back();
            continue;
        }
        if (line.rfind("ativo=", 0) == 0) {
            result.enabled = line.substr(6) != "0";
            continue;
        }
        if (current == nullptr) {
            continue;
        }
        if (line.rfind("ligado=", 0) == 0) {
            current->enabled = line.substr(7) != "0";
            continue;
        }
        if (!current->codes.empty()) {
            current->codes += '\n';
        }
        current->codes += line;
    }
    return result;
}

bool Save(const std::filesystem::path &file, const GameCheats &cheats) {
    std::error_code ec{};
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    if (!out) {
        return false;
    }
    out << "# Visionmir - cheats (formato Action Replay)\n";
    out << "ativo=" << (cheats.enabled ? 1 : 0) << "\n";
    for (const auto &cheat : cheats.list) {
        out << "\n[" << cheat.name << "]\n";
        out << "ligado=" << (cheat.enabled ? 1 : 0) << "\n";
        ForEachLine(cheat.codes, [&](std::string_view line) {
            line = Trim(line);
            if (!line.empty()) {
                out << line << "\n";
            }
        });
    }
    return static_cast<bool>(out);
}

} // namespace app::cheats
